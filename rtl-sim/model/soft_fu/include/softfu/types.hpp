// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include <cstdint>

namespace softfu {
using Word = std::uint64_t;

// Work in unsigned register bits, including on overflow.
constexpr Word sext32(std::uint32_t x) {
  return static_cast<Word>(static_cast<std::int32_t>(x));
}

struct BranchResult {
  bool taken;
  Word target;
  Word link;
};

struct FpResult {
  Word data;
  std::uint8_t flags;
};
} // namespace softfu
