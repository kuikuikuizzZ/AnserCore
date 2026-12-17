// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "support.hpp"
using namespace tests;

// Manual #ldst, #_load_and_store_instructions, #nanboxing and #fld_fsd.
// Literal expected words are independent of the model's extension/mask helpers.
static void words() {
  StandaloneMemory ram(A, 64);
  Model m(ram, actual());
  ram.write_word(0, 0x887766558000ff80ULL, 255);
  struct Case {
    Op op;
    unsigned offset;
    uint64_t value;
  };
  for (auto c :
       {Case{Op::LB, 0, 0xffffffffffffff80ULL}, Case{Op::LBU, 0, 0x80},
        Case{Op::LH, 0, 0xffffffffffffff80ULL}, Case{Op::LHU, 0, 0xff80},
        Case{Op::LW, 0, 0xffffffff8000ff80ULL}, Case{Op::LWU, 0, 0x8000ff80},
        Case{Op::LD, 0, 0x887766558000ff80ULL}, Case{Op::LBU, 7, 0x88},
        Case{Op::FLW, 4, 0xffffffff88776655ULL},
        Case{Op::FLD, 0, 0x887766558000ff80ULL}}) {
    const auto LEFT = inst(3, c.op);
    const auto RESULT =
        m.step(issue({LEFT}, {addr(LEFT, A + 8 + c.offset, 0, 0xff8)}))
            .loads[0]
            .result.value();
    CHECK(RESULT.value == c.value && RESULT.int_wen == LEFT.int_wen &&
          RESULT.fp_wen == LEFT.fp_wen);
    CHECK(!RESULT.replay && RESULT.fault == Fault::NONE);
    m.step(retire(3, 1, 1, 0));
  }
  for (auto c : {Case{Op::SB, 7, 0xEF22334455667788ULL},
                 Case{Op::SH, 2, 0x11223344CDEF7788ULL},
                 Case{Op::SW, 4, 0x89ABCDEF55667788ULL},
                 Case{Op::FSW, 0, 0x1122334489ABCDEFULL},
                 Case{Op::SD, 0, 0x0123456789ABCDEFULL},
                 Case{Op::FSD, 0, 0x0123456789ABCDEFULL}}) {
    ram.write_word(0, 0x1122334455667788ULL, 255);
    const auto LEFT = inst(4, c.op);
    const auto &out = m.step(issue({LEFT}, {data(LEFT, 0x0123456789ABCDEFULL),
                                            addr(LEFT, A, 0, c.offset)}));
    CHECK(out.completions[0] && out.completions[1]);
    CHECK(ram.read_word(0) == 0x1122334455667788ULL);
    m.step(retire(4, 1, 0, 1));
    CHECK(ram.read_word(0) == c.value);
  }
  CHECK(effective_address(Op::LD, 0, 0xfff) == UINT64_MAX);
  CHECK(effective_address(Op::LD, UINT64_MAX, 1) == 0);
  CHECK(!ram.contains(A - 1, 1) && !ram.contains(A + 64, 1));
  CHECK(ram.contains(A + 56, 8) && !ram.contains(A + 57, 8));
  CHECK(!ram.contains(UINT64_MAX, 8));
  rejects([&] { ram.read_word(1); });
  rejects([&] { ram.write_word(64, 0, 1); });
}

// Manual #ext:zaamo, #ext:zalrsc and #sec:lrscseq.
static Result atomic(Model &m, Op op, uint64_t address, uint64_t value = 0) {
  auto a = inst(7, op);
  a.aqrl = 3;
  auto &req = m.step(issue({a}, {addr(a, address, 0, 7), data(a, value)}, 7));
  CHECK(req.non_spec_request == a.key.id && !req.loads[0].result &&
        !req.completions[0]);
  const auto &granted = m.step(grant(a.key.id));
  CHECK(granted.non_spec_done == a.key.id && !granted.completions[0]);
  auto result = granted.loads[0].result.value();
  if (result.fault == Fault::NONE)
    m.step(retire(7, 1, 1, 1));
  else
    m.step(flush(7));
  CHECK(m.occupancy() == Counts{});
  return result;
}

