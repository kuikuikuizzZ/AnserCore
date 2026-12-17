// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "softmem/model.hpp"
#include "standalone_memory.hpp"
#include "test_device.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

#define CHECK(...)                                                             \
  do {                                                                         \
    if (!(__VA_ARGS__))                                                        \
      throw std::runtime_error(std::string(__FILE__) + ":" +                   \
                               std::to_string(__LINE__) + " " #__VA_ARGS__);   \
  } while (0)

namespace tests {
using namespace softmem;
constexpr uint64_t A = DEFAULT_BASE;

inline Allocation inst(unsigned rob, Op op, unsigned lq, unsigned sq) {
  const bool FP = (op == Op::FLW || op == Op::FLD);
  const bool REG = ((is_load(op) && !is_prefetch(op)) || is_atomic(op)) && !FP;
  return {{{rob, 0}, lq, sq}, op, (REG || FP) ? rob % 31 + 1 : 0, REG, FP};
}
inline Allocation inst(unsigned rob, Op op) { return inst(rob, op, rob, rob); }
inline Request addr(const Allocation &a, uint64_t address = A,
                    unsigned lane = 0, uint16_t displacement = 0) {
  return {is_load(a.op) ? Port::LOAD : Port::ADDRESS,
          lane,
          a.key,
          address,
          displacement,
          a};
}
inline Request data(const Allocation &a, uint64_t value, unsigned lane = 0) {
  return {Port::DATA, lane, {a.key.id, 0, a.key.sq}, value};
}
inline CycleInput issue(std::vector<Allocation> allocations,
                        std::vector<Request> requests, unsigned head = 0) {
  CycleInput in;
  in.allocations = std::move(allocations);
  in.requests = std::move(requests);
  in.commit.head = head;
  return in;
}
inline CycleInput retire(unsigned head, unsigned count, unsigned loads,
                         unsigned stores) {
  CycleInput in;
  in.commit = {head, count, {loads, stores}};
  return in;
}
inline CycleInput flush(unsigned rob, bool itself = true) {
  CycleInput in;
  in.flush = Redirect{rob, itself};
  return in;
}
inline Config actual() {
  Config cfg;
  cfg.early_wakeup = false;
  return cfg;
}
inline CycleInput grant(Id id) {
  auto in = issue({}, {}, id.rob);
  in.grant = id;
  return in;
}
template <class F> void rejects(F f) {
  bool rejected = false;
  try {
    f();
  } catch (const std::logic_error &) {
    rejected = true;
  }
  CHECK(rejected);
}
} // namespace tests
