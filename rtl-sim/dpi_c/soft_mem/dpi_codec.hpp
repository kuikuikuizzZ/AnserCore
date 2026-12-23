// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include "softmem/model.hpp"
#include "softmem_layout.hpp"
#include <svdpi.h>

namespace softmem::dpi {
Config configuration();
CycleInput decode(const svBitVecVal *words);
void encode(svBitVecVal *words, const CycleOutput &output);
} // namespace softmem::dpi
