// SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
// SPDX-License-Identifier: MulanPSL-2.0

#include "session/session.hpp"
#include <iostream>

namespace {
volatile std::sig_atomic_t interrupted = 0;
void request_stop(int) { interrupted = 1; }
} // namespace

int main(int argc, char **argv) {
  try {
    SimConfig config;
    const auto PARSED = config.parse(argc, argv);
    if (PARSED != ParseStatus::OK)
      return PARSED == ParseStatus::HELP ? 0 : 2;
    std::signal(SIGINT, request_stop);
    Session session(config, argc, argv);
    return session.run(interrupted);
  } catch (const std::exception &e) {
    std::cerr << "Simulation failed: " << e.what() << "\n";
    return 1;
  }
}
