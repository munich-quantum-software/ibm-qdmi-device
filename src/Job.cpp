/*
 * Copyright (c) 2026 Munich Quantum Software Company GmbH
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

#include "Job.hpp"

#include "ibm-qdmi-device/constants.h"
#include "ibm-qdmi-device/diagnostics.h"
#include "ibm_qdmi/constants.h"

#include "Auth.hpp"
#include "Http.hpp"
#include "Storage.hpp"

#include "nlohmann/json.hpp"
#include "nlohmann/json_fwd.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ibm {
namespace {
void require(bool condition, int code = QDMI_ERROR_FATAL) {
  if (!condition) {
    throw Failure{code};
  }
}
nlohmann::json defaultDynamicalDecoupling() {
  return {
      {"enable", false},
      {"sequence_type", "XX"},
      {"extra_slack_distribution", "middle"},
      {"scheduling_method", "alap"},
      {"skip_reset_qubits", false},
  };
}
bool identifier(const std::string& text) {
  return !text.empty() && text.size() <= 255 &&
         std::ranges::all_of(text, [](unsigned char character) {
           return std::isalnum(character) != 0 || character == '_' ||
                  character == '-';
         });
}
std::size_t positiveInteger(const nlohmann::json& value) {
  require(value.is_number_integer());
  if (value.is_number_integer() && !value.is_number_unsigned()) {
    require(value.get<std::int64_t>() > 0);
  }
  const auto result = value.get<std::uint64_t>();
  require(result > 0 && result <= std::numeric_limits<std::size_t>::max());
  return static_cast<std::size_t>(result);
}
QDMI_Job_Status parseJobStatus(const nlohmann::json& data,
                               bool system = false) {
  const auto value =
      (system ? data.at("status") : data.at("state").at("status"))
          .get<std::string>();
  if (value == "Completed") {
    return QDMI_JOB_STATUS_DONE;
  }
  if (value == "Cancelled" || value == "Canceled") {
    return QDMI_JOB_STATUS_CANCELED;
  }
  if (value == "Failed") {
    return QDMI_JOB_STATUS_FAILED;
  }
  if (value == "Running") {
    return QDMI_JOB_STATUS_RUNNING;
  }
  if (value == "Queued") {
    return QDMI_JOB_STATUS_QUEUED;
  }
  if (value == "Creating" || value == "Created" || value == "Validating") {
    return QDMI_JOB_STATUS_SUBMITTED;
  }
  throw Failure{QDMI_ERROR_FATAL};
}
std::string bitstring(const std::string& sample, std::size_t width) {
  require(sample.starts_with("0x") && sample.size() > 2);
  std::string bits;
  for (const auto character : sample.substr(2)) {
    const auto value = std::string("0123456789abcdef")
                           .find(static_cast<char>(std::tolower(
                               static_cast<unsigned char>(character))));
    require(value != std::string::npos);
    for (const auto shift : {3U, 2U, 1U, 0U}) {
      bits += ((value >> shift) & 1U) != 0 ? '1' : '0';
    }
  }
  if (bits.size() > width) {
    require(bits.find('1') >= bits.size() - width);
    bits.erase(0, bits.size() - width);
  }
  bits.insert(0, width - bits.size(), '0');
  return bits;
}
void checkSamplerExecutions(std::size_t count, std::size_t shots) {
  // IBM limits each Sampler job to ten million circuit executions.
  require(count <= 10'000'000 / shots, QDMI_ERROR_NOTSUPPORTED);
}
void append(std::string& destination, const std::string& value) {
  if (!destination.empty()) {
    destination += ',';
  }
  destination += value;
}
} // namespace

Results decodeResults(const nlohmann::json& data,
                      const std::vector<Register>& registers,
                      std::size_t shots) {
  const auto& output = data.at("data");
  require(output.is_object() && output.size() == registers.size());
  std::vector<std::string> samples(shots);
  // QDMI strings put the highest classical-bit index on the left. Preserve
  // declaration order even when JSON objects sort their keys differently.
  for (const auto& reg : registers) {
    const auto& result = output.at(reg.name);
    if (result.contains("num_bits")) {
      require(positiveInteger(result.at("num_bits")) == reg.width);
    }
    const auto& values = result.at("samples");
    require(values.is_array() && values.size() == shots);
    for (std::size_t index = 0; index < shots; ++index) {
      samples[index] =
          bitstring(values.at(index).get<std::string>(), reg.width) +
          samples[index];
    }
  }
  Results result;
  std::map<std::string, std::size_t> histogram;
  for (const auto& sample : samples) {
    append(result.shots, sample);
    ++histogram[sample];
  }
  for (const auto& [key, count] : histogram) {
    append(result.keys, key);
    result.counts.push_back(count);
  }
  return result;
}

Job::Job(Auth& authValue, std::string backendValue, std::size_t qubitsValue)
    : auth(&authValue), backend(std::move(backendValue)), qubits(qubitsValue),
      dynamicalDecoupling(defaultDynamicalDecoupling()) {}
bool Job::configurable() const {
  return !attempted && status == QDMI_JOB_STATUS_CREATED;
}
bool terminal(QDMI_Job_Status status) {
  return status == QDMI_JOB_STATUS_DONE || status == QDMI_JOB_STATUS_CANCELED ||
         status == QDMI_JOB_STATUS_FAILED;
}
void Job::checkProgramSupport(QDMI_Program_Format value,
                              std::size_t count) const {
  require(count != 0, QDMI_ERROR_INVALIDARGUMENT);
  require(!auth->quantumSystem() || value == QDMI_PROGRAM_FORMAT_QASM3,
          QDMI_ERROR_NOTSUPPORTED);
  require(value == QDMI_PROGRAM_FORMAT_QASM3 ||
              value == QDMI_PROGRAM_FORMAT_QPY ||
              value == IBM_QDMI_PROGRAM_FORMAT_EXECUTOR,
          QDMI_ERROR_NOTSUPPORTED);
  require(value != IBM_QDMI_PROGRAM_FORMAT_EXECUTOR ||
              (count == 1 && !samplerOptionsSet),
          QDMI_ERROR_NOTSUPPORTED);
  if (value != IBM_QDMI_PROGRAM_FORMAT_EXECUTOR) {
    checkSamplerExecutions(count, shots);
  }
}
void Job::setPrograms(QDMI_Program_Format value,
                      std::vector<std::string> sources) {
  require(configurable(), QDMI_ERROR_BADSTATE);
  checkProgramSupport(value, sources.size());
  std::vector<std::vector<Register>> layouts;
  auto configuredShots = shots;
  if (value == IBM_QDMI_PROGRAM_FORMAT_EXECUTOR) {
    const auto params = nlohmann::json::parse(sources.front(), nullptr, false);
    require(params.is_object() && params.contains("schema_version"),
            QDMI_ERROR_INVALIDARGUMENT);
    require(params["schema_version"] == "v2.0", QDMI_ERROR_NOTSUPPORTED);
    require(params.contains("quantum_program") &&
                params["quantum_program"].is_object(),
            QDMI_ERROR_INVALIDARGUMENT);
    const auto& quantumProgram = params["quantum_program"];
    require(quantumProgram.contains("shots") &&
                quantumProgram["shots"].is_number_integer() &&
                quantumProgram["shots"] > 0 &&
                quantumProgram.contains("circuits") &&
                quantumProgram["circuits"].is_object() &&
                quantumProgram.contains("items") &&
                quantumProgram["items"].is_array() &&
                !quantumProgram["items"].empty() &&
                (!params.contains("options") || params["options"].is_object()),
            QDMI_ERROR_INVALIDARGUMENT);
    const auto count = quantumProgram["shots"].get<std::uint64_t>();
    require(count <= std::numeric_limits<std::size_t>::max(),
            QDMI_ERROR_INVALIDARGUMENT);
    configuredShots = static_cast<std::size_t>(count);
  } else {
    layouts.reserve(sources.size());
    for (const auto& source : sources) {
      layouts.push_back(value == QDMI_PROGRAM_FORMAT_QPY
                            ? qpyRegisters(source, qubits)
                            : outputRegisters(source));
    }
  }
  programs = std::move(sources);
  registers = std::move(layouts);
  format = value;
  shots = configuredShots;
  cached.reset();
  cachedExecutor.reset();
}
void Job::setShots(std::size_t value) {
  require(format != IBM_QDMI_PROGRAM_FORMAT_EXECUTOR, QDMI_ERROR_NOTSUPPORTED);
  require(value != 0, QDMI_ERROR_INVALIDARGUMENT);
  checkSamplerExecutions(std::max(programs.size(), std::size_t{1}), value);
  shots = value;
  samplerOptionsSet = true;
}
void Job::setDynamicalDecoupling(const std::string& options) {
  require(configurable(), QDMI_ERROR_BADSTATE);
  require(format != IBM_QDMI_PROGRAM_FORMAT_EXECUTOR, QDMI_ERROR_NOTSUPPORTED);
  const auto parsed = nlohmann::json::parse(options, nullptr, false);
  require(parsed.is_object(), QDMI_ERROR_INVALIDARGUMENT);
  for (const auto& [key, value] : parsed.items()) {
    bool valid = false;
    if (key == "enable" || key == "skip_reset_qubits") {
      valid = value.is_boolean();
    } else if (key == "sequence_type") {
      valid = value == "XX" || value == "XpXm" || value == "XY4";
    } else if (key == "extra_slack_distribution") {
      valid = value == "middle" || value == "edges";
    } else if (key == "scheduling_method") {
      valid = value == "alap" || value == "asap";
    }
    require(valid, QDMI_ERROR_INVALIDARGUMENT);
  }
  auto configured = defaultDynamicalDecoupling();
  configured.update(parsed);
  dynamicalDecoupling = std::move(configured);
  samplerOptionsSet = true;
}
nlohmann::json Job::samplerParams() const {
  nlohmann::json pubs = nlohmann::json::array();
  for (const auto& source : programs) {
    nlohmann::json circuit =
        format == QDMI_PROGRAM_FORMAT_QPY
            ? nlohmann::json{
                  {"__type__", "QuantumCircuit"},
                  {"__value__", encodeQpy(source)},
              }
            : nlohmann::json(declareNativeGates(source));
    pubs.push_back(nlohmann::json::array({std::move(circuit), nullptr, shots}));
  }
  return {
      {"version", 2},
      {"support_qiskit", false},
      {"pubs", std::move(pubs)},
      {
          "options",
          {
              {"execution", {{"meas_type", "classified"}}},
              {"dynamical_decoupling", dynamicalDecoupling},
              {
                  "twirling",
                  {{"enable_gates", false}, {"enable_measure", false}},
              },
          },
      },
  };
}
void Job::submit() {
  require(configurable() && format.has_value() && !programs.empty(),
          QDMI_ERROR_BADSTATE);
  const bool executor = format == IBM_QDMI_PROGRAM_FORMAT_EXECUTOR;
  auto params =
      executor ? nlohmann::json::parse(programs.front()) : samplerParams();
  const bool system = auth->quantumSystem();
  auto body = system ? params.dump()
                     : nlohmann::json{
                           {"program_id", executor ? "executor" : "sampler"},
                           {"backend", backend},
                           {"cost", maxExecutionTime},
                           {"params", std::move(params)},
                       }.dump();
  // Once submission starts, even a lost response must never permit a duplicate.
  attempted = true;
  status = QDMI_JOB_STATUS_FAILED;
  std::string submissionId;
  if (system) {
    StorageSubmission prepared = auth->prepareStorageSubmission();
    nlohmann::json storage;
    for (auto& [kind, url] : prepared.descriptors) {
      storage[kind] = {
          {"type", "s3_compatible"},
          {"presigned_url", std::move(url)},
      };
    }
    auth->storagePut(std::move(prepared.inputPut), std::move(body));
    body =
        nlohmann::json{
            {"id", prepared.id},
            {"backend", backend},
            {"program_id", "sampler"},
            {"timeout_secs", maxExecutionTime},
            {"storage", std::move(storage)},
        }
            .dump();
    submissionId = std::move(prepared.id);
  }
  const auto response = auth->request("/v1/jobs", true, body);
  if (system) {
    const bool transportError = response.failed || response.timedOut;
    const bool accepted = !transportError && response.status == 204;
    const bool mayHaveAccepted =
        transportError ? !response.failedBeforeSending
                       : (response.status >= 200 && response.status < 300) ||
                             (response.status >= 500 && response.status < 600);
    if (mayHaveAccepted) {
      id = std::move(submissionId);
      status = QDMI_JOB_STATUS_SUBMITTED;
    }
    if (!accepted) {
      checkResponse(response);
      throw Failure{QDMI_ERROR_FATAL, IBM_QDMI_DIAGNOSTIC_SERVICE};
    }
    return;
  }
  checkResponse(response);
  const auto data = nlohmann::json::parse(response.body);
  const auto remoteId = data.at("id").get<std::string>();
  require(identifier(remoteId));
  id = remoteId;
  require(data.at("backend") == backend);
  status = QDMI_JOB_STATUS_SUBMITTED;
}
void Job::retrieve(const std::string& remoteId) {
  require(identifier(remoteId), QDMI_ERROR_INVALIDARGUMENT);
  auto data = nlohmann::json::parse(auth->get("/v1/jobs/" + remoteId));
  require(data.at("id") == remoteId && data.at("backend") == backend,
          QDMI_ERROR_INVALIDARGUMENT);
  const auto programId = auth->quantumSystem() ? data.at("program_id")
                                               : data.at("program").at("id");
  require((programId == "sampler" ||
           (programId == "executor" && !auth->quantumSystem())) &&
              !data.value("private", false),
          QDMI_ERROR_NOTSUPPORTED);
  auto parameters = auth->quantumSystem()
                        ? nlohmann::json::parse(
                              auth->storageGet("input_" + remoteId + ".json"))
                        : std::move(data.at("params"));
  if (parameters.is_string()) {
    parameters =
        nlohmann::json::parse(parameters.get_ref<const std::string&>());
  }
  if (programId == "executor") {
    setPrograms(IBM_QDMI_PROGRAM_FORMAT_EXECUTOR, {parameters.dump()});
    id = remoteId;
    attempted = true;
    status = parseJobStatus(data, auth->quantumSystem());
    return;
  }
  require(parameters.at("version") == 2 &&
              !parameters.value("support_qiskit", true),
          QDMI_ERROR_NOTSUPPORTED);
  const auto& pubs = parameters.at("pubs");
  require(pubs.is_array() && !pubs.empty(), QDMI_ERROR_NOTSUPPORTED);
  std::vector<std::string> sources;
  const auto& first = pubs.front();
  require(first.is_array() && first.size() == 3, QDMI_ERROR_NOTSUPPORTED);
  const auto retrievedFormat = first.at(0).is_string()
                                   ? QDMI_PROGRAM_FORMAT_QASM3
                                   : QDMI_PROGRAM_FORMAT_QPY;
  require(!auth->quantumSystem() ||
              retrievedFormat == QDMI_PROGRAM_FORMAT_QASM3,
          QDMI_ERROR_NOTSUPPORTED);
  const auto commonShots = positiveInteger(first.at(2));
  checkSamplerExecutions(pubs.size(), commonShots);
  for (const auto& pub : pubs) {
    require(pub.is_array() && pub.size() == 3 &&
                (pub.at(0).is_string() || pub.at(0).is_object()) &&
                (pub.at(1).is_null() || pub.at(1).empty()),
            QDMI_ERROR_NOTSUPPORTED);
    require(positiveInteger(pub.at(2)) == commonShots, QDMI_ERROR_NOTSUPPORTED);
    const auto& circuit = pub.at(0);
    const auto sourceFormat = circuit.is_string() ? QDMI_PROGRAM_FORMAT_QASM3
                                                  : QDMI_PROGRAM_FORMAT_QPY;
    require(retrievedFormat == sourceFormat, QDMI_ERROR_NOTSUPPORTED);
    if (circuit.is_object()) {
      require(circuit.value("__type__", "") == "QuantumCircuit" &&
                  circuit.contains("__value__") &&
                  circuit["__value__"].is_string(),
              QDMI_ERROR_NOTSUPPORTED);
      sources.push_back(
          decodeQpy(circuit["__value__"].get_ref<const std::string&>()));
    } else {
      sources.push_back(circuit.get<std::string>());
    }
  }
  setShots(commonShots);
  setPrograms(retrievedFormat, std::move(sources));
  id = remoteId;
  attempted = true;
  status = parseJobStatus(data, auth->quantumSystem());
}
QDMI_Job_Status Job::check(Deadline deadline) {
  if (!id.empty() && !terminal(status)) {
    const auto resource = "/v1/jobs/" + id +
                          (auth->quantumSystem() ? "" : "?exclude_params=true");
    const auto data = nlohmann::json::parse(auth->get(resource, deadline));
    require(data.at("id") == id && data.at("backend") == backend);
    status = parseJobStatus(data, auth->quantumSystem());
  }
  return status;
}
void Job::cancel() {
  require(!id.empty(), QDMI_ERROR_BADSTATE);
  require(status != QDMI_JOB_STATUS_DONE, QDMI_ERROR_INVALIDARGUMENT);
  if (status == QDMI_JOB_STATUS_CANCELED) {
    return;
  }
  require(!terminal(status), QDMI_ERROR_BADSTATE);
  const auto response = auth->request("/v1/jobs/" + id + "/cancel", true);
  if (!response.failed && !response.timedOut && response.status == 204) {
    status = QDMI_JOB_STATUS_CANCELED;
    return;
  }
  if (!response.failed && !response.timedOut && response.status == 409) {
    check();
    require(status != QDMI_JOB_STATUS_DONE, QDMI_ERROR_INVALIDARGUMENT);
    require(status == QDMI_JOB_STATUS_CANCELED, QDMI_ERROR_BADSTATE);
    return;
  }
  checkResponse(response);
  throw Failure{QDMI_ERROR_FATAL};
}
const Results& Job::results(std::size_t index) {
  require(index < programs.size(), QDMI_ERROR_OUTOFRANGE);
  require(format != IBM_QDMI_PROGRAM_FORMAT_EXECUTOR, QDMI_ERROR_NOTSUPPORTED);
  const auto current = check();
  if (current == QDMI_JOB_STATUS_FAILED) {
    throw Failure{QDMI_ERROR_BADSTATE, IBM_QDMI_DIAGNOSTIC_JOB_FAILED};
  }
  require(current == QDMI_JOB_STATUS_DONE, QDMI_ERROR_BADSTATE);
  if (!cached) {
    const auto response =
        auth->quantumSystem()
            ? Response{.status = 200,
                       .body = auth->storageGet("results_" + id + ".json"),}
            : auth->request("/v1/jobs/" + id + "/results");
    require(response.failed || response.timedOut || response.status != 204,
            QDMI_ERROR_BADSTATE);
    checkResponse(response);
    auto data = nlohmann::json::parse(response.body);
    if (data.is_string()) {
      data = nlohmann::json::parse(data.get<std::string>());
    }
    const auto& pubs = data.at("results");
    require(pubs.is_array() && pubs.size() == programs.size());
    std::vector<Results> decoded;
    decoded.reserve(pubs.size());
    for (std::size_t programIndex = 0; programIndex < pubs.size();
         ++programIndex) {
      decoded.push_back(decodeResults(pubs.at(programIndex),
                                      registers.at(programIndex), shots));
    }
    cached = std::move(decoded);
  }
  return cached->at(index);
}
const std::string& Job::executorResults() {
  require(format == IBM_QDMI_PROGRAM_FORMAT_EXECUTOR, QDMI_ERROR_NOTSUPPORTED);
  const auto current = check();
  if (current == QDMI_JOB_STATUS_FAILED) {
    throw Failure{QDMI_ERROR_BADSTATE, IBM_QDMI_DIAGNOSTIC_JOB_FAILED};
  }
  require(current == QDMI_JOB_STATUS_DONE, QDMI_ERROR_BADSTATE);
  if (!cachedExecutor) {
    const auto response = auth->request("/v1/jobs/" + id + "/results");
    require(response.failed || response.timedOut || response.status != 204,
            QDMI_ERROR_BADSTATE);
    checkResponse(response);
    auto data = nlohmann::json::parse(response.body);
    if (data.is_string()) {
      data = nlohmann::json::parse(data.get<std::string>());
    }
    require(data.is_object() && data.value("schema_version", "") == "v2.0");
    cachedExecutor = data.dump();
  }
  return *cachedExecutor;
}
} // namespace ibm
