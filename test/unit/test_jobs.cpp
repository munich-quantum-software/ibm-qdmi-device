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

#include "ibm-qdmi-device/constants.h"
#include "ibm_qdmi/constants.h"

#include "Auth.hpp"
#include "Http.hpp"
#include "Job.hpp"
#include "Storage.hpp"

#include "gtest/gtest.h"
#include "nlohmann/json.hpp"
#include "nlohmann/json_fwd.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {
constexpr auto* PROGRAM =
    "OPENQASM 3.0; include \"stdgates.inc\"; qubit[2] q; "
    "bit[2] z; bit a; x q[1]; z[0] = measure q[1]; a = measure q[0];";
template <class Function> void fails(Function&& function, int expected) {
  try {
    std::forward<Function>(function)();
    FAIL() << "Expected a QDMI error";
  } catch (const ibm::Failure& error) {
    EXPECT_EQ(error.status, expected);
  }
}
nlohmann::json results() {
  return {
      {
          "results",
          nlohmann::json::array({
              {
                  {
                      "data",
                      {
                          {
                              "a",
                              {
                                  {"samples", {"0x1", "0x0", "0x1"}},
                                  {"num_bits", 1},
                              },
                          },
                          {
                              "z",
                              {
                                  {"samples", {"0x1", "0x0", "0x1"}},
                                  {"num_bits", 2},
                              },
                          },
                      },
                  },
              },
          }),
      },
  };
}
struct Service {
  std::vector<std::string> requests;
  std::string status = "Queued";
  int submissionStatus = 200;
  int cancellationStatus = 204;
  bool loseSubmission = false;
  nlohmann::json output = results();
  nlohmann::json submitted;
  ibm::Response operator()(const ibm::Request& request) {
    requests.push_back(request.url);
    if (!request.form.empty()) {
      return {
          .status = 200,
          .body = R"({"access_token":"synthetic","expires_in":3600})",
      };
    }
    if (request.url.ends_with("/cancel")) {
      return {.status = cancellationStatus, .body = ""};
    }
    if (request.post) {
      submitted = nlohmann::json::parse(request.body);
      return {
          .status = submissionStatus,
          .body = R"({"id":"synthetic-job","backend":"ibm_test"})",
          .timedOut = loseSubmission,
      };
    }
    if (request.url.ends_with("/results")) {
      return {.status = 200, .body = output.dump()};
    }
    return {
        .status = 200,
        .body =
            nlohmann::json{
                {"id", "synthetic-job"},
                {"backend", "ibm_test"},
                {"state", {{"status", status}}},
                {"program", {{"id", "sampler"}}},
                {"params", submitted.at("params")},
            }
                .dump(),
    };
  }
};
ibm::Configuration configuration() {
  return {
      .apiKey = "synthetic-key",
      .backend = "ibm_test",
      .crn = "crn:v1:bluemix:public:quantum-computing:us-east:a:instance::",
      .baseUrl = "http://127.0.0.1:1",
  };
}
void configure(ibm::Job& job) {
  job.setPrograms(QDMI_PROGRAM_FORMAT_QASM3, {PROGRAM});
  job.shots = 3;
}
} // namespace

