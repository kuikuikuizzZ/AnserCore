// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

// ISA vectors: manual #ldst, #ext:m and #ext:d. The expected values are
// independent constants: 6 * 7 / 6 = 7; (double(7) + 1) * 1 + 7 = 15.
// Exercise LSU-to-EXU dependencies and fixed/uncertain execution completion.
#include "common.inc"
  li t0, 6
  sd t0, 0(s1)
  li t1, 7
  sd t1, 8(s1)
  ld t2, 0(s1)
  ld t3, 8(s1)
  mul t4, t2, t3
  div t5, t4, t2
  sd t5, 16(s1)
  ld t6, 16(s1)
  bne t6, t1, fail

  lui t0, 2
  csrs mstatus, t0
  fcvt.d.l f1, t6
  li t0, 1
  fcvt.d.l f2, t0
  fadd.d f3, f1, f2
  fmadd.d f4, f3, f2, f1
  fdiv.d f5, f4, f2
  fsd f5, 24(s1)
  ld t0, 24(s1)
  li t1, 0x402e000000000000
  bne t0, t1, fail
  csrr t0, fflags
  bnez t0, fail
  finish
