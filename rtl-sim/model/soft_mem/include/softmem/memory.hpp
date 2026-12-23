// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include <cstdint>

namespace softmem {
constexpr uint64_t DEFAULT_BASE = 0x80000000;
constexpr uint64_t DEFAULT_SIZE = 256ULL << 20;

class MemoryBackend {
public:
  MemoryBackend(uint64_t base, uint64_t size);
  virtual ~MemoryBackend() = default;
  uint64_t base() const { return BASE_STATE; }
  uint64_t size() const { return SIZE_STATE; }
  bool contains(uint64_t address, uint64_t bytes) const;

  // The public word port takes aligned byte offsets relative to base.
  virtual uint64_t read_word(uint64_t offset) = 0;
  virtual void write_word(uint64_t offset, uint64_t data, uint8_t strobe) = 0;

  // The LSU supplies absolute, naturally aligned physical addresses.
  uint64_t read(uint64_t address, unsigned bytes);
  void write(uint64_t address, uint64_t value, unsigned bytes);

protected:
  void check_word(uint64_t offset) const;

private:
  const uint64_t BASE_STATE;
  const uint64_t SIZE_STATE;
  void check(uint64_t address, unsigned bytes) const;
};

struct DeviceResponse {
  uint64_t value = 0;
  bool error = false;
};

class Device {
public:
  virtual ~Device() = default;
  virtual bool contains(uint64_t address, unsigned bytes) const = 0;
  // Called only after a grant. An error must leave device state unchanged.
  virtual DeviceResponse access(uint64_t address, unsigned bytes, bool write,
                                uint64_t value) = 0;
};
} // namespace softmem