TEST(Results, PreservesShotsAndClassicalBitOrder) {
  const auto decoded = ibm::decodeResults(results()["results"][0],
                                          ibm::outputRegisters(PROGRAM), 3);
  EXPECT_EQ(decoded.shots, "101,000,101");
  EXPECT_EQ(decoded.keys, "000,101");
  EXPECT_EQ(decoded.counts, (std::vector<std::size_t>{1, 2}));
}
TEST(QuantumSystem, StorageSubmissionRetrievalAndCredentialIsolation) {
  auto config = configuration();
  config.accessMode = "quantum-system";
  config.storage = ibm::StorageConfiguration{
      .endpoint = "http://127.0.0.1:9000",
      .bucket = "synthetic",
      .region = "us-east-1",
      .accessKey = "synthetic-access",
      .secretKey = "synthetic-secret",
  };
  nlohmann::json input;
  nlohmann::json submitted;
  int submissions = 0;
  int uploads = 0;
  ibm::Auth auth(config, [&](const ibm::Request& request) {
    if (request.presigned) {
      EXPECT_FALSE(request.headers.contains("Authorization"));
      EXPECT_FALSE(request.headers.contains("Service-CRN"));
      EXPECT_NE(request.url.find("X-Amz-Signature="), std::string::npos);
      if (request.put) {
        ++uploads;
        input = nlohmann::json::parse(request.body);
        return ibm::Response{.status = 200};
      }
      return ibm::Response{
          .status = 200,
          .body = request.url.find("/input_") != std::string::npos
                      ? input.dump()
                      : results().dump(),
      };
    }
    if (!request.form.empty()) {
      return ibm::Response{
          .status = 200,
          .body = R"({"access_token":"synthetic","expires_in":3600})",
      };
    }
    EXPECT_TRUE(request.headers.contains("Authorization"));
    if (request.post) {
      ++submissions;
      submitted = nlohmann::json::parse(request.body);
      return ibm::Response{.status = 204};
    }
    return ibm::Response{
        .status = 200,
        .body =
            nlohmann::json{
                {"id", submitted.at("id")},
                {"backend", "ibm_test"},
                {"program_id", "sampler"},
                {"status", "Completed"},
            }
                .dump(),
    };
  });
  ibm::Job job(auth, "ibm_test", 2);
  fails([&] { job.checkProgramSupport(IBM_QDMI_PROGRAM_FORMAT_EXECUTOR, 1); },
        QDMI_ERROR_NOTSUPPORTED);
  fails([&] { job.checkProgramSupport(QDMI_PROGRAM_FORMAT_QPY, 1); },
        QDMI_ERROR_NOTSUPPORTED);
  configure(job);
  job.submit();
  EXPECT_EQ(submitted.at("id"), job.id);
  EXPECT_EQ(submitted.at("timeout_secs"), 60);
  EXPECT_FALSE(submitted.contains("params"));
  EXPECT_EQ(input.at("pubs").size(), 1);
  EXPECT_EQ(job.results(0).shots, "101,000,101");
  ibm::Job restored(auth, "ibm_test", 2);
  restored.retrieve(job.id);
  EXPECT_EQ(restored.programs, job.programs);
  EXPECT_EQ(restored.results(0).shots, job.results(0).shots);
  fails([&] { job.submit(); }, QDMI_ERROR_BADSTATE);
  EXPECT_EQ(submissions, 1);
  EXPECT_EQ(uploads, 1);
}

TEST(QuantumSystem, SignsClientAndServiceEndpointsWithoutLeakingSecrets) {
  const ibm::StorageConfiguration config{
      .endpoint = "http://127.0.0.1:9000",
      .bucket = "synthetic",
      .region = "us-east-1",
      .accessKey = "synthetic-access",
      .secretKey = "synthetic-secret",
      .sessionToken = "synthetic-token",
      .serviceEndpoint = "http://localhost:9000",
  };
  for (const bool put : {false, true}) {
    const auto client = ibm::storageUrl(config, "input_id.json", put, false);
    const auto service = ibm::storageUrl(config, "input_id.json", put, true);
    EXPECT_TRUE(
        client.starts_with("http://127.0.0.1:9000/synthetic/input_id.json?"));
    EXPECT_TRUE(
        service.starts_with("http://localhost:9000/synthetic/input_id.json?"));
    for (const auto* url : {&client, &service}) {
      EXPECT_NE(url->find("X-Amz-Expires=86400"), std::string::npos);
      const std::string header = "X-Amz-SignedHeaders=host";
      const auto start = url->find(header);
      ASSERT_NE(start, std::string::npos);
      const auto end = start + header.size();
      EXPECT_TRUE(end == url->size() || url->at(end) == '&');
      EXPECT_NE(url->find("X-Amz-Security-Token=synthetic-token"),
                std::string::npos);
      EXPECT_NE(url->find("X-Amz-Credential=synthetic-access%2F"),
                std::string::npos);
      EXPECT_EQ(url->find("synthetic-secret"), std::string::npos);
    }
    EXPECT_NE(client.substr(client.find("X-Amz-Signature=")),
              service.substr(service.find("X-Amz-Signature=")));
  }
  for (const auto* bucket : {"data--x-s3", "data--use1-az1--x-s3"}) {
    auto express = config;
    express.bucket = bucket;
    EXPECT_THROW((void)ibm::storageUrl(express, "input_id.json", false, false),
                 ibm::Failure);
  }
  auto prefixed = config;
  prefixed.endpoint += "/storage";
  EXPECT_TRUE(
      ibm::storageUrl(prefixed, "input_id.json", false, false)
          .starts_with(
              "http://127.0.0.1:9000/storage/synthetic/input_id.json?"));
  EXPECT_NE(ibm::storageUrl(config, "input_id.json", false, false),
            ibm::storageUrl(config, "input_id.json", true, false));
}

