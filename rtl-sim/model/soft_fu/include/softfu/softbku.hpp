// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include "softfu/types.hpp"

namespace softfu::bku {
Word add_uw(Word a, Word b);
Word sh1add(Word a, Word b);
Word sh2add(Word a, Word b);
Word sh3add(Word a, Word b);
Word sh1add_uw(Word a, Word b);
Word sh2add_uw(Word a, Word b);
Word sh3add_uw(Word a, Word b);
Word slli_uw(Word a, Word b);
Word andn(Word a, Word b);
Word orn(Word a, Word b);
Word xnor(Word a, Word b);
Word clz(Word a);
Word clzw(Word a);
Word ctz(Word a);
Word ctzw(Word a);
Word cpop(Word a);
Word cpopw(Word a);
Word min(Word a, Word b);
Word max(Word a, Word b);
Word minu(Word a, Word b);
Word maxu(Word a, Word b);
Word sext_b(Word a);
Word sext_h(Word a);
Word zext_h(Word a);
Word rol(Word a, Word b);
Word ror(Word a, Word b);
Word rolw(Word a, Word b);
Word rorw(Word a, Word b);
Word orc_b(Word a);
Word rev8(Word a);
Word bclr(Word a, Word b);
Word bset(Word a, Word b);
Word binv(Word a, Word b);
Word bext(Word a, Word b);
Word czero_eqz(Word a, Word b);
Word czero_nez(Word a, Word b);
} // namespace softfu::bku
