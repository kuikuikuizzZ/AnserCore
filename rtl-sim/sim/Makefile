# SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
# SPDX-License-Identifier: MulanPSL-2.0

# Compatibility entry point. All targets and sources live in rtl-sim.
.DEFAULT_GOAL := build-am-sim
.PHONY: forward
forward:
	$(MAKE) -C .. $(MAKECMDGOALS)
$(if $(MAKECMDGOALS),$(MAKECMDGOALS),build-am-sim): forward ;
