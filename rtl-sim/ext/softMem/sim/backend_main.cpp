// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "simulation.hpp"
#include "support.hpp"
#include <cstdlib>

using namespace tests;
namespace {
// Directed independent encodings, manual #ldst, #ext:zalrsc, #ext:zaamo.
uint32_t addi(unsigned rd, unsigned rs, unsigned imm) {
  return (imm << 20) | (rs << 15) | (rd << 7) | 0x13;
}
uint32_t load(unsigned rd, unsigned rs, unsigned imm) {
  return (imm << 20) | (rs << 15) | (rd << 7) | 0x3003;
}
uint32_t store(unsigned value, unsigned rs, unsigned imm) {
  return ((imm & 0xfe0) << 20) | (value << 20) | (rs << 15) |
         ((imm & 31) << 7) | 0x3023;
}
uint32_t amo(unsigned funct, unsigned rd, unsigned rs, unsigned value) {
  return (funct << 27) | (3 << 25) | (value << 20) | (rs << 15) | (rd << 7) |
         0x302f;
}
struct Driver {
  StandaloneMemory ram{0x1000, 65536};
  TestDevice device;
  Simulation sim;
  VTop &t;
  unsigned pc = 0x1000;
  unsigned steps = 0, results = 0, replays = 0, grants = 0, cancelled = 0;
  uint64_t last = 0;

