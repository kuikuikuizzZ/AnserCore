#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
# SPDX-License-Identifier: MulanPSL-2.0
exec bash "$(dirname "$0")/../../model/soft_fu/build.sh" "$@"
