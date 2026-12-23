// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "service/monitor/events.hpp"

class CommitWatchdog {
public:
  // Count idle cycles outside WFI. Retirement does not require a known PC
  // or a register destination (stores and branches still count).
  bool expired(const CycleEvents &events, uint64_t limit) {
    const auto &rob = events.rob();
    if (events.retirement)
      idle = 0;
    else if (!(rob.head_valid && rob.head_wfi))
      ++idle;
    return limit && idle >= limit;
  }

private:
  uint64_t idle = 0;
};