  explicit Driver(Config cfg) : sim(ram, cfg, &device), t(sim.top) {
    t.valid = t.mtip = 0;
    sim.reset();
    for (unsigned i = 0; i < 4; ++i)
      step();
  }
  void step() {
    t.eval();
    const auto &o = sim.model().outputs();
    if (std::getenv("SOFTMEM_TRACE")) {
      std::cerr << "cycle " << steps << " head " << +t.head << " rob "
                << +t.occupancy << " pending " << +t.pending << " retired "
                << t.retired << " mcause " << t.cause << " redirect "
                << +t.redirect << " lqFree " << +t.lqFree << " sqFree "
                << +t.sqFree << "\n";
    }
    if (o.non_spec_done)
      ++grants;
    if (t.replay)
      ++replays;
    for (const auto &l : o.loads) {
      if (l.cancel)
        ++cancelled;
      if (l.result && l.result->fault == Fault::NONE && !l.result->replay) {
        ++results;
        last = l.result->value;
      }
    }
    sim.tick();
    ++steps;
  }
  template <class Predicate> void until(Predicate done) {
    for (unsigned i = 0; i < 500; ++i) {
      t.eval();
      if (done())
        return;
      step();
    }
    throw std::runtime_error("backend timeout at PC " + std::to_string(pc) +
                             " head " + std::to_string(t.head) + " retired " +
                             std::to_string(t.retired) + " mcause " +
                             std::to_string(t.cause) + " tval " +
                             std::to_string(t.tval));
  }
  void send(unsigned insn) {
    t.valid = 1;
    t.pc = pc;
    t.instruction = insn;
    until([&] { return t.ready; });
    step();
    t.valid = 0;
    pc += 4;
  }
  void execute(unsigned insn) {
    uint64_t next = t.retired + 1;
    send(insn);
    until(
        [&] { return t.retired == next && t.occupancy == 0 && !t.recovering; });
    CHECK(sim.model().occupancy() == Counts{});
  }
};

void basic(bool early) {
  auto cfg = dpi::configuration();
  cfg.early_wakeup = early;
  cfg.device_latency = 7;
  Driver d(cfg);
  // x1 = 0x1400 using ADDI only, also valid on ExuBlockStub.
  d.execute(addi(1, 0, 0x500));
  d.execute(addi(1, 1, 0x500));
  d.execute(addi(1, 1, 0x500));
  d.execute(addi(1, 1, 0x500));
  d.execute(addi(2, 0, 0x55));
  d.execute(store(2, 1, 0));
  CHECK(d.ram.read_word(0x400) == 0x55);
  d.execute(load(3, 1, 0));
  CHECK(d.last == 0x55);
  d.execute(addi(4, 3, 1));
  d.execute(store(4, 1, 8));
  CHECK(d.ram.read_word(0x408) == 0x56);
  d.execute(amo(0, 5, 1, 2)); // AMOADD.D
  CHECK(d.last == 0x55 && d.ram.read_word(0x400) == 0xaa);
  d.execute(amo(2, 6, 1, 0)); // LR.D
  CHECK(d.last == 0xaa);
  d.execute(amo(3, 7, 1, 2)); // SC.D
  CHECK(d.last == 0 && d.ram.read_word(0x400) == 0x55);
  d.execute(amo(3, 7, 1, 4));
  CHECK(d.last == 1 && d.ram.read_word(0x400) == 0x55);
  d.execute(addi(8, 0, 0x600));
  d.execute(load(9, 8, 0));
  CHECK(d.last == 0x99 && d.device.reads == 1);
  d.execute(store(2, 8, 0));
  CHECK(d.device.writes == 1 && d.device.reg == 0x55 && d.grants == 6);
  d.execute(0x0ff0000f); // FENCE rw,rw with full predecessor/successor masks
  for (unsigned i = 0; i < 8; ++i)
    d.step();
  CHECK(d.t.lqFree == 72 && d.t.sqFree == 64);
  CHECK(!d.t.cause);
  std::cout << "PASS Backend RAM, AMO, LR/SC, MMIO, FENCE early=" << early
            << "\n";
}

void raw_replay() {
  auto cfg = dpi::configuration();
  unsigned retries = 0;
  cfg.attempt = [&](uint64_t, const Request &r) {
    if (r.port == Port::ADDRESS && retries < 2) {
      ++retries;
      return Attempt{true, false};
    }
    return Attempt{};
  };
  Driver d(cfg);
  d.execute(addi(1, 0, 0x500));
  d.execute(addi(1, 1, 0x500));
  d.execute(addi(1, 1, 0x500));
  d.execute(addi(1, 1, 0x500));
  d.execute(addi(2, 0, 0x66));
  d.send(store(2, 1, 0));
  const auto REPLAY_PC = d.pc;
  d.send(load(3, 1, 0));
  d.send(store(3, 1, 8));
  d.until([&] { return d.t.replay; });
  CHECK(d.t.redirectTarget == REPLAY_PC && retries == 2 && d.results == 0);
  d.step();
  d.until([&] {
    return !d.t.recovering && !d.t.occupancy && d.t.lqFree == 72 &&
           d.t.sqFree == 64;
  });
  CHECK(d.replays == 1 && d.cancelled == 1 && d.ram.read_word(0x400) == 0x66);
  CHECK(d.ram.read_word(0x408) == 0 && d.sim.model().occupancy() == Counts{});
  d.pc = REPLAY_PC;
  d.execute(load(3, 1, 0));
  d.execute(store(3, 1, 8));
  CHECK(d.ram.read_word(0x408) == 0x66 && d.results == 1);
  std::cout << "PASS Backend RAW replay, cancel/retry, PC redirect and "
               "wrong-path suppression\n";
}

void mmio_error(bool write) {
  Driver d(dpi::configuration());
  d.execute(addi(3, 0, 0x600));
  d.execute(addi(4, 0, 0x75));
  d.device.fail_next = true;
  d.send(write ? store(4, 3, 0) : load(5, 3, 0));
  d.until([&] { return d.t.cause == (write ? 7u : 5u); });
  CHECK(d.t.tval == 0x600 && d.t.epc == 0x1008 && d.t.retired == 2);
  d.until([&] {
    return !d.t.recovering && !d.t.occupancy && d.t.lqFree == 72 &&
           d.t.sqFree == 64;
  });
  CHECK(d.device.reg == 0x99 && d.grants == 1);
  d.execute(write ? store(4, 3, 0) : load(5, 3, 0));
  CHECK(d.grants == 2 && d.device.reads + d.device.writes == 2);
  CHECK(write ? d.device.reg == 0x75 : d.last == 0x99);
  std::cout << "PASS Backend MMIO fault, grant and ROB reuse write=" << write
            << "\n";
}

void interrupt(bool write) {
  auto cfg = dpi::configuration();
  cfg.device_latency = 16;
  Driver d(cfg);
  d.execute(addi(1, 0, 0x400));
  d.execute(0x30509073); // CSRW mtvec,x1
  d.execute(addi(1, 0, 0x80));
  d.execute(0x30409073); // CSRW mie,x1
  d.execute(addi(1, 0, 8));
  d.execute(0x30009073); // CSRW mstatus,x1
  for (unsigned i = 0; i < 15; ++i)
    d.step();
  d.execute(addi(3, 0, 0x600));
  d.execute(addi(4, 0, 0x22));
  d.send(write ? store(4, 3, 0) : load(5, 3, 0));
  d.until([&] { return d.sim.model().outputs().mmio_busy; });
  d.t.mtip = 1;
  for (unsigned i = 0; i < 8; ++i) {
    CHECK(d.t.cause == 0 && d.grants == 0 && !d.device.writes &&
          !d.device.reads);
    d.step();
  }
  d.until([&] { return d.t.redirect; });
  CHECK(d.t.redirectTarget == 0x400 && d.grants == 1 &&
        d.device.reads + d.device.writes == 1);
  CHECK(d.t.cause == 0x8000000000000007ULL && d.t.epc == d.pc &&
        d.t.retired == 9);
  CHECK(write ? d.device.reg == 0x22 : d.last == 0x99);
  d.t.mtip = 0;
  d.step();
  d.until([&] {
    return !d.t.recovering && !d.t.occupancy && d.t.lqFree == 72 &&
           d.t.sqFree == 64;
  });
  std::cout << "PASS Backend precise interrupt during MMIO write=" << write
            << "\n";
}

void faults() {
  Driver d(dpi::configuration());
  d.send(load(0, 0, 7)); // Even x0 must report an invalid address.
  d.until([&] { return d.t.cause == 4; });
  CHECK(d.t.epc == 0x1000 && d.t.tval == 7 && d.t.retired == 0);
  d.until([&] {
    return !d.t.recovering && d.t.occupancy == 0 && d.t.lqFree == 72;
  });
  CHECK(d.sim.model().occupancy() == Counts{});
  std::cout << "PASS Backend precise load misalignment and LSQ recovery\n";
}
} // namespace

int main() {
  Verilated::randReset(0);
  basic(false);
  basic(true);
  faults();
  raw_replay();
  mmio_error(false);
  mmio_error(true);
  interrupt(false);
  interrupt(true);
}
