// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include <cstdint>

namespace softmem {
class Clint {
public:
  static constexpr uint64_t MSIP = 0x02000000;
  static constexpr uint64_t MTIMECMP = 0x02004000;
  static constexpr uint64_t MTIME = 0x0200bff8;

  explicit Clint(bool minimal) : minimal(minimal) {}
  bool contains(uint64_t address, unsigned bytes) const;
  uint64_t access(uint64_t address, unsigned bytes, bool write, uint64_t value);
  void tick();
  uint64_t time() const { return time_state; }
  uint64_t time_compare() const { return compare_state; }
  bool timer_pending() const { return !minimal && time_state >= compare_state; }
  bool software_pending() const { return software_state != 0; }

private:
  bool minimal;
  uint32_t software_state = 0;
  uint64_t time_state = 0;
  uint64_t compare_state = UINT64_MAX;
  unsigned divider_state = 0;
};
} // namespace softmem
