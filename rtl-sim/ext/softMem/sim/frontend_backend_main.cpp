// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "icache_memory_bridge.hpp"
#include "rtl_sim_memory.hpp"
#include "simulation.hpp"
#include "test_device.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace softmem;
namespace {
// Each program reports a signature by committing a store, then spins.
constexpr uint64_t SIGNATURE = 0x700;
constexpr uint64_t SUCCESS = 0x5a;

int run(const std::string &image, const std::string &scenario,
        const std::string &ini, const std::string &directory) {
  MemoryConfig opts;
  opts.ram_size = std::to_string(DEFAULT_SIZE);
  opts.image_path = image;
#ifdef EMU_DRAMSIM3
  opts.ini_path = ini;
  opts.output_dir = directory;
#else
  (void)ini;
  (void)directory;
#endif
  MemoryService service(opts);
  RtlSimMemory ram(service, DEFAULT_BASE, DEFAULT_SIZE);
  ICacheMemoryBridge bridge(service, ram);
  TestDevice device;
  auto cfg = dpi::configuration();
  unsigned retries = 0;
  if (scenario == "load_raw_replay")
    cfg.attempt = [&](uint64_t, const Request &r) {
      if (r.port == Port::ADDRESS && retries < 2) {
        ++retries;
        return Attempt{true, false};
      }
      return Attempt{};
    };
  if (scenario == "mixed_mem_stress") {
    cfg.load_latency = 7;
    cfg.stall = [](uint64_t cycle, Port p, unsigned lane) {
      return (cycle + 3 * unsigned(p) + lane) % 5 == 0;
    };
  }
  cfg.device_latency = 12;
  Simulation sim(ram, cfg, &device);
  auto &t = sim.top;
  t.mtip = 0;
  t.ramBase = ram.base();
  t.ramSize = ram.size();
  t.resetVector = ram.base() >> 1;
  bridge.drive(t, false);
  sim.reset();
  unsigned replays = 0, fences = 0, redirects = 0, cancels = 0, non_spec = 0;
  const bool TRACE = std::getenv("SOFTMEM_TRACE");
  bool finished = false;
  const unsigned LIMIT = 50000;
  for (unsigned cycle = 0; cycle < LIMIT; ++cycle) {
    bridge.drive(t, !finished && cycle % 7 != 0);
    t.eval();
    bridge.sample(t);
    const auto &o = sim.model().outputs();
    replays += t.replay;
    fences += t.fenceI;
    redirects += t.redirect;
    non_spec += bool(o.non_spec_done);
    for (auto &lane : o.loads)
      cancels += bool(lane.cancel);
    if (scenario == "mmio_interrupt" && o.mmio_busy)
      t.mtip = 1;
    if (TRACE && (cycle < 500 || cycle % 1000 == 0))
      std::cerr << "cycle " << cycle << " pc 0x" << std::hex << t.redirectTarget
                << " cause " << t.cause << " tval " << t.tval << std::dec
                << " redirect " << +t.redirect << " head " << +t.head << " rob "
                << +t.occupancy << " pending " << +t.pending << " retired "
                << t.retired << " req " << bridge.requests() << " resp "
                << bridge.completed() << "\n";
    sim.tick();
    bridge.advance();
    const uint64_t STATUS = ram.read_word(SIGNATURE);
    if (STATUS && STATUS != SUCCESS)
      throw std::runtime_error("failure signature " + std::to_string(STATUS));
    finished = finished || STATUS == SUCCESS;
    if (!finished || !bridge.empty())
      continue;
    if (scenario == "fence_i_self_modify" && !fences)
      throw std::runtime_error("missing FENCE.I");
    if (scenario == "load_raw_replay" && (!replays || !cancels || retries != 2))
      throw std::runtime_error("missing RAW replay");
    if (scenario == "mixed_mem_stress" && !cancels)
      throw std::runtime_error("missing late cancellation");
    if (scenario == "branch_flush_store" &&
        (!redirects || ram.read_word(0x608)))
      throw std::runtime_error("wrong-path store committed");
    if (scenario == "mmio_interrupt" &&
        (device.writes != 1 || device.reg != 0x55 ||
         t.cause != 0x8000000000000007ULL))
      throw std::runtime_error("MMIO interrupt failed");
    if (scenario == "misaligned_access" &&
        (t.cause != 4 || t.tval != ram.base() + 0x601))
      throw std::runtime_error("misalignment trap mismatch");
    if (scenario == "access_fault" && (t.cause != 7 || t.tval != 0x100))
      throw std::runtime_error("access trap mismatch");
    if (scenario == "load_access_fault" && (t.cause != 5 || t.tval != 0x100))
      throw std::runtime_error("load access trap mismatch");
    if (scenario == "atomic_fault" &&
        (t.cause != 6 || t.tval != ram.base() + 0x603 || non_spec != 1))
      throw std::runtime_error("atomic misalignment trap mismatch");
    if (scenario == "atomic_amo" && non_spec != 18)
      throw std::runtime_error("missing AMO completion");
    if (scenario == "atomic_lrsc" && non_spec != 5)
      throw std::runtime_error("missing LR/SC completion");
    if (scenario == "atomic_rd_zero" && non_spec != 3)
      throw std::runtime_error("missing x0 atomic");
    if (scenario != "access_fault" && scenario != "misaligned_access" &&
        scenario != "mmio_interrupt" && scenario != "atomic_fault" &&
        scenario != "load_access_fault" && t.cause)
      throw std::runtime_error("unexpected exception");
    if (bridge.requests() != bridge.completed() || !bridge.requests())
      throw std::runtime_error("ICache request leak");
    std::cout << "PASS " << scenario << " cycles=" << cycle + 1
              << " retired=" << t.retired << " refills=" << bridge.completed()
              << " replays=" << replays << " cancels=" << cancels
              << " nonSpec=" << non_spec << " fenceI=" << fences << "\n";
    return 0;
  }
  std::cerr << "Timeout " << scenario << " retired=" << t.retired
            << " cause=" << t.cause << " tval=" << std::hex << t.tval
            << " epc=" << t.epc << std::dec << " rob=" << +t.occupancy
            << " head=" << +t.head << " pending=" << +t.pending
            << " refills=" << bridge.completed() << "\n";
  return 1;
}
} // namespace

int main(int argc, char **argv) {
  if (argc != 5) {
    std::cerr << "Usage: frontend-backend IMAGE SCENARIO INI OUTPUT_DIR\n";
    return 2;
  }
  Verilated::randReset(0);
  try {
    return run(argv[1], argv[2], argv[3], argv[4]);
  } catch (const std::exception &e) {
    std::cerr << "FAIL " << argv[2] << " " << e.what() << "\n";
    return 1;
  }
}
