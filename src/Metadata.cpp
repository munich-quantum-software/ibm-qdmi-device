/*
 * Copyright (c) 2026 - 2027 Munich Quantum Software Company GmbH
 * All rights reserved.
 *
 * Licensed under the Apache License v2.0 with LLVM Exceptions (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * https://llvm.org/LICENSE.txt
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
 * WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. See the
 * License for the specific language governing permissions and limitations under
 * the License.
 *
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 */

#include "Metadata.hpp"

#include "ibm_qdmi/constants.h"

#include "Http.hpp"

#include "nlohmann/json.hpp"
#include "nlohmann/json_fwd.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace ibm {
namespace {
bool operational(const nlohmann::json& parameter) {
  const auto& value = parameter.at("value");
  if (value.is_boolean()) {
    return value.get<bool>();
  }
  if (value.is_number() && (value == 0 || value == 1)) {
    return value == 1;
  }
  throw Failure{QDMI_ERROR_FATAL};
}
std::size_t index(const nlohmann::json& value) {
  if (!value.is_number_integer() || value.get<double>() < 0 ||
      value.get<double>() >=
          static_cast<double>(std::numeric_limits<std::size_t>::max())) {
    throw Failure{QDMI_ERROR_FATAL};
  }
  return value.get<std::size_t>();
}
Sites tuple(const nlohmann::json& values, std::size_t count) {
  if (!values.is_array() || values.empty()) {
    throw Failure{QDMI_ERROR_FATAL};
  }
  Sites sites;
  for (const auto& value : values) {
    const auto site = index(value);
    if (site >= count || std::ranges::find(sites, site) != sites.end()) {
      throw Failure{QDMI_ERROR_FATAL};
    }
    sites.push_back(site);
  }
  return sites;
}
std::optional<std::uint64_t> duration(const nlohmann::json& parameter) {
  if (!parameter.contains("value") || !parameter["value"].is_number() ||
      !parameter.contains("unit") || !parameter["unit"].is_string()) {
    return std::nullopt;
  }
  const auto value = parameter["value"].get<double>();
  const auto unit = parameter["unit"].get<std::string>();
  double scale = 0;
  if (unit == "s") {
    scale = 1e15;
  } else if (unit == "ms") {
    scale = 1e12;
  } else if (unit == "us" || unit == "µs") {
    scale = 1e9;
  } else if (unit == "ns") {
    scale = 1e6;
  } else if (unit == "ps") {
    scale = 1e3;
  } else if (unit == "fs") {
    scale = 1;
  }
  const auto rounded = std::round(value * scale);
  // The upper bound is exclusive: UINT64_MAX rounds up in binary64.
  if (scale == 0 || !std::isfinite(value) || value < 0 ||
      !std::isfinite(rounded) ||
      rounded >=
          static_cast<double>(std::numeric_limits<std::uint64_t>::max())) {
    return std::nullopt;
  }
  return static_cast<std::uint64_t>(rounded);
}
std::optional<double> fidelity(const nlohmann::json& parameter) {
  if (!parameter.contains("value") || !parameter["value"].is_number()) {
    return std::nullopt;
  }
  const auto error = parameter["value"].get<double>();
  if (!std::isfinite(error) || error < 0 || error > 1) {
    return std::nullopt;
  }
  return 1 - error;
}
void addSites(Operation& operation, const Sites& sites) {
  if (operation.arity && *operation.arity != sites.size()) {
    throw Failure{QDMI_ERROR_FATAL};
  }
  operation.arity = sites.size();
  if (std::ranges::find(operation.sites, sites) == operation.sites.end()) {
    operation.sites.push_back(sites);
  }
}

nlohmann::json timing(const nlohmann::json& configuration) {
  const auto dt = configuration.find("dt");
  if (dt == configuration.end() || !dt->is_number()) {
    return {};
  }
  const double seconds = dt->get<double>() * 1e-9;
  if (!std::isfinite(seconds) || seconds <= 0) {
    return {};
  }
  nlohmann::json result{{"schema", "ibm.timing.v1"}, {"dt", seconds}};
  const auto constraints = configuration.find("timing_constraints");
  if (constraints != configuration.end() && !constraints->is_null()) {
    if (!constraints->is_object()) {
      return {};
    }
    for (const auto* key : {
             "granularity",
             "min_length",
             "pulse_alignment",
             "acquire_alignment",
         }) {
      const auto value = constraints->find(key);
      if (value == constraints->end()) {
        continue;
      }
      if (!value->is_number_integer() || value->get<double>() < 1 ||
          value->get<double>() > std::numeric_limits<std::uint32_t>::max()) {
        return {};
      }
      result[key] = *value;
    }
  }
  return result;
}
} // namespace

