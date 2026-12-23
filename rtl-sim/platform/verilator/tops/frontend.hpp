// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include "VTop.h"
#include "platform/platform.hpp"

inline void drive(VTop &top, const PlatformIO &io) {
  top.ramBase = io.base;
  top.ramSize = io.size;
  top.resetVector = io.base >> 1;
  top.externalItlb = io.external_itlb;
  top.itlbRespPpn = io.ppn;
  top.itlbRespPageFault = io.page_fault;
  top.itlbRespAccessFault = io.access_fault;
  top.mtip = io.mtip;
  top.msip = io.msip;
#ifdef ANSER_SYSTEM_TOP
  top.mtime = io.time;
  top.meip = io.meip;
  top.seip = io.seip;
#endif
  const auto &p = io.refill;
  top.l2_req_ready = p.request_ready;
  top.l2_resp_valid = p.response_valid;
  top.l2_resp_bits_id = p.response_id;
  top.l2_resp_bits_last = p.last;
  for (unsigned i = 0; i < p.data.size(); ++i)
    top.l2_resp_bits_data[i] = p.data[i];
}

inline void sample(const VTop &top, PlatformIO &io) {
  auto &p = io.refill;
  p.request_valid = top.l2_req_valid;
  p.request_id = top.l2_req_bits_id;
  p.request_address = top.l2_req_bits_addr << 5;
  p.response_ready = top.l2_resp_ready;
  io.fetch = top.itlbReqValid;
  io.vpn = top.itlbReqVpn;
  auto &ctx = io.context;
  io.satp = top.mmuSatp;
  ctx.satp = SATP(io.satp);
  ctx.privilege = static_cast<PrivilegeMode>(top.mmuPrivilege);
  const auto FLAGS = top.mmuMstatus;
  ctx.mpp = static_cast<PrivilegeMode>((FLAGS >> 11) & 3);
  ctx.mprv = (FLAGS >> 17) & 1;
  ctx.sum = (FLAGS >> 18) & 1;
  ctx.mxr = (FLAGS >> 19) & 1;
  auto unpack = [](const auto &words, auto &values) {
    for (unsigned i = 0; i < values.size(); ++i)
      values[i] = words[2 * i] | (uint64_t(words[2 * i + 1]) << 32);
  };
  std::array<uint64_t, 2> config;
  std::array<uint64_t, 16> addresses;
  unpack(top.mmuPmpConfig, config);
  unpack(top.mmuPmpAddress, addresses);
  ctx.protection = PMP(config.data(), addresses.data());
}
