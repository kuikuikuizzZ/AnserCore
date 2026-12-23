// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "softfu/softbku.hpp"

#include <bit>

namespace softfu::bku {
// RISC-V ISA 20260917 #ext:zba. Zero-extend rs1 before shifting or adding.
Word add_uw(Word a, Word b) { return uint32_t(a) + b; }
Word sh1add(Word a, Word b) { return (a << 1) + b; }
Word sh2add(Word a, Word b) { return (a << 2) + b; }
Word sh3add(Word a, Word b) { return (a << 3) + b; }
Word sh1add_uw(Word a, Word b) { return sh1add(uint32_t(a), b); }
Word sh2add_uw(Word a, Word b) { return sh2add(uint32_t(a), b); }
Word sh3add_uw(Word a, Word b) { return sh3add(uint32_t(a), b); }
Word slli_uw(Word a, Word b) { return Word(uint32_t(a)) << (b & 63); }

// #ext:zbb. The bit-count functions are defined for zero operands.
Word andn(Word a, Word b) { return a & ~b; }
Word orn(Word a, Word b) { return a | ~b; }
Word xnor(Word a, Word b) { return ~(a ^ b); }
Word clz(Word a) { return std::countl_zero(a); }
Word clzw(Word a) { return std::countl_zero(uint32_t(a)); }
Word ctz(Word a) { return std::countr_zero(a); }
Word ctzw(Word a) { return std::countr_zero(uint32_t(a)); }
Word cpop(Word a) { return std::popcount(a); }
Word cpopw(Word a) { return std::popcount(uint32_t(a)); }
Word min(Word a, Word b) { return int64_t(a) < int64_t(b) ? a : b; }
Word max(Word a, Word b) { return int64_t(a) > int64_t(b) ? a : b; }
Word minu(Word a, Word b) { return a < b ? a : b; }
Word maxu(Word a, Word b) { return a > b ? a : b; }
Word sext_b(Word a) { return int8_t(a); }
Word sext_h(Word a) { return int16_t(a); }
Word zext_h(Word a) { return uint16_t(a); }
Word rol(Word a, Word b) { return std::rotl(a, b & 63); }
Word ror(Word a, Word b) { return std::rotr(a, b & 63); }
Word rolw(Word a, Word b) { return sext32(std::rotl(uint32_t(a), b & 31)); }
Word rorw(Word a, Word b) { return sext32(std::rotr(uint32_t(a), b & 31)); }
Word orc_b(Word a) {
  Word result = 0;
  for (unsigned pos = 0; pos < 64; pos += 8) {
    const Word MASK = Word{0xff} << pos;
    if (a & MASK)
      result |= MASK;
  }
  return result;
}
Word rev8(Word a) { return __builtin_bswap64(a); }

// #ext:zbs and #ext:zicond.
Word bclr(Word a, Word b) { return a & ~(Word{1} << (b & 63)); }
Word bset(Word a, Word b) { return a | (Word{1} << (b & 63)); }
Word binv(Word a, Word b) { return a ^ (Word{1} << (b & 63)); }
Word bext(Word a, Word b) { return (a >> (b & 63)) & 1; }
Word czero_eqz(Word a, Word b) { return b == 0 ? 0 : a; }
Word czero_nez(Word a, Word b) { return b != 0 ? 0 : a; }
} // namespace softfu::bku
