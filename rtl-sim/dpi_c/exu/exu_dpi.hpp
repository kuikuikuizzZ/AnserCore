// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include "exu_opcodes.hpp"
#include "softfu/types.hpp"

// Match the Verilator DPI ABI, including svBit for the single-bit output.
extern "C" void anser_exu_eval(unsigned int fu, unsigned int op,
                               unsigned long long src0, unsigned long long src1,
                               unsigned long long src2, unsigned long long pc,
                               unsigned long long imm, unsigned char instr_len,
                               unsigned char rm, unsigned char fli,
                               unsigned long long *data, unsigned char *taken,
                               unsigned long long *target,
                               unsigned char *fflags, unsigned char *status);

namespace exu_dpi {
using softfu::Word;
enum class Status : uint8_t {
  OK,
  UNSUPPORTED,
  INVALID_RM,
  INVALID_LENGTH,
  INVALID_FLI
};

struct Result {
  Word data = 0;
  bool taken = false;
  Word target = 0;
  uint8_t flags = 0;
  Status status = Status::OK;

  Result(Word value) : data(value) {}
  Result(softfu::FpResult fp) : data(fp.data), flags(fp.flags) {}
  Result(softfu::BranchResult branch)
      : data(branch.link), taken(branch.taken), target(branch.target) {}
  Result(Status error) : status(error) {}
};

Result dispatch(Op op, Word a, Word b, Word c, Word pc, Word offset,
                uint8_t length, uint8_t rm, uint8_t fli);
} // namespace exu_dpi
