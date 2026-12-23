// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "model/mmu/mmu.hpp"
#include "softmem/mmu.hpp"

// Use the same functional walker and PMP for a fetch or an LSU request.
// Device routing follows translation and the final physical protection check.
softmem::Translation translate(const SoftMMU &mmu, const MMUContext &context,
                               uint64_t address, unsigned bytes,
                               softmem::AccessType access);
uint64_t fetch_virtual_address(uint64_t vpn, const MMUContext &context);
