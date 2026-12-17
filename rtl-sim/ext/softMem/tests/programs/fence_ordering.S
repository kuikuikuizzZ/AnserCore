// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, zero, 0x99
  sd t0, 0(s1)
  fence iorw, iorw
  ld t1, 0(s1)
  bne t1, t0, fail
  sfence.vma zero, zero
  .word 0x0100000f
  finish
