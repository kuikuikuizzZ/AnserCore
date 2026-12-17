// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "simulation.hpp"
#include "support.hpp"

using namespace tests;
int main() {
  Verilated::randReset(0);
  StandaloneMemory ram;
  TestDevice dev;
  Simulation sim(ram, dpi::configuration(), &dev);
  auto &t = sim.top;
  sim.reset();
  CHECK(t.io_mem_request_0_ready && t.io_mem_request_3_ready);
  ram.write_word(8, 0x8055ffee01000102ULL, 255);

  t.io_mem_commit_pendingPtr_flag = 1;
  t.io_mem_commit_pendingPtr_value = 125;
  t.io_mem_lsqEnq_req_0_valid = 1;
  t.io_mem_lsqEnq_req_0_bits_allocate = 2;
  t.io_mem_lsqEnq_req_0_bits_fuOpType = 3;
  t.io_mem_lsqEnq_req_0_bits_robIdx = 253;
  t.io_mem_lsqEnq_req_0_bits_sqIdx = 255;
  t.io_mem_lsqEnq_req_1_valid = 1;
  t.io_mem_lsqEnq_req_1_bits_allocate = 1;
  t.io_mem_lsqEnq_req_1_bits_fuOpType = 3;
  t.io_mem_lsqEnq_req_1_bits_robIdx = 254;
  t.io_mem_lsqEnq_req_1_bits_robUopIdx = 2;
  t.io_mem_lsqEnq_req_1_bits_lqIdx = 215;
  t.io_mem_lsqEnq_req_1_bits_intWen = 1;
  t.io_mem_lsqEnq_req_1_bits_pdest = 223;
  t.io_mem_lsqEnq_req_3_valid = 1;
  t.io_mem_lsqEnq_req_3_bits_allocate = 1;
  t.io_mem_lsqEnq_req_3_bits_fuOpType = 3;
  t.io_mem_lsqEnq_req_3_bits_robIdx = 255;
  t.io_mem_lsqEnq_req_3_bits_lqIdx = 216;
  t.io_mem_lsqEnq_req_3_bits_intWen = 1;
  t.io_mem_lsqEnq_req_3_bits_pdest = 19;
  sim.tick();
  t.io_mem_lsqEnq_req_0_valid = t.io_mem_lsqEnq_req_1_valid =
      t.io_mem_lsqEnq_req_3_valid = 0;
  CHECK(sim.model().occupancy() == Counts{2, 1});

  t.io_mem_request_0_valid = t.io_mem_request_1_valid = 1;
  t.io_mem_request_0_bits_rs1 = A + 8;
  t.io_mem_request_0_bits_displacement = 0xff8;
  t.io_mem_request_0_bits_wen = 1;
  t.io_mem_request_0_bits_op = 3;
  t.io_mem_request_0_bits_robIdx = 254;
  t.io_mem_request_0_bits_robUopIdx = 2;
  t.io_mem_request_0_bits_lqIdx = 215;
  t.io_mem_request_0_bits_pdest = 223;
  t.io_mem_request_1_bits_rs1 = A + 8;
  t.io_mem_request_1_bits_wen = 1;
  t.io_mem_request_1_bits_op = 3;
  t.io_mem_request_1_bits_robIdx = 255;
  t.io_mem_request_1_bits_lqIdx = 216;
  t.io_mem_request_1_bits_pdest = 19;
  sim.tick();
  CHECK(t.io_mem_feedback_0_early_valid && t.io_mem_feedback_1_early_valid);
  CHECK(t.io_mem_feedback_0_early_bits_lqIdx == 215 &&
        t.io_mem_feedback_0_early_bits_action == 1);
  CHECK(t.io_mem_loadWakeup_0_valid && t.io_mem_loadWakeup_1_valid);
  CHECK(t.io_mem_loadWakeup_0_bits_pdest == 223 &&
        t.io_mem_loadWakeup_0_bits_robUopIdx == 2);
  t.io_mem_request_0_valid = t.io_mem_request_1_valid = 0;
  t.io_mem_request_2_valid = t.io_mem_request_3_valid = 1;
  t.io_mem_request_2_bits_op = 3;
  t.io_mem_request_2_bits_rs1 = A;
  t.io_mem_request_2_bits_robIdx = t.io_mem_request_3_bits_robIdx = 253;
  t.io_mem_request_2_bits_sqIdx = t.io_mem_request_3_bits_sqIdx = 255;
  t.io_mem_request_3_bits_storeData = 0xfedcba9876543210ULL;
  sim.tick();
  CHECK(t.io_mem_completion_0_valid && t.io_mem_completion_1_valid);
  CHECK(t.io_mem_completion_1_bits_completionIdx == 1 &&
        !t.io_mem_completion_0_bits_completionIdx);
  CHECK(t.io_mem_feedback_2_early_bits_sqIdx == 255);
  t.io_mem_request_2_valid = t.io_mem_request_3_valid = 0;
  sim.tick();
  CHECK(!t.io_mem_loadResult_0_valid && !t.io_mem_loadCancel_0_second);
  sim.tick();
  CHECK(t.io_mem_loadCancel_0_second && !t.io_mem_loadCancel_0_first &&
        !t.io_mem_loadResult_0_valid);
  CHECK(t.io_mem_loadResult_1_valid &&
        t.io_mem_loadResult_1_bits_value == 0x8055ffee01000102ULL);
  CHECK(!ram.read_word(0));
  t.io_mem_commit_deqCount = t.io_mem_commit_scommit = 1;
  t.eval();
  CHECK(t.io_mem_release_scommit == 1);
  sim.tick();
  CHECK(ram.read_word(0) == 0xfedcba9876543210ULL);
  CHECK(t.io_mem_loadResult_0_valid && t.io_mem_loadResult_0_bits_replayInst &&
        !t.io_mem_loadResult_0_bits_intWen);
  t.io_mem_commit_deqCount = t.io_mem_commit_scommit = 0;
  t.io_mem_flush_valid = 1;
  t.io_mem_flush_bits_robIdx = 254;
  t.io_mem_flush_bits_flushItself = 1;
  t.eval();
  CHECK(!t.io_mem_loadResult_0_valid);
  const auto BEFORE = sim.model().cycle();
  for (unsigned i = 0; i < 30; ++i)
    t.eval();
  CHECK(sim.model().cycle() == BEFORE);
  sim.tick();
  t.io_mem_flush_valid = 0;
  CHECK(!t.io_mem_release_lqCancelCnt);
  sim.tick();
  CHECK(t.io_mem_release_lqCancelCnt == 2 && !t.io_mem_release_sqCancelCnt);
  sim.tick();
  CHECK(!t.io_mem_release_lqCancelCnt && sim.model().occupancy() == Counts{});

  t.io_mem_commit_pendingPtr_flag = 0;
  t.io_mem_commit_pendingPtr_value = 9;
  t.io_mem_maintenanceRequest_valid = 1;
  t.io_mem_maintenanceRequest_bits_robIdx = 9;
  t.io_mem_maintenanceRequest_bits_op = 18;
  sim.tick();
  t.io_mem_maintenanceRequest_valid = 0;
  for (unsigned i = 0; i < 5; ++i) {
    CHECK(t.io_mem_maintenanceResponse_valid &&
          t.io_mem_maintenanceResponse_bits_robIdx == 9);
    sim.tick();
  }
  t.io_mem_maintenanceResponse_ready = 1;
  sim.tick();
  CHECK(!t.io_mem_maintenanceResponse_valid &&
        t.io_mem_maintenanceRequest_ready);
  sim.reset();
  CHECK(sim.model().cycle() == 0 && ram.read_word(0) == 0xfedcba9876543210ULL);
  std::cout << "PASS Verilator packed DPI, simultaneous lanes, RAW, C3, T+2, "
               "maintenance, reset\n";
}
