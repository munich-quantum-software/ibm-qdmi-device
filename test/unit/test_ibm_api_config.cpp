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

#include "ibm_qdmi/constants.h"

#include "Auth.hpp"
#include "Http.hpp"
#include "Storage.hpp"

#include "gtest/gtest.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {
ibm::Configuration configuration() {
  return {
      .apiKey = "synthetic-key",
      .backend = "ibm_test",
      .crn = "crn:v1:bluemix:public:quantum-computing:us-east:a:instance::",
      .apiKeyConfigured = true,
      .backendConfigured = true,
      .crnConfigured = true,
  };
}
template <class Function> void expectFailure(Function&& function, int status) {
  try {
    std::forward<Function>(function)();
    FAIL() << "Expected a QDMI failure";
  } catch (const ibm::Failure& error) {
    EXPECT_EQ(error.status, status);
  }
}
} // namespace

TEST(Configuration, RegionsAndOverrides) {
  EXPECT_EQ(ibm::resolve(configuration()).baseUrl,
            "https://quantum.cloud.ibm.com/api");
  auto config = configuration();
  config.crn = "crn:v1:bluemix:public:quantum-computing:eu-de:a:instance::";
  EXPECT_EQ(ibm::resolve(config).baseUrl,
            "https://eu-de.quantum.cloud.ibm.com/api");
  config.baseUrl = "http://127.0.0.1:12345/api/";
  EXPECT_EQ(ibm::resolve(config).baseUrl, "http://127.0.0.1:12345/api");
  config.apiKey.clear();
  expectFailure([&] { (void)ibm::resolve(config); },
                QDMI_ERROR_PERMISSIONDENIED);
}
TEST(Configuration, QuantumSystemRequiresExplicitEndpointsAndStorage) {
  auto config = configuration();
  config.accessMode = "quantum-system";
  config.crn = "crn:v1:local:qsa_sim";
  expectFailure([&] { (void)ibm::resolve(config); },
                QDMI_ERROR_INVALIDARGUMENT);
  config.baseUrl = "http://127.0.0.1:8290";
  config.authUrl = "http://127.0.0.1:8290/identity/token";
  expectFailure([&] { (void)ibm::resolve(config); },
                QDMI_ERROR_INVALIDARGUMENT);
  config.accessMode = "unknown";
  expectFailure([&] { (void)ibm::resolve(config); },
                QDMI_ERROR_INVALIDARGUMENT);
}
TEST(Configuration, RejectsUnsafeEndpointsAndInvalidSelection) {
  for (const auto* url : {
           "http://example.com",
           "file:///tmp/test",
           "https://user:secret@example.com",
           "http://127.0.0.1.example.com",
           "https://example.com?token=secret",
       }) {
    EXPECT_FALSE(ibm::validEndpoint(url));
  }
  auto config = configuration();
  config.backend = "../jobs";
  expectFailure([&] { (void)ibm::resolve(config); },
                QDMI_ERROR_INVALIDARGUMENT);
  config = configuration();
  config.crn += "\r\nInjected: header";
  expectFailure([&] { (void)ibm::resolve(config); },
                QDMI_ERROR_INVALIDARGUMENT);
}

#ifdef _MSC_VER
#include <cstddef>
#include <memory>
#include <stdlib.h> // NOLINT(modernize-deprecated-headers) -- MSVC environment extensions
#endif

