// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, zero, 0x321
  addi t1, zero, 4
  sh t0, 2(s1)
  sb t1, 3(s1)
  lhu t2, 2(s1)
  addi t3, zero, 0x421
  bne t2, t3, fail
  sd t2, 8(s1)
  ld t4, 8(s1)
  bne t4, t3, fail
  finish
