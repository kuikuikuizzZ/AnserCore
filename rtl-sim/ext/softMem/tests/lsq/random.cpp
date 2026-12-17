// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "support.hpp"

#include <algorithm>
#include <deque>
#include <numeric>
#include <random>
#include <sstream>

using namespace tests;

// Independent byte RAM, architectural order only. No load/extend/atomic
// helpers from the implementation are used to compute expectations.
struct Reference {
  std::array<uint8_t, 64> bytes{};
  std::optional<unsigned> reservation;
  uint64_t read(unsigned offset, unsigned size) const {
    uint64_t value = 0;
    for (unsigned b = 0; b < size; ++b)
      value |= uint64_t(bytes[offset + b]) << (8 * b);
    return value;
  }
  void write(unsigned offset, unsigned size, uint64_t value) {
    for (unsigned b = 0; b < size; ++b)
      bytes[offset + b] = value >> (8 * b);
    if (reservation && offset / 8 == *reservation / 8)
      reservation.reset();
  }
};

struct Item {
  Allocation a;
  bool load;
  bool atomic;
  unsigned offset;
  unsigned size;
  uint64_t value;
  bool address_issued = false, data_issued = false, address_done = false,
       data_done = false;
  bool replay = false;
  uint64_t returned = 0;
  bool done() const { return address_done && (load || atomic || data_done); }

  void retire(Reference &ref) const {
    uint64_t expected = ref.read(offset, size);
    if (atomic) {
      switch (a.op) {
      case Op::LR_D:
        ref.reservation = offset;
        break;
      case Op::SC_D:
        expected = (ref.reservation == offset) ? 0 : 1;
        ref.reservation.reset();
        if (!expected)
          ref.write(offset, 8, value);
        break;
      case Op::ADD_D:
        ref.write(offset, 8, expected + value);
        break;
      default:
        throw std::logic_error("unexpected atomic");
      }
    } else if (!load) {
      ref.write(offset, size, value);
      return;
    }
    CHECK(!replay && returned == expected);
  }
};

