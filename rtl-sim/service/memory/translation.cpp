// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "service/memory/translation.hpp"

#include <limits>

softmem::Translation translate(const ::SoftMMU &mmu,
                               const ::MMUContext &context, uint64_t address,
                               unsigned bytes, softmem::AccessType access) {
  const ::AccessType KIND =
      access == softmem::AccessType::FETCH  ? ::AccessType::FETCH
      : access == softmem::AccessType::LOAD ? ::AccessType::LOAD
                                            : ::AccessType::STORE;
  const auto RESULT = mmu.translate({address, KIND}, context);
  if (RESULT.fault == ::MMUFault::PAGE)
    return {0, true, false};
  if (RESULT.fault == ::MMUFault::ACCESS)
    return {0, false, true};

  bool allowed =
      ::SoftMMU::check_pmp({RESULT.physical_address, bytes}, KIND, context);
  if (access == softmem::AccessType::ATOMIC)
    allowed = allowed && ::SoftMMU::check_pmp({RESULT.physical_address, bytes},
                                              ::AccessType::LOAD, context);
  return allowed ? softmem::Translation{RESULT.physical_address, false, false}
                 : softmem::Translation{0, false, true};
}

uint64_t fetch_virtual_address(uint64_t vpn, const ::MMUContext &context) {
  uint64_t address = vpn << 12;
  const auto MODE = context.satp.get_mode();
  if (context.privilege != ::PrivilegeMode::MACHINE &&
      (MODE == ::SATPMode::SV39 || MODE == ::SATPMode::SV48)) {
    // The frontend carries 48 VA bits even in Sv39. Preserve bits 47:39 so
    // the shared MMU can reject noncanonical Sv39 addresses.
    constexpr unsigned WIDTH = 48;
    const unsigned VPN_BITS = WIDTH - 12;
    if ((vpn >> (VPN_BITS - 1)) & 1)
      address |= std::numeric_limits<uint64_t>::max() << WIDTH;
  }
  return address;
}