TEST(QuantumSystem, ExpiredStorageDeadlineSkipsSigning) {
  auto config = configuration();
  config.storage.emplace();
  ibm::Auth auth(config, [](const ibm::Request&) {
    ADD_FAILURE() << "Expired storage request reached transport";
    return ibm::Response{};
  });
  fails(
      [&] {
        (void)auth.storageGet("input_id.json",
                              std::chrono::steady_clock::time_point::min());
      },
      QDMI_ERROR_TIMEOUT);
}

TEST(QuantumSystem, PreSubmissionFailureLeavesNoId) {
  enum class Stage : std::uint8_t { Authentication, Upload, Refresh };
  for (const auto stage :
       {Stage::Authentication, Stage::Upload, Stage::Refresh}) {
    auto config = configuration();
    config.accessMode = "quantum-system";
    config.storage = ibm::StorageConfiguration{
        .endpoint = "http://127.0.0.1:9000",
        .bucket = "synthetic",
        .region = "us-east-1",
        .accessKey = "synthetic-access",
        .secretKey = "synthetic-secret",
    };
    int uploads = 0;
    int tokenRequests = 0;
    auto now = std::chrono::steady_clock::now();
    ibm::Auth auth(
        config,
        [&](const ibm::Request& request) {
          if (request.presigned) {
            ++uploads;
            EXPECT_TRUE(request.put);
            now += std::chrono::hours{2};
            return ibm::Response{.status = stage == Stage::Upload ? 403 : 200};
          }
          ++tokenRequests;
          EXPECT_FALSE(request.form.empty());
          if (stage == Stage::Authentication || tokenRequests > 1) {
            return ibm::Response{.status = 400};
          }
          return ibm::Response{
              .status = 200,
              .body = R"({"access_token":"synthetic","expires_in":3600})",
          };
        },
        [&] { return now; });
    ibm::Job job(auth, "ibm_test", 2);
    configure(job);
    fails([&] { job.submit(); }, QDMI_ERROR_PERMISSIONDENIED);
    fails([&] { job.submit(); }, QDMI_ERROR_BADSTATE);
    EXPECT_EQ(uploads, stage == Stage::Authentication ? 0 : 1);
    EXPECT_EQ(tokenRequests, stage == Stage::Refresh ? 2 : 1);
    EXPECT_TRUE(job.id.empty());
    EXPECT_EQ(job.check(), QDMI_JOB_STATUS_FAILED);
  }
}

TEST(QuantumSystem, RejectsExecutorRetrievalBeforeStorageAccess) {
  auto config = configuration();
  config.accessMode = "quantum-system";
  ibm::Auth auth(config, [](const ibm::Request& request) {
    EXPECT_FALSE(request.presigned);
    if (!request.form.empty()) {
      return ibm::Response{
          .status = 200,
          .body = R"({"access_token":"synthetic","expires_in":3600})",
      };
    }
    return ibm::Response{
        .status = 200,
        .body =
            R"({"id":"synthetic-job","backend":"ibm_test","program_id":"executor"})",
    };
  });
  ibm::Job job(auth, "ibm_test", 2);
  fails([&] { job.retrieve("synthetic-job"); }, QDMI_ERROR_NOTSUPPORTED);
}

