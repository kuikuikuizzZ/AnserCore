// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "exu_dpi.hpp"
#include "softfu/softbju.hpp"
#include "softfu/softbku.hpp"
#include "softfu/softfp.hpp"
#include "softfu/softint.hpp"

namespace exu_dpi {
using namespace softfu;

Result dispatch(Op op, Word a, Word b, Word c, Word pc, Word offset,
                uint8_t length, uint8_t rm, uint8_t fli) {
  if (needs_rm(op) && rm > 4)
    return Status::INVALID_RM;
  if ((op == Op::JAL || op == Op::JALR) && length != 2 && length != 4)
    return Status::INVALID_LENGTH;
  if ((op == Op::FLI_S || op == Op::FLI_D) && fli > 31)
    return Status::INVALID_FLI;

  // Keep the switch exhaustive. New generated enumerators must fail the build
  // until implemented.
  switch (op) {
  case Op::LUI:
    return integer::lui(b);
  case Op::AUIPC:
    return integer::auipc(a, b);
  case Op::JAL:
    return branch::jal(pc, offset, length);
  case Op::JALR:
    return branch::jalr(pc, a, offset, length);
  case Op::BEQ:
    return branch::conditional(branch::beq(a, b), pc, offset);
  case Op::BNE:
    return branch::conditional(branch::bne(a, b), pc, offset);
  case Op::BLT:
    return branch::conditional(branch::blt(a, b), pc, offset);
  case Op::BGE:
    return branch::conditional(branch::bge(a, b), pc, offset);
  case Op::BLTU:
    return branch::conditional(branch::bltu(a, b), pc, offset);
  case Op::BGEU:
    return branch::conditional(branch::bgeu(a, b), pc, offset);
  case Op::ADD:
    return integer::add(a, b);
  case Op::SUB:
    return integer::sub(a, b);
  case Op::SLL:
    return integer::sll(a, b);
  case Op::SLT:
    return integer::slt(a, b);
  case Op::SLTU:
    return integer::sltu(a, b);
  case Op::XOR:
    return integer::bit_xor(a, b);
  case Op::SRL:
    return integer::srl(a, b);
  case Op::SRA:
    return integer::sra(a, b);
  case Op::OR:
    return integer::bit_or(a, b);
  case Op::AND:
    return integer::bit_and(a, b);
  case Op::ADDW:
    return integer::addw(a, b);
  case Op::SUBW:
    return integer::subw(a, b);
  case Op::SLLW:
    return integer::sllw(a, b);
  case Op::SRLW:
    return integer::srlw(a, b);
  case Op::SRAW:
    return integer::sraw(a, b);
  case Op::MUL:
    return integer::mul(a, b);
  case Op::MULH:
    return integer::mulh(a, b);
  case Op::MULHSU:
    return integer::mulhsu(a, b);
  case Op::MULHU:
    return integer::mulhu(a, b);
  case Op::MULW:
    return integer::mulw(a, b);
  case Op::DIV:
    return integer::div(a, b);
  case Op::DIVU:
    return integer::divu(a, b);
  case Op::REM:
    return integer::rem(a, b);
  case Op::REMU:
    return integer::remu(a, b);
  case Op::DIVW:
    return integer::divw(a, b);
  case Op::DIVUW:
    return integer::divuw(a, b);
  case Op::REMW:
    return integer::remw(a, b);
  case Op::REMUW:
    return integer::remuw(a, b);
  case Op::NTL_P1:
    return integer::mop();
  case Op::MOP_R:
    return integer::mop();
  case Op::MOP_RR:
    return integer::mop();
  case Op::ADD_UW:
    return bku::add_uw(a, b);
  case Op::SH1ADD:
    return bku::sh1add(a, b);
  case Op::SH1ADD_UW:
    return bku::sh1add_uw(a, b);
  case Op::SH2ADD:
    return bku::sh2add(a, b);
  case Op::SH2ADD_UW:
    return bku::sh2add_uw(a, b);
  case Op::SH3ADD:
    return bku::sh3add(a, b);
  case Op::SH3ADD_UW:
    return bku::sh3add_uw(a, b);
  case Op::SLLI_UW:
    return bku::slli_uw(a, b);
  case Op::ANDN:
    return bku::andn(a, b);
  case Op::ORN:
    return bku::orn(a, b);
  case Op::XNOR:
    return bku::xnor(a, b);
  case Op::CLZ:
    return bku::clz(a);
  case Op::CLZW:
    return bku::clzw(a);
  case Op::CTZ:
    return bku::ctz(a);
  case Op::CTZW:
    return bku::ctzw(a);
  case Op::CPOP:
    return bku::cpop(a);
  case Op::CPOPW:
    return bku::cpopw(a);
  case Op::MIN:
    return bku::min(a, b);
  case Op::MINU:
    return bku::minu(a, b);
  case Op::MAX:
    return bku::max(a, b);
  case Op::MAXU:
    return bku::maxu(a, b);
  case Op::SEXT_B:
    return bku::sext_b(a);
  case Op::SEXT_H:
    return bku::sext_h(a);
  case Op::ZEXT_H:
    return bku::zext_h(a);
  case Op::ROL:
    return bku::rol(a, b);
  case Op::ROLW:
    return bku::rolw(a, b);
  case Op::ROR:
    return bku::ror(a, b);
  case Op::RORW:
    return bku::rorw(a, b);
  case Op::ORC_B:
    return bku::orc_b(a);
  case Op::REV8:
    return bku::rev8(a);
  case Op::BCLR:
    return bku::bclr(a, b);
  case Op::BEXT:
    return bku::bext(a, b);
  case Op::BINV:
    return bku::binv(a, b);
  case Op::BSET:
    return bku::bset(a, b);
  case Op::CZERO_EQZ:
    return bku::czero_eqz(a, b);
  case Op::CZERO_NEZ:
    return bku::czero_nez(a, b);
  case Op::FMADD_S:
    return fp::fmadd_s(a, b, c, rm);
  case Op::FMSUB_S:
    return fp::fmsub_s(a, b, c, rm);
  case Op::FNMSUB_S:
    return fp::fnmsub_s(a, b, c, rm);
  case Op::FNMADD_S:
    return fp::fnmadd_s(a, b, c, rm);
  case Op::FADD_S:
    return fp::add_s(a, b, rm);
  case Op::FSUB_S:
    return fp::sub_s(a, b, rm);
  case Op::FMUL_S:
    return fp::mul_s(a, b, rm);
  case Op::FDIV_S:
    return fp::div_s(a, b, rm);
  case Op::FSQRT_S:
    return fp::sqrt_s(a, rm);
  case Op::FSGNJ_S:
    return fp::fsgnj_s(a, b);
  case Op::FSGNJN_S:
    return fp::fsgnjn_s(a, b);
  case Op::FSGNJX_S:
    return fp::fsgnjx_s(a, b);
  case Op::FMIN_S:
    return fp::fmin_s(a, b);
  case Op::FMAX_S:
    return fp::fmax_s(a, b);
  case Op::FEQ_S:
    return fp::feq_s(a, b);
  case Op::FLT_S:
    return fp::flt_s(a, b);
  case Op::FLE_S:
    return fp::fle_s(a, b);
  case Op::FCLASS_S:
    return fp::fclass_s(a);
  case Op::FMV_X_W:
    return fp::fmv_x_w(a);
  case Op::FMV_W_X:
    return fp::fmv_w_x(a);
  case Op::FCVT_W_S:
    return fp::fcvt_w_s(a, rm);
  case Op::FCVT_WU_S:
    return fp::fcvt_wu_s(a, rm);
  case Op::FCVT_L_S:
    return fp::fcvt_l_s(a, rm);
  case Op::FCVT_LU_S:
    return fp::fcvt_lu_s(a, rm);
  case Op::FCVT_S_W:
    return fp::fcvt_s_w(a, rm);
  case Op::FCVT_S_WU:
    return fp::fcvt_s_wu(a, rm);
  case Op::FCVT_S_L:
    return fp::fcvt_s_l(a, rm);
  case Op::FCVT_S_LU:
    return fp::fcvt_s_lu(a, rm);
  case Op::FMADD_D:
    return fp::fmadd_d(a, b, c, rm);
  case Op::FMSUB_D:
    return fp::fmsub_d(a, b, c, rm);
  case Op::FNMSUB_D:
    return fp::fnmsub_d(a, b, c, rm);
  case Op::FNMADD_D:
    return fp::fnmadd_d(a, b, c, rm);
  case Op::FADD_D:
    return fp::add_d(a, b, rm);
  case Op::FSUB_D:
    return fp::sub_d(a, b, rm);
  case Op::FMUL_D:
    return fp::mul_d(a, b, rm);
  case Op::FDIV_D:
    return fp::div_d(a, b, rm);
  case Op::FSQRT_D:
    return fp::sqrt_d(a, rm);
  case Op::FSGNJ_D:
    return fp::fsgnj_d(a, b);
  case Op::FSGNJN_D:
    return fp::fsgnjn_d(a, b);
  case Op::FSGNJX_D:
    return fp::fsgnjx_d(a, b);
  case Op::FMIN_D:
    return fp::fmin_d(a, b);
  case Op::FMAX_D:
    return fp::fmax_d(a, b);
  case Op::FEQ_D:
    return fp::feq_d(a, b);
  case Op::FLT_D:
    return fp::flt_d(a, b);
  case Op::FLE_D:
    return fp::fle_d(a, b);
  case Op::FCLASS_D:
    return fp::fclass_d(a);
  case Op::FMV_X_D:
    return fp::fmv_x_d(a);
  case Op::FMV_D_X:
    return fp::fmv_d_x(a);
  case Op::FCVT_W_D:
    return fp::fcvt_w_d(a, rm);
  case Op::FCVT_WU_D:
    return fp::fcvt_wu_d(a, rm);
  case Op::FCVT_L_D:
    return fp::fcvt_l_d(a, rm);
  case Op::FCVT_LU_D:
    return fp::fcvt_lu_d(a, rm);
  case Op::FCVT_D_W:
    return fp::fcvt_d_w(a, rm);
  case Op::FCVT_D_WU:
    return fp::fcvt_d_wu(a, rm);
  case Op::FCVT_D_L:
    return fp::fcvt_d_l(a, rm);
  case Op::FCVT_D_LU:
    return fp::fcvt_d_lu(a, rm);
  case Op::FCVT_S_D:
    return fp::fcvt_s_d(a, rm);
  case Op::FCVT_D_S:
    return fp::fcvt_d_s(a, rm);
  case Op::FLI_S:
    return fp::fli_s(fli);
  case Op::FLI_D:
    return fp::fli_d(fli);
  case Op::FMINM_S:
    return fp::fminm_s(a, b);
  case Op::FMAXM_S:
    return fp::fmaxm_s(a, b);
  case Op::FMINM_D:
    return fp::fminm_d(a, b);
  case Op::FMAXM_D:
    return fp::fmaxm_d(a, b);
  case Op::FLEQ_S:
    return fp::fleq_s(a, b);
  case Op::FLTQ_S:
    return fp::fltq_s(a, b);
  case Op::FLEQ_D:
    return fp::fleq_d(a, b);
  case Op::FLTQ_D:
    return fp::fltq_d(a, b);
  case Op::FROUND_S:
    return fp::fround_s(a, rm);
  case Op::FROUND_D:
    return fp::fround_d(a, rm);
  case Op::FROUNDNX_S:
    return fp::froundnx_s(a, rm);
  case Op::FROUNDNX_D:
    return fp::froundnx_d(a, rm);
  case Op::FCVTMOD_W_D:
    return fp::fcvtmod_w_d(a);
  }
  return Status::UNSUPPORTED;
}
} // namespace exu_dpi
