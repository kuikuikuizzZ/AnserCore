// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

// Use 32-bit encodings throughout, including all directed redirect targets.
.option norvc
.option norelax
.section .text
.globl _start
_start:
  auipc s0, 0
  addi s1, s0, 0x600

.macro finish
  addi t6, zero, 0x5a
  sd t6, 0x700(s0)
1: jal zero, 1b
fail:
  addi t6, zero, 1
  sd t6, 0x700(s0)
2: jal zero, 2b
.endm