TEST(QuantumSystem, CancellationAndCompletionRaceUseTopLevelStatus) {
  for (const bool completed : {false, true}) {
    auto config = configuration();
    config.accessMode = "quantum-system";
    config.storage = ibm::StorageConfiguration{
        .endpoint = "http://127.0.0.1:9000",
        .bucket = "synthetic",
        .region = "us-east-1",
        .accessKey = "synthetic-access",
        .secretKey = "synthetic-secret",
    };
    std::string id;
    ibm::Auth auth(config, [&](const ibm::Request& request) {
      if (!request.form.empty()) {
        return ibm::Response{
            .status = 200,
            .body = R"({"access_token":"synthetic","expires_in":3600})",
        };
      }
      if (request.presigned) {
        return ibm::Response{.status = 200};
      }
      if (request.url.ends_with("/cancel")) {
        return ibm::Response{.status = completed ? 409 : 204};
      }
      if (request.post) {
        id = nlohmann::json::parse(request.body).at("id").get<std::string>();
        return ibm::Response{.status = 204};
      }
      return ibm::Response{
          .status = 200,
          .body =
              nlohmann::json{
                  {"id", id},
                  {"backend", "ibm_test"},
                  {"status", "Completed"},
              }
                  .dump(),
      };
    });
    ibm::Job job(auth, "ibm_test", 2);
    configure(job);
    job.submit();
    if (completed) {
      fails([&] { job.cancel(); }, QDMI_ERROR_INVALIDARGUMENT);
      EXPECT_EQ(job.check(), QDMI_JOB_STATUS_DONE);
    } else {
      job.cancel();
      EXPECT_EQ(job.check(), QDMI_JOB_STATUS_CANCELED);
      job.cancel();
    }
  }
}

TEST(QuantumSystem, OnlyAmbiguousSubmissionRemainsCheckableWithoutRetry) {
  struct Outcome {
    ibm::Response response;
    int error = QDMI_ERROR_FATAL;
    bool retainsId = false;
  };
  const std::array outcomes{
      Outcome{
          .response = {.timedOut = true},
          .error = QDMI_ERROR_TIMEOUT,
          .retainsId = true,
      },
      Outcome{.response = {.status = 502}, .retainsId = true},
      Outcome{.response = {.status = 200}, .retainsId = true},
      Outcome{
          .response = {.status = 401},
          .error = QDMI_ERROR_PERMISSIONDENIED,
      },
      Outcome{.response = {.failed = true, .failedBeforeSending = true}},
  };
  for (const auto& [response, error, retainsId] : outcomes) {
    auto config = configuration();
    config.accessMode = "quantum-system";
    config.storage = ibm::StorageConfiguration{
        .endpoint = "http://127.0.0.1:9000",
        .bucket = "synthetic",
        .region = "us-east-1",
        .accessKey = "synthetic-access",
        .secretKey = "synthetic-secret",
    };
    int submissions = 0;
    int cancellations = 0;
    std::string id;
    ibm::Auth auth(config, [&](const ibm::Request& request) {
      if (!request.form.empty()) {
        return ibm::Response{
            .status = 200,
            .body = R"({"access_token":"synthetic","expires_in":3600})",
        };
      }
      if (request.presigned) {
        return ibm::Response{.status = 200};
      }
      if (request.url.ends_with("/cancel")) {
        ++cancellations;
        return ibm::Response{.status = 204};
      }
      if (request.post) {
        ++submissions;
        id = nlohmann::json::parse(request.body).at("id").get<std::string>();
        return response;
      }
      return ibm::Response{
          .status = 200,
          .body =
              nlohmann::json{
                  {"id", id},
                  {"backend", "ibm_test"},
                  {"status", "Running"},
              }
                  .dump(),
      };
    });
    ibm::Job job(auth, "ibm_test", 2);
    configure(job);
    fails([&] { job.submit(); }, error);
    fails([&] { job.submit(); }, QDMI_ERROR_BADSTATE);
    EXPECT_FALSE(id.empty());
    EXPECT_EQ(submissions, 1);
    if (retainsId) {
      EXPECT_EQ(job.id, id);
      EXPECT_EQ(job.check(), QDMI_JOB_STATUS_RUNNING);
      job.cancel();
      EXPECT_EQ(job.check(), QDMI_JOB_STATUS_CANCELED);
      EXPECT_EQ(cancellations, 1);
    } else {
      EXPECT_TRUE(job.id.empty());
      EXPECT_EQ(job.check(), QDMI_JOB_STATUS_FAILED);
      fails([&] { job.cancel(); }, QDMI_ERROR_BADSTATE);
      EXPECT_EQ(cancellations, 0);
    }
  }
}

