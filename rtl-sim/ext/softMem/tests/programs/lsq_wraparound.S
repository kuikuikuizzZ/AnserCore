// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, zero, 300
  addi t1, zero, 0
loop:
  sd t1, 0(s1)
  ld t2, 0(s1)
  bne t2, t1, fail
  addi t1, t1, 1
  bne t1, t0, loop
  finish
