// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, zero, 0x37
  amoadd.d zero, t0, (s1)
  ld t1, 0(s1)
  bne t1, t0, fail
  lr.d zero, (s1)
  sc.d zero, zero, (s1)
  ld t1, 0(s1)
  bne t1, zero, fail
  finish
