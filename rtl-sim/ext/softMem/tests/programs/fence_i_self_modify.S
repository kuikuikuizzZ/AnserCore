// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi a0, zero, 0
  jal ra, patched
  addi t0, zero, 1
  bne a0, t0, fail
  lw t1, 0x90(s0)
  sw t1, 0x80(s0)
  fence.i
  jal ra, patched
  addi t0, zero, 2
  bne a0, t0, fail
  finish

  .org 0x80
patched:
  addi a0, zero, 1
  jalr zero, 0(ra)
  .org 0x90
  addi a0, zero, 2
