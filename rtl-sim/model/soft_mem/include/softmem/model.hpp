// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "softmem/isa.hpp"
#include "softmem/memory.hpp"
#include "softmem/mmu.hpp"

#include <array>
#include <functional>
#include <list>
#include <optional>
#include <vector>

namespace softmem {

struct Id {
  unsigned rob = 0;
  unsigned uop = 0;
  bool operator==(const Id &) const = default;
};

struct Key {
  Id id;
  unsigned lq = 0;
  unsigned sq = 0;
  bool operator==(const Key &) const = default;
};

struct Allocation {
  Key key;
  Op op;
  unsigned pdest = 0;
  bool int_wen = false;
  bool fp_wen = false;
  unsigned aqrl = 0;
};

enum class Port { LOAD, ADDRESS, DATA };
struct Request {
  Port port;
  unsigned lane;
  Key key;
  uint64_t operand; // rs1 for an address port, storeData for STD.
  uint16_t displacement = 0;
  // Address ports duplicate allocation metadata. Verify it at the boundary.
  std::optional<Allocation> metadata = std::nullopt;
};

struct Redirect {
  unsigned rob;
  bool itself;
};

struct Counts {
  uint64_t loads = 0;
  uint64_t stores = 0;
  bool operator==(const Counts &) const = default;
};

struct Commit {
  unsigned head = 0;
  unsigned count = 0;
  Counts release;
};

enum class Maintenance { FENCE, FENCE_I, SFENCE_VMA, PAUSE };
struct MaintenanceRequest {
  Id id;
  Maintenance op;
};

struct CycleInput {
  bool reset = false;
  Commit commit{};
  std::optional<Redirect> flush;
  std::vector<Allocation> allocations;
  std::vector<Request> requests; // Only ports that fired, in any order.
  std::optional<Id> grant;
  std::optional<MaintenanceRequest> maintenance;
  bool maintenance_taken = false;
};

struct Feedback {
  Key key;
  bool retry;
};
struct Wakeup {
  Id id;
  unsigned pdest;
};
struct Result {
  Id id;
  unsigned pdest;
  uint64_t value;
  bool int_wen;
  bool fp_wen;
  Fault fault;
  bool replay;
  bool mmio;
};
struct Completion {
  Id id;
  unsigned half;
  Fault fault;
  uint64_t trap_value;
  bool mmio;
};
struct FeedbackPort {
  std::optional<Feedback> early, late;
};
struct LoadPort {
  std::optional<Wakeup> wakeup;
  // The tag is internal. Hardware exports only the second-cancel bit.
  std::optional<Id> cancel;
  std::optional<Result> result;
};
struct CycleOutput {
  std::vector<bool> ready;            // LDU, STA, STD
  std::vector<FeedbackPort> feedback; // LDU, STA
  std::vector<LoadPort> loads;
  std::vector<std::optional<Completion>> completions;
  Counts cancel;
  std::optional<Id> non_spec_request;
  std::optional<Id> non_spec_done;
  bool mmio_busy = false;
  bool maintenance_ready = true;
  std::optional<Id> maintenance_response;
};

struct Attempt {
  bool retry = false;
  bool late = false;
};
struct Statistics {
  Counts allocated, retired, cancelled, peak;
  uint64_t ldu = 0, sta = 0, std_data = 0, retries = 0, late_feedback = 0;
  uint64_t load_reads = 0, store_writes = 0, forwarded = 0, partial = 0;
  uint64_t speculative = 0, violations = 0, replays = 0, cancels = 0;
  uint64_t grants = 0, completions = 0, lr = 0, sc_success = 0, sc_failure = 0,
           amo = 0;
  uint64_t mmio_reads = 0, mmio_writes = 0, page_faults = 0, access_faults = 0,
           misaligned = 0;
};

enum class EventKind { ADDRESS, STORE, LR, SC, AMO };
struct MemoryEvent {
  EventKind kind;
  Op op;
  uint64_t va, pa, before = 0, after = 0;
};

struct Config {
  unsigned loads = 2;
  unsigned sta = 1;
  unsigned std_ports = 1;
  unsigned completions = 2;
  unsigned lq_entries = 72;
  unsigned sq_entries = 64;
  unsigned rob_entries = 128;
  unsigned dispatch_width = 4;
  unsigned commit_width = 4;
  bool early_wakeup = true;
  bool speculate = true;
  unsigned load_latency = 1;
  unsigned device_latency = 1;
  std::function<void(const MemoryEvent &)> trace;
  std::function<Translation(uint64_t, unsigned, AccessType)> translate;
  // Optional deterministic test hooks. Feedback is sent at T+1 or T+2.
  std::function<Attempt(uint64_t, const Request &)> attempt;
  std::function<bool(uint64_t, Port, unsigned)> stall;
  std::function<Fault(Op, uint64_t)> fault;
};

class Model {
public:
  explicit Model(MemoryBackend &ram, Config config = {},
                 Device *device = nullptr);
  Model(const Model &) = delete;
  Model &operator=(const Model &) = delete;
  const CycleOutput &step(const CycleInput &input);
  const CycleOutput &outputs() const { return out_state; }
  const Statistics &statistics() const { return stats; }
  Counts occupancy() const { return live_state; }
  uint64_t cycle() const { return cycle_state; }
  void external_write(uint64_t address, unsigned bytes);
  void reset();

private:
  // Each transaction has a single owner, even if it occupies both queues.
  struct Entry {
    Entry(const Allocation &a, uint64_t seq) : alloc(a), sequence(seq) {}
    Allocation alloc;
    uint64_t sequence;
    bool addressed = false;
    uint64_t address = 0;
    uint64_t virtual_address = 0;
    std::optional<uint64_t> data;
    bool mmio = false;
    Fault fault = Fault::NONE;
    bool address_sent = false;
    bool data_sent = false;
    bool terminal = false;
    bool side_effect = false;
    bool non_spec_complete = false;
    unsigned lane = 0;
    uint64_t earliest = 0;
    uint64_t feedback_due = 0;
    std::optional<uint64_t> prediction;
    bool read = false;
    bool validated = false;
    bool replay = false;
    uint64_t value = 0;
    std::array<uint64_t, 8> sources{};
    Op op() const { return alloc.op; }
    Id id() const { return alloc.key.id; }
    bool non_spec() const { return is_atomic(op()) || mmio; }
  };
  struct DeferredFeedback {
    unsigned port;
    uint64_t sequence;
    Feedback response;
  };
  struct Reservation {
    uint64_t address;
    unsigned size;
  };

  MemoryBackend &ram_state;
  Config cfg_state;
  Device *device_state;
  uint64_t cycle_state = 0;
  uint64_t sequence_state = 0;
  std::list<Entry> entries_state;
  std::array<Entry *, 256> lq_state{}, sq_state{};
  Counts live_state, cancel_delay_state;
  Statistics stats;
  std::optional<Reservation> reservation_state;
  Entry *granted_state = nullptr;
  uint64_t device_due_state = 0;
  std::optional<MaintenanceRequest> maintenance_state;
  std::vector<DeferredFeedback> deferred_state;
  CycleOutput out_state;

  void require(bool ok, const char *reason, Id id = {}) const;
  bool killed(Id id, const std::optional<Redirect> &redirect) const;
  void allocate(const Allocation &a);
  void release(Entry &e, Counts &delta);
  void commit(const Commit &c);
  void flush(const std::optional<Redirect> &redirect);
  void check_conservation() const;
  void set_ready();
  void receive(const CycleInput &in);
  void address(Entry &e, const Request &request);
  void validate(Entry &e);
  void schedule_results();
  void result(Entry &e, unsigned lane);
  void store_completions();
  void non_spec(unsigned head);
  void execute_atomic(Entry &e);
  void maintain();
};
} // namespace softmem
