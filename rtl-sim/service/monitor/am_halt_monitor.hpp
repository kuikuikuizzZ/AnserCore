// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace softmem {
struct AmIntWrite {
  unsigned address;
  uint64_t data;
};

struct AmRabCommit {
  bool writes_a0;
  unsigned physical;
};

struct AmBackendCycle {
  std::vector<AmIntWrite> writes;
  std::vector<AmRabCommit> rab;
  uint64_t rab_pending = 0;
  uint64_t retired_destinations = 0;
  bool trap_fire = false;
  bool interrupt = false;
  unsigned cause = 0;
  uint64_t pc = 0;
  uint64_t tval = 0;
};

struct AmExit {
  uint64_t pc;
  uint64_t tval;
  uint64_t code;
};

class AmHaltMonitor {
public:
  void reset();
  void observe(const AmBackendCycle &cycle);
  bool done() const { return exit_state.has_value(); }
  const std::optional<AmExit> &result() const { return exit_state; }
  uint64_t committed_a0() const { return a0_state; }

private:
  uint64_t physical_state[256]{};
  uint64_t a0_state = 0;
  uint64_t drain_state = 0;
  uint64_t trap_pc = 0;
  uint64_t trap_tval = 0;
  bool waiting_state = false;
  std::optional<AmExit> exit_state;
};
} // namespace softmem
