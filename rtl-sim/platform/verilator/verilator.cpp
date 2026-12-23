/*
 * SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
 *
 * SPDX-License-Identifier: MulanPSL-2.0
 */

#include <verilated.h>

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "platform/platform.hpp"
#include "platform/verilator/clock.hpp"
#include "platform/verilator/tops/frontend.hpp"
#include "session/options.hpp"

#if defined(EMU_TRACE_FST)
#include <verilated_fst_c.h>
using TraceFile = VerilatedFstC;
#define EMU_HAS_TRACE 1
#elif defined(EMU_TRACE_VCD)
#include <verilated_vcd_c.h>
using TraceFile = VerilatedVcdC;
#define EMU_HAS_TRACE 1
#endif

namespace {

// Older Verilator releases have no clone hooks. Only single-threaded
// models are safe to fork without those hooks.
template <class Top> void clone_boundary(Top &top, bool before) {
  if constexpr (requires {
                  top.prepareClone();
                  top.atClone();
                }) {
    if (before)
      top.prepareClone();
    else
      top.atClone();
  } else if (top.threads() != 1) {
    throw std::runtime_error(
        "multithreaded LightSSS requires Verilator clone hooks");
  }
}

class VerilatorPlatform final : public Platform {
public:
  VerilatorPlatform(PlatformConfig parsed, PlatformIO &pins,
                    std::function<void()> sample, int argc, char **argv);

  void reset() override;
  void tick() override;
  bool has_finished() override { return context->gotFinish(); }
  bool has_error() override { return context->gotError(); }
  void finish() override { dut->final(); }
  void open_waveform() override;
  void prepare_clone() override { clone_boundary(*dut, true); }
  void at_clone() override { clone_boundary(*dut, false); }

private:
  PlatformConfig config_values;
  PlatformIO &io;
  std::function<void()> on_sample;
  std::unique_ptr<VerilatedContext> context;
  std::unique_ptr<VTop> dut;
#if defined(EMU_HAS_TRACE)
  std::unique_ptr<TraceFile> waveform;
#endif
};

VerilatorPlatform::VerilatorPlatform(PlatformConfig parsed, PlatformIO &pins,
                                     std::function<void()> sample, int argc,
                                     char **argv)
    : config_values(std::move(parsed)), io(pins), on_sample(std::move(sample)) {
  context = std::make_unique<VerilatedContext>();
  context->threads(ANSER_RTL_THREADS);
  context->randReset(0);
  context->commandArgs(argc, argv);
  // Let Session handle $stop via gotError() instead of aborting before replay.
  context->fatalOnError(false);
#if defined(EMU_HAS_TRACE)
  // Tracing must be enabled before reset, even if the file opens on replay.
  if (config_values.dump_wave) {
    context->traceEverOn(true);
  }
#endif
  dut = std::make_unique<VTop>(context.get());
}

void VerilatorPlatform::reset() {
  dut->reset = 1;
  for (uint32_t cycle = 0; cycle < config_values.reset_cycles; ++cycle) {
    tick();
    if (has_finished() || has_error())
      break;
  }
  dut->reset = 0;
}

void VerilatorPlatform::open_waveform() {
#if defined(EMU_HAS_TRACE)
  if (!config_values.dump_wave || waveform) {
    return;
  }
  std::string path = config_values.wave_path;
  if (path.empty()) {
#if defined(EMU_TRACE_FST)
    path = "wave.fst";
#else
    path = "wave.vcd";
#endif
  }
  waveform = std::make_unique<TraceFile>();
  dut->trace(waveform.get(), 99);
  waveform->open(path.c_str());
  if (!waveform->isOpen())
    throw std::runtime_error("cannot open waveform file: " + path);
#endif
}

void VerilatorPlatform::tick() {
  drive(*dut, io);
  clock_cycle(
      *dut, *context,
      [&] {
        if (!dut->reset) {
          sample(*dut, io);
          on_sample();
        }
      },
      [&](bool high) {
#if defined(EMU_HAS_TRACE)
        if (waveform && (high || config_values.dump_wave_full))
          waveform->dump(context->time());
#else
        (void)high;
#endif
      });
}

} // namespace

void register_platform_options(OptionSet &options, PlatformConfig &config) {
  options.add("reset-cycles", &config.reset_cycles,
              "reset for N cycles before the main loop (default 4)");
  options.add(
      "dump-wave", &config.dump_wave,
      "record rising edges (with --lightsss, only during error replay)");
  options.add("dump-wave-full", &config.dump_wave_full,
              "record both half-cycles; requires --dump-wave");
  options.add("wave-path", &config.wave_path, "waveform output path");
}

std::unique_ptr<Platform> create_platform(const PlatformConfig &config,
                                          PlatformIO &pins,
                                          std::function<void()> sample,
                                          int argc, char **argv) {
  return std::make_unique<VerilatorPlatform>(config, pins, std::move(sample),
                                             argc, argv);
}
