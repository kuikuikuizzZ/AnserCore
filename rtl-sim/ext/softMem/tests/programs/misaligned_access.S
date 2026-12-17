// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, s0, 0x80
  csrw mtvec, t0
  ld zero, 1(s1)
  jal zero, fail
  .org 0x80
  csrr t1, mcause
  addi t0, zero, 4
  bne t1, t0, fail
  csrr t1, mtval
  addi t0, s1, 1
  bne t1, t0, fail
  finish
