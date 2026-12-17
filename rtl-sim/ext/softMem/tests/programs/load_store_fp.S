// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  lui t0, 2
  csrs mstatus, t0
  addi t0, zero, 0x55
  sd t0, 0(s1)
  flw f1, 0(s1)
  fsd f1, 8(s1)
  lw t1, 12(s1)
  addi t2, zero, -1
  bne t1, t2, fail
  fld f2, 8(s1)
  fsw f2, 16(s1)
  lw t1, 16(s1)
  bne t1, t0, fail
  finish
