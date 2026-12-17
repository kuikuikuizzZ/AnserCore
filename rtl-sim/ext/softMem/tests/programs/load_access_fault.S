// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, s0, 0x80
  csrw mtvec, t0
  ld zero, 0x100(zero)
  jal zero, fail
  .org 0x80
  csrr t1, mcause
  addi t0, zero, 5
  bne t1, t0, fail
  csrr t1, mtval
  addi t0, zero, 0x100
  bne t1, t0, fail
  finish
