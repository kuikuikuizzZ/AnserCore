// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "softmem/isa.hpp"

#include <algorithm>
#include <stdexcept>

namespace softmem {
unsigned width(Op op) {
  if (is_cbo(op))
    return 64;
  if (is_prefetch(op))
    return 0;
  if (is_atomic(op))
    return op < Op::LR_D ? 4 : 8;
  switch (op) {
  case Op::LB:
  case Op::LBU:
  case Op::SB:
    return 1;
  case Op::LH:
  case Op::LHU:
  case Op::SH:
    return 2;
  case Op::LW:
  case Op::LWU:
  case Op::SW:
  case Op::FLW:
  case Op::FSW:
    return 4;
  case Op::LD:
  case Op::SD:
  case Op::FLD:
  case Op::FSD:
    return 8;
  default:
    throw std::invalid_argument("unknown LSU operation");
  }
}

uint64_t mask(unsigned bytes) {
  if (bytes > 8)
    throw std::invalid_argument("word too wide");
  return bytes == 8 ? UINT64_MAX : (uint64_t{1} << (8 * bytes)) - 1;
}

static uint64_t sext(uint64_t x, unsigned bits) {
  const uint64_t SIGN = uint64_t{1} << (bits - 1);
  return (x ^ SIGN) - SIGN;
}

uint64_t effective_address(Op op, uint64_t rs1, uint16_t displacement) {
  if (is_atomic(op) || is_cbo(op))
    return rs1;
  return rs1 + sext(displacement & 0xfff, 12);
}

uint64_t extend(Op op, uint64_t value) {
  const unsigned BYTES = width(op);
  value &= mask(BYTES);
  if (op == Op::FLW)
    return value | 0xffffffff00000000ULL;
  if (op == Op::LBU || op == Op::LHU || op == Op::LWU || BYTES == 8)
    return value;
  if (BYTES == 0)
    throw std::invalid_argument("empty load");
  return sext(value, 8 * BYTES);
}

uint64_t amo_value(Op op, uint64_t before, uint64_t operand) {
  if (!is_atomic(op))
    throw std::invalid_argument("expected AMO");
  const unsigned BYTES = width(op);
  const uint64_t BITS = mask(BYTES);
  const uint64_t LEFT = before & BITS;
  const uint64_t B = operand & BITS;
  // Flipping the sign bit maps signed ordering to unsigned ordering.
  const uint64_t SIGN = uint64_t{1} << (BYTES * 8 - 1);
  const bool LESS = (LEFT ^ SIGN) < (B ^ SIGN);
  switch (op) {
  case Op::SWAP_W:
  case Op::SWAP_D:
    return B;
  case Op::ADD_W:
  case Op::ADD_D:
    return (LEFT + B) & BITS;
  case Op::XOR_W:
  case Op::XOR_D:
    return LEFT ^ B;
  case Op::AND_W:
  case Op::AND_D:
    return LEFT & B;
  case Op::OR_W:
  case Op::OR_D:
    return LEFT | B;
  case Op::MIN_W:
  case Op::MIN_D:
    return LESS ? LEFT : B;
  case Op::MAX_W:
  case Op::MAX_D:
    return LESS ? B : LEFT;
  case Op::MINU_W:
  case Op::MINU_D:
    return std::min(LEFT, B);
  case Op::MAXU_W:
  case Op::MAXU_D:
    return std::max(LEFT, B);
  default:
    throw std::invalid_argument("expected an AMO arithmetic operation");
  }
}

Fault access_fault(Op op, bool misaligned) {
  if (is_load(op) || is_lr(op))
    return misaligned ? Fault::LOAD_MISALIGNED : Fault::LOAD_ACCESS;
  return misaligned ? Fault::STORE_MISALIGNED : Fault::STORE_ACCESS;
}
} // namespace softmem
