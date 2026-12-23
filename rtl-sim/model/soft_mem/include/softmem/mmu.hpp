// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include <cstdint>

namespace softmem {
enum class AccessType : uint8_t { FETCH, LOAD, STORE, ATOMIC };

struct Translation {
  uint64_t physical_address = 0;
  bool page_fault = false;
  bool access_fault = false;
};
} // namespace softmem
