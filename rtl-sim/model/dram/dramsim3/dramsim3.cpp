/*
 * SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
 *
 * SPDX-License-Identifier: MulanPSL-2.0
 */

#include <autoconf.h>

#ifdef CONFIG_DRAM_BACKEND_DRAMSIM3

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include "cosimulation.h"
#include "model/dram/dram.hpp"

namespace {

class DRAMSim3Model final : public DRAMModel {
public:
  explicit DRAMSim3Model(const DRAMConfig &config);
  ~DRAMSim3Model() override;

  bool request(uint64_t address, bool is_write, uint32_t id) override;
  void tick() override { model->tick(); }
  bool complete(bool is_write, uint32_t *id) override;

private:
  // The co-simulator borrows the request until we consume its response.
  std::unordered_map<const CoDRAMRequest *,
                     std::pair<std::unique_ptr<CoDRAMRequest>, uint32_t>>
      outstanding;
  std::unique_ptr<CoDRAMsim3> model;
};

DRAMSim3Model::DRAMSim3Model(const DRAMConfig &config) {
  if (config.ini_path.empty())
    throw std::invalid_argument("missing --dramsim3-ini");
  if (config.output_dir.empty())
    throw std::invalid_argument("missing --dramsim3-outdir");

  // DRAMsim3 aborts if it cannot load its configuration.
  if (std::ifstream(config.ini_path).peek() == std::char_traits<char>::eof())
    throw std::runtime_error("cannot read DRAMSim3 config file " +
                             config.ini_path);
  std::filesystem::create_directories(config.output_dir);
  model =
      std::make_unique<ComplexCoDRAMsim3>(config.ini_path, config.output_dir);
}

bool DRAMSim3Model::request(uint64_t address, bool is_write, uint32_t id) {
  if (!model->will_accept(address, is_write)) {
    return false;
  }
  auto request = std::make_unique<CoDRAMRequest>(address, is_write, nullptr);
  auto *key = request.get();
  outstanding.try_emplace(key, std::move(request), id);
  if (model->add_request(key))
    return true;
  outstanding.erase(key);
  return false;
}

bool DRAMSim3Model::complete(bool is_write, uint32_t *id) {
  std::unique_ptr<CoDRAMResponse> response(
      is_write ? model->check_write_response() : model->check_read_response());
  if (!response)
    return false;
  auto it = outstanding.find(response->req);
  if (it == outstanding.end() || it->first->is_write != is_write)
    throw std::logic_error("unexpected DRAMSim3 response");
  *id = it->second.second;
  outstanding.erase(it);
  return true;
}

DRAMSim3Model::~DRAMSim3Model() {
  // An early halt may leave accepted fetches in the external timing model.
  // Drain those responses without advancing the DUT or touching functional RAM.
  try {
    for (unsigned i = 0; !outstanding.empty() && i < 100000; ++i) {
      model->tick();
      uint32_t id = 0;
      while (complete(false, &id) || complete(true, &id)) {
      }
    }
    if (!outstanding.empty())
      std::fprintf(stderr, "DRAMSim3: incomplete drain at shutdown\n");
  } catch (const std::exception &e) {
    std::fprintf(stderr, "DRAMSim3 shutdown: %s\n", e.what());
  }
}

} // namespace

bool uses_dramsim3() { return true; }

std::unique_ptr<DRAMModel> create_dram(const DRAMConfig &settings) {
  return std::make_unique<DRAMSim3Model>(settings);
}

#endif
