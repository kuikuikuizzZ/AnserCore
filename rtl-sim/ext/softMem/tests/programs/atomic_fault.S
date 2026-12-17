// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, s0, 0x80
  csrw mtvec, t0
  addi t0, zero, 0x45
  sd t0, 0(s1)
  addi t1, s1, 3
  amoadd.w.aqrl zero, t0, (t1)
  jal zero, fail
  .org 0x80
  csrr t2, mcause
  addi t3, zero, 6
  bne t2, t3, fail
  csrr t2, mtval
  bne t1, t2, fail
  ld t2, 0(s1)
  bne t2, t0, fail
  finish