namespace {
class ScopedEnvVar {
public:
  ScopedEnvVar(const char* key, const char* value) : name(key) {
#ifdef _MSC_VER
    char* raw = nullptr;
    std::size_t size = 0;
    EXPECT_EQ(_dupenv_s(&raw, &size, key), 0);
    const std::unique_ptr<char, decltype(&std::free)> owned(raw, std::free);
    if (raw != nullptr) {
      previous = raw;
    }
#else
    if (const auto* old = std::getenv(key)) {
      previous = old;
    }
#endif
    assign(value);
  }
  ~ScopedEnvVar() { assign(previous ? previous->c_str() : nullptr); }
  ScopedEnvVar(const ScopedEnvVar&) = delete;
  ScopedEnvVar& operator=(const ScopedEnvVar&) = delete;

private:
  void assign(const char* value) const {
#ifdef _WIN32
    _putenv_s(name, value == nullptr ? "" : value);
#else
    if (value == nullptr) {
      unsetenv(name);
    } else {
      setenv(name, value, 1);
    }
#endif
  }
  const char* name;
  std::optional<std::string> previous;
};
class ConfigurationFileTest : public testing::Test {
protected:
  ScopedEnvVar key{"IBM_QUANTUM_API_KEY", "environment-key"};
  std::filesystem::path path =
      std::filesystem::path(testing::TempDir()) /
      ("ibm-qdmi-key-" +
       std::to_string(
           std::chrono::steady_clock::now().time_since_epoch().count()));
  void TearDown() override { std::filesystem::remove(path); }
  bool write(const std::string& text) {
    std::ofstream output(path, std::ios::binary);
    output << text;
    output.close();
    return output.good();
  }
  [[nodiscard]] ibm::Configuration config() const {
    auto value = configuration();
    value.apiKey.clear();
    value.apiKeyConfigured = false;
    value.authFile = path.string();
    return value;
  }
};
} // namespace

TEST(Configuration, EnvironmentDefaultsAndExplicitEmptyValues) {
  const ScopedEnvVar key{"IBM_QUANTUM_API_KEY", "environment-key"};
  const ScopedEnvVar backend{"IBM_QUANTUM_BACKEND", "ibm_test"};
  const ScopedEnvVar crn{
      "IBM_QUANTUM_INSTANCE_CRN",
      "crn:v1:bluemix:public:quantum-computing:us-east:a:instance::"};
  const auto resolved = ibm::resolve({});
  EXPECT_EQ(resolved.apiKey, "environment-key");
  EXPECT_EQ(resolved.backend, "ibm_test");
  EXPECT_EQ(resolved.crn, configuration().crn);
  auto explicitValues = configuration();
  EXPECT_EQ(ibm::resolve(explicitValues).apiKey, "synthetic-key");
  explicitValues.apiKey.clear();
  expectFailure([&] { (void)ibm::resolve(explicitValues); },
                QDMI_ERROR_PERMISSIONDENIED);
  explicitValues = configuration();
  explicitValues.backend.clear();
  expectFailure([&] { (void)ibm::resolve(explicitValues); },
                QDMI_ERROR_INVALIDARGUMENT);
  explicitValues = configuration();
  explicitValues.crn.clear();
  expectFailure([&] { (void)ibm::resolve(explicitValues); },
                QDMI_ERROR_INVALIDARGUMENT);
}

TEST_F(ConfigurationFileTest, QuantumSystemIgnoresCloudEnvironment) {
  const ScopedEnvVar backend{"IBM_QUANTUM_BACKEND", "cloud_backend"};
  const ScopedEnvVar crn{
      "IBM_QUANTUM_INSTANCE_CRN",
      "crn:v1:bluemix:public:quantum-computing:us-east:a:instance::",
  };
  write(R"({"endpoint":"http://127.0.0.1:9000","bucket":"synthetic",
            "region":"us-east-1","access_key":"synthetic-access",
            "secret_key":"synthetic-secret"})");
  auto system = configuration();
  system.accessMode = "quantum-system";
  system.baseUrl = "http://127.0.0.1:8290";
  system.authUrl = "http://127.0.0.1:8290/identity/token";
  system.storageFile = path.string();
  system.crn = "local-system";
  EXPECT_EQ(ibm::resolve(system).apiKey, "synthetic-key");

  auto missing = system;
  missing.apiKey.clear();
  missing.apiKeyConfigured = false;
  expectFailure([&] { (void)ibm::resolve(missing); },
                QDMI_ERROR_PERMISSIONDENIED);
  missing = system;
  missing.crn.clear();
  missing.crnConfigured = false;
  expectFailure([&] { (void)ibm::resolve(missing); },
                QDMI_ERROR_INVALIDARGUMENT);
  missing = std::move(system);
  missing.backend.clear();
  missing.backendConfigured = false;
  expectFailure([&] { (void)ibm::resolve(missing); },
                QDMI_ERROR_INVALIDARGUMENT);
}

