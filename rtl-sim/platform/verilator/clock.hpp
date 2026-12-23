// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#pragma once

// Both the production platform and test fixtures sample the settled low phase.
// Only the rising edge may advance a stateful DPI model.
template <class Top, class Context, class Sample, class Dump>
void clock_cycle(Top &top, Context &context, Sample sample, Dump dump) {
  top.clock = 0;
  top.eval();
  sample();
  dump(false);
  context.timeInc(1);
  top.clock = 1;
  top.eval();
  dump(true);
  context.timeInc(1);
}
