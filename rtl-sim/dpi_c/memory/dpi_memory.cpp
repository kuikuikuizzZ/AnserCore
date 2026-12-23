/*
 * SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
 *
 * SPDX-License-Identifier: MulanPSL-2.0
 */

#include <cstdint>
#include <stdexcept>
#include <string>

#include "dpi_c/context.hpp"
#include "service/memory/memory.hpp"

// For both reads and writes, the RTL caller must supply an 8-byte-aligned
// offset from the start of RAM. Write strobe bit i enables byte offset + i.
extern "C" void memory_write(uint64_t offset, uint64_t data,
                             unsigned char strobe) {
  DPIContext::invoke(__func__, [&](DPIContext &dpi) {
    dpi.memory().write_word(offset, data, strobe);
  });
}

extern "C" uint64_t memory_read(uint64_t offset) {
  return DPIContext::invoke(__func__, [&](DPIContext &dpi) {
    return dpi.memory().read_word(offset);
  });
}
