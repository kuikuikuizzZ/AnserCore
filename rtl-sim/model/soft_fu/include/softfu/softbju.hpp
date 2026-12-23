// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include "softfu/types.hpp"

namespace softfu::branch {
bool beq(Word a, Word b);
bool bne(Word a, Word b);
bool blt(Word a, Word b);
bool bge(Word a, Word b);
bool bltu(Word a, Word b);
bool bgeu(Word a, Word b);

// Offsets are signed byte displacements represented in XLEN bits.
BranchResult conditional(bool taken, Word pc, Word offset);
BranchResult jal(Word pc, Word offset, uint8_t length);
BranchResult jalr(Word pc, Word base, Word offset, uint8_t length);
} // namespace softfu::branch
