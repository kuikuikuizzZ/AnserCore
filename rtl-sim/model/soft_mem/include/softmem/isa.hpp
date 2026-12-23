// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include <cstdint>

namespace softmem {

// Semantic operations. The DPI adapter translates the three overlapping
// LSUOpType namespaces using the allocation mask and the STA atomic bit.
enum class Op {
  LB,
  LBU,
  LH,
  LHU,
  LW,
  LWU,
  LD,
  FLW,
  FLD,
  PREFETCH_I,
  PREFETCH_R,
  PREFETCH_W,
  SB,
  SH,
  SW,
  SD,
  FSW,
  FSD,
  CBO_ZERO,
  CBO_CLEAN,
  CBO_FLUSH,
  CBO_INVAL,
  LR_W,
  SC_W,
  SWAP_W,
  ADD_W,
  XOR_W,
  AND_W,
  OR_W,
  MIN_W,
  MAX_W,
  MINU_W,
  MAXU_W,
  LR_D,
  SC_D,
  SWAP_D,
  ADD_D,
  XOR_D,
  AND_D,
  OR_D,
  MIN_D,
  MAX_D,
  MINU_D,
  MAXU_D
};

enum class Fault {
  NONE,
  LOAD_MISALIGNED,
  LOAD_ACCESS,
  LOAD_PAGE,
  STORE_MISALIGNED,
  STORE_ACCESS,
  STORE_PAGE
};

constexpr bool is_prefetch(Op op) {
  return op >= Op::PREFETCH_I && op <= Op::PREFETCH_W;
}
constexpr bool is_load(Op op) { return op <= Op::PREFETCH_W; }
constexpr bool is_cbo(Op op) {
  return op >= Op::CBO_ZERO && op <= Op::CBO_INVAL;
}
constexpr bool is_atomic(Op op) { return op >= Op::LR_W; }
constexpr bool is_lr(Op op) { return op == Op::LR_W || op == Op::LR_D; }
constexpr bool is_sc(Op op) { return op == Op::SC_W || op == Op::SC_D; }
constexpr unsigned ownership(Op op) {
  return is_atomic(op) ? 3 : is_load(op) ? 1 : 2;
}

// Manual anchors #ldst, #nanboxing, #ext:zaamo, #ext:zalrsc.
unsigned width(Op op);
uint64_t mask(unsigned bytes);
uint64_t effective_address(Op op, uint64_t rs1, uint16_t displacement);
uint64_t extend(Op op, uint64_t value);
uint64_t amo_value(Op op, uint64_t before, uint64_t operand);
Fault access_fault(Op op, bool misaligned = false);
} // namespace softmem
