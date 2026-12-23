// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

#include <cstdint>

extern "C" void monitor_probe_push(const char *name, const uint64_t *words,
                                   int nwords);