static void run(uint64_t seed, unsigned loads, unsigned stores) {
  std::mt19937_64 rng(seed);
  Config cfg;
  cfg.loads = loads;
  cfg.sta = cfg.std_ports = stores;
  cfg.early_wakeup = seed & 1;
  cfg.load_latency = 1 + seed % 6;
  cfg.device_latency = 1 + seed % 4;
  cfg.stall = [&](uint64_t, Port, unsigned) { return rng() % 5 == 0; };
  StandaloneMemory ram(A, 64);
  Reference ref;
  Model model(ram, cfg);
  std::deque<Item> queue;
  std::deque<std::string> trace;
  unsigned rob = 249, lq = 248, sq = 250;
  unsigned retired = 0, replays = 0, cycles = 0, cancelled = 0;
  Counts prior;
  auto find = [&](Id id) -> Item & {
    for (auto &x : queue)
      if (x.a.key.id == id)
        return x;
    throw std::logic_error("orphan completion");
  };
  try {
    while (retired < 5000 || !queue.empty()) {
      CHECK(++cycles < 250000);
      CycleInput in;
      const auto &last = model.outputs();
      in.commit.head = queue.empty() ? rob : queue.front().a.key.id.rob;
      if (last.non_spec_request)
        in.grant = last.non_spec_request;
      const auto MAX_RETIRE = 1 + rng() % 4;
      while (!queue.empty() && queue.front().done() && !queue.front().replay &&
             in.commit.count < MAX_RETIRE) {
        const auto &x = queue.front();
        x.retire(ref);
        in.commit.release.loads += x.load || x.atomic;
        in.commit.release.stores += !x.load;
        ++in.commit.count;
        ++retired;
        queue.pop_front();
      }
      Counts killed;
      if (!queue.empty() &&
          (queue.front().replay || (queue.size() > 5 && rng() % 43 == 0))) {
        // An independent branch can discard a suffix, never an authorized head.
        const unsigned BEGIN =
            queue.front().replay ? 0 : 1 + rng() % (queue.size() - 1);
        if (BEGIN == 0)
          ++replays;
        rob = queue[BEGIN].a.key.id.rob;
        in.flush = Redirect{rob, true};
        while (queue.size() > BEGIN) {
          const Item &x = queue.back();
          killed.loads += x.load || x.atomic;
          killed.stores += !x.load;
          ++cancelled;
          queue.pop_back();
        }
        lq = (lq - killed.loads) & 255;
        sq = (sq - killed.stores) & 255;
      } else if (retired < 5000) {
        const unsigned COUNT = rng() % 5;
        for (unsigned i = 0; i < COUNT && queue.size() < 22; ++i) {
          const bool ATOMIC = rng() % 24 == 0;
          const bool LOAD = !ATOMIC && (rng() & 1);
          const unsigned LOG = ATOMIC ? 3 : rng() % 4;
          const unsigned SIZE = 1u << LOG, OFFSET = (rng() % 32) & ~(SIZE - 1);
          static const Op LD[] = {Op::LBU, Op::LHU, Op::LWU, Op::LD};
          static const Op ST[] = {Op::SB, Op::SH, Op::SW, Op::SD};
          static const Op AM[] = {Op::LR_D, Op::SC_D, Op::ADD_D};
          const Op OP = ATOMIC ? AM[rng() % 3] : LOAD ? LD[LOG] : ST[LOG];
          auto a = inst(rob, OP, lq, sq);
          in.allocations.push_back(a);
          queue.push_back({a, LOAD, ATOMIC, OFFSET, SIZE, rng()});
          rob = (rob + 1) & 255;
          lq = (lq + (LOAD || ATOMIC)) & 255;
          sq = (sq + (!LOAD)) & 255;
        }
      }

      std::vector<unsigned> indices(queue.size());
      std::iota(indices.begin(), indices.end(), 0);
      std::shuffle(indices.begin(), indices.end(), rng);
      unsigned ld = 0, sta = 0, std_lane = 0;
      for (auto i : indices) {
        auto &x = queue[i];
        unsigned &port = x.load ? ld : sta;
        const unsigned LIMIT = x.load ? loads : stores;
        if (!x.address_issued && port < LIMIT && rng() % 3) {
          if (last.ready[port + (x.load ? 0 : loads)]) {
            in.requests.push_back(addr(x.a, A + x.offset, port));
            x.address_issued = true;
          }
          ++port;
        }
        if (!x.load && !x.data_issued && std_lane < stores && rng() % 3) {
          if (last.ready[std_lane + loads + stores]) {
            in.requests.push_back(data(x.a, x.value, std_lane));
            x.data_issued = true;
          }
          ++std_lane;
        }
      }
      std::ostringstream line;
      line << cycles << " head=" << in.commit.head
           << " retire=" << in.commit.count
           << " alloc=" << in.allocations.size()
           << " flush=" << (in.flush ? int(in.flush->rob) : -1);
      for (auto &r : in.requests)
        line << " " << int(r.port) << "." << r.lane << "@" << r.key.id.rob;
      trace.push_back(line.str());
      if (trace.size() > 16)
        trace.pop_front();
      const auto &out = model.step(in);
      CHECK(out.cancel == prior);
      prior = killed;
      for (auto &lane : out.loads)
        if (lane.result) {
          const auto &r = *lane.result;
          auto &x = find(r.id);
          CHECK(!x.address_done && (x.load || x.atomic) &&
                r.fault == Fault::NONE);
          CHECK(r.int_wen != r.replay && !r.fp_wen &&
                (!x.atomic || out.non_spec_done == r.id));
          x.address_done = true;
          x.returned = r.value;
          x.replay = r.replay;
        }
      for (auto &event : out.completions)
        if (event) {
          auto &x = find(event->id);
          CHECK(!x.load && !x.atomic && event->fault == Fault::NONE);
          auto &flag = event->half ? x.data_done : x.address_done;
          CHECK(!flag);
          flag = true;
        }
      Counts occ;
      for (const auto &x : queue) {
        occ.loads += x.load || x.atomic;
        occ.stores += !x.load;
      }
      CHECK(model.occupancy() == occ);
      // Authorized atomics can lead the retirement model by one transaction.
      if (queue.empty() || !queue.front().atomic || !queue.front().address_done)
        CHECK(std::equal(ref.bytes.begin(), ref.bytes.end(),
                         ram.bytes().begin()));
    }
    CHECK(model.step({}).cancel == prior);
    CHECK(model.occupancy() == Counts{} && replays && cancelled);
    std::cout << "PASS random seed=" << seed << " lanes=" << loads << "L/"
              << stores << "S retired=" << retired << " replays=" << replays
              << " cancelled=" << cancelled << " cycles=" << cycles << "\n";
  } catch (...) {
    std::cerr << "FAIL seed=" << seed << "\n";
    for (auto &line : trace)
      std::cerr << line << "\n";
    throw;
  }
}

int main(int argc, char **argv) {
  const auto SEED = argc > 1 ? std::stoull(argv[1], nullptr, 0) : 20261215;
  run(SEED, 1, 1);
  run(SEED + 1, 2, 1);
  run(SEED + 2, 2, 2);
  run(SEED + 3, 4, 2);
}