TEST_F(ConfigurationFileTest, FilePrecedesEnvironmentAndAcceptsLineEndings) {
  for (const auto* ending : {"", "\n", "\r\n"}) {
    const std::string keyText = "synthetic-\xc3\xa4-key";
    ASSERT_TRUE(write(keyText + ending));
    EXPECT_EQ(ibm::resolve(config()).apiKey, keyText);
  }
}

TEST_F(ConfigurationFileTest, ExplicitTokenSkipsFileAccess) {
  auto value = configuration();
  value.authFile = path.string();
  ASSERT_FALSE(std::filesystem::exists(path));
  EXPECT_EQ(ibm::resolve(value).apiKey, "synthetic-key");
}

TEST_F(ConfigurationFileTest, LoadsAndNormalizesStorageConfiguration) {
  const auto read = [&] {
    return ibm::readStorageConfiguration(path.string());
  };
  expectFailure([&] { (void)read(); }, QDMI_ERROR_PERMISSIONDENIED);
  ASSERT_TRUE(write(R"({
    "endpoint": "http://127.0.0.1:9000/client//",
    "service_endpoint": "http://localhost:9000/service//",
    "bucket": "synthetic",
    "region": "us-east-1",
    "access_key": "synthetic-access",
    "secret_key": "synthetic-secret",
    "session_token": "synthetic-token"
  })"));
  const auto storage = read();
  EXPECT_EQ(storage.endpoint, "http://127.0.0.1:9000/client");
  EXPECT_EQ(storage.serviceEndpoint, "http://localhost:9000/service");
  EXPECT_EQ(storage.bucket, "synthetic");
  EXPECT_EQ(storage.region, "us-east-1");
  EXPECT_EQ(storage.accessKey, "synthetic-access");
  EXPECT_EQ(storage.secretKey, "synthetic-secret");
  EXPECT_EQ(storage.sessionToken, "synthetic-token");
}

TEST_F(ConfigurationFileTest, RejectsInvalidStorageDocuments) {
  for (const auto& text :
       std::vector<std::string>{"{", "[]", "{}", std::string(65537, ' ')}) {
    ASSERT_TRUE(write(text));
    expectFailure([&] { (void)ibm::readStorageConfiguration(path.string()); },
                  QDMI_ERROR_INVALIDARGUMENT);
  }
}

TEST_F(ConfigurationFileTest, RejectsMalformedFilesAndAllowsRecovery) {
  for (const auto& content : std::vector<std::string>{
           "",
           "\n",
           "key\n\n",
           "key\r",
           "ke\ny",
           "ke\ry",
           std::string("ke\0y", 4),
           "key\xff",
       }) {
    ASSERT_TRUE(write(content));
    expectFailure([&] { (void)ibm::resolve(config()); },
                  QDMI_ERROR_INVALIDARGUMENT);
    ASSERT_TRUE(write("recovered-key"));
    EXPECT_EQ(ibm::resolve(config()).apiKey, "recovered-key");
  }
}

TEST_F(ConfigurationFileTest, UnreadableFilesDoNotFallBackToEnvironment) {
  expectFailure([&] { (void)ibm::resolve(config()); },
                QDMI_ERROR_PERMISSIONDENIED);
  auto value = config();
  value.authFile = "";
  expectFailure([&] { (void)ibm::resolve(value); }, QDMI_ERROR_INVALIDARGUMENT);
}

TEST_F(ConfigurationFileTest, StorageConfigurationIsValidatedAndSnapshotted) {
  write(
      R"({"endpoint":"http://127.0.0.1:9000","bucket":"synthetic","region":"us-east-1","access_key":"synthetic","secret_key":"synthetic-secret"})");
  auto value = configuration();
  value.accessMode = "quantum-system";
  value.baseUrl = "http://127.0.0.1:8290";
  value.authUrl = value.baseUrl + "/identity/token";
  value.crn = "crn:v1:local:qsa_sim";
  value.storageFile = path.string();
  const auto resolved = ibm::resolve(value);
  ASSERT_TRUE(resolved.storage);
  EXPECT_EQ(resolved.storage->bucket, "synthetic");
  write("{}");
  EXPECT_EQ(resolved.storage->bucket, "synthetic");
  expectFailure([&] { (void)ibm::resolve(value); }, QDMI_ERROR_INVALIDARGUMENT);
  value.accessMode = "cloud";
  expectFailure([&] { (void)ibm::resolve(value); }, QDMI_ERROR_INVALIDARGUMENT);
}

TEST_F(ConfigurationFileTest, RejectsInvalidStorageEndpoints) {
  for (const auto* endpoint : {
           "http://127.0.0.1:9000?",
           "http://127.0.0.1:9000#",
           "http://example.org",
       }) {
    write(
        R"({"endpoint":")" + std::string(endpoint) +
        R"(","bucket":"synthetic","region":"us-east-1","access_key":"synthetic","secret_key":"synthetic-secret"})");
    expectFailure([&] { (void)ibm::readStorageConfiguration(path.string()); },
                  QDMI_ERROR_INVALIDARGUMENT);
  }
}

