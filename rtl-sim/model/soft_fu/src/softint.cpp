// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "softfu/softint.hpp"

#include <limits>
#include <type_traits>

namespace softfu::integer {
// RV64I: RISC-V ISA 20260917 #_integer_computational_instructions_2.
// C++20 defines signed right shift as arithmetic shift.
Word add(Word a, Word b) { return a + b; }
Word sub(Word a, Word b) { return a - b; }
Word slt(Word a, Word b) { return int64_t(a) < int64_t(b); }
Word sltu(Word a, Word b) { return a < b; }
Word bit_and(Word a, Word b) { return a & b; }
Word bit_or(Word a, Word b) { return a | b; }
Word bit_xor(Word a, Word b) { return a ^ b; }
Word sll(Word a, Word b) { return a << (b & 63); }
Word srl(Word a, Word b) { return a >> (b & 63); }
Word sra(Word a, Word b) { return int64_t(a) >> (b & 63); }
Word addw(Word a, Word b) { return sext32(a + b); }
Word subw(Word a, Word b) { return sext32(a - b); }
Word sllw(Word a, Word b) { return sext32(uint32_t(a) << (b & 31)); }
Word srlw(Word a, Word b) { return sext32(uint32_t(a) >> (b & 31)); }
Word sraw(Word a, Word b) { return sext32(int32_t(a) >> (b & 31)); }
Word lui(Word expanded) { return expanded; }
Word auipc(Word pc, Word expanded) { return pc + expanded; }
Word mop() { return 0; }

// M: #m-mul. Widen both operands before multiplying, preserving signedness.
Word mul(Word a, Word b) { return a * b; }
Word mulw(Word a, Word b) { return sext32(a * b); }
Word mulh(Word a, Word b) {
  return Word((__int128(int64_t(a)) * int64_t(b)) >> 64);
}
Word mulhsu(Word a, Word b) {
  return Word((__int128(int64_t(a)) * __int128(b)) >> 64);
}
Word mulhu(Word a, Word b) {
  return Word((static_cast<unsigned __int128>(a) * b) >> 64);
}

// #_division_operations, #divby0. Guard both cases before host / or %.
// The word variants sign-extend even unsigned remainders and divide-by-zero
// results.
template <typename T, bool Remainder> static Word divide(T a, T b) {
  T result;
  if (b == 0) {
    result = Remainder ? a : T(-1);
  } else if (std::is_signed_v<T> && a == std::numeric_limits<T>::min() &&
             b == T(-1)) {
    result = Remainder ? 0 : a;
  } else {
    result = Remainder ? a % b : a / b;
  }
  return sizeof(T) == 4 ? sext32(result) : Word(result);
}

Word div(Word a, Word b) { return divide<int64_t, false>(a, b); }
Word divu(Word a, Word b) { return divide<uint64_t, false>(a, b); }
Word divw(Word a, Word b) { return divide<int32_t, false>(a, b); }
Word divuw(Word a, Word b) { return divide<uint32_t, false>(a, b); }
Word rem(Word a, Word b) { return divide<int64_t, true>(a, b); }
Word remu(Word a, Word b) { return divide<uint64_t, true>(a, b); }
Word remw(Word a, Word b) { return divide<int32_t, true>(a, b); }
Word remuw(Word a, Word b) { return divide<uint32_t, true>(a, b); }
} // namespace softfu::integer