Metadata parseMetadata(const nlohmann::json& configuration,
                       const nlohmann::json& properties, bool quantumSystem) {
  Metadata result;
  result.name = configuration.at("backend_name").get<std::string>();
  result.version = configuration.at("backend_version").get<std::string>();
  const auto count = index(configuration.at("n_qubits"));
  if (result.name.empty() || result.version.empty() || count == 0) {
    throw Failure{QDMI_ERROR_FATAL};
  }
  result.sites.resize(count);
  for (std::size_t i = 0; i < count; ++i) {
    result.sites[i].index = i;
  }
  const auto& coupling = configuration.at("coupling_map");
  if (!coupling.is_array()) {
    throw Failure{QDMI_ERROR_FATAL};
  }
  for (const auto& item : coupling) {
    auto sites = tuple(item, count);
    if (sites.size() != 2) {
      throw Failure{QDMI_ERROR_FATAL};
    }
    if (std::ranges::find(result.coupling, sites) == result.coupling.end()) {
      result.coupling.push_back(std::move(sites));
    }
  }
  const auto& basis = configuration.at("basis_gates");
  const auto& gates = configuration.at("gates");
  if (!basis.is_array() || basis.empty() || !gates.is_array() ||
      !properties.is_object()) {
    throw Failure{QDMI_ERROR_FATAL};
  }
  std::set<std::string> names;
  static constexpr std::array FIXED_GATES{"id", "x", "sx", "cx", "cz", "ecr"};
  for (const auto& item : basis) {
    auto name = item.get<std::string>();
    if (name.empty() || !names.insert(name).second) {
      throw Failure{QDMI_ERROR_FATAL};
    }
    Operation operation;
    operation.name = std::move(name);
    bool defined = false;
    for (const auto& gate : gates) {
      if (gate.at("name") != operation.name) {
        continue;
      }
      if (defined || !gate.at("parameters").is_array()) {
        throw Failure{QDMI_ERROR_FATAL};
      }
      defined = true;
      for (const auto& parameter : gate.at("parameters")) {
        if (!parameter.is_string()) {
          throw Failure{QDMI_ERROR_FATAL};
        }
      }
      operation.parameters = gate.at("parameters").size();
      if (gate.contains("coupling_map") && !gate["coupling_map"].is_null()) {
        if (!gate["coupling_map"].is_array()) {
          throw Failure{QDMI_ERROR_FATAL};
        }
        for (const auto& entry : gate["coupling_map"]) {
          addSites(operation, tuple(entry, count));
        }
      }
    }
    // Quantum System configuration may omit definitions for fixed IBM gates.
    if (quantumSystem && !operation.parameters &&
        std::ranges::find(FIXED_GATES, operation.name) != FIXED_GATES.end()) {
      operation.parameters = 0;
    }
    result.operations.push_back(std::move(operation));
  }
  // IBM lists these native instructions separately from its basis gates.
  if (configuration.contains("supported_instructions")) {
    const auto& instructions = configuration.at("supported_instructions");
    if (!instructions.is_array()) {
      throw Failure{QDMI_ERROR_FATAL};
    }
    for (const auto& item : instructions) {
      const auto name = item.get<std::string>();
      if ((name != "measure" && name != "reset" && name != "delay" &&
           name != "if_else") ||
          names.contains(name)) {
        continue;
      }
      names.insert(name);
      Operation operation;
      operation.name = name;
      if (name == "if_else") {
        result.operations.push_back(std::move(operation));
        continue;
      }
      operation.arity = 1;
      operation.parameters = name == "delay" ? 1 : 0;
      for (std::size_t i = 0; i < count; ++i) {
        operation.sites.push_back({i});
      }
      result.operations.push_back(std::move(operation));
    }
  }
  const auto timingData = timing(configuration);
  const bool branching = names.contains("if_else");
  if (!timingData.empty() || branching) {
    nlohmann::json payload{
        {"schema", "mqt.payload-capabilities.v1"},
        {"capabilities", nlohmann::json::array()},
    };
    if (!timingData.empty()) {
      result.timing = timingData.dump();
      payload["dt"] = timingData.at("dt");
    }
    if (branching) {
      payload["capabilities"].push_back({
          {"id", "forward-branching"},
          {
              "constraints",
              {
                  {"max-control-flow-nesting-depth", 1},
                  {"max-condition-width", 32},
                  {"requires-register-equality", 1},
                  {"unitary-only-branches", 1},
              },
          },
      });
    }
    result.payloadCapabilities = payload.dump();
  }
  std::set<std::size_t> faultySites;
  std::set<Sites> readoutCalibrations;
  if (properties.contains("qubits") && !properties["qubits"].is_null()) {
    const auto& qubits = properties["qubits"];
    if (!qubits.is_array() || qubits.size() > count) {
      throw Failure{QDMI_ERROR_FATAL};
    }
    for (std::size_t i = 0; i < qubits.size(); ++i) {
      if (!qubits[i].is_array()) {
        throw Failure{QDMI_ERROR_FATAL};
      }
      Calibration readout;
      for (const auto& parameter : qubits[i]) {
        const auto name = parameter.at("name").get<std::string>();
        if (name == "T1") {
          result.sites[i].t1 = duration(parameter);
        } else if (name == "T2") {
          result.sites[i].t2 = duration(parameter);
        } else if (name == "operational" && !operational(parameter)) {
          faultySites.insert(i);
        } else if (name == "readout_length") {
          readout.duration = duration(parameter);
        } else if (name == "readout_error") {
          if (const auto value = fidelity(parameter)) {
            readout.fidelity = value;
          }
        }
      }
      const auto measurement =
          std::ranges::find(result.operations, "measure", &Operation::name);
      if (measurement != result.operations.end() &&
          (readout.duration || readout.fidelity)) {
        measurement->calibrations.emplace(Sites{i}, readout);
        readoutCalibrations.insert(Sites{i});
      }
    }
  }
  if (properties.contains("gates") && !properties["gates"].is_null()) {
    if (!properties["gates"].is_array()) {
      throw Failure{QDMI_ERROR_FATAL};
    }
    // Configuration tuples are authoritative when supplied. Calibration tuples
    // provide explicit support information only when configuration omits them.
    std::set<std::string> configured;
    for (const auto& operation : result.operations) {
      if (!operation.sites.empty()) {
        configured.insert(operation.name);
      }
    }
    for (const auto& gate : properties["gates"]) {
      const auto name = gate.at("gate").get<std::string>();
      const auto operation =
          std::ranges::find(result.operations, name, &Operation::name);
      if (operation == result.operations.end()) {
        continue;
      }
      const auto sites = tuple(gate.at("qubits"), count);
      if (configured.contains(name) &&
          std::ranges::find(operation->sites, sites) ==
              operation->sites.end()) {
        throw Failure{QDMI_ERROR_FATAL};
      }
      addSites(*operation, sites);
      Calibration calibration;
      if (!gate.at("parameters").is_array()) {
        throw Failure{QDMI_ERROR_FATAL};
      }
      for (const auto& parameter : gate.at("parameters")) {
        const auto parameterName = parameter.at("name").get<std::string>();
        if (parameterName == "operational") {
          calibration.operational = operational(parameter);
        } else if (parameterName == "gate_length") {
          calibration.duration = duration(parameter);
        } else if (parameterName == "gate_error") {
          if (const auto value = fidelity(parameter)) {
            calibration.fidelity = value;
          }
        }
      }
      const auto [existing, inserted] =
          operation->calibrations.emplace(sites, calibration);
      if (!inserted) {
        // IBM repeats readout calibration as qubit properties and as a
        // measurement gate. Keep the readout values and fill missing fields.
        if (name != "measure" || readoutCalibrations.erase(sites) == 0) {
          throw Failure{QDMI_ERROR_FATAL};
        }
        existing->second.operational =
            existing->second.operational && calibration.operational;
        if (!existing->second.duration) {
          existing->second.duration = calibration.duration;
        }
        if (!existing->second.fidelity) {
          existing->second.fidelity = calibration.fidelity;
        }
      }
    }
  }
  for (auto& operation : result.operations) {
    const auto faulty = [&](const Sites& sites) {
      const auto calibration = operation.calibrations.find(sites);
      return std::ranges::any_of(
                 sites,
                 [&](const auto site) { return faultySites.contains(site); }) ||
             (calibration != operation.calibrations.end() &&
              !calibration->second.operational);
    };
    std::erase_if(operation.sites, faulty);
    std::erase_if(operation.calibrations, [&](const auto& entry) {
      return std::ranges::find(operation.sites, entry.first) ==
             operation.sites.end();
    });
  }
  return result;
}

Status parseStatus(const nlohmann::json& data) {
  Status result;
  result.queue = index(data.at("length_queue"));
  if (data.contains("state") && !data["state"].is_null()) {
    result.available = data["state"].get<bool>();
  }
  return result;
}
} // namespace ibm
