// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once
#include <svdpi.h>

#ifdef __cplusplus
#include "softmem/model.hpp"
namespace softmem::dpi {
// The caller retains ownership of the configured RAM/device and any hooks.
Config configuration();
void configure(unsigned instance, MemoryBackend &ram, Config cfg,
               Device *device = nullptr);
const Model &model(unsigned instance);
} // namespace softmem::dpi

extern "C" {
#endif
void anser_softmem_init(unsigned instance_id);
void anser_softmem_step(unsigned instance_id, unsigned layout_crc, svBit reset,
                        const svBitVecVal *payload, svBitVecVal *response);
void anser_softmem_destroy(unsigned instance_id);
#ifdef __cplusplus
}
#endif
