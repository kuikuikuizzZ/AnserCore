// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "exu_dpi.hpp"

static_assert(sizeof(unsigned int) == 4 && sizeof(unsigned long long) == 8);

extern "C" void anser_exu_eval(unsigned int fu, unsigned int op,
                               unsigned long long src0, unsigned long long src1,
                               unsigned long long src2, unsigned long long pc,
                               unsigned long long imm, unsigned char instr_len,
                               unsigned char rm, unsigned char fli,
                               unsigned long long *data, unsigned char *taken,
                               unsigned long long *target,
                               unsigned char *fflags, unsigned char *status) {
  const auto KEY = static_cast<exu_dpi::Op>((uint64_t{fu} << 32) | op);
  const auto RESULT =
      exu_dpi::dispatch(KEY, src0, src1, src2, pc, imm, instr_len, rm, fli);
  *data = RESULT.data;
  *taken = RESULT.taken;
  *target = RESULT.target;
  *fflags = RESULT.flags;
  *status = static_cast<unsigned char>(RESULT.status);
}
