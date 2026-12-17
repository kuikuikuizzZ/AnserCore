// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "support.hpp"
using namespace tests;

// AnserCore IQ ownership and C0/C3 timing. The input edge returns next-cycle
// signals.
static void wakeups() {
  StandaloneMemory ram;
  Model m(ram);
  auto s = inst(3, Op::SD), a = inst(4, Op::LD), b = inst(5, Op::LD);
  auto &c0 = m.step(issue({s, a, b}, {addr(a), addr(b, A + 8, 1)}));
  CHECK(c0.loads[0].wakeup && c0.loads[1].wakeup && !c0.loads[0].result);
  CHECK(!m.step({}).loads[0].result);
  CHECK(!m.step(issue({}, {addr(s), data(s, 0x22)})).loads[1].result);
  auto &c3 = m.step({});
  CHECK(c3.loads[0].cancel == a.key.id && !c3.loads[0].result);
  CHECK(!c3.loads[1].cancel && c3.loads[1].result->id == b.key.id);
  CHECK(m.step({}).loads[0].result->replay);
  CHECK(!m.step({}).loads[0].result);
  m.step(flush(3));

  m.step(issue({s, a}, {addr(a)}));
  m.step({});
  m.step({});
  CHECK(!m.step(flush(4)).loads[0].cancel);
  CHECK(m.step({}).cancel == Counts{1, 0});
  m.step(flush(3));

  Config cfg;
  cfg.load_latency = 7;
  Model slow(ram, cfg);
  slow.step(issue({a}, {addr(a)}));
  for (unsigned i = 1; i < 6; ++i) {
    auto &o = slow.step({});
    CHECK(!o.feedback[0].early && !o.loads[0].result);
    CHECK(bool(o.loads[0].cancel) == (i == 3));
  }
  CHECK(slow.step({}).loads[0].result->id == a.key.id);
}

static void feedback() {
  StandaloneMemory ram;
  auto cfg = actual();
  cfg.attempt = [](uint64_t cycle, const Request &) {
    return Attempt{cycle == 1, cycle <= 2};
  };
  cfg.stall = [](uint64_t cycle, Port p, unsigned) {
    return cycle == 1 && p == Port::LOAD;
  };
  Model m(ram, cfg);
  auto a = inst(10, Op::SD, 64, 20), b = inst(11, Op::LD, 64, 21);
  auto &o = m.step(issue({a, b}, {addr(a), data(a, 0x33)}));
  CHECK(!o.ready[0] && !o.feedback[2].early && !o.completions[0]);
  auto &f = m.step({});
  CHECK(f.feedback[2].late->key == a.key && f.feedback[2].late->retry);
  auto &r = m.step(issue({}, {addr(a), addr(b)}));
  CHECK(r.feedback[2].early->key == a.key && !r.feedback[2].early->retry);
  CHECK(r.completions[0] && r.completions[1] &&
        r.loads[0].result->value == 0x33);
  m.step(retire(10, 2, 1, 1));
  CHECK(ram.read_word(0) == 0x33);
  m.reset();
  CHECK(ram.read_word(0) == 0x33);

  cfg.attempt = [](uint64_t cycle, const Request &) {
    return Attempt{cycle == 1, cycle == 2};
  };
  cfg.stall = {};
  Model late(ram, cfg);
  CHECK(late.step(issue({b}, {addr(b)})).feedback[0].early->retry);
  CHECK(!late.step(issue({}, {addr(b)})).loads[0].result);
  auto next = inst(12, Op::LD);
  auto &both = late.step(issue({next}, {addr(next)}));
  CHECK(both.feedback[0].late->key == b.key && !both.feedback[0].late->retry);
  CHECK(both.feedback[0].early->key == next.key &&
        both.loads[0].result->id == b.key.id);
  CHECK(late.step({}).loads[0].result->id == next.key.id);
}

static void devices() {
  StandaloneMemory ram;
  TestDevice device;
  Config cfg;
  cfg.device_latency = 4;
  Model m(ram, cfg, &device);
  auto l = inst(5, Op::LD), s = inst(6, Op::SD), young = inst(7, Op::SD);
  auto &o = m.step(issue({l, s}, {addr(s, 0x600), data(s, 0x55)}, 5));
  CHECK(!o.non_spec_request && !o.completions[0]);
  CHECK(m.step(issue({}, {addr(l, 0x600)}, 5)).non_spec_request == l.key.id);
  CHECK(m.step(issue({}, {}, 5)).non_spec_request == l.key.id);
  CHECK(!device.reads && !device.writes);
  CHECK(m.step(grant(l.key.id)).mmio_busy);
  CHECK(m.step(issue({}, {}, 5)).mmio_busy);
  CHECK(m.step(issue({}, {}, 5)).mmio_busy);
  CHECK(!device.reads);
  auto &done = m.step(issue({}, {}, 5));
  CHECK(done.non_spec_done == l.key.id && done.mmio_busy);
  CHECK(done.loads[0].result->mmio && done.loads[0].result->value == 0x99);
  CHECK(device.reads == 1 && !device.writes);
  m.step(retire(5, 1, 1, 0));
  CHECK(m.step(issue({}, {}, 6)).non_spec_request == s.key.id);
  m.step(grant(s.key.id));
  m.step({});
  m.step({});
  auto &sd = m.step(issue({young}, {addr(young), data(young, 17)}, 6));
  CHECK(sd.completions[0]->id == s.key.id && sd.completions[1]->mmio);
  CHECK(sd.non_spec_done == s.key.id && device.reg == 0x55);
  CHECK(m.step(retire(6, 1, 0, 1)).completions[0]->id == young.key.id);
  CHECK(device.writes == 1);
  m.step(flush(7));
  CHECK(!ram.read_word(0));

  cfg.device_latency = 1;
  Model failing(ram, cfg, &device);
  device.fail_next = true;
  failing.step(issue({l}, {addr(l, 0x600)}, 5));
  auto &fault = failing.step(grant(l.key.id));
  CHECK(fault.non_spec_done == l.key.id &&
        fault.loads[0].result->fault == Fault::LOAD_ACCESS);
  CHECK(!fault.loads[0].result->int_wen &&
        fault.loads[0].result->value == 0x600);
  failing.step(flush(5));
  failing.step(issue({s}, {addr(s, 0x600), data(s, 0)}, 6));
  failing.step(flush(6));
  CHECK(device.reg == 0x55 && device.writes == 1 && device.reads == 2);

  m.step(issue({s}, {addr(s, 0x600), data(s, 0)}, 6));
  m.step(grant(s.key.id));
  rejects([&] { m.step(flush(6)); });
}

static void fences() {
  StandaloneMemory ram;
  Model m(ram);
  for (auto op : {Maintenance::FENCE, Maintenance::FENCE_I,
                  Maintenance::SFENCE_VMA, Maintenance::PAUSE}) {
    auto in = issue({}, {}, 18);
    in.maintenance = MaintenanceRequest{{18, 0}, op};
    auto &first = m.step(in);
    CHECK(!first.maintenance_ready && first.maintenance_response == Id{18, 0});
    for (unsigned i = 0; i < 9; ++i)
      CHECK(m.step({}).maintenance_response == Id{18, 0});
    CycleInput ack;
    ack.maintenance_taken = true;
    auto &o = m.step(ack);
    CHECK(o.maintenance_ready && !o.maintenance_response);
  }
}

int main() {
  wakeups();
  feedback();
  devices();
  fences();
  std::cout << "PASS IQ feedback, C3, non-speculative MMIO and maintenance\n";
}
