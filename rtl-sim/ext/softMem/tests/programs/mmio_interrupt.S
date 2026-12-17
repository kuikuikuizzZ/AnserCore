// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, s0, 0x80
  csrw mtvec, t0
  addi t1, zero, 0x80
  csrw mie, t1
  csrsi mstatus, 8
  addi t0, zero, 0x55
  sd t0, 0x600(zero)
after_write:
  jal zero, fail
  .org 0x80
  csrr t2, mepc
  addi t3, s0, 36
  bne t2, t3, fail
  finish
