// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>

struct Writeback {
  uint64_t pdest, data;
};
struct RabDestination {
  uint64_t ldest, pdest;
  bool int_write, fp_write;
};
struct Retirement {
  uint64_t mask, count, destinations;
  bool pc_valid;
  uint64_t pc;
};
struct Trap {
  bool interrupt;
  uint64_t cause, pc, tval;
};
struct MonitorRedirect {
  uint64_t target, action;
  bool mispredict, replay;
};
struct RobStatus {
  uint64_t head, occupancy, pending, rab_pending;
  bool head_valid, head_wfi, recovering;
  uint64_t minstret, cause, epc, tval;
};

// Callbacks may run in any order. The consumer visits only valid lanes, in
// increasing lane order, once all posedge callbacks have returned.
struct CycleEvents {
  std::array<std::optional<Writeback>, 32> writes;
  std::array<std::optional<RabDestination>, 32> rab;
  std::optional<Retirement> retirement;
  std::optional<Trap> trap;
  std::optional<MonitorRedirect> redirect;
  std::optional<RobStatus> status;
  bool fence_i = false;

  const RobStatus &rob() const {
    if (!status)
      throw std::logic_error("missing ROB status after rising edge");
    return *status;
  }
};
