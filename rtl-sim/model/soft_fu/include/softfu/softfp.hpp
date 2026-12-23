// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include "softfu/types.hpp"

namespace softfu::fp {
// Raw FLEN=64 inputs. Pass a resolved rounding mode (0..4) to operations
// requiring one. Flags describe only this operation, in RISC-V bit order.
FpResult fli_s(uint8_t index);
FpResult fli_d(uint8_t index);
FpResult fmv_w_x(Word a);
FpResult fmv_x_w(Word a);
FpResult fmv_d_x(Word a);
FpResult fmv_x_d(Word a);
FpResult fcvt_s_d(Word a, uint8_t rm);
FpResult fcvt_d_s(Word a, uint8_t rm);
FpResult fcvtmod_w_d(Word a);
FpResult add_s(Word a, Word b, uint8_t rm);
FpResult sub_s(Word a, Word b, uint8_t rm);
FpResult mul_s(Word a, Word b, uint8_t rm);
FpResult div_s(Word a, Word b, uint8_t rm);
FpResult sqrt_s(Word a, uint8_t rm);
FpResult fmadd_s(Word a, Word b, Word c, uint8_t rm);
FpResult fmsub_s(Word a, Word b, Word c, uint8_t rm);
FpResult fnmsub_s(Word a, Word b, Word c, uint8_t rm);
FpResult fnmadd_s(Word a, Word b, Word c, uint8_t rm);
FpResult fsgnj_s(Word a, Word b);
FpResult fsgnjn_s(Word a, Word b);
FpResult fsgnjx_s(Word a, Word b);
FpResult fmin_s(Word a, Word b);
FpResult fmax_s(Word a, Word b);
FpResult fminm_s(Word a, Word b);
FpResult fmaxm_s(Word a, Word b);
FpResult feq_s(Word a, Word b);
FpResult flt_s(Word a, Word b);
FpResult fle_s(Word a, Word b);
FpResult fltq_s(Word a, Word b);
FpResult fleq_s(Word a, Word b);
FpResult fclass_s(Word a);
FpResult fround_s(Word a, uint8_t rm);
FpResult froundnx_s(Word a, uint8_t rm);
FpResult fcvt_w_s(Word a, uint8_t rm);
FpResult fcvt_s_w(Word a, uint8_t rm);
FpResult fcvt_wu_s(Word a, uint8_t rm);
FpResult fcvt_s_wu(Word a, uint8_t rm);
FpResult fcvt_l_s(Word a, uint8_t rm);
FpResult fcvt_s_l(Word a, uint8_t rm);
FpResult fcvt_lu_s(Word a, uint8_t rm);
FpResult fcvt_s_lu(Word a, uint8_t rm);
FpResult add_d(Word a, Word b, uint8_t rm);
FpResult sub_d(Word a, Word b, uint8_t rm);
FpResult mul_d(Word a, Word b, uint8_t rm);
FpResult div_d(Word a, Word b, uint8_t rm);
FpResult sqrt_d(Word a, uint8_t rm);
FpResult fmadd_d(Word a, Word b, Word c, uint8_t rm);
FpResult fmsub_d(Word a, Word b, Word c, uint8_t rm);
FpResult fnmsub_d(Word a, Word b, Word c, uint8_t rm);
FpResult fnmadd_d(Word a, Word b, Word c, uint8_t rm);
FpResult fsgnj_d(Word a, Word b);
FpResult fsgnjn_d(Word a, Word b);
FpResult fsgnjx_d(Word a, Word b);
FpResult fmin_d(Word a, Word b);
FpResult fmax_d(Word a, Word b);
FpResult fminm_d(Word a, Word b);
FpResult fmaxm_d(Word a, Word b);
FpResult feq_d(Word a, Word b);
FpResult flt_d(Word a, Word b);
FpResult fle_d(Word a, Word b);
FpResult fltq_d(Word a, Word b);
FpResult fleq_d(Word a, Word b);
FpResult fclass_d(Word a);
FpResult fround_d(Word a, uint8_t rm);
FpResult froundnx_d(Word a, uint8_t rm);
FpResult fcvt_w_d(Word a, uint8_t rm);
FpResult fcvt_d_w(Word a, uint8_t rm);
FpResult fcvt_wu_d(Word a, uint8_t rm);
FpResult fcvt_d_wu(Word a, uint8_t rm);
FpResult fcvt_l_d(Word a, uint8_t rm);
FpResult fcvt_d_l(Word a, uint8_t rm);
FpResult fcvt_lu_d(Word a, uint8_t rm);
FpResult fcvt_d_lu(Word a, uint8_t rm);
} // namespace softfu::fp