static void atomics() {
  StandaloneMemory ram;
  Model m(ram);
  struct Case {
    Op w;
    Op d;
    uint64_t word;
    uint64_t wide;
  };
  for (auto c :
       {Case{Op::SWAP_W, Op::SWAP_D, 3, 3}, Case{Op::ADD_W, Op::ADD_D, 1, 1},
        Case{Op::XOR_W, Op::XOR_D, 0xfffffffdU, ~2ULL},
        Case{Op::AND_W, Op::AND_D, 2, 2},
        Case{Op::OR_W, Op::OR_D, 0xffffffffU, UINT64_MAX},
        Case{Op::MIN_W, Op::MIN_D, 0xfffffffeU, ~1ULL},
        Case{Op::MAX_W, Op::MAX_D, 3, 3}, Case{Op::MINU_W, Op::MINU_D, 3, 3},
        Case{Op::MAXU_W, Op::MAXU_D, 0xfffffffeU, ~1ULL}}) {
    ram.write_word(0, 0xfffffffe12345678ULL, 255);
    CHECK(atomic(m, c.w, A + 4, 0xbad00000003ULL).value == ~1ULL);
    CHECK(ram.read_word(0) == ((c.word << 32) | 0x12345678));
    ram.write_word(0, ~1ULL, 255);
    CHECK(atomic(m, c.d, A, 3).value == ~1ULL);
    CHECK(ram.read_word(0) == c.wide);
  }
  ram.write_word(0, 0x00000000ffffffffULL, 255);
  CHECK(atomic(m, Op::LR_W, A).value == UINT64_MAX);
  CHECK(atomic(m, Op::SC_W, A, 9).value == 0);
  CHECK(atomic(m, Op::SC_W, A, 8).value == 1);
  CHECK(ram.read_word(0) == 9);
  CHECK(atomic(m, Op::LR_D, A).value == 9);
  m.step(flush(10));
  CHECK(atomic(m, Op::SC_D, A, 11).value == 0);
  CHECK(atomic(m, Op::LR_D, A).value == 11);
  m.external_write(A + 7, 1);
  CHECK(atomic(m, Op::SC_D, A, 0).value == 1);
  atomic(m, Op::LR_D, A);
  const auto S = inst(8, Op::SB);
  m.step(issue({S}, {addr(S, A + 2), data(S, 5)}));
  m.step(retire(8, 1, 0, 1));
  CHECK(atomic(m, Op::SC_D, A, 0).value == 1);
  CHECK(ram.read_word(0) == 0x5000b);
  atomic(m, Op::LR_D, A);
  CHECK(atomic(m, Op::SC_W, A, 0).value == 1);
  CHECK(atomic(m, Op::SC_D, A, 0).value == 1);
  CHECK(atomic(m, Op::LR_D, A + 1).fault == Fault::LOAD_MISALIGNED);
  CHECK(atomic(m, Op::SC_D, A + 1).fault == Fault::STORE_MISALIGNED);
  CHECK(atomic(m, Op::SC_D, 0).fault == Fault::STORE_ACCESS);
  CHECK(atomic(m, Op::ADD_W, 0x600).fault == Fault::STORE_ACCESS);
  CHECK(ram.read_word(0) == 0x5000b);
}

// Manual #mcause, #norm:fault_excep_csr, #ext:zicbom, #ext:zicboz and
// #ext:zicbop.
static void faults_and_hints() {
  StandaloneMemory ram(A, 128);
  Model m(ram);
  for (unsigned off = 0; off < 128; off += 8)
    ram.write_word(off, UINT64_MAX, 255);
  for (auto op : {Op::CBO_CLEAN, Op::CBO_FLUSH, Op::CBO_INVAL, Op::CBO_ZERO}) {
    auto a = inst(1, op);
    CHECK(!m.step(issue({a}, {addr(a, A + 63, 0, 9)})).completions[0]);
    auto &o = m.step(issue({}, {data(a, 0xdead)}));
    CHECK(o.completions[0] && !o.completions[1] &&
          o.completions[0]->fault == Fault::NONE);
    CHECK(ram.read_word(56) == UINT64_MAX);
    m.step(retire(1, 1, 0, 1));
  }
  for (unsigned off = 0; off < 128; off += 8)
    CHECK(ram.read_word(off) == (off < 64 ? 0 : UINT64_MAX));

  for (auto op : {Op::PREFETCH_I, Op::PREFETCH_R, Op::PREFETCH_W}) {
    auto a = inst(0, op);
    auto result = m.step(issue({a}, {addr(a, 1)})).loads[0].result.value();
    CHECK(result.fault == Fault::NONE && !result.int_wen && !result.fp_wen);
    m.step(retire(0, 1, 1, 0));
  }

  for (auto op : {Op::LD, Op::SD, Op::CBO_ZERO}) {
    auto a = inst(5, op);
    a.int_wen = false;
    for (auto address : {A + 1, A + 128}) {
      if (op == Op::CBO_ZERO && address == A + 1)
        continue;
      std::vector<Request> requests{addr(a, address)};
      if (op != Op::LD)
        requests.push_back(data(a, 0x55));
      auto &o = m.step(issue({a}, requests));
      if (op == Op::LD) {
        auto r = o.loads[0].result.value();
        CHECK(!r.int_wen && r.value == address && !o.loads[0].wakeup);
        CHECK(r.fault ==
              (address == A + 1 ? Fault::LOAD_MISALIGNED : Fault::LOAD_ACCESS));
      } else {
        auto c = o.completions[0].value();
        CHECK(!o.completions[1] && c.trap_value == address);
        CHECK(c.fault == (address == A + 1 ? Fault::STORE_MISALIGNED
                                           : Fault::STORE_ACCESS));
      }
      m.step(flush(5));
    }
  }
}

int main() {
  words();
  atomics();
  faults_and_hints();
  std::cout << "PASS ISA vectors, 22 atomic operations, faults and CMO\n";
}
