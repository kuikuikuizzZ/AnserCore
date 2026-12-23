// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include <array>
#include <cstdint>

namespace softmem {
// Single-hart platform: context 0 is M-mode, context 1 is S-mode.
class Plic {
public:
  static constexpr uint64_t BASE = 0x0c000000;
  bool contains(uint64_t address, unsigned bytes) const;
  uint32_t access(uint64_t address, bool write, uint32_t value);
  void set_level(unsigned source, bool level);
  bool interrupt(unsigned context) const { return notifications.at(context); }

private:
  unsigned select(unsigned context) const;
  void refresh();
  std::array<uint8_t, 1024> priority{};
  std::array<uint32_t, 32> pending{}, busy{}, levels{};
  std::array<std::array<uint32_t, 32>, 2> enable{};
  std::array<uint8_t, 2> threshold{};
  std::array<bool, 2> notifications{};
};
} // namespace softmem
