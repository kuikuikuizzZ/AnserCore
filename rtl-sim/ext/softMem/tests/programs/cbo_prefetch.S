// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, zero, 0x65
  sd t0, 0(s1)
  sd t0, 56(s1)
  sd t0, 64(s1)
  addi a0, s1, 63
  .word 0x0015200f  // CBO.CLEAN (a0)
  .word 0x0025200f  // CBO.FLUSH (a0)
  .word 0x0005200f  // CBO.INVAL (a0)
  ld t1, 0(s1)
  bne t1, t0, fail
  .word 0x0045200f  // CBO.ZERO (a0)
  ld t1, 0(s1)
  bne t1, zero, fail
  ld t1, 56(s1)
  bne t1, zero, fail
  ld t1, 64(s1)
  bne t1, t0, fail
  .word 0x00006013  // PREFETCH.I 0(zero)
  .word 0x00106013  // PREFETCH.R 0(zero)
  .word 0x00306013  // PREFETCH.W 0(zero)
  finish
