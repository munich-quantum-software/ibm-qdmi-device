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
#include "ibm-qdmi-device/diagnostics.h"
#include "ibm_qdmi/conformance.hpp"
#include "ibm_qdmi/device.h"

#include "Http.hpp"
#include "http_stub.hpp"

#include "gtest/gtest.h"
#include "nlohmann/json.hpp"
#include "nlohmann/json_fwd.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <limits>
#include <new>
#include <numbers>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {
constexpr auto MULTI_REGISTER_MEASUREMENT = std::to_array(
    "OPENQASM 3; include \"stdgates.inc\"; qubit[2] q; bit[2] z; bit a; "
    "z[0] = measure q[1]; a = measure q[0];");
constexpr auto SINGLE_BIT_MEASUREMENT =
    std::to_array("OPENQASM 3.0; qubit[2] q; bit b; b = measure q[0];");
class DeviceTest : public testing::Test {
protected:
  ibm::test_support::HttpStub http;
  nlohmann::json data;
  IBM_QDMI_Device_Session session = nullptr;
  std::vector<IBM_QDMI_Device_Session> sessions;
  std::vector<IBM_QDMI_Device_Job> jobs;
  void SetUp() override {
    std::ifstream input(IBM_QDMI_FIXTURE_FILE);
    data = nlohmann::json::parse(input);
    ASSERT_EQ(IBM_QDMI_device_initialize(), QDMI_SUCCESS);
    allocate(session);
  }
  void TearDown() override {
    for (auto* job : jobs) {
      IBM_QDMI_device_job_free(job);
    }
    for (auto* owned : sessions) {
      IBM_QDMI_device_session_free(owned);
    }
    EXPECT_EQ(IBM_QDMI_device_finalize(), QDMI_SUCCESS);
  }
  void allocate(IBM_QDMI_Device_Session& value) {
    ASSERT_EQ(IBM_QDMI_device_session_alloc(&value), QDMI_SUCCESS);
    sessions.push_back(value);
    ASSERT_EQ(set(value, QDMI_DEVICE_SESSION_PARAMETER_TOKEN, "synthetic-key"),
              QDMI_SUCCESS);
    ASSERT_EQ(set(value, IBM_QDMI_DEVICE_SESSION_PARAMETER_BACKEND, "ibm_test"),
              QDMI_SUCCESS);
    ASSERT_EQ(
        set(value, IBM_QDMI_DEVICE_SESSION_PARAMETER_INSTANCE_CRN,
            "crn:v1:bluemix:public:quantum-computing:us-east:a:instance::"),
        QDMI_SUCCESS);
    ASSERT_EQ(
        set(value, QDMI_DEVICE_SESSION_PARAMETER_BASEURL, "http://127.0.0.1:1"),
        QDMI_SUCCESS);
    ASSERT_EQ(set(value, QDMI_DEVICE_SESSION_PARAMETER_AUTHURL,
                  "http://127.0.0.1:1/auth"),
              QDMI_SUCCESS);
  }
  static int set(IBM_QDMI_Device_Session value,
                 QDMI_Device_Session_Parameter parameter,
                 const std::string& text) {
    return IBM_QDMI_device_session_set_parameter(value, parameter,
                                                 text.size() + 1, text.c_str());
  }
  void queueInit(int propertiesStatus = 200) {
    http.queue("/auth", {.status = 200, .body = data["auth"].dump()}, true);
    http.queue("/configuration",
               {.status = 200, .body = data["configuration"].dump()});
    http.queue("/properties",
               {.status = propertiesStatus, .body = data["properties"].dump()});
  }
  int initialize() {
    queueInit();
    return IBM_QDMI_device_session_init(session);
  }
  template <class T> std::vector<T> handles(QDMI_Device_Property property) {
    std::size_t size = 0;
    EXPECT_EQ(IBM_QDMI_device_session_query_device_property(session, property,
                                                            0, nullptr, &size),
              QDMI_SUCCESS);
    std::vector<T> values(size / sizeof(T));
    EXPECT_EQ(IBM_QDMI_device_session_query_device_property(
                  session, property, size, static_cast<void*>(values.data()),
                  nullptr),
              QDMI_SUCCESS);
    return values;
  }
};

TEST_F(DeviceTest, DeviceConformance) {
  http.serveGet("http://127.0.0.1:1/v1/backends/ibm_test/status",
                data.at("status").dump());
  ASSERT_EQ(initialize(), QDMI_SUCCESS);
  qdmi::conformance::check_device(session, QDMI_PROGRAM_FORMAT_QASM3,
                                  MULTI_REGISTER_MEASUREMENT,
                                  SINGLE_BIT_MEASUREMENT);
}

