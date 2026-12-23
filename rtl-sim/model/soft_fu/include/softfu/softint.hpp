// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include "softfu/types.hpp"

namespace softfu::integer {
// Register and immediate forms use the same operations after operand selection.
Word add(Word a, Word b);
Word sub(Word a, Word b);
Word slt(Word a, Word b);
Word sltu(Word a, Word b);
Word bit_and(Word a, Word b);
Word bit_or(Word a, Word b);
Word bit_xor(Word a, Word b);
Word sll(Word a, Word b);
Word srl(Word a, Word b);
Word sra(Word a, Word b);
Word addw(Word a, Word b);
Word subw(Word a, Word b);
Word sllw(Word a, Word b);
Word srlw(Word a, Word b);
Word sraw(Word a, Word b);
Word lui(Word expanded);
Word auipc(Word pc, Word expanded);
Word mop();

Word mul(Word a, Word b);
Word mulh(Word a, Word b);
Word mulhsu(Word a, Word b);
Word mulhu(Word a, Word b);
Word mulw(Word a, Word b);
Word div(Word a, Word b);
Word divu(Word a, Word b);
Word divw(Word a, Word b);
Word divuw(Word a, Word b);
Word rem(Word a, Word b);
Word remu(Word a, Word b);
Word remw(Word a, Word b);
Word remuw(Word a, Word b);
} // namespace softfu::integer
