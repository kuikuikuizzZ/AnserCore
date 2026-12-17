// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, zero, 60
  addi t1, zero, 0
loop:
  sd t1, 0(s1)
  sd t0, 8(s1)
  ld t2, 0(s1)
  ld t3, 8(s1)
  addi t4, t2, 1
  sd t4, 16(s1)
  ld t5, 16(s1)
  bne t2, t1, fail
  bne t3, t0, fail
  bne t5, t4, fail
  addi t1, t1, 1
  bne t1, t0, loop
  finish
