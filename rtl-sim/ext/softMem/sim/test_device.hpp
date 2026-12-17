// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "softmem/memory.hpp"

namespace softmem {
// A non-idempotent device window for the MMIO and interrupt harness.
class TestDevice final : public Device {
public:
  bool contains(uint64_t address, unsigned bytes) const override;
  DeviceResponse access(uint64_t address, unsigned bytes, bool write,
                        uint64_t value) override;
  uint64_t reg = 0x99;
  unsigned reads = 0;
  unsigned writes = 0;
  bool fail_next = false;
};
} // namespace softmem