TEST(Job, RejectsExcessiveRetrievedExecutionsBeforeDecodingQpy) {
  Service service;
  ibm::Auth auth(configuration(),
                 [&](const auto& request) { return service(request); });
  const nlohmann::json circuit = {
      {"__type__", "QuantumCircuit"},
      {"__value__", "invalid!"},
  };
  const auto pub = nlohmann::json::array({circuit, nullptr, 6'000'000});
  service.submitted = {
      {
          "params",
          {{"version", 2}, {"support_qiskit", false}, {"pubs", {pub, pub}}},
      },
  };
  ibm::Job job(auth, "ibm_test", 2);
  fails([&] { job.retrieve("synthetic-job"); }, QDMI_ERROR_NOTSUPPORTED);
  EXPECT_TRUE(job.programs.empty());
  EXPECT_TRUE(job.id.empty());
}
TEST(Results, RejectsWrongWidthsCountsAndSamples) {
  for (const auto* sample : {"0x4", "0xg", "0x", "10", "-1"}) {
    auto data = results();
    data["results"][0]["data"]["z"]["samples"][0] = sample;
    fails(
        [&] {
          (void)ibm::decodeResults(data["results"][0],
                                   ibm::outputRegisters(PROGRAM), 3);
        },
        QDMI_ERROR_FATAL);
  }
  auto data = results();
  data["results"][0]["data"]["z"]["num_bits"] = 1;
  fails(
      [&] {
        (void)ibm::decodeResults(data["results"][0],
                                 ibm::outputRegisters(PROGRAM), 3);
      },
      QDMI_ERROR_FATAL);
  fails(
      [&] {
        (void)ibm::decodeResults(results()["results"][0],
                                 ibm::outputRegisters(PROGRAM), 4);
      },
      QDMI_ERROR_FATAL);
}
TEST(Job, SamplerExecutionLimitPreservesConfiguration) {
  Service service;
  ibm::Auth auth(configuration(),
                 [&](const auto& request) { return service(request); });
  ibm::Job job(auth, "ibm_test", 2);
  job.setShots(10'000);
  job.checkProgramSupport(QDMI_PROGRAM_FORMAT_QASM3, 1000);
  fails([&] { job.checkProgramSupport(QDMI_PROGRAM_FORMAT_QASM3, 1001); },
        QDMI_ERROR_NOTSUPPORTED);
  fails(
      [&] {
        job.checkProgramSupport(QDMI_PROGRAM_FORMAT_QASM3,
                                std::numeric_limits<std::size_t>::max());
      },
      QDMI_ERROR_NOTSUPPORTED);
  job.setPrograms(QDMI_PROGRAM_FORMAT_QASM3, {PROGRAM, PROGRAM});
  job.setShots(5'000'000);
  fails(
      [&] {
        job.setPrograms(QDMI_PROGRAM_FORMAT_QASM3, {PROGRAM, PROGRAM, PROGRAM});
      },
      QDMI_ERROR_NOTSUPPORTED);
  fails([&] { job.setShots(5'000'001); }, QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(job.programs, (std::vector<std::string>{PROGRAM, PROGRAM}));
  EXPECT_EQ(job.shots, 5'000'000);
  EXPECT_TRUE(service.requests.empty());
}
TEST(Job, SubmitsOnceCachesResultsAndRetrieves) {
  Service service;
  ibm::Auth auth(configuration(),
                 [&](const auto& request) { return service(request); });
  ibm::Job job(auth, "ibm_test", 2);
  fails([&] { job.submit(); }, QDMI_ERROR_BADSTATE);
  configure(job);
  job.maxExecutionTime = 42;
  job.submit();
  EXPECT_EQ(service.submitted["cost"], 42);
  EXPECT_EQ(service.submitted["params"]["pubs"][0][2], 3);
  EXPECT_EQ(service.submitted["params"]["support_qiskit"], false);
  EXPECT_EQ(
      service.submitted["params"]["options"]["twirling"]["enable_measure"],
      false);
  EXPECT_EQ(service.submitted["params"]["options"]["dynamical_decoupling"],
            (nlohmann::json{{"enable", false},
                            {"sequence_type", "XX"},
                            {"extra_slack_distribution", "middle"},
                            {"scheduling_method", "alap"},
                            {"skip_reset_qubits", false}}));
  fails([&] { job.submit(); }, QDMI_ERROR_BADSTATE);
  EXPECT_EQ(job.check(), QDMI_JOB_STATUS_QUEUED);
  fails([&] { (void)job.results(0); }, QDMI_ERROR_BADSTATE);
  service.status = "Running";
  EXPECT_EQ(job.check(), QDMI_JOB_STATUS_RUNNING);
  service.status = "Completed";
  EXPECT_EQ(job.results(0).shots, "101,000,101");
  const auto requestCount = service.requests.size();
  EXPECT_EQ(job.results(0).counts, (std::vector<std::size_t>{1, 2}));
  EXPECT_EQ(service.requests.size(), requestCount);
  ibm::Job retrieved(auth, "ibm_test", 2);
  retrieved.retrieve(job.id);
  EXPECT_EQ(retrieved.programs, (std::vector<std::string>{PROGRAM}));
  EXPECT_EQ(retrieved.shots, job.shots);
  EXPECT_FALSE(retrieved.configurable());
  EXPECT_EQ(retrieved.results(0).shots, job.results(0).shots);
  fails([&] { retrieved.submit(); }, QDMI_ERROR_BADSTATE);
}
TEST(Job, ConfiguresDynamicalDecouplingWithoutChangingExecutionLimits) {
  for (const auto* sequence : {"XX", "XpXm", "XY4"}) {
    Service service;
    ibm::Auth auth(configuration(),
                   [&](const auto& request) { return service(request); });
    ibm::Job job(auth, "ibm_test", 2);
    configure(job);
    job.maxExecutionTime = 42;
    const nlohmann::json options{
        {"enable", true},
        {"sequence_type", sequence},
        {"extra_slack_distribution", "edges"},
        {"scheduling_method", "asap"},
        {"skip_reset_qubits", true},
    };
    job.setDynamicalDecoupling(options.dump());
    EXPECT_TRUE(service.requests.empty());
    job.submit();
    const auto& submitted = service.submitted["params"]["options"];
    EXPECT_EQ(submitted["dynamical_decoupling"], options);
    EXPECT_EQ(
        submitted["twirling"],
        (nlohmann::json{{"enable_gates", false}, {"enable_measure", false}}));
    EXPECT_EQ(service.submitted["cost"], 42);
    EXPECT_EQ(service.submitted["params"]["pubs"][0][2], 3);
    fails([&] { job.setDynamicalDecoupling("{}"); }, QDMI_ERROR_BADSTATE);
  }
}
TEST(Job, ValidatesAndReplacesDynamicalDecouplingAtomically) {
  Service service;
  ibm::Auth auth(configuration(),
                 [&](const auto& request) { return service(request); });
  ibm::Job job(auth, "ibm_test", 2);
  configure(job);
  job.setDynamicalDecoupling(
      R"({"enable":true,"sequence_type":"XY4","skip_reset_qubits":true})");
  job.setDynamicalDecoupling(R"({"enable":true})");
  for (const auto* invalid : {
           "",
           "{",
           "[]",
           "null",
           "true",
           "42",
           R"("XX")",
           R"({"unknown":true})",
           R"({"enable":1})",
           R"({"enable":"true"})",
           R"({"skip_reset_qubits":null})",
           R"({"sequence_type":"xx"})",
           R"({"sequence_type":true})",
           R"({"extra_slack_distribution":"center"})",
           R"({"extra_slack_distribution":[]})",
           R"({"scheduling_method":"ALAP"})",
           R"({"scheduling_method":0})",
           R"({"enable":false,"invalid":true})",
       }) {
    fails([&] { job.setDynamicalDecoupling(invalid); },
          QDMI_ERROR_INVALIDARGUMENT);
  }
  EXPECT_TRUE(service.requests.empty());
  job.submit();
  EXPECT_EQ(service.submitted["params"]["options"]["dynamical_decoupling"],
            (nlohmann::json{{"enable", true},
                            {"sequence_type", "XX"},
                            {"extra_slack_distribution", "middle"},
                            {"scheduling_method", "alap"},
                            {"skip_reset_qubits", false}}));
}
TEST(Job, NeverRetriesUnauthorizedOrAmbiguousSubmission) {
  for (const bool ambiguous : {false, true}) {
    Service service;
    service.submissionStatus = ambiguous ? 200 : 401;
    service.loseSubmission = ambiguous;
    ibm::Auth auth(configuration(),
                   [&](const auto& request) { return service(request); });
    ibm::Job job(auth, "ibm_test", 2);
    configure(job);
    job.setPrograms(QDMI_PROGRAM_FORMAT_QASM3, {PROGRAM, PROGRAM});
    job.setDynamicalDecoupling(R"({"enable":true})");
    fails([&] { job.submit(); },
          ambiguous ? QDMI_ERROR_TIMEOUT : QDMI_ERROR_PERMISSIONDENIED);
    const auto count = service.requests.size();
    fails([&] { job.submit(); }, QDMI_ERROR_BADSTATE);
    EXPECT_EQ(service.requests.size(), count);
    EXPECT_EQ(count, 2);
    EXPECT_EQ(job.check(), QDMI_JOB_STATUS_FAILED);
  }
}
TEST(Job, CancelsAndHandlesCompletionRace) {
  for (const bool race : {false, true}) {
    Service service;
    ibm::Auth auth(configuration(),
                   [&](const auto& request) { return service(request); });
    ibm::Job job(auth, "ibm_test", 2);
    configure(job);
    job.submit();
    if (race) {
      service.cancellationStatus = 409;
      service.status = "Completed";
      fails([&] { job.cancel(); }, QDMI_ERROR_INVALIDARGUMENT);
      EXPECT_EQ(job.check(), QDMI_JOB_STATUS_DONE);
      const auto requests = service.requests.size();
      fails([&] { job.cancel(); }, QDMI_ERROR_INVALIDARGUMENT);
      EXPECT_EQ(service.requests.size(), requests);
    } else {
      job.cancel();
      EXPECT_EQ(job.check(), QDMI_JOB_STATUS_CANCELED);
      job.cancel();
      fails([&] { (void)job.results(0); }, QDMI_ERROR_BADSTATE);
    }
  }
}
TEST(Auth, DeadlineIncludesRefreshAndBackendRequest) {
  auto now = std::chrono::steady_clock::now();
  const auto deadline = now + std::chrono::seconds{5};
  std::vector<std::chrono::milliseconds> timeouts;
  ibm::Auth auth(
      configuration(),
      [&](const ibm::Request& request) {
        timeouts.push_back(request.timeout);
        now += std::chrono::seconds{2};
        return ibm::Response{
            .status = 200,
            .body = request.form.empty()
                        ? "{}"
                        : R"({"access_token":"synthetic","expires_in":3600})",
        };
      },
      [&] { return now; });
  (void)auth.get("/v1/jobs/synthetic", deadline);
  ASSERT_EQ(timeouts.size(), 2);
  EXPECT_EQ(timeouts[0], std::chrono::seconds{5});
  EXPECT_EQ(timeouts[1], std::chrono::seconds{3});
  now = deadline;
  fails([&] { (void)auth.get("/v1/jobs/synthetic", deadline); },
        QDMI_ERROR_TIMEOUT);
  EXPECT_EQ(timeouts.size(), 2);
}

TEST(Job, MultipleProgramsAreAtomicOrderedAndRetrieved) {
  Service service;
  ibm::Auth auth(configuration(),
                 [&](const auto& request) { return service(request); });
  ibm::Job job(auth, "ibm_test", 2);
  const std::string second = "OPENQASM 3.0; gate x a { U(0,0,0) a; } "
                             "qubit[2] q; bit b; x q[0]; b = measure q[0];";
  job.setPrograms(QDMI_PROGRAM_FORMAT_QASM3, {PROGRAM, second});
  fails(
      [&] { job.setPrograms(QDMI_PROGRAM_FORMAT_QASM3, {PROGRAM, "invalid"}); },
      QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(job.programs, (std::vector<std::string>{PROGRAM, second}));
  job.shots = 3;
  job.submit();
  EXPECT_EQ(job.programs, (std::vector<std::string>{PROGRAM, second}));
  EXPECT_EQ(
      service.submitted["params"]["pubs"],
      nlohmann::json::array({nlohmann::json::array({PROGRAM, nullptr, 3}),
                             nlohmann::json::array({second, nullptr, 3})}));
  service.status = "Completed";
  service.output["results"].push_back(nlohmann::json::parse(
      R"({"data":{"b":{"num_bits":1,"samples":["0x0","0x1","0x0"]}}})"));
  EXPECT_EQ(job.results(1).shots, "0,1,0");
  EXPECT_EQ(job.results(0).shots, "101,000,101");
  const auto requests = service.requests.size();
  EXPECT_EQ(job.results(1).keys, "0,1");
  EXPECT_EQ(service.requests.size(), requests);
  ibm::Job restored(auth, "ibm_test", 2);
  restored.retrieve(job.id);
  EXPECT_EQ(restored.programs, (std::vector<std::string>{PROGRAM, second}));
  EXPECT_EQ(restored.shots, 3);
  EXPECT_EQ(restored.results(1).shots, "0,1,0");
}
TEST(Job, BatchResultsRejectWrongCardinality) {
  Service service;
  ibm::Auth auth(configuration(),
                 [&](const auto& request) { return service(request); });
  ibm::Job job(auth, "ibm_test", 2);
  job.setPrograms(QDMI_PROGRAM_FORMAT_QASM3, {PROGRAM, PROGRAM});
  job.shots = 3;
  job.submit();
  service.status = "Completed";
  fails([&] { (void)job.results(0); }, QDMI_ERROR_FATAL);
}
TEST(Job, RetrievalRejectsInconsistentBatch) {
  Service service;
  ibm::Auth auth(configuration(),
                 [&](const auto& request) { return service(request); });
  ibm::Job job(auth, "ibm_test", 2);
  configure(job);
  job.submit();
  service.submitted["params"]["pubs"].push_back(
      nlohmann::json::array({PROGRAM, nullptr, 4}));
  ibm::Job restored(auth, "ibm_test", 2);
  fails([&] { restored.retrieve(job.id); }, QDMI_ERROR_NOTSUPPORTED);
  service.submitted["params"]["pubs"][1] = nlohmann::json::array(
      {{{"__type__", "QuantumCircuit"}, {"__value__", ""}}, nullptr, 3});
  fails([&] { restored.retrieve(job.id); }, QDMI_ERROR_NOTSUPPORTED);
}

TEST(Job, MalformedLaterResultDoesNotCachePartialBatch) {
  Service service;
  ibm::Auth auth(configuration(),
                 [&](const auto& request) { return service(request); });
  ibm::Job job(auth, "ibm_test", 2);
  job.setPrograms(QDMI_PROGRAM_FORMAT_QASM3, {PROGRAM, PROGRAM});
  job.shots = 3;
  job.submit();
  service.status = "Completed";
  service.output["results"].push_back(service.output["results"][0]);
  service.output["results"][1]["data"]["z"]["samples"] = {"0x0"};
  fails([&] { (void)job.results(0); }, QDMI_ERROR_FATAL);
  service.output["results"][1] = service.output["results"][0];
  EXPECT_EQ(job.results(1).shots, "101,000,101");
}
