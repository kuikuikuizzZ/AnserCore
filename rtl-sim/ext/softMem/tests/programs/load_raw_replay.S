// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, zero, 0x48
  sd t0, 0(s1)
  ld t1, 0(s1)
  sd t1, 8(s1)
  ld t2, 8(s1)
  bne t2, t0, fail
  finish
