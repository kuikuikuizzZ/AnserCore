/*
 * SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
 *
 * SPDX-License-Identifier: MulanPSL-2.0
 */

#pragma once

#include <atomic>
#include <cstdio>
#include <stdexcept>
#include <type_traits>

namespace softmem {
class Instances;
}
class MemoryService;
struct Models;
struct CycleEvents;

// Bind callbacks before platform reset and keep them bound through teardown.
class DPIContext {
public:
  softmem::Instances &lsu;
  CycleEvents *events = nullptr;

  explicit DPIContext(softmem::Instances &lsu, MemoryService *memory = nullptr,
                      Models *models = nullptr)
      : lsu(lsu), ram(memory), devices(models) {
    if (active)
      throw std::logic_error("a DPI context is already bound");
    active = this;
  }
  ~DPIContext() { active = nullptr; }
  DPIContext(const DPIContext &) = delete;
  DPIContext &operator=(const DPIContext &) = delete;

  static DPIContext &current() {
    if (!active)
      throw std::logic_error("no active DPI context");
    return *active;
  }
  MemoryService &memory() const {
    if (!ram)
      throw std::logic_error("DPI memory service unavailable");
    return *ram;
  }
  Models &models() const {
    if (!devices)
      throw std::logic_error("DPI models unavailable");
    return *devices;
  }
  bool failed() const { return error.load(); }

  // Never propagate a C++ exception across the DPI boundary. Return zeroed
  // outputs until Session regains control and stops the simulation.
  template <typename Callback>
  static auto invoke(const char *name, Callback callback) noexcept {
    using Result = std::invoke_result_t<Callback, DPIContext &>;
    if (!active) {
      std::fprintf(stderr, "%s: no active DPI context\n", name);
      return Result();
    }
    if (active->failed())
      return Result();
    try {
      return callback(*active);
    } catch (const std::exception &e) {
      active->fail(name, e.what());
    } catch (...) {
      active->fail(name, "unknown exception");
    }
    return Result();
  }

private:
  void fail(const char *name, const char *reason) noexcept {
    if (!error.exchange(true))
      std::fprintf(stderr, "%s: %s\n", name, reason);
  }

  MemoryService *ram;
  Models *devices;
  inline static DPIContext *active = nullptr;
  std::atomic<bool> error{false};
};

struct SimState;
class Services;
void bind_dpi(DPIContext &, SimState &, Services &);
