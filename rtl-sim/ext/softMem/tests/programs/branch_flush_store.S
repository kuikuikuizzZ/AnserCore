// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, zero, 0x15
  ld t1, 0(s1)
  beq t1, zero, right
  sd t0, 8(s1)
  jal zero, fail
right:
  ld t2, 8(s1)
  bne t2, zero, fail
  finish
