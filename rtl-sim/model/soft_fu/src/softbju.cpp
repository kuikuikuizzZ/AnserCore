// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "softfu/softbju.hpp"

namespace softfu::branch {
// RISC-V ISA 20260917 #_control_transfer_instructions and #norm:c-jalr_op.
bool beq(Word a, Word b) { return a == b; }
bool bne(Word a, Word b) { return a != b; }
bool blt(Word a, Word b) { return int64_t(a) < int64_t(b); }
bool bge(Word a, Word b) { return int64_t(a) >= int64_t(b); }
bool bltu(Word a, Word b) { return a < b; }
bool bgeu(Word a, Word b) { return a >= b; }

BranchResult conditional(bool taken, Word pc, Word offset) {
  return {taken, pc + offset, 0};
}
BranchResult jal(Word pc, Word offset, uint8_t length) {
  return {true, pc + offset, pc + length};
}
BranchResult jalr(Word pc, Word base, Word offset, uint8_t length) {
  return {true, (base + offset) & ~Word{1}, pc + length};
}
} // namespace softfu::branch
