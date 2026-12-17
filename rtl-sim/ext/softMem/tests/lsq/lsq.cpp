// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "support.hpp"
using namespace tests;

// AnserCore queue contract, not ISA timing.
static void forwarding() {
  StandaloneMemory ram;
  ram.write_word(0, 0x1122334455667788ULL, 255);
  auto cfg = actual();
  cfg.sta = cfg.std_ports = 2;
  cfg.loads = 4;
  cfg.dispatch_width = 6;
  Model m(ram, cfg);
  auto s = inst(252, Op::SH, 216, 10), t = inst(253, Op::SB, 216, 11);
  auto l = inst(254, Op::LD, 216, 12), b = inst(255, Op::LBU, 217, 12);
  auto h = inst(0, Op::LHU, 218, 12), w = inst(1, Op::LWU, 219, 12);
  auto &o = m.step(issue({s, t, l, b, h, w},
                         {addr(l), data(t, 0xcc), addr(t, A + 3, 1),
                          addr(b, A + 3, 1), addr(s, A + 2), addr(h, A + 2, 2),
                          addr(w, A, 3), data(s, 0xaabb, 1)},
                         252));
  CHECK(o.loads[0].result->value == 0x11223344ccbb7788ULL);
  CHECK(o.loads[1].result->value == 0xcc);
  CHECK(o.loads[2].result->value == 0xccbb);
  CHECK(o.loads[3].result->value == 0xccbb7788);
  CHECK(o.completions[0]->id == s.key.id && o.completions[1]->id == s.key.id);
  CHECK(ram.read_word(0) == 0x1122334455667788ULL);
  CHECK(m.step(issue({}, {}, 252)).completions[0]->id == t.key.id);
  m.step(retire(252, 4, 2, 2));
  CHECK(ram.read_word(0) == 0x11223344ccbb7788ULL);
  m.step(retire(0, 2, 2, 0));
  CHECK(m.occupancy() == Counts{});
}

static void raw() {
  StandaloneMemory ram;
  Model m(ram, actual());
  auto old = inst(14, Op::SD), mid = inst(15, Op::SD), l = inst(16, Op::LD);
  // Equal data still changes the source.
  CHECK(!m.step(issue({old, l}, {addr(l)})).loads[0].result);
  auto &r = m.step(issue({}, {addr(old), data(old, 0)}));
  CHECK(r.loads[0].result->replay && !r.loads[0].result->int_wen &&
        !r.loads[0].result->fp_wen && r.loads[0].result->fault == Fault::NONE);
  CHECK(!m.step({}).loads[0].result);
  m.step(retire(14, 1, 0, 1));
  m.step(flush(16));
  CHECK(m.step({}).cancel == Counts{1, 0});

  // An intervening full-width writer masks the late alias.
  CHECK(!m.step(issue({old, mid, l}, {addr(mid), data(mid, 0xf0), addr(l)}))
             .loads[0]
             .result);
  auto value =
      m.step(issue({}, {addr(old), data(old, 0x11)})).loads[0].result.value();
  CHECK(!value.replay && value.value == 0xf0);
  m.step(retire(14, 3, 1, 2));

  mid.op = Op::SB;
  m.step(issue({old, mid, l}, {addr(mid), data(mid, 0x33), addr(l)}));
  CHECK(m.step(issue({}, {addr(old)})).loads[0].result->replay);
  m.step(flush(14));

  // A known alias with missing data must wait, then read the supplied value.
  CHECK(!m.step(issue({old, l}, {addr(old), addr(l)})).loads[0].result);
  CHECK(m.step(issue({}, {data(old, 0x42)})).loads[0].result->value == 0x42);
  m.step(flush(14));
  CHECK(ram.read_word(0) == 0xf0);

  // A forwarded source may retire while another store is unresolved.
  m.step(issue({old, mid, l}, {addr(old), data(old, 0x1234), addr(l)}));
  m.step(retire(14, 1, 0, 1));
  auto r2 = m.step(issue({}, {addr(mid, A + 8)})).loads[0].result.value();
  CHECK(r2.value == 0x1234 && !r2.replay);
  m.step(flush(15));

  Config cfg = actual();
  cfg.speculate = false;
  Model conservative(ram, cfg);
  conservative.step(issue({old, l}, {addr(l)}));
  CHECK(!conservative.step(issue({}, {addr(old)})).loads[0].result);
  auto safe =
      conservative.step(issue({}, {data(old, 87)})).loads[0].result.value();
  CHECK(!safe.replay && safe.value == 87);
}

static void recovery() {
  StandaloneMemory ram;
  Model m(ram, actual());
  // Full 8-bit logical tags 216 and 0 collide under naive modulo 72.
  for (unsigned i = 0; i < 72; i += 4) {
    CycleInput in;
    for (unsigned j = i; j < i + 4; ++j)
      in.allocations.push_back(
          inst((220 + j) & 255, Op::LD, (216 + j) & 255, 0));
    m.step(in);
  }
  CHECK(m.occupancy() == Counts{72, 0});
  CHECK(m.step(flush(0)).cancel == Counts{});
  CHECK(m.occupancy() == Counts{36, 0});
  CHECK(m.step(flush(227, false)).cancel == Counts{36, 0});
  CHECK(m.occupancy() == Counts{8, 0});
  CHECK(m.step(flush(220)).cancel == Counts{28, 0});
  CHECK(m.step({}).cancel == Counts{8, 0});
  CHECK(m.occupancy() == Counts{});

  for (unsigned i = 0; i < 64; i += 4) {
    CycleInput in;
    for (unsigned j = i; j < i + 4; ++j)
      in.allocations.push_back(inst(j, Op::ADD_D));
    m.step(in);
  }
  m.step(flush(0));
  CHECK(m.step({}).cancel == Counts{64, 64});

  auto a = inst(40, Op::LD), b = inst(41, Op::SD), c = inst(42, Op::LD);
  auto d = inst(43, Op::SD), e = inst(44, Op::LD);
  m.step(issue({a, b, c, d}, {addr(a), addr(b), data(b, 0x99)}));
  auto combined = retire(40, 2, 1, 1);
  combined.allocations = {e};
  combined.requests = {data(d, 0x55), addr(c)};
  combined.flush = Redirect{42, true};
  m.step(combined);
  CHECK(m.occupancy() == Counts{});
  CHECK(m.step({}).cancel == Counts{2, 1});
  CHECK(ram.read_word(0) == 0x99);

  // Same physical index after a redirect is a fresh allocation.
  m.step(issue({c}, {addr(c)}));
  m.step(retire(42, 1, 1, 0));
  CHECK(m.occupancy() == Counts{});
}

static void invalid_events() {
  StandaloneMemory ram;
  Model m(ram);
  auto s = inst(3, Op::SD);
  rejects([&] { m.step(issue({}, {addr(s)})); });
  m.reset();
  m.step(issue({s}, {data(s, 1)}));
  rejects([&] { m.step(issue({}, {data(s, 2)})); });
  m.reset();
  m.step(issue({s}, {addr(s), data(s, 1)}));
  rejects([&] { m.step(retire(3, 1, 0, 0)); });
  CHECK(ram.read_word(0) == 0);
  m.reset();
  m.step(issue({s}, {}));
  rejects([&] { m.step(retire(3, 1, 0, 1)); });
}
int main() {
  forwarding();
  raw();
  recovery();
  invalid_events();
  std::cout << "PASS LSQ multiport, forwarding, RAW, wrap and cancellation\n";
}
