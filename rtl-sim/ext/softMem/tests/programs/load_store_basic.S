// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, zero, -1
  sd t0, 0(s1)
  ld t1, 0(s1)
  bne t1, t0, fail
  addi t2, zero, 0x77
  sb t2, 3(s1)
  lbu t3, 3(s1)
  bne t3, t2, fail
  sh t2, 6(s1)
  lhu t4, 6(s1)
  bne t4, t2, fail
  sw t0, 0(s1)
  lw t5, 0(s1)
  bne t5, t0, fail
  finish
