// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "dpi_codec.hpp"
#include <algorithm>
#include <stdexcept>
#include <string>

namespace softmem::dpi {
static_assert(abi::version == 1 && sizeof(svBitVecVal) == 4);
static constexpr auto LOAD_PORTS = abi::loads;
static constexpr auto ADDRESS_PORTS = abi::loads + abi::sta;
static_assert(abi::request.size == ADDRESS_PORTS + abi::stdPorts);

Config configuration() {
  Config cfg;
  cfg.loads = abi::loads;
  cfg.sta = abi::sta;
  cfg.std_ports = abi::stdPorts;
  cfg.completions = abi::completion.size;
  cfg.lq_entries = abi::lqEntries;
  cfg.sq_entries = abi::sqEntries;
  cfg.rob_entries = abi::robEntries;
  cfg.dispatch_width = abi::alloc.size;
  cfg.commit_width = abi::commitWidth;
  return cfg;
}

// Bit 0 is in the least significant word. No native structs cross the ABI.
template <class F> static void chunks(abi::Field f, F fn) {
  for (unsigned done = 0; done < f.width;) {
    const unsigned POS = f.start + done;
    const unsigned TAKE = std::min(32 - POS % 32, f.width - done);
    const uint32_t MASK = UINT32_MAX >> (32 - TAKE);
    fn(POS / 32, POS % 32, MASK, done);
    done += TAKE;
  }
}

static Op operation(unsigned owns, unsigned op) {
  for (auto code : abi::codes)
    if (ownership(code.op) == owns && code.encoding == op)
      return code.op;
  throw std::logic_error("unrecognized LSUOpType " + std::to_string(op) +
                         " for allocation " + std::to_string(owns));
}

static Maintenance fence(unsigned op) {
  switch (op) {
  case abi::fence:
    return Maintenance::FENCE;
  case abi::fenceI:
    return Maintenance::FENCE_I;
  case abi::sfence:
    return Maintenance::SFENCE_VMA;
  case abi::pauseHint:
    return Maintenance::PAUSE;
  default:
    throw std::logic_error("unrecognized maintenance operation");
  }
}

CycleInput decode(const svBitVecVal *words) {
  auto read = [&](abi::Field f) {
    uint64_t result = 0;
    chunks(f, [&](unsigned word, unsigned shift, uint32_t mask, unsigned done) {
      result |= uint64_t((words[word] >> shift) & mask) << done;
    });
    return result;
  };
  auto get = [&](abi::Field f) { return unsigned(read(f)); };
  auto id = [&](auto group, unsigned i = 0) {
    return Id{get(group.rob(i)), get(group.uop(i))};
  };
  auto meta = [&](auto group, unsigned i) {
    Key key{id(group, i), get(group.lq(i)), get(group.sq(i))};
    auto op = operation(get(group.owns(i)), get(group.op(i)));
    return Allocation{key,
                      op,
                      get(group.pdest(i)),
                      bool(get(group.intWen(i))),
                      bool(get(group.fpWen(i))),
                      get(group.aqrl(i))};
  };

  CycleInput in;
  auto c = abi::retire;
  in.commit = {get(c.head), get(c.count), {get(c.loads), get(c.stores)}};
  if (get(abi::redirect.valid))
    in.flush =
        Redirect{get(abi::redirect.rob), bool(get(abi::redirect.itself))};
  for (unsigned i = 0; i < abi::alloc.size; ++i)
    if (get(abi::alloc.valid(i)))
      in.allocations.push_back(meta(abi::alloc, i));
  auto q = abi::request;
  for (unsigned i = 0; i < q.size; ++i) {
    if (!get(q.valid(i)))
      continue;
    const auto OPERAND = read(q.operand(i));
    if (i >= ADDRESS_PORTS) {
      in.requests.push_back({Port::DATA,
                             i - ADDRESS_PORTS,
                             {id(q, i), 0, get(q.sq(i))},
                             OPERAND});
      continue;
    }
    const auto ALLOCATION = meta(q, i);
    const bool LOAD = i < LOAD_PORTS;
    in.requests.push_back({LOAD ? Port::LOAD : Port::ADDRESS,
                           LOAD ? i : i - LOAD_PORTS, ALLOCATION.key, OPERAND,
                           uint16_t(get(q.disp(i))), ALLOCATION});
  }
  if (get(abi::grant.valid))
    in.grant = id(abi::grant);
  if (get(abi::maintenance.valid))
    in.maintenance = MaintenanceRequest{id(abi::maintenance),
                                        fence(get(abi::maintenance.op))};
  in.maintenance_taken = get(abi::maintenance.taken);
  return in;
}

static unsigned fault_bits(Fault fault) {
  switch (fault) {
  case Fault::NONE:
    return 0;
  case Fault::LOAD_ACCESS:
    return 1u << abi::loadAccess;
  case Fault::LOAD_MISALIGNED:
    return 1u << abi::loadMisaligned;
  case Fault::LOAD_PAGE:
    return 1u << abi::loadPage;
  case Fault::STORE_ACCESS:
    return 1u << abi::storeAccess;
  case Fault::STORE_MISALIGNED:
    return 1u << abi::storeMisaligned;
  case Fault::STORE_PAGE:
    return 1u << abi::storePage;
  }
  throw std::logic_error("unknown fault");
}

void encode(svBitVecVal *words, const CycleOutput &o) {
  std::fill_n(words, (abi::outputBits + 31) / 32, 0);
  auto set = [&](abi::Field f, uint64_t value) {
    if (f.width < 64 && (value >> f.width))
      throw std::logic_error("DPI field overflow");
    chunks(f, [&](unsigned word, unsigned shift, uint32_t mask, unsigned done) {
      words[word] |= uint32_t((value >> done) & mask) << shift;
    });
  };
  auto valid = [&](auto group, Id id, unsigned i = 0) {
    set(group.valid(i), 1);
    set(group.rob(i), id.rob);
    set(group.uop(i), id.uop);
  };
  for (unsigned i = 0; i < o.ready.size(); ++i)
    set(abi::ready.valid(i), o.ready[i]);
  auto f = abi::feedback;
  for (unsigned i = 0; i < f.size; ++i) {
    const auto &port = o.feedback.at(i / 2);
    const auto &r = i % 2 ? port.late : port.early;
    if (!r)
      continue;
    valid(f, r->key.id, i);
    set(f.lq(i), r->key.lq);
    set(f.sq(i), r->key.sq);
    set(f.action(i), r->retry ? abi::retryIq : abi::releaseIq);
  }
  auto r = abi::result;
  for (unsigned i = 0; i < o.loads.size(); ++i) {
    auto &lane = o.loads[i];
    if (lane.wakeup) {
      valid(abi::wakeup, lane.wakeup->id, i);
      set(abi::wakeup.pdest(i), lane.wakeup->pdest);
    }
    if (lane.cancel)
      valid(abi::cancel, *lane.cancel, i);
    if (!lane.result)
      continue;
    const auto &v = *lane.result;
    valid(r, v.id, i);
    set(r.pdest(i), v.pdest);
    set(r.intWen(i), v.int_wen);
    set(r.fpWen(i), v.fp_wen);
    set(r.value(i), v.value);
    set(r.fault(i), fault_bits(v.fault));
    set(r.mmio(i), v.mmio);
    set(r.replay(i), v.replay);
  }
  auto c = abi::completion;
  for (unsigned i = 0; i < o.completions.size(); ++i) {
    if (!o.completions[i])
      continue;
    const auto &v = *o.completions[i];
    valid(c, v.id, i);
    set(c.half(i), v.half);
    set(c.fault(i), fault_bits(v.fault));
    set(c.value(i), v.trap_value);
    set(c.mmio(i), v.mmio);
  }
  set(abi::release.loads, o.cancel.loads);
  set(abi::release.stores, o.cancel.stores);
  if (o.non_spec_request)
    valid(abi::permission, *o.non_spec_request);
  if (o.non_spec_done)
    valid(abi::done, *o.non_spec_done);
  set(abi::done.mmioBusy, o.mmio_busy);
  set(abi::response.ready, o.maintenance_ready);
  if (o.maintenance_response)
    valid(abi::response, *o.maintenance_response);
}
} // namespace softmem::dpi
