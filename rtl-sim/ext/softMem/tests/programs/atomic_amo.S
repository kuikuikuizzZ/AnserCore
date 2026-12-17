// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "common.inc"
  addi t0, zero, -2
  addi t1, zero, 3
  addi t2, zero, -1
  addi t3, zero, 2
  addi t4, zero, -3
  addi t5, zero, 1

.macro check_amo op, result, readback
  sd t0, 0(s1)
  \op a0, t1, (s1)
  bne a0, t0, fail
  \readback a1, 0(s1)
  bne a1, \result, fail
.endm

  check_amo amoswap.w, t1, lw
  check_amo amoadd.w.aqrl, t5, lw
  check_amo amoxor.w, t4, lw
  check_amo amoand.w, t3, lw
  check_amo amoor.w, t2, lw
  check_amo amomin.w, t0, lw
  check_amo amomax.w, t1, lw
  check_amo amominu.w, t1, lw
  check_amo amomaxu.w, t0, lw
  check_amo amoswap.d, t1, ld
  check_amo amoadd.d.aqrl, t5, ld
  check_amo amoxor.d, t4, ld
  check_amo amoand.d, t3, ld
  check_amo amoor.d, t2, ld
  check_amo amomin.d, t0, ld
  check_amo amomax.d, t1, ld
  check_amo amominu.d, t1, ld
  check_amo amomaxu.d, t0, ld
  finish
