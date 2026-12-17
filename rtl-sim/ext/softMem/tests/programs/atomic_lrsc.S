// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, zero, 0x75
  lr.d.aq t1, (s1)
  bne t1, zero, fail
  sc.d.rl t2, t0, (s1)
  bne t2, zero, fail
  sc.d t2, zero, (s1)
  beq t2, zero, fail
  lr.w t1, (s1)
  bne t1, t0, fail
  sc.w t2, zero, (s1)
  bne t2, zero, fail
  ld t3, 0(s1)
  bne t3, zero, fail
  finish
