// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "softfu/softfp.hpp"
#include "softfloat.h"

#include <array>

namespace softfu::fp {
namespace {
// RISC-V ISA 20260917 #sec:fcsr. The DPI transport uses the architectural
// encodings directly. A SoftFloat port with different constants needs a map.
static_assert(softfloat_round_near_even == 0 && softfloat_round_minMag == 1 &&
              softfloat_round_min == 2 && softfloat_round_max == 3 &&
              softfloat_round_near_maxMag == 4);
static_assert(softfloat_flag_inexact == 1 && softfloat_flag_underflow == 2 &&
              softfloat_flag_overflow == 4 && softfloat_flag_infinite == 8 &&
              softfloat_flag_invalid == 16);

// #sec:fcsr. The C library and all its clients use TLS. Restore all three
// variables so repeated evaluations cannot affect another SoftFloat client.
struct Environment {
  uint_fast8_t mode = softfloat_roundingMode;
  uint_fast8_t tiny = softfloat_detectTininess;
  uint_fast8_t flags = softfloat_exceptionFlags;

  explicit Environment(uint8_t rm) {
    softfloat_roundingMode = rm;
    softfloat_detectTininess = softfloat_tininess_afterRounding;
    softfloat_exceptionFlags = 0;
  }
  ~Environment() {
    softfloat_roundingMode = mode;
    softfloat_detectTininess = tiny;
    softfloat_exceptionFlags = flags;
  }
};

// RISC-V ISA 20260917 #nanboxing. FMV transfers use the raw bits instead.
constexpr Word BOX = 0xffffffff00000000ULL;
float32_t single(Word x) {
  return {(x & BOX) == BOX ? uint32_t(x) : 0x7fc00000U};
}
float64_t dbl(Word x) { return {x}; }
Word bits(float32_t x) { return BOX | x.v; }
Word bits(float64_t x) { return x.v; }
Word bits(Word x) { return x; }

template <typename Op> FpResult eval(uint8_t rm, Op op) {
  Environment env(rm);
  const Word VALUE = bits(op());
  return {VALUE, uint8_t(softfloat_exceptionFlags & 31)};
}

template <typename T> struct Format {
  static constexpr int FRAC = sizeof(T) == 4 ? 23 : 52;
  static constexpr int BIAS = sizeof(T) == 4 ? 127 : 1023;
  static constexpr T SIGN = T(1) << (sizeof(T) * 8 - 1);
  static constexpr T INF = T(2 * BIAS + 1) << FRAC;
  static constexpr T QUIET = T(1) << (FRAC - 1);
  static constexpr T NAN_BITS = INF | QUIET;
  static bool nan(T a) { return (a & ~SIGN) > INF; }
  static bool snan(T a) { return nan(a) && !(a & QUIET); }
  static T unbox(Word a) {
    if constexpr (sizeof(T) == 4)
      return single(a).v;
    return a;
  }
  static Word box(T a) { return sizeof(T) == 4 ? BOX | a : a; }

  static Word classify(T a) {
    const bool NEG = a & SIGN;
    const T ABS = a & ~SIGN;
    if (nan(a))
      return snan(a) ? 256 : 512;
    if (ABS == INF)
      return NEG ? 1 : 128;
    if (ABS == 0)
      return NEG ? 8 : 16;
    if (ABS < (T(1) << FRAC))
      return NEG ? 4 : 32;
    return NEG ? 2 : 64;
  }

  // #ext:f and #ext:zfa. Unsigned ordered keys put -0 below +0.
  static FpResult minmax(Word lhs, Word rhs, bool maximum, bool propagate) {
    const T A = unbox(lhs), B = unbox(rhs);
    const uint8_t FLAGS = snan(A) || snan(B) ? softfloat_flag_invalid : 0;
    if (nan(A) || nan(B)) {
      const T VALUE =
          propagate || (nan(A) && nan(B)) ? NAN_BITS : (nan(A) ? B : A);
      return {box(VALUE), FLAGS};
    }
    auto key = [](T x) -> T { return x & SIGN ? ~x : x ^ SIGN; };
    return {box((key(A) < key(B)) == maximum ? B : A), FLAGS};
  }

  // #_round_to_integer_instructions. A finite input with a fractional
  // part fits in int64_t, and the rounded integer converts back exactly.
  static FpResult round(Word src, uint8_t rm, bool exact) {
    const T X = unbox(src);
    if (nan(X))
      return {box(NAN_BITS), uint8_t(snan(X) ? softfloat_flag_invalid : 0)};
    if ((X & ~SIGN) >= (T(BIAS + FRAC) << FRAC))
      return {box(X), 0};
    return eval(rm, [&]() -> Word {
      if constexpr (sizeof(T) == 4) {
        const auto N = f32_to_i64(single(src), rm, exact);
        return box(N == 0 ? X & SIGN : i64_to_f32(N).v);
      } else {
        const auto N = f64_to_i64(dbl(src), rm, exact);
        return box(N == 0 ? X & SIGN : i64_to_f64(N).v);
      }
    });
  }
};
using Single = Format<uint32_t>;
using Double = Format<uint64_t>;

// Zfa, Table 31. Index 1 depends on the destination format.
constexpr std::array<uint32_t, 32> FLI = {
    0xbf800000, 0x00800000, 0x37800000, 0x38000000, 0x3b800000, 0x3c000000,
    0x3d800000, 0x3e000000, 0x3e800000, 0x3ea00000, 0x3ec00000, 0x3ee00000,
    0x3f000000, 0x3f200000, 0x3f400000, 0x3f600000, 0x3f800000, 0x3fa00000,
    0x3fc00000, 0x3fe00000, 0x40000000, 0x40200000, 0x40400000, 0x40800000,
    0x41000000, 0x41800000, 0x43000000, 0x43800000, 0x47000000, 0x47800000,
    0x7f800000, 0x7fc00000};
} // namespace

FpResult fli_s(uint8_t index) { return {BOX | FLI[index & 31], 0}; }
FpResult fli_d(uint8_t index) {
  if (index == 1)
    return {0x0010000000000000ULL, 0};
  return eval(0, [&] { return f32_to_f64({FLI[index & 31]}); });
}

FpResult fmv_w_x(Word a) { return {BOX | a, 0}; }
FpResult fmv_x_w(Word a) { return {sext32(a), 0}; }
FpResult fmv_d_x(Word a) { return {a, 0}; }
FpResult fmv_x_d(Word a) { return {a, 0}; }
FpResult fcvt_s_d(Word a, uint8_t rm) {
  return eval(rm, [&] { return f64_to_f32(dbl(a)); });
}
FpResult fcvt_d_s(Word a, uint8_t rm) {
  return eval(rm, [&] { return f32_to_f64(single(a)); });
}

// #_modular_convert_to_integer_instruction. FCVT.W.D supplies the flags;
// derive low bits of the unbounded result even when that conversion saturates.
FpResult fcvtmod_w_d(Word a) {
  return eval(softfloat_round_minMag, [&]() -> Word {
    (void)f64_to_i32(dbl(a), softfloat_round_minMag, true);
    const int EXP = int((a >> 52) & 0x7ff) - 1023;
    if (EXP < 0 || EXP >= 84)
      return 0;
    const Word SIG = (a & ((Word{1} << 52) - 1)) | (Word{1} << 52);
    const Word MAG = EXP < 52 ? SIG >> (52 - EXP) : SIG << (EXP - 52);
    return sext32(a & Double::SIGN ? -MAG : MAG);
  });
}

FpResult add_s(Word a, Word b, uint8_t rm) {
  return eval(rm, [&] { return f32_add(single(a), single(b)); });
}
FpResult sub_s(Word a, Word b, uint8_t rm) {
  return eval(rm, [&] { return f32_sub(single(a), single(b)); });
}
FpResult mul_s(Word a, Word b, uint8_t rm) {
  return eval(rm, [&] { return f32_mul(single(a), single(b)); });
}
FpResult div_s(Word a, Word b, uint8_t rm) {
  return eval(rm, [&] { return f32_div(single(a), single(b)); });
}
FpResult sqrt_s(Word a, uint8_t rm) {
  return eval(rm, [&] { return f32_sqrt(single(a)); });
}
FpResult fmadd_s(Word a, Word b, Word c, uint8_t rm) {
  return eval(rm, [&] { return f32_mulAdd(single(a), single(b), single(c)); });
}
FpResult fmsub_s(Word a, Word b, Word c, uint8_t rm) {
  return eval(rm, [&] {
    return f32_mulAdd(single(a), single(b), single(c ^ Single::SIGN));
  });
}
FpResult fnmsub_s(Word a, Word b, Word c, uint8_t rm) {
  return eval(rm, [&] {
    return f32_mulAdd(single(a ^ Single::SIGN), single(b), single(c));
  });
}
FpResult fnmadd_s(Word a, Word b, Word c, uint8_t rm) {
  return eval(rm, [&] {
    return f32_mulAdd(single(a ^ Single::SIGN), single(b),
                      single(c ^ Single::SIGN));
  });
}

FpResult fsgnj_s(Word a, Word b) {
  const auto X = single(a).v, Y = single(b).v;
  return {Single::box((X & ~Single::SIGN) | (Y & Single::SIGN)), 0};
}
FpResult fsgnjn_s(Word a, Word b) {
  const auto X = single(a).v, Y = single(b).v;
  return {Single::box((X & ~Single::SIGN) | (~Y & Single::SIGN)), 0};
}
FpResult fsgnjx_s(Word a, Word b) {
  const auto X = single(a).v, Y = single(b).v;
  return {Single::box((X & ~Single::SIGN) | ((X ^ Y) & Single::SIGN)), 0};
}
FpResult fmin_s(Word a, Word b) { return Single::minmax(a, b, false, false); }
FpResult fmax_s(Word a, Word b) { return Single::minmax(a, b, true, false); }
FpResult fminm_s(Word a, Word b) { return Single::minmax(a, b, false, true); }
FpResult fmaxm_s(Word a, Word b) { return Single::minmax(a, b, true, true); }
FpResult feq_s(Word a, Word b) {
  return eval(0, [&] { return Word(f32_eq(single(a), single(b))); });
}
FpResult flt_s(Word a, Word b) {
  return eval(0, [&] { return Word(f32_lt(single(a), single(b))); });
}
FpResult fle_s(Word a, Word b) {
  return eval(0, [&] { return Word(f32_le(single(a), single(b))); });
}
FpResult fltq_s(Word a, Word b) {
  return eval(0, [&] { return Word(f32_lt_quiet(single(a), single(b))); });
}
FpResult fleq_s(Word a, Word b) {
  return eval(0, [&] {
    return Word(f32_lt_quiet(single(a), single(b)) ||
                f32_eq(single(a), single(b)));
  });
}
FpResult fclass_s(Word a) { return {Single::classify(single(a).v), 0}; }
FpResult fround_s(Word a, uint8_t rm) { return Single::round(a, rm, false); }
FpResult froundnx_s(Word a, uint8_t rm) { return Single::round(a, rm, true); }

FpResult fcvt_w_s(Word a, uint8_t rm) {
  return eval(rm, [&] { return sext32(f32_to_i32(single(a), rm, true)); });
}
FpResult fcvt_s_w(Word a, uint8_t rm) {
  return eval(rm, [&] { return i32_to_f32(int32_t(a)); });
}
FpResult fcvt_wu_s(Word a, uint8_t rm) {
  return eval(rm, [&] { return sext32(f32_to_ui32(single(a), rm, true)); });
}
FpResult fcvt_s_wu(Word a, uint8_t rm) {
  return eval(rm, [&] { return ui32_to_f32(uint32_t(a)); });
}
FpResult fcvt_l_s(Word a, uint8_t rm) {
  return eval(rm, [&] { return Word(f32_to_i64(single(a), rm, true)); });
}
FpResult fcvt_s_l(Word a, uint8_t rm) {
  return eval(rm, [&] { return i64_to_f32(int64_t(a)); });
}
FpResult fcvt_lu_s(Word a, uint8_t rm) {
  return eval(rm, [&] { return Word(f32_to_ui64(single(a), rm, true)); });
}
FpResult fcvt_s_lu(Word a, uint8_t rm) {
  return eval(rm, [&] { return ui64_to_f32(uint64_t(a)); });
}

FpResult add_d(Word a, Word b, uint8_t rm) {
  return eval(rm, [&] { return f64_add(dbl(a), dbl(b)); });
}
FpResult sub_d(Word a, Word b, uint8_t rm) {
  return eval(rm, [&] { return f64_sub(dbl(a), dbl(b)); });
}
FpResult mul_d(Word a, Word b, uint8_t rm) {
  return eval(rm, [&] { return f64_mul(dbl(a), dbl(b)); });
}
FpResult div_d(Word a, Word b, uint8_t rm) {
  return eval(rm, [&] { return f64_div(dbl(a), dbl(b)); });
}
FpResult sqrt_d(Word a, uint8_t rm) {
  return eval(rm, [&] { return f64_sqrt(dbl(a)); });
}
FpResult fmadd_d(Word a, Word b, Word c, uint8_t rm) {
  return eval(rm, [&] { return f64_mulAdd(dbl(a), dbl(b), dbl(c)); });
}
FpResult fmsub_d(Word a, Word b, Word c, uint8_t rm) {
  return eval(
      rm, [&] { return f64_mulAdd(dbl(a), dbl(b), dbl(c ^ Double::SIGN)); });
}
FpResult fnmsub_d(Word a, Word b, Word c, uint8_t rm) {
  return eval(
      rm, [&] { return f64_mulAdd(dbl(a ^ Double::SIGN), dbl(b), dbl(c)); });
}
FpResult fnmadd_d(Word a, Word b, Word c, uint8_t rm) {
  return eval(rm, [&] {
    return f64_mulAdd(dbl(a ^ Double::SIGN), dbl(b), dbl(c ^ Double::SIGN));
  });
}

FpResult fsgnj_d(Word a, Word b) {
  const auto X = dbl(a).v, Y = dbl(b).v;
  return {Double::box((X & ~Double::SIGN) | (Y & Double::SIGN)), 0};
}
FpResult fsgnjn_d(Word a, Word b) {
  const auto X = dbl(a).v, Y = dbl(b).v;
  return {Double::box((X & ~Double::SIGN) | (~Y & Double::SIGN)), 0};
}
FpResult fsgnjx_d(Word a, Word b) {
  const auto X = dbl(a).v, Y = dbl(b).v;
  return {Double::box((X & ~Double::SIGN) | ((X ^ Y) & Double::SIGN)), 0};
}
FpResult fmin_d(Word a, Word b) { return Double::minmax(a, b, false, false); }
FpResult fmax_d(Word a, Word b) { return Double::minmax(a, b, true, false); }
FpResult fminm_d(Word a, Word b) { return Double::minmax(a, b, false, true); }
FpResult fmaxm_d(Word a, Word b) { return Double::minmax(a, b, true, true); }
FpResult feq_d(Word a, Word b) {
  return eval(0, [&] { return Word(f64_eq(dbl(a), dbl(b))); });
}
FpResult flt_d(Word a, Word b) {
  return eval(0, [&] { return Word(f64_lt(dbl(a), dbl(b))); });
}
FpResult fle_d(Word a, Word b) {
  return eval(0, [&] { return Word(f64_le(dbl(a), dbl(b))); });
}
FpResult fltq_d(Word a, Word b) {
  return eval(0, [&] { return Word(f64_lt_quiet(dbl(a), dbl(b))); });
}
FpResult fleq_d(Word a, Word b) {
  return eval(0, [&] {
    return Word(f64_lt_quiet(dbl(a), dbl(b)) || f64_eq(dbl(a), dbl(b)));
  });
}
FpResult fclass_d(Word a) { return {Double::classify(dbl(a).v), 0}; }
FpResult fround_d(Word a, uint8_t rm) { return Double::round(a, rm, false); }
FpResult froundnx_d(Word a, uint8_t rm) { return Double::round(a, rm, true); }

FpResult fcvt_w_d(Word a, uint8_t rm) {
  return eval(rm, [&] { return sext32(f64_to_i32(dbl(a), rm, true)); });
}
FpResult fcvt_d_w(Word a, uint8_t rm) {
  return eval(rm, [&] { return i32_to_f64(int32_t(a)); });
}
FpResult fcvt_wu_d(Word a, uint8_t rm) {
  return eval(rm, [&] { return sext32(f64_to_ui32(dbl(a), rm, true)); });
}
FpResult fcvt_d_wu(Word a, uint8_t rm) {
  return eval(rm, [&] { return ui32_to_f64(uint32_t(a)); });
}
FpResult fcvt_l_d(Word a, uint8_t rm) {
  return eval(rm, [&] { return Word(f64_to_i64(dbl(a), rm, true)); });
}
FpResult fcvt_d_l(Word a, uint8_t rm) {
  return eval(rm, [&] { return i64_to_f64(int64_t(a)); });
}
FpResult fcvt_lu_d(Word a, uint8_t rm) {
  return eval(rm, [&] { return Word(f64_to_ui64(dbl(a), rm, true)); });
}
FpResult fcvt_d_lu(Word a, uint8_t rm) {
  return eval(rm, [&] { return ui64_to_f64(uint64_t(a)); });
}
} // namespace softfu::fp