TEST(QuantumSystem, ExplicitStorageIgnoresAmbientAwsSelection) {
  const ScopedEnvVar profile{"AWS_PROFILE", "unavailable-synthetic-profile"};
  const ScopedEnvVar endpoint{"AWS_ENDPOINT_URL", "http://wrong.invalid"};
  const ScopedEnvVar serviceEndpoint{"AWS_ENDPOINT_URL_S3",
                                     "http://wrong.invalid"};
  const ScopedEnvVar region{"AWS_REGION", "wrong-region"};
  const ScopedEnvVar defaultRegion{"AWS_DEFAULT_REGION", "wrong-region"};
  const ScopedEnvVar fips{"AWS_USE_FIPS_ENDPOINT", "true"};
  const ScopedEnvVar dual{"AWS_USE_DUALSTACK_ENDPOINT", "true"};
  const ScopedEnvVar arn{"AWS_S3_USE_ARN_REGION", "true"};
  const ScopedEnvVar key{"AWS_ACCESS_KEY_ID", "wrong-access"};
  const ScopedEnvVar secret{"AWS_SECRET_ACCESS_KEY", "wrong-secret"};
  const ibm::StorageConfiguration config{
      .endpoint = "http://127.0.0.1:9000",
      .bucket = "synthetic",
      .region = "us-east-1",
      .accessKey = "synthetic-access",
      .secretKey = "synthetic-secret",
  };
  const auto url = ibm::storageUrl(config, "input_id.json");
  EXPECT_TRUE(
      url.starts_with("http://127.0.0.1:9000/synthetic/input_id.json?"));
  EXPECT_NE(url.find("synthetic-access%2F"), std::string::npos);
  EXPECT_NE(url.find("%2Fus-east-1%2Fs3%2Faws4_request"), std::string::npos);
  EXPECT_EQ(url.find("wrong-"), std::string::npos);
}

TEST(QuantumSystem, PreparesStorageSubmissionWithConsistentObjectKeys) {
  ibm::StorageConfiguration config{
      .endpoint = "http://127.0.0.1:9000/client",
      .bucket = "synthetic",
      .region = "us-east-1",
      .accessKey = "synthetic-access",
      .secretKey = "synthetic-secret",
      .serviceEndpoint = "http://localhost:9000/service",
  };
  const auto prepare = [&] { return ibm::prepareStorageSubmission(config); };
  const auto submission = prepare();
  ASSERT_FALSE(submission.id.empty());
  EXPECT_TRUE(submission.inputPut.starts_with(
      config.endpoint + "/synthetic/input_" + submission.id + ".json?"));
  EXPECT_NE(submission.inputPut.find("X-Amz-Signature="), std::string::npos);
  EXPECT_STREQ(submission.descriptors[0].first, "input");
  EXPECT_STREQ(submission.descriptors[1].first, "results");
  for (const auto& [kind, url] : submission.descriptors) {
    EXPECT_TRUE(url.starts_with(config.serviceEndpoint + "/synthetic/" + kind +
                                "_" + submission.id + ".json?"));
    EXPECT_NE(url.find("X-Amz-Signature="), std::string::npos);
  }
  for (const auto* path : {"a%2Fb", "%00", "%2E%2E", "%zz"}) {
    config.serviceEndpoint = std::string{"http://localhost:9000/"} + path;
    expectFailure(prepare, QDMI_ERROR_INVALIDARGUMENT);
  }
}
