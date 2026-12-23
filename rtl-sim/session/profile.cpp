// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "session/profile.hpp"
#include <cstdlib>
#include <stdexcept>

ParseStatus SimConfig::parse(int argc, char **argv) {
  OptionSet options;
  register_memory_options(options, memory);
  register_platform_options(options, platform);
  register_lightsss_options(options, lightsss);
  if (uses_dramsim3()) {
    options.add("dramsim3-ini", &dram.ini_path, "DRAMSim3 configuration file");
    options.add("dramsim3-outdir", &dram.output_dir,
                "DRAMSim3 output directory");
  }
#ifdef ANSER_SYSTEM_TOP
  options.add("profile", &profile, "am (default) or linux");
  options.add("am-ebreak", &am_ebreak,
              "interpret AM breakpoint with committed a0");
  options.add("linux-success", &linux_success, "success string on Linux UART");
#else
  board = softmem::Board::PROGRAM;
  profile = "program";
  max_cycles = 50000;
  options.add("scenario", &scenario, "bare-metal test name");
  if (argc == 5 && argv[1][0] != '-') {
    memory.image_path = argv[1];
    scenario = argv[2];
    dram = {argv[3], argv[4]};
    argc = 1;
  }
#endif
  options.add("max-cycles", &max_cycles, "maximum post-reset ticks");
  options.add("commit-timeout", &commit_timeout,
              "limit consecutive idle cycles outside WFI (0 disables)");
  options.add("trace-retire", &trace_retire,
              "keep recent retirement, redirect, register and trap events");
  options.add("trace-from", &trace_from, "print events starting at this cycle");
  options.add("progress-every", &progress_every,
              "print progress every N cycles");
  options.add("stats", &stats, "print final statistics");
  options.add("trace-memory", &trace_memory, "trace memory requests");
  options.add("trace-atomic", &trace_atomic,
              "trace non-speculative atomic operations");
  auto result = options.parse(argc, argv);
  if (result == ParseStatus::HELP)
    options.print(argv[0]);
  if (result != ParseStatus::OK)
    return result;
  trace_retire |= trace_from != UINT64_MAX;
  trace_memory |= std::getenv("SOFTMEM_TRACE") != nullptr;
  trace_atomic |= std::getenv("SOFTMEM_TRACE_ATOMIC") != nullptr;
  if (!max_cycles || !platform.reset_cycles)
    throw std::invalid_argument(
        "cycle limits and reset duration must be positive");
  if (!platform.dump_wave &&
      (platform.dump_wave_full || !platform.wave_path.empty()))
    throw std::invalid_argument("waveform options require --dump-wave");
  if (board == softmem::Board::PROGRAM) {
    if (scenario.empty())
      throw std::invalid_argument("missing --scenario");
  } else if (profile == "linux") {
    board = softmem::Board::LINUX;
    if (am_ebreak || linux_success.empty())
      throw std::invalid_argument(
          "Linux requires nonempty --linux-success and forbids --am-ebreak");
  } else if (profile != "am" || !am_ebreak) {
    throw std::invalid_argument(
        "expected --profile=linux or --profile=am --am-ebreak");
  }
  return result;
}