TEST_F(DeviceTest, DirectedCalibrationAndAuthentication) {
  ASSERT_EQ(initialize(), QDMI_SUCCESS);
  EXPECT_EQ(IBM_QDMI_device_session_set_parameter(
                session, QDMI_DEVICE_SESSION_PARAMETER_TOKEN, 0, nullptr),
            QDMI_ERROR_BADSTATE);
  const auto name = handles<char>(QDMI_DEVICE_PROPERTY_NAME);
  ASSERT_FALSE(name.empty());
  EXPECT_STREQ(name.data(), "ibm_test");
  const auto sites = handles<IBM_QDMI_Site>(QDMI_DEVICE_PROPERTY_SITES);
  const auto operations =
      handles<IBM_QDMI_Operation>(QDMI_DEVICE_PROPERTY_OPERATIONS);
  ASSERT_EQ(sites.size(), 2);
  ASSERT_EQ(operations.size(), 3);
  EXPECT_EQ(handles<IBM_QDMI_Site>(QDMI_DEVICE_PROPERTY_COUPLINGMAP), sites);
  std::uint64_t value = 0;
  EXPECT_EQ(IBM_QDMI_device_session_query_site_property(
                session, sites[0], QDMI_SITE_PROPERTY_T1, sizeof(value), &value,
                nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(value, 100'500'000'000ULL);
  EXPECT_EQ(IBM_QDMI_device_session_query_site_property(
                session, sites[1], QDMI_SITE_PROPERTY_T1, 0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                session, operations[2], 2, sites.data(), 0, nullptr,
                QDMI_OPERATION_PROPERTY_DURATION, sizeof(value), &value,
                nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(value, 35'555'500);
  const std::array reverse{sites[1], sites[0]};
  EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                session, operations[2], 2, reverse.data(), 0, nullptr,
                QDMI_OPERATION_PROPERTY_DURATION, 0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                session, operations[2], 0, nullptr, 0, nullptr,
                QDMI_OPERATION_PROPERTY_DURATION, 0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
  const auto& requests = http.requests();
  ASSERT_EQ(requests.size(), 3);
  EXPECT_FALSE(requests[0].headers.contains("Authorization"));
  EXPECT_EQ(requests[0].form.at("apikey"), "synthetic-key");
  for (std::size_t i = 1; i < requests.size(); ++i) {
    EXPECT_EQ(requests[i].headers.at("Authorization"),
              "Bearer synthetic-bearer");
    EXPECT_EQ(requests[i].headers.at("IBM-API-Version"), "2026-04-15");
    EXPECT_EQ(requests[i].headers.at("Service-CRN"),
              "crn:v1:bluemix:public:quantum-computing:us-east:a:instance::");
    EXPECT_TRUE(requests[i].body.empty());
  }
}

TEST_F(DeviceTest, DiagnosticClearsAfterSuccess) {
  http.queue("/auth", {.status = 0, .failed = true}, true);
  EXPECT_EQ(IBM_QDMI_device_session_init(session), QDMI_ERROR_FATAL);
  EXPECT_EQ(IBM_QDMI_device_last_diagnostic(), IBM_QDMI_DIAGNOSTIC_TRANSPORT);
  EXPECT_EQ(IBM_QDMI_device_session_set_parameter(
                session, QDMI_DEVICE_SESSION_PARAMETER_TOKEN, 0, nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(IBM_QDMI_device_last_diagnostic(), IBM_QDMI_DIAGNOSTIC_NONE);
  EXPECT_EQ(IBM_QDMI_device_session_init(nullptr), QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(IBM_QDMI_device_last_diagnostic(),
            IBM_QDMI_DIAGNOSTIC_INVALID_ARGUMENT);
  std::thread other([] {
    EXPECT_EQ(IBM_QDMI_device_last_diagnostic(), IBM_QDMI_DIAGNOSTIC_NONE);
    EXPECT_EQ(IBM_QDMI_device_session_init(nullptr),
              QDMI_ERROR_INVALIDARGUMENT);
    EXPECT_EQ(IBM_QDMI_device_last_diagnostic(),
              IBM_QDMI_DIAGNOSTIC_INVALID_ARGUMENT);
  });
  other.join();
  EXPECT_EQ(IBM_QDMI_device_last_diagnostic(),
            IBM_QDMI_DIAGNOSTIC_INVALID_ARGUMENT);
}

TEST_F(DeviceTest, BackendCapabilitiesAreAvailableWithoutRequests) {
  data["configuration"]["supported_instructions"] = {"x", "measure", "if_else"};
  ASSERT_EQ(initialize(), QDMI_SUCCESS);
  const auto before = http.requests().size();
  const auto version = handles<char>(QDMI_DEVICE_PROPERTY_LIBRARYVERSION);
  ASSERT_FALSE(version.empty());
  EXPECT_STREQ(version.data(), QDMI_VERSION);
  double scale = 0;
  EXPECT_EQ(IBM_QDMI_device_session_query_device_property(
                session, QDMI_DEVICE_PROPERTY_DURATIONSCALEFACTOR,
                sizeof(scale), &scale, nullptr),
            QDMI_SUCCESS);
  EXPECT_DOUBLE_EQ(scale, 1.0);
  std::size_t qubits = 0;
  EXPECT_EQ(IBM_QDMI_device_session_query_device_property(
                session, QDMI_DEVICE_PROPERTY_QUBITSNUM, sizeof(qubits),
                &qubits, nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(qubits, 2);
  EXPECT_EQ(handles<QDMI_Program_Format>(
                QDMI_DEVICE_PROPERTY_SUPPORTEDPROGRAMFORMATS),
            (std::vector{QDMI_PROGRAM_FORMAT_QASM3, QDMI_PROGRAM_FORMAT_QPY,
                         IBM_QDMI_PROGRAM_FORMAT_EXECUTOR}));
  const auto capabilityText = handles<char>(QDMI_DEVICE_PROPERTY_CUSTOM3);
  const auto capabilities = nlohmann::json::parse(capabilityText.data());
  EXPECT_EQ(capabilities.at("schema"), "mqt.payload-capabilities.v1");
  const auto& branch = capabilities.at("capabilities").at(0);
  EXPECT_EQ(branch.at("id"), "forward-branching");
  EXPECT_EQ(branch.at("constraints").at("max-condition-width"), 32);
  EXPECT_EQ(branch.at("constraints").at("max-control-flow-nesting-depth"), 1);
  EXPECT_EQ(branch.at("constraints").at("requires-register-equality"), 1);
  EXPECT_EQ(branch.at("constraints").at("unitary-only-branches"), 1);
  EXPECT_EQ(IBM_QDMI_device_session_query_device_property(
                session, QDMI_DEVICE_PROPERTY_CUSTOM1, 0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(http.requests().size(), before);
}

TEST_F(DeviceTest, OmitsBranchingWithoutConditionalInstructions) {
  data["configuration"]["supported_instructions"] = {"x", "measure"};
  ASSERT_EQ(initialize(), QDMI_SUCCESS);
  EXPECT_EQ(IBM_QDMI_device_session_query_device_property(
                session, QDMI_DEVICE_PROPERTY_CUSTOM3, 0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
}

TEST_F(DeviceTest, ExposesBackendTimingWithoutAnotherRequest) {
  auto& configuration = data["configuration"];
  configuration["supported_instructions"] = {"x", "measure", "delay"};
  configuration["dt"] = 0.25;
  configuration["timing_constraints"] = {{"pulse_alignment", 16}};
  ASSERT_EQ(initialize(), QDMI_SUCCESS);

  const auto before = http.requests().size();
  const auto text = handles<char>(IBM_QDMI_DEVICE_PROPERTY_TIMING);
  const auto timing = nlohmann::json::parse(text.data());
  EXPECT_EQ(timing.at("schema"), "ibm.timing.v1");
  EXPECT_DOUBLE_EQ(timing.at("dt").get<double>(), 2.5e-10);
  EXPECT_EQ(timing.at("pulse_alignment"), 16);
  char tooSmall{};
  EXPECT_EQ(IBM_QDMI_device_session_query_device_property(
                session, IBM_QDMI_DEVICE_PROPERTY_TIMING, sizeof(tooSmall),
                &tooSmall, nullptr),
            QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(http.requests().size(), before);
}

TEST_F(DeviceTest, LeavesTimingUnsupportedWithInvalidAlignment) {
  data["configuration"]["dt"] = 0.25;
  data["configuration"]["timing_constraints"] = {{"pulse_alignment", 0}};
  ASSERT_EQ(initialize(), QDMI_SUCCESS);

  EXPECT_EQ(IBM_QDMI_device_session_query_device_property(
                session, IBM_QDMI_DEVICE_PROPERTY_TIMING, 0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
}

TEST_F(DeviceTest, StatusAndQueueLengthRefreshFromBackend) {
  ASSERT_EQ(initialize(), QDMI_SUCCESS);
  for (const auto& [body, expected] :
       std::vector<std::pair<nlohmann::json, QDMI_Device_Status>>{
           {{{"state", true}, {"length_queue", 2}}, QDMI_DEVICE_STATUS_BUSY},
           {{{"state", true}, {"length_queue", 0}}, QDMI_DEVICE_STATUS_IDLE},
           {
               {{"state", false}, {"length_queue", 0}},
               QDMI_DEVICE_STATUS_OFFLINE,
           },
       }) {
    http.queue("/status", {.status = 200, .body = body.dump()});
    QDMI_Device_Status status{};
    EXPECT_EQ(IBM_QDMI_device_session_query_device_property(
                  session, QDMI_DEVICE_PROPERTY_STATUS, sizeof(status), &status,
                  nullptr),
              QDMI_SUCCESS);
    EXPECT_EQ(status, expected);
  }
  http.queue("/status", {.status = 200, .body = R"({"length_queue":4})"});
  std::size_t count = 0;
  EXPECT_EQ(IBM_QDMI_device_session_query_device_property(
                session, QDMI_DEVICE_PROPERTY_QUEUELENGTH, sizeof(count),
                &count, nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(count, 4);
  http.queue("/status", {.status = 200, .body = R"({"length_queue":4})"});
  EXPECT_EQ(IBM_QDMI_device_session_query_device_property(
                session, QDMI_DEVICE_PROPERTY_STATUS, 0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
}

TEST_F(DeviceTest, CloudAndQuantumSystemCapabilitiesCoexist) {
  ASSERT_EQ(initialize(), QDMI_SUCCESS);
  auto* cloud = session;
  ASSERT_NO_FATAL_FAILURE(allocate(session));
  const auto path =
      std::filesystem::path(testing::TempDir()) /
      ("ibm-qdmi-storage-" +
       std::to_string(
           std::chrono::steady_clock::now().time_since_epoch().count()));
  {
    std::ofstream file(path);
    file
        << R"({"endpoint":"http://127.0.0.1:9000","bucket":"synthetic","region":"us-east-1","access_key":"synthetic","secret_key":"synthetic"})";
    ASSERT_TRUE(file.good());
  }
  IBM_QDMI_Device_Session invalid = nullptr;
  ASSERT_EQ(IBM_QDMI_device_session_alloc(&invalid), QDMI_SUCCESS);
  sessions.push_back(invalid);
  set(invalid, QDMI_DEVICE_SESSION_PARAMETER_TOKEN, "synthetic-key");
  set(invalid, IBM_QDMI_DEVICE_SESSION_PARAMETER_BACKEND, "ibm_test");
  set(invalid, IBM_QDMI_DEVICE_SESSION_PARAMETER_INSTANCE_CRN, "local-service");
  set(invalid, QDMI_DEVICE_SESSION_PARAMETER_BASEURL, "http://127.0.0.1:2");
  set(invalid, IBM_QDMI_DEVICE_SESSION_PARAMETER_ACCESS_MODE, "quantum-system");
  set(invalid, IBM_QDMI_DEVICE_SESSION_PARAMETER_STORAGE_CONFIG, path.string());
  EXPECT_EQ(IBM_QDMI_device_session_set_parameter(
                invalid, QDMI_DEVICE_SESSION_PARAMETER_AUTHURL, 1, "x"),
            QDMI_ERROR_INVALIDARGUMENT);
  const auto requests = http.requests().size();
  EXPECT_EQ(IBM_QDMI_device_session_init(invalid), QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(http.requests().size(), requests);
  set(session, IBM_QDMI_DEVICE_SESSION_PARAMETER_ACCESS_MODE, "quantum-system");
  set(session, IBM_QDMI_DEVICE_SESSION_PARAMETER_STORAGE_CONFIG, path.string());
  set(session, IBM_QDMI_DEVICE_SESSION_PARAMETER_INSTANCE_CRN, "local-service");
  set(session, QDMI_DEVICE_SESSION_PARAMETER_BASEURL, "http://127.0.0.1:2");
  set(session, QDMI_DEVICE_SESSION_PARAMETER_AUTHURL,
      "http://127.0.0.1:2/auth");
  queueInit();
  const auto initialized = IBM_QDMI_device_session_init(session);
  std::filesystem::remove(path);
  ASSERT_EQ(initialized, QDMI_SUCCESS);
  EXPECT_EQ(handles<QDMI_Program_Format>(
                QDMI_DEVICE_PROPERTY_SUPPORTEDPROGRAMFORMATS),
            (std::vector<QDMI_Program_Format>{QDMI_PROGRAM_FORMAT_QASM3}));
  for (const auto& [state, expected] :
       std::vector<std::pair<std::string, QDMI_Device_Status>>{
           {"online", QDMI_DEVICE_STATUS_IDLE},
           {"offline", QDMI_DEVICE_STATUS_OFFLINE},
       }) {
    http.queue("/backends/ibm_test",
               {
                   .status = 200,
                   .body = nlohmann::json{{"status", state}}.dump(),
               });
    QDMI_Device_Status actual{};
    EXPECT_EQ(IBM_QDMI_device_session_query_device_property(
                  session, QDMI_DEVICE_PROPERTY_STATUS, sizeof(actual), &actual,
                  nullptr),
              QDMI_SUCCESS);
    EXPECT_EQ(actual, expected);
  }
  EXPECT_EQ(IBM_QDMI_device_session_query_device_property(
                session, QDMI_DEVICE_PROPERTY_QUEUELENGTH, 0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
  session = cloud;
  EXPECT_EQ(handles<QDMI_Program_Format>(
                QDMI_DEVICE_PROPERTY_SUPPORTEDPROGRAMFORMATS),
            (std::vector<QDMI_Program_Format>{
                QDMI_PROGRAM_FORMAT_QASM3, QDMI_PROGRAM_FORMAT_QPY,
                IBM_QDMI_PROGRAM_FORMAT_EXECUTOR}));
}

TEST_F(DeviceTest, ForeignHandlesAndCalibrationSnapshots) {
  ASSERT_EQ(initialize(), QDMI_SUCCESS);
  IBM_QDMI_Device_Session second = nullptr;
  ASSERT_NO_FATAL_FAILURE(allocate(second));
  queueInit();
  ASSERT_EQ(IBM_QDMI_device_session_init(second), QDMI_SUCCESS);
  const auto sites = handles<IBM_QDMI_Site>(QDMI_DEVICE_PROPERTY_SITES);
  const auto operations =
      handles<IBM_QDMI_Operation>(QDMI_DEVICE_PROPERTY_OPERATIONS);
  EXPECT_EQ(
      IBM_QDMI_device_session_query_site_property(
          second, sites[0], QDMI_SITE_PROPERTY_INDEX, 0, nullptr, nullptr),
      QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                second, operations[0], 0, nullptr, 0, nullptr,
                QDMI_OPERATION_PROPERTY_NAME, 0, nullptr, nullptr),
            QDMI_ERROR_INVALIDARGUMENT);
  data["properties"] = nlohmann::json::object();
  EXPECT_EQ(IBM_QDMI_device_session_query_site_property(
                session, sites[0], QDMI_SITE_PROPERTY_T1, 0, nullptr, nullptr),
            QDMI_SUCCESS);
  IBM_QDMI_Device_Session third = nullptr;
  ASSERT_NO_FATAL_FAILURE(allocate(third));
  queueInit();
  ASSERT_EQ(IBM_QDMI_device_session_init(third), QDMI_SUCCESS);
  session = third;
  const auto thirdSites = handles<IBM_QDMI_Site>(QDMI_DEVICE_PROPERTY_SITES);
  EXPECT_EQ(IBM_QDMI_device_session_query_site_property(third, thirdSites[0],
                                                        QDMI_SITE_PROPERTY_T1,
                                                        0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
}

TEST_F(DeviceTest, InvalidCredentialsDoNotMakeRequests) {
  EXPECT_EQ(IBM_QDMI_device_session_set_parameter(
                session, QDMI_DEVICE_SESSION_PARAMETER_TOKEN, 1, "x"),
            QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(IBM_QDMI_device_session_set_parameter(
                session, QDMI_DEVICE_SESSION_PARAMETER_TOKEN, 4, "a\0b"),
            QDMI_ERROR_INVALIDARGUMENT);
  ASSERT_EQ(set(session, QDMI_DEVICE_SESSION_PARAMETER_TOKEN, ""),
            QDMI_SUCCESS);
  EXPECT_EQ(IBM_QDMI_device_session_init(session), QDMI_ERROR_PERMISSIONDENIED);
  EXPECT_TRUE(http.requests().empty());
}

TEST_F(DeviceTest, MissingCalibrationStillInitializes) {
  queueInit(404);
  ASSERT_EQ(IBM_QDMI_device_session_init(session), QDMI_SUCCESS);
  const auto sites = handles<IBM_QDMI_Site>(QDMI_DEVICE_PROPERTY_SITES);
  EXPECT_EQ(IBM_QDMI_device_session_query_site_property(
                session, sites[0], QDMI_SITE_PROPERTY_T1, 0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
}

TEST_F(DeviceTest, InitializationContainsExceptionsAndAllowsRecovery) {
  for (const auto& body : {
           std::string("not json"),
           std::string(R"({"backend_name":"ibm_test"})"),
       }) {
    http.queue("/auth", {.status = 200, .body = data["auth"].dump()}, true);
    http.queue("/configuration", {.status = 200, .body = body});
    if (body.front() == '{') {
      http.queue("/properties",
                 {.status = 200, .body = data["properties"].dump()});
    }
    EXPECT_EQ(IBM_QDMI_device_session_init(session), QDMI_ERROR_FATAL);
  }
  const auto transport = ibm::internal::hooks().transport;
  ibm::internal::hooks().transport = [](const auto&) -> ibm::Response {
    throw std::bad_alloc{};
  };
  EXPECT_EQ(IBM_QDMI_device_session_init(session), QDMI_ERROR_OUTOFMEM);
  ibm::internal::hooks().transport = [](const auto&) -> ibm::Response {
    throw std::runtime_error("synthetic");
  };
  EXPECT_EQ(IBM_QDMI_device_session_init(session), QDMI_ERROR_FATAL);
  ibm::internal::hooks().transport = transport;
  EXPECT_EQ(initialize(), QDMI_SUCCESS);
}

TEST_F(DeviceTest, AuthenticationAndBackendErrorsRemainConfigurable) {
  for (const auto& [status, expected] : std::vector<std::pair<int, int>>{
           {401, QDMI_ERROR_PERMISSIONDENIED},
           {403, QDMI_ERROR_PERMISSIONDENIED},
           {404, QDMI_ERROR_NOTFOUND},
           {429, QDMI_ERROR_FATAL},
           {500, QDMI_ERROR_FATAL},
           {302, QDMI_ERROR_FATAL},
       }) {
    http.queue("/auth", {.status = 200, .body = data["auth"].dump()}, true);
    http.queue("/configuration", {.status = status, .body = "{}"});
    if (status == 401) {
      http.queue("/auth", {.status = 200, .body = data["auth"].dump()}, true);
      http.queue("/configuration", {.status = status, .body = "{}"});
    }
    if (status == 429 || status == 500) {
      http.queue("/configuration", {.status = status, .body = "{}"});
      http.queue("/configuration", {.status = status, .body = "{}"});
    }
    EXPECT_EQ(IBM_QDMI_device_session_init(session), expected);
    EXPECT_EQ(IBM_QDMI_device_session_set_parameter(
                  session, QDMI_DEVICE_SESSION_PARAMETER_TOKEN, 0, nullptr),
              QDMI_SUCCESS);
  }
  for (const auto status : {400, 403}) {
    http.queue("/auth", {.status = status, .body = "{}"}, true);
    EXPECT_EQ(IBM_QDMI_device_session_init(session),
              QDMI_ERROR_PERMISSIONDENIED);
  }
  EXPECT_EQ(initialize(), QDMI_SUCCESS);
}

TEST_F(DeviceTest, MalformedAuthenticationStopsBeforeBackendRequests) {
  for (const auto& body : {
           std::string("not json"),
           std::string("{}"),
           std::string(R"({"access_token":"x","expires_in":"bad"})"),
       }) {
    const auto before = http.requests().size();
    http.queue("/auth", {.status = 200, .body = body}, true);
    EXPECT_EQ(IBM_QDMI_device_session_init(session), QDMI_ERROR_FATAL);
    EXPECT_EQ(http.requests().size(), before + 1);
  }
}

TEST_F(DeviceTest, OperationAndSiteCalibrationAndParameters) {
  ASSERT_EQ(initialize(), QDMI_SUCCESS);
  const auto sites = handles<IBM_QDMI_Site>(QDMI_DEVICE_PROPERTY_SITES);
  const auto operations =
      handles<IBM_QDMI_Operation>(QDMI_DEVICE_PROPERTY_OPERATIONS);
  std::size_t index = 99;
  EXPECT_EQ(IBM_QDMI_device_session_query_site_property(
                session, sites[1], QDMI_SITE_PROPERTY_INDEX, sizeof(index),
                &index, nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(index, 1);
  std::uint64_t t2 = 0;
  EXPECT_EQ(
      IBM_QDMI_device_session_query_site_property(
          session, sites[0], QDMI_SITE_PROPERTY_T2, sizeof(t2), &t2, nullptr),
      QDMI_SUCCESS);
  EXPECT_EQ(t2, 200'000'000'000ULL);
  EXPECT_EQ(
      IBM_QDMI_device_session_query_site_property(
          session, sites[0], QDMI_SITE_PROPERTY_CUSTOM1, 0, nullptr, nullptr),
      QDMI_ERROR_NOTSUPPORTED);
  for (const auto property : {
           QDMI_OPERATION_PROPERTY_QUBITSNUM,
           QDMI_OPERATION_PROPERTY_PARAMETERSNUM,
       }) {
    std::size_t value = 0;
    EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                  session, operations[1], 0, nullptr, 0, nullptr, property,
                  sizeof(value), &value, nullptr),
              QDMI_SUCCESS);
    EXPECT_EQ(value, 1);
  }
  std::array<char, 8> name{};
  EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                session, operations[1], 0, nullptr, 0, nullptr,
                QDMI_OPERATION_PROPERTY_NAME, name.size(), name.data(),
                nullptr),
            QDMI_SUCCESS);
  EXPECT_STREQ(name.data(), "rz");
  std::array<IBM_QDMI_Site, 2> supported{};
  EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                session, operations[1], 0, nullptr, 0, nullptr,
                QDMI_OPERATION_PROPERTY_SITES, sizeof(supported),
                static_cast<void*>(supported.data()), nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ((std::vector<IBM_QDMI_Site>{supported.begin(), supported.end()}),
            sites);
  double fidelity = 0;
  EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                session, operations[2], 2, sites.data(), 0, nullptr,
                QDMI_OPERATION_PROPERTY_FIDELITY, sizeof(fidelity), &fidelity,
                nullptr),
            QDMI_SUCCESS);
  EXPECT_DOUBLE_EQ(fidelity, 0.98);
  double parameter = 0.5;
  EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                session, operations[1], 1, sites.data(), 1, &parameter,
                QDMI_OPERATION_PROPERTY_NAME, 0, nullptr, nullptr),
            QDMI_SUCCESS);
  parameter = std::numeric_limits<double>::infinity();
  EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                session, operations[1], 1, sites.data(), 1, &parameter,
                QDMI_OPERATION_PROPERTY_NAME, 0, nullptr, nullptr),
            QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                session, operations[0], 1, sites.data(), 1, &parameter,
                QDMI_OPERATION_PROPERTY_NAME, 0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                session, operations[0], 0, nullptr, 0, nullptr,
                QDMI_OPERATION_PROPERTY_CUSTOM1, 0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
}

TEST_F(DeviceTest, FractionalRzzReportsInclusiveParameterBounds) {
  for (const std::string name : {"rx", "rzz"}) {
    const auto coupling =
        name == "rx" ? nlohmann::json{{0}, {1}} : nlohmann::json{{0, 1}};
    data.at("configuration").at("basis_gates").push_back(name);
    data.at("configuration")
        .at("gates")
        .push_back({
            {"name", name},
            {"parameters", {"theta"}},
            {"coupling_map", coupling},
        });
  }
  ASSERT_EQ(initialize(), QDMI_SUCCESS);
  const auto operations =
      handles<IBM_QDMI_Operation>(QDMI_DEVICE_PROPERTY_OPERATIONS);
  std::array<double, 2> domain{};
  EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                session, operations.at(3), 0, nullptr, 0, nullptr,
                QDMI_OPERATION_PROPERTY_PARAMETERDOMAIN, 0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
  ASSERT_EQ(IBM_QDMI_device_session_query_operation_property(
                session, operations.at(4), 0, nullptr, 0, nullptr,
                QDMI_OPERATION_PROPERTY_PARAMETERDOMAIN, sizeof(domain),
                domain.data(), nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(domain, (std::array{0.0, std::numbers::pi / 2}));
}

int setProgram(IBM_QDMI_Device_Job job, QDMI_Program_Format format,
               std::size_t size, const void* program) {
  const std::array<const void*, 1> programs{program};
  return IBM_QDMI_device_job_set_programs(job, format, 1, &size,
                                          programs.data());
}

class DeviceJobMockTest : public DeviceTest {
protected:
  IBM_QDMI_Device_Job job = nullptr;
  void SetUp() override {
    ASSERT_NO_FATAL_FAILURE(DeviceTest::SetUp());
    ASSERT_EQ(initialize(), QDMI_SUCCESS);
    ASSERT_EQ(IBM_QDMI_device_session_create_device_job(session, &job),
              QDMI_SUCCESS);
    jobs.push_back(job);
  }
  void configure() {
    const auto format = QDMI_PROGRAM_FORMAT_QASM3;
    const std::size_t shots = 3;
    ASSERT_EQ(setProgram(job, format, MULTI_REGISTER_MEASUREMENT.size(),
                         MULTI_REGISTER_MEASUREMENT.data()),
              QDMI_SUCCESS);
    ASSERT_EQ(
        IBM_QDMI_device_job_set_parameter(
            job, QDMI_DEVICE_JOB_PARAMETER_SHOTSNUM, sizeof(shots), &shots),
        QDMI_SUCCESS);
  }
  int submit() {
    http.queue("/jobs",
               {
                   .status = 200,
                   .body = R"({"id":"synthetic-job","backend":"ibm_test"})",
               },
               true);
    return IBM_QDMI_device_job_submit(job);
  }
  void queueStatus(const std::string& status, bool includeParams = false) {
    nlohmann::json jobData{
        {"id", "synthetic-job"},
        {"backend", "ibm_test"},
        {"state", {{"status", status}}},
    };
    if (includeParams) {
      jobData["program"] = {{"id", "sampler"}};
      jobData["params"] = {
          {"version", 2},
          {"support_qiskit", false},
          {
              "pubs",
              nlohmann::json::array({
                  nlohmann::json::array(
                      {MULTI_REGISTER_MEASUREMENT.data(), nullptr, 3}),
              }),
          },
      };
    }
    http.queue(includeParams ? "/synthetic-job"
                             : "/synthetic-job?exclude_params=true",
               {.status = 200, .body = jobData.dump()});
  }
};

TEST_F(DeviceJobMockTest, QpyBinaryProgramsProbeAndReplaceAtomically) {
  std::ifstream file(std::string(IBM_QDMI_QPY_FIXTURES) + "/native.qpy",
                     std::ios::binary);
  const std::string program{std::istreambuf_iterator<char>(file), {}};
  ASSERT_FALSE(program.empty());
  EXPECT_EQ(IBM_QDMI_device_job_set_programs(job, QDMI_PROGRAM_FORMAT_QPY, 2,
                                             nullptr, nullptr),
            QDMI_SUCCESS);
  ASSERT_EQ(
      setProgram(job, QDMI_PROGRAM_FORMAT_QPY, program.size(), program.data()),
      QDMI_SUCCESS);
  std::size_t size = 0;
  ASSERT_EQ(IBM_QDMI_device_job_get_program(job, 0, 0, nullptr, &size),
            QDMI_SUCCESS);
  ASSERT_EQ(size, program.size());
  std::string copied(size, '\0');
  EXPECT_EQ(
      IBM_QDMI_device_job_get_program(job, 0, size - 1, copied.data(), nullptr),
      QDMI_ERROR_INVALIDARGUMENT);
  ASSERT_EQ(
      IBM_QDMI_device_job_get_program(job, 0, size, copied.data(), nullptr),
      QDMI_SUCCESS);
  EXPECT_EQ(copied, program);
  const std::array<std::size_t, 2> sizes{program.size(), 3};
  const std::array<const void*, 2> programs{program.data(), "bad"};
  EXPECT_EQ(IBM_QDMI_device_job_set_programs(job, QDMI_PROGRAM_FORMAT_QPY, 2,
                                             sizes.data(), programs.data()),
            QDMI_ERROR_INVALIDARGUMENT);
  copied.assign(size, '\0');
  ASSERT_EQ(
      IBM_QDMI_device_job_get_program(job, 0, size, copied.data(), nullptr),
      QDMI_SUCCESS);
  EXPECT_EQ(copied, program);
}

TEST_F(DeviceJobMockTest, LifecycleResultsAndRetrievalPreserveRegisterOrder) {
  ASSERT_NO_FATAL_FAILURE(configure());
  ASSERT_EQ(submit(), QDMI_SUCCESS);
  EXPECT_EQ(IBM_QDMI_device_job_submit(job), QDMI_ERROR_BADSTATE);
  queueStatus("Completed");
  EXPECT_EQ(IBM_QDMI_device_job_wait(job, 1), QDMI_SUCCESS);
  http.queue("/results", {
                             .status = 200,
                             .body = R"({"results":[{"data":{
      "z":{"num_bits":2,"samples":["0x1","0x0","0x1"]},
      "a":{"num_bits":1,"samples":["0x1","0x0","0x1"]}}}]})",
                         });
  std::size_t required = 0;
  EXPECT_EQ(IBM_QDMI_device_job_get_results(job, 0, QDMI_JOB_RESULT_SHOTS, 0,
                                            nullptr, &required),
            QDMI_SUCCESS);
  EXPECT_EQ(required, 12);
  std::array<char, 32> text{};
  EXPECT_EQ(IBM_QDMI_device_job_get_results(job, 0, QDMI_JOB_RESULT_SHOTS, 1,
                                            text.data(), nullptr),
            QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(IBM_QDMI_device_job_get_results(job, 0, QDMI_JOB_RESULT_SHOTS,
                                            text.size(), text.data(), nullptr),
            QDMI_SUCCESS);
  EXPECT_STREQ(text.data(), "101,000,101");
  EXPECT_EQ(IBM_QDMI_device_job_get_results(job, 0, QDMI_JOB_RESULT_HIST_KEYS,
                                            text.size(), text.data(), nullptr),
            QDMI_SUCCESS);
  EXPECT_STREQ(text.data(), "000,101");
  std::array<std::size_t, 2> counts{};
  EXPECT_EQ(IBM_QDMI_device_job_get_results(job, 0, QDMI_JOB_RESULT_HIST_VALUES,
                                            sizeof(counts), counts.data(),
                                            nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(counts, (std::array<std::size_t, 2>{1, 2}));
  EXPECT_EQ(IBM_QDMI_device_job_get_results(
                job, 0, QDMI_JOB_RESULT_STATEVECTOR_DENSE, 0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(std::ranges::count_if(http.requests(),
                                  [](const auto& request) {
                                    return request.url.ends_with("/results");
                                  }),
            1);
  const auto submitted = nlohmann::json::parse(http.requests()[3].body);
  EXPECT_EQ(submitted["cost"], 60);
  EXPECT_EQ(
      submitted["params"]["pubs"][0],
      nlohmann::json::array({MULTI_REGISTER_MEASUREMENT.data(), nullptr, 3}));
  queueStatus("Completed", true);
  IBM_QDMI_Device_Job retrieved = nullptr;
  ASSERT_EQ(IBM_QDMI_device_session_retrieve_device_job_by_id(
                session, "synthetic-job", &retrieved),
            QDMI_SUCCESS);
  jobs.push_back(retrieved);
  EXPECT_EQ(IBM_QDMI_device_job_submit(retrieved), QDMI_ERROR_BADSTATE);
}

TEST_F(DeviceJobMockTest, JobRetainsSessionAndFreeNeverCancels) {
  ASSERT_NO_FATAL_FAILURE(configure());
  IBM_QDMI_device_session_free(session);
  EXPECT_EQ(IBM_QDMI_device_session_init(session), QDMI_ERROR_INVALIDARGUMENT);
  ASSERT_EQ(submit(), QDMI_SUCCESS);
  queueStatus("Completed");
  EXPECT_EQ(IBM_QDMI_device_job_wait(job, 1), QDMI_SUCCESS);
  EXPECT_EQ(IBM_QDMI_device_finalize(), QDMI_ERROR_FATAL);
  IBM_QDMI_device_job_free(job);
  EXPECT_EQ(IBM_QDMI_device_job_submit(job), QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_FALSE(std::ranges::any_of(http.requests(), [](const auto& request) {
    return request.url.ends_with("/cancel");
  }));
}

TEST_F(DeviceJobMockTest, ParameterAndPropertyContracts) {
  EXPECT_EQ(IBM_QDMI_device_job_submit(job), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(IBM_QDMI_device_job_query_property(job, QDMI_DEVICE_JOB_PROPERTY_ID,
                                               0, nullptr, nullptr),
            QDMI_ERROR_BADSTATE);
  const std::size_t one = 1;
  for (const auto parameter : {
           IBM_QDMI_DEVICE_JOB_PARAMETER_MAX_EXECUTION_TIME,
           IBM_QDMI_DEVICE_JOB_PARAMETER_DYNAMICAL_DECOUPLING,
       }) {
    EXPECT_EQ(IBM_QDMI_device_job_set_parameter(job, parameter, 0, &one),
              QDMI_ERROR_INVALIDARGUMENT);
    EXPECT_EQ(IBM_QDMI_device_job_set_parameter(job, parameter, 0, nullptr),
              QDMI_SUCCESS);
  }
  EXPECT_EQ(IBM_QDMI_device_job_set_parameter(
                job, QDMI_DEVICE_JOB_PARAMETER_CUSTOM3, 0, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
  for (const std::uint64_t seconds : {0U, 10801U}) {
    EXPECT_EQ(IBM_QDMI_device_job_set_parameter(
                  job, IBM_QDMI_DEVICE_JOB_PARAMETER_MAX_EXECUTION_TIME,
                  sizeof(seconds), &seconds),
              QDMI_ERROR_INVALIDARGUMENT);
  }
  const std::uint64_t seconds = 42;
  EXPECT_EQ(
      IBM_QDMI_device_job_set_parameter(
          job, IBM_QDMI_DEVICE_JOB_PARAMETER_MAX_EXECUTION_TIME, 1, &seconds),
      QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(IBM_QDMI_device_job_set_parameter(
                job, IBM_QDMI_DEVICE_JOB_PARAMETER_MAX_EXECUTION_TIME,
                sizeof(seconds), &seconds),
            QDMI_SUCCESS);
  const std::size_t zero = 0;
  EXPECT_EQ(IBM_QDMI_device_job_set_parameter(
                job, QDMI_DEVICE_JOB_PARAMETER_SHOTSNUM, sizeof(zero), &zero),
            QDMI_ERROR_INVALIDARGUMENT);
  const auto unsupported = QDMI_PROGRAM_FORMAT_QASM2;
  EXPECT_EQ(
      IBM_QDMI_device_job_set_programs(job, unsupported, 1, nullptr, nullptr),
      QDMI_ERROR_NOTSUPPORTED);
  ASSERT_NO_FATAL_FAILURE(configure());
  ASSERT_EQ(submit(), QDMI_SUCCESS);
  EXPECT_EQ(nlohmann::json::parse(http.requests().back().body)["cost"], 42);
  std::array<char, 32> id{};
  EXPECT_EQ(IBM_QDMI_device_job_query_property(job, QDMI_DEVICE_JOB_PROPERTY_ID,
                                               id.size(), id.data(), nullptr),
            QDMI_SUCCESS);
  EXPECT_STREQ(id.data(), "synthetic-job");
  EXPECT_EQ(IBM_QDMI_device_job_query_property(
                job, QDMI_DEVICE_JOB_PROPERTY_CUSTOM1, 0, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
}

TEST_F(DeviceJobMockTest, WaitAdvancesClockWithoutImplicitCancellation) {
  ASSERT_NO_FATAL_FAILURE(configure());
  EXPECT_EQ(IBM_QDMI_device_job_wait(job, 1), QDMI_ERROR_BADSTATE);
  ASSERT_EQ(submit(), QDMI_SUCCESS);
  queueStatus("Queued");
  const auto started = http.now();
  EXPECT_EQ(IBM_QDMI_device_job_wait(job, 1), QDMI_ERROR_TIMEOUT);
  EXPECT_EQ(http.now() - started, std::chrono::seconds{1});
  EXPECT_FALSE(std::ranges::any_of(http.requests(), [](const auto& request) {
    return request.url.ends_with("/cancel");
  }));
  http.queue("/cancel", {.status = 204, .body = ""}, true);
  EXPECT_EQ(IBM_QDMI_device_job_cancel(job), QDMI_SUCCESS);
  EXPECT_EQ(IBM_QDMI_device_job_wait(job, 1), QDMI_SUCCESS);
  EXPECT_EQ(IBM_QDMI_device_job_get_results(job, 0, QDMI_JOB_RESULT_SHOTS, 0,
                                            nullptr, nullptr),
            QDMI_ERROR_BADSTATE);
}

TEST_F(DeviceJobMockTest, FailedJobHasFixedDiagnostic) {
  ASSERT_NO_FATAL_FAILURE(configure());
  ASSERT_EQ(submit(), QDMI_SUCCESS);
  queueStatus("Failed");
  EXPECT_EQ(IBM_QDMI_device_job_wait(job, 1), QDMI_SUCCESS);
  EXPECT_EQ(IBM_QDMI_device_last_diagnostic(), IBM_QDMI_DIAGNOSTIC_NONE);
  QDMI_Job_Status status = QDMI_JOB_STATUS_CREATED;
  EXPECT_EQ(IBM_QDMI_device_job_check(job, &status), QDMI_SUCCESS);
  EXPECT_EQ(status, QDMI_JOB_STATUS_FAILED);
  EXPECT_EQ(IBM_QDMI_device_job_get_results(job, 0, QDMI_JOB_RESULT_SHOTS, 0,
                                            nullptr, nullptr),
            QDMI_ERROR_BADSTATE);
  EXPECT_EQ(IBM_QDMI_device_last_diagnostic(), IBM_QDMI_DIAGNOSTIC_JOB_FAILED);
}

TEST_F(DeviceJobMockTest, SubmissionFailureAndTimeoutNeverRetry) {
  ASSERT_NO_FATAL_FAILURE(configure());
  http.queue("/jobs", {.status = 0, .body = "", .timedOut = true}, true);
  const auto before = http.requests().size();
  EXPECT_EQ(IBM_QDMI_device_job_submit(job), QDMI_ERROR_TIMEOUT);
  EXPECT_EQ(IBM_QDMI_device_job_submit(job), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(IBM_QDMI_device_job_wait(job, 1), QDMI_SUCCESS);
  EXPECT_EQ(http.requests().size(), before + 1);
}

TEST_F(DeviceTest, FaultyOperationSitesRespectBooleanAndIntegerFlags) {
  const auto original = data;
  for (const auto* kind : {"qubit", "gate"}) {
    for (const auto& flag : {
             nlohmann::json(0),
             nlohmann::json(false),
             nlohmann::json(1),
             nlohmann::json(true),
         }) {
      data = original;
      ASSERT_NO_FATAL_FAILURE(allocate(session));
      const nlohmann::json parameter = {
          {"name", "operational"},
          {"value", flag},
          {"unit", ""},
      };
      const bool qubit = std::string(kind) == "qubit";
      if (qubit) {
        data["properties"]["qubits"][0].push_back(parameter);
      } else {
        data["properties"]["gates"][0]["parameters"].push_back(parameter);
      }
      ASSERT_EQ(initialize(), QDMI_SUCCESS);
      const auto sites = handles<IBM_QDMI_Site>(QDMI_DEVICE_PROPERTY_SITES);
      const auto operations =
          handles<IBM_QDMI_Operation>(QDMI_DEVICE_PROPERTY_OPERATIONS);
      const bool enabled = flag == true || flag == 1;
      for (const auto property : {
               QDMI_OPERATION_PROPERTY_DURATION,
               QDMI_OPERATION_PROPERTY_FIDELITY,
           }) {
        EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                      session, operations[2], 2, sites.data(), 0, nullptr,
                      property, 0, nullptr, nullptr),
                  enabled ? QDMI_SUCCESS : QDMI_ERROR_NOTSUPPORTED);
      }
      EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                    session, operations[2], 0, nullptr, 0, nullptr,
                    QDMI_OPERATION_PROPERTY_SITES, 0, nullptr, nullptr),
                enabled ? QDMI_SUCCESS : QDMI_ERROR_NOTSUPPORTED);
      bool everywhere = false;
      EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                    session, operations[0], 0, nullptr, 0, nullptr,
                    QDMI_OPERATION_PROPERTY_ISAPPLICABLEEVERYWHERE,
                    sizeof(everywhere), &everywhere, nullptr),
                QDMI_SUCCESS);
      EXPECT_EQ(everywhere, !qubit || enabled);
      std::array<IBM_QDMI_Site, 2> supported{};
      std::size_t required = 0;
      EXPECT_EQ(IBM_QDMI_device_session_query_operation_property(
                    session, operations[0], 0, nullptr, 0, nullptr,
                    QDMI_OPERATION_PROPERTY_SITES, sizeof(supported),
                    static_cast<void*>(supported.data()), &required),
                QDMI_SUCCESS);
      EXPECT_EQ(required, (qubit && !enabled ? 1 : 2) * sizeof(IBM_QDMI_Site));
      EXPECT_EQ(supported[0], sites[qubit && !enabled ? 1 : 0]);
    }
  }
}

TEST_F(DeviceTest, RequestTimeoutRejectsInvalidUpdates) {
  const std::uint64_t maximum = 2147483647;
  ASSERT_EQ(IBM_QDMI_device_session_set_parameter(
                session, QDMI_DEVICE_SESSION_PARAMETER_REQUESTTIMEOUT,
                sizeof(maximum), &maximum),
            QDMI_SUCCESS);
  const auto overflow = maximum + 1;
  EXPECT_EQ(IBM_QDMI_device_session_set_parameter(
                session, QDMI_DEVICE_SESSION_PARAMETER_REQUESTTIMEOUT,
                sizeof(overflow), &overflow),
            QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(
      IBM_QDMI_device_session_set_parameter(
          session, QDMI_DEVICE_SESSION_PARAMETER_REQUESTTIMEOUT, 0, nullptr),
      QDMI_SUCCESS);
  ASSERT_EQ(initialize(), QDMI_SUCCESS);
  EXPECT_EQ(http.requests().front().timeout,
            std::chrono::milliseconds{2147483647});
  EXPECT_EQ(
      IBM_QDMI_device_session_set_parameter(
          session, QDMI_DEVICE_SESSION_PARAMETER_REQUESTTIMEOUT, 0, nullptr),
      QDMI_ERROR_BADSTATE);
}

TEST_F(DeviceJobMockTest, DynamicalDecouplingReplacesOptionsWithoutSubmission) {
  ASSERT_NO_FATAL_FAILURE(configure());
  const std::string initial =
      R"({"enable":true,"sequence_type":"XpXm","skip_reset_qubits":true})";
  const auto before = http.requests().size();
  for (const auto& options : {
           nlohmann::json::object(),
           nlohmann::json{{"enable", true}},
           nlohmann::json{{"enable", false}, {"sequence_type", "XY4"}},
       }) {
    IBM_QDMI_Device_Job next = nullptr;
    ASSERT_EQ(IBM_QDMI_device_session_create_device_job(session, &next),
              QDMI_SUCCESS);
    jobs.push_back(next);
    job = next;
    ASSERT_NO_FATAL_FAILURE(configure());
    EXPECT_EQ(IBM_QDMI_device_job_set_parameter(
                  job, IBM_QDMI_DEVICE_JOB_PARAMETER_DYNAMICAL_DECOUPLING,
                  initial.size() + 1, initial.c_str()),
              QDMI_SUCCESS);
    const auto encoded = options.dump();
    EXPECT_EQ(IBM_QDMI_device_job_set_parameter(
                  job, IBM_QDMI_DEVICE_JOB_PARAMETER_DYNAMICAL_DECOUPLING,
                  encoded.size() + 1, encoded.c_str()),
              QDMI_SUCCESS);
    EXPECT_EQ(IBM_QDMI_device_job_set_parameter(
                  job, IBM_QDMI_DEVICE_JOB_PARAMETER_DYNAMICAL_DECOUPLING, 0,
                  nullptr),
              QDMI_SUCCESS);
    ASSERT_EQ(submit(), QDMI_SUCCESS);
    EXPECT_EQ(IBM_QDMI_device_job_set_parameter(
                  job, IBM_QDMI_DEVICE_JOB_PARAMETER_DYNAMICAL_DECOUPLING,
                  encoded.size() + 1, encoded.c_str()),
              QDMI_ERROR_BADSTATE);
    EXPECT_EQ(IBM_QDMI_device_job_submit(job), QDMI_ERROR_BADSTATE);
    nlohmann::json expected = {
        {"enable", false},
        {"sequence_type", "XX"},
        {"extra_slack_distribution", "middle"},
        {"scheduling_method", "alap"},
        {"skip_reset_qubits", false},
    };
    expected.update(options);
    const auto payload = nlohmann::json::parse(http.requests().back().body);
    EXPECT_EQ(payload["params"]["options"]["dynamical_decoupling"], expected);
    EXPECT_EQ(
        payload["params"]["options"]["twirling"],
        (nlohmann::json{{"enable_gates", false}, {"enable_measure", false}}));
    EXPECT_EQ(payload["cost"], 60);
  }
  EXPECT_EQ(http.requests().size(), before + 3);
}

TEST_F(DeviceJobMockTest, InvalidDynamicalDecouplingPreservesLastValidOptions) {
  ASSERT_NO_FATAL_FAILURE(configure());
  const std::string options = R"({"enable":true,"sequence_type":"XY4"})";
  EXPECT_EQ(IBM_QDMI_device_job_set_parameter(
                job, IBM_QDMI_DEVICE_JOB_PARAMETER_DYNAMICAL_DECOUPLING,
                options.size() + 1, options.c_str()),
            QDMI_SUCCESS);
  const auto before = http.requests().size();
  for (const std::string invalid : {
           "{",
           "[]",
           "null",
           R"({"unknown":true})",
           R"({"enable":1})",
           R"({"sequence_type":"ZZ"})",
       }) {
    EXPECT_EQ(IBM_QDMI_device_job_set_parameter(
                  job, IBM_QDMI_DEVICE_JOB_PARAMETER_DYNAMICAL_DECOUPLING,
                  invalid.size() + 1, invalid.c_str()),
              QDMI_ERROR_INVALIDARGUMENT);
  }
  for (const auto size : {std::size_t{0}, options.size()}) {
    EXPECT_EQ(IBM_QDMI_device_job_set_parameter(
                  job, IBM_QDMI_DEVICE_JOB_PARAMETER_DYNAMICAL_DECOUPLING, size,
                  options.c_str()),
              QDMI_ERROR_INVALIDARGUMENT);
  }
  EXPECT_EQ(
      IBM_QDMI_device_job_set_parameter(
          job, IBM_QDMI_DEVICE_JOB_PARAMETER_DYNAMICAL_DECOUPLING, 6, "{}\0{}"),
      QDMI_ERROR_INVALIDARGUMENT);
  EXPECT_EQ(http.requests().size(), before);
  ASSERT_EQ(submit(), QDMI_SUCCESS);
  const auto sent = nlohmann::json::parse(
      http.requests().back().body)["params"]["options"]["dynamical_decoupling"];
  EXPECT_EQ(sent["enable"], true);
  EXPECT_EQ(sent["sequence_type"], "XY4");
}
} // namespace

TEST_F(DeviceJobMockTest, ExecutorPreservesPayloadResultsAndRetrieval) {
  const auto format = IBM_QDMI_PROGRAM_FORMAT_EXECUTOR;
  const std::string params = R"({"schema_version":"v2.0","quantum_program":{
    "shots":3,"circuits":{},"items":[{"item_type":"circuit"},{"item_type":"samplex"}]},
    "options":{"rep_delay":0.001}})";
  ASSERT_EQ(setProgram(job, format, params.size() + 1, params.c_str()),
            QDMI_SUCCESS);
  std::size_t shots = 0;
  ASSERT_EQ(
      IBM_QDMI_device_job_query_property(job, QDMI_DEVICE_JOB_PROPERTY_SHOTSNUM,
                                         sizeof(shots), &shots, nullptr),
      QDMI_SUCCESS);
  EXPECT_EQ(shots, 3);
  EXPECT_EQ(IBM_QDMI_device_job_set_parameter(
                job, QDMI_DEVICE_JOB_PARAMETER_SHOTSNUM, 0, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(
      IBM_QDMI_device_job_set_parameter(
          job, IBM_QDMI_DEVICE_JOB_PARAMETER_DYNAMICAL_DECOUPLING, 0, nullptr),
      QDMI_ERROR_NOTSUPPORTED);
  ASSERT_EQ(submit(), QDMI_SUCCESS);
  const auto submitted = nlohmann::json::parse(http.requests().back().body);
  EXPECT_EQ(submitted["program_id"], "executor");
  EXPECT_EQ(submitted["params"], nlohmann::json::parse(params));
  EXPECT_EQ(submitted["cost"], 60);
  EXPECT_EQ(IBM_QDMI_device_job_submit(job), QDMI_ERROR_BADSTATE);
  queueStatus("Completed");
  ASSERT_EQ(IBM_QDMI_device_job_wait(job, 1), QDMI_SUCCESS);
  const auto output =
      nlohmann::json::parse(R"({"schema_version":"v2.0","data":[
    {"results":{"meas":{"shape":[2,3,1],"data":"synthetic"},
    "measurement_flips.meas":{"shape":[2,1,1],"data":"corrections"}}}],
    "metadata":{"chunk_timing":[]}})");
  http.queue("/results", {.status = 200, .body = output.dump()});
  std::size_t required = 0;
  ASSERT_EQ(IBM_QDMI_device_job_get_results(
                job, 0, IBM_QDMI_JOB_RESULT_EXECUTOR, 0, nullptr, &required),
            QDMI_SUCCESS);
  const auto requests = http.requests().size();
  std::vector<char> buffer(required);
  EXPECT_EQ(
      IBM_QDMI_device_job_get_results(job, 0, IBM_QDMI_JOB_RESULT_EXECUTOR,
                                      required - 1, buffer.data(), nullptr),
      QDMI_ERROR_INVALIDARGUMENT);
  ASSERT_EQ(IBM_QDMI_device_job_get_results(job, 0,
                                            IBM_QDMI_JOB_RESULT_EXECUTOR,
                                            required, buffer.data(), nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(nlohmann::json::parse(buffer.data()), output);
  EXPECT_EQ(IBM_QDMI_device_job_get_results(job, 0, QDMI_JOB_RESULT_SHOTS, 0,
                                            nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(http.requests().size(), requests);

  http.queue("/synthetic-job", {
                                   .status = 200,
                                   .body =
                                       nlohmann::json{
                                           {"id", "synthetic-job"},
                                           {"backend", "ibm_test"},
                                           {"program", {{"id", "executor"}}},
                                           {"params", params},
                                           {"state", {{"status", "Completed"}}},
                                       }
                                           .dump(),
                               });
  IBM_QDMI_Device_Job retrieved = nullptr;
  ASSERT_EQ(IBM_QDMI_device_session_retrieve_device_job_by_id(
                session, "synthetic-job", &retrieved),
            QDMI_SUCCESS);
  jobs.push_back(retrieved);
  QDMI_Program_Format retrievedFormat{};
  EXPECT_EQ(IBM_QDMI_device_job_query_property(
                retrieved, QDMI_DEVICE_JOB_PROPERTY_PROGRAMFORMAT,
                sizeof(retrievedFormat), &retrievedFormat, nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(retrievedFormat, format);
  http.queue("/results",
             {.status = 200, .body = nlohmann::json(output.dump()).dump()});
  ASSERT_EQ(IBM_QDMI_device_job_get_results(retrieved, 0,
                                            IBM_QDMI_JOB_RESULT_EXECUTOR,
                                            required, buffer.data(), nullptr),
            QDMI_SUCCESS);
  EXPECT_EQ(nlohmann::json::parse(buffer.data()), output);
}

TEST_F(DeviceJobMockTest, ExecutorRejectsInvalidInputsWithoutSubmission) {
  const auto format = IBM_QDMI_PROGRAM_FORMAT_EXECUTOR;
  const auto before = http.requests().size();
  for (
      const auto* params : {
          "not json",
          "[]",
          "{}",
          R"({"schema_version":"v2.0","quantum_program":{"shots":-1,"circuits":{},"items":[{}]}})",
          R"({"schema_version":"v2.0","quantum_program":{"shots":3,"circuits":{},"items":[]}})",
      }) {
    const std::string text = params;
    EXPECT_EQ(setProgram(job, format, text.size() + 1, text.c_str()),
              QDMI_ERROR_INVALIDARGUMENT);
  }
  const std::string version = R"({"schema_version":"v9.0"})";
  EXPECT_EQ(setProgram(job, format, version.size() + 1, version.c_str()),
            QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(IBM_QDMI_device_job_submit(job), QDMI_ERROR_BADSTATE);
  EXPECT_EQ(http.requests().size(), before);
}

TEST_F(DeviceJobMockTest, ExecutorCannotDiscardConfiguredSamplerOptions) {
  const std::size_t shots = 4;
  ASSERT_EQ(IBM_QDMI_device_job_set_parameter(
                job, QDMI_DEVICE_JOB_PARAMETER_SHOTSNUM, sizeof(shots), &shots),
            QDMI_SUCCESS);
  const auto format = IBM_QDMI_PROGRAM_FORMAT_EXECUTOR;
  EXPECT_EQ(IBM_QDMI_device_job_set_programs(job, format, 1, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
  EXPECT_EQ(IBM_QDMI_device_job_get_results(
                job, 0, IBM_QDMI_JOB_RESULT_EXECUTOR, 0, nullptr, nullptr),
            QDMI_ERROR_OUTOFRANGE);
}

TEST_F(DeviceJobMockTest, InvalidQasmReplacementPreservesSubmission) {
  const auto format = QDMI_PROGRAM_FORMAT_QASM3;
  EXPECT_EQ(IBM_QDMI_device_job_set_programs(
                job, IBM_QDMI_PROGRAM_FORMAT_EXECUTOR, 2, nullptr, nullptr),
            QDMI_ERROR_NOTSUPPORTED);
  const std::array sizes{
      MULTI_REGISTER_MEASUREMENT.size(),
      SINGLE_BIT_MEASUREMENT.size(),
  };
  const std::array<const void*, 2> programs{
      MULTI_REGISTER_MEASUREMENT.data(),
      SINGLE_BIT_MEASUREMENT.data(),
  };
  ASSERT_EQ(IBM_QDMI_device_job_set_programs(job, format, programs.size(),
                                             sizes.data(), programs.data()),
            QDMI_SUCCESS);

  constexpr auto invalid = std::to_array("invalid");
  const std::array invalidSizes{
      MULTI_REGISTER_MEASUREMENT.size(),
      invalid.size(),
  };
  const std::array<const void*, 2> invalidPrograms{
      MULTI_REGISTER_MEASUREMENT.data(),
      invalid.data(),
  };
  EXPECT_EQ(IBM_QDMI_device_job_set_programs(
                job, format, invalidPrograms.size(), invalidSizes.data(),
                invalidPrograms.data()),
            QDMI_ERROR_INVALIDARGUMENT);
  ASSERT_EQ(IBM_QDMI_device_job_set_programs(
                job, IBM_QDMI_PROGRAM_FORMAT_EXECUTOR, 1, nullptr, nullptr),
            QDMI_SUCCESS);

  ASSERT_EQ(submit(), QDMI_SUCCESS);
  const auto submitted = nlohmann::json::parse(http.requests().back().body);
  const auto& pubs = submitted.at("params").at("pubs");
  ASSERT_EQ(pubs.size(), programs.size());
  EXPECT_EQ(pubs.at(0).at(0), MULTI_REGISTER_MEASUREMENT.data());
  EXPECT_EQ(pubs.at(1).at(0), SINGLE_BIT_MEASUREMENT.data());
  EXPECT_EQ(IBM_QDMI_device_job_set_programs(job, format, 1, nullptr, nullptr),
            QDMI_ERROR_BADSTATE);
}
