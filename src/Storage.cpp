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

#include "Storage.hpp"

#include "Http.hpp"

#include <algorithm>
#include <array>
#include <aws/common/byte_buf.h>
#include <aws/common/uri.h>
#include <aws/crt/Allocator.h>
#include <aws/crt/Api.h>
#include <aws/crt/Types.h>
#include <aws/crt/UUID.h>
#include <aws/crt/auth/Credentials.h>
#include <aws/crt/auth/Sigv4Signing.h>
#include <aws/crt/http/HttpRequestResponse.h>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ibm_qdmi/constants.h>
#include <ios>
#include <memory>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <string>
#include <utility>

namespace ibm {
namespace {
namespace crt = Aws::Crt;
void require(bool condition) {
  if (!condition) {
    throw Failure{QDMI_ERROR_INVALIDARGUMENT};
  }
}
std::string field(const nlohmann::json& data, const char* name,
                  bool optional = false) {
  const auto it = data.find(name);
  if (optional && it == data.end()) {
    return {};
  }
  require(it != data.end() && it->is_string());
  const auto& result = it->get_ref<const std::string&>();
  require(!result.empty() && result.size() <= 8192 &&
          std::ranges::none_of(
              result, [](unsigned char ch) { return ch < 32 || ch == 127; }));
  return result;
}
} // namespace

StorageConfiguration readStorageConfiguration(const std::string& path) {
  require(!path.empty());
  const auto filename =
      std::filesystem::path{std::u8string{path.begin(), path.end()}};
  std::ifstream input(filename, std::ios::binary);
  if (!input) {
    throw Failure{QDMI_ERROR_PERMISSIONDENIED};
  }
  std::string contents(65537, '\0');
  input.read(contents.data(), static_cast<std::streamsize>(contents.size()));
  require(!input.bad() && input.gcount() <= 65536);
  contents.resize(static_cast<std::size_t>(input.gcount()));
  const auto data = nlohmann::json::parse(contents, nullptr, false);
  require(data.is_object());
  StorageConfiguration config{
      .endpoint = field(data, "endpoint"),
      .bucket = field(data, "bucket"),
      .region = field(data, "region"),
      .accessKey = field(data, "access_key"),
      .secretKey = field(data, "secret_key"),
      .sessionToken = field(data, "session_token", true),
      .serviceEndpoint = field(data, "service_endpoint", true),
  };
  const auto normalize = [](std::string& url) {
    while (url.ends_with('/')) {
      url.pop_back();
    }
    require(validEndpoint(url) && url.find_first_of("?#") == std::string::npos);
  };
  normalize(config.endpoint);
  if (!config.serviceEndpoint.empty()) {
    normalize(config.serviceEndpoint);
  }
  require(config.bucket.size() >= 3 && config.bucket.size() <= 63 &&
          std::isalnum(static_cast<unsigned char>(config.bucket.front())) !=
              0 &&
          std::isalnum(static_cast<unsigned char>(config.bucket.back())) != 0 &&
          config.bucket.find("..") == std::string::npos &&
          std::ranges::all_of(config.bucket, [](unsigned char ch) {
            return (ch >= 'a' && ch <= 'z') || std::isdigit(ch) != 0 ||
                   ch == '-' || ch == '.';
          }));
  require(std::ranges::all_of(config.region, [](unsigned char ch) {
    return std::isalnum(ch) != 0 || ch == '-';
  }));
  return config;
}
namespace {
crt::Allocator* signingAllocator() {
  // Only the runtime is shared. Signing uses no CRT worker threads.
  static const crt::ApiHandle RUNTIME;
  return crt::ApiAllocator();
}

struct Signer {
  crt::Auth::AwsSigningConfig signing{signingAllocator()};

  explicit Signer(const StorageConfiguration& config) {
    // Directory buckets require virtual-hosted addressing.
    if (config.bucket.ends_with("--x-s3")) {
      throw Failure{QDMI_ERROR_FATAL};
    }
    const auto credentials = std::make_shared<crt::Auth::Credentials>(
        crt::ByteCursorFromCString(config.accessKey.c_str()),
        crt::ByteCursorFromCString(config.secretKey.c_str()),
        crt::ByteCursorFromCString(config.sessionToken.c_str()), UINT64_MAX);
    if (!*credentials) {
      throw Failure{QDMI_ERROR_FATAL};
    }
    signing.SetCredentials(credentials);
    signing.SetRegion({config.region.data(), config.region.size()});
    signing.SetService("s3");
    signing.SetSignatureType(
        crt::Auth::SignatureType::HttpRequestViaQueryParams);
    signing.SetSignedBodyValue(
        crt::Auth::SignedBodyValue::UnsignedPayloadStr());
    signing.SetUseDoubleUriEncode(false);
    signing.SetShouldNormalizeUriPath(false);
    signing.SetExpirationInSeconds(86400);
  }

  std::string sign(const std::string& url, const char* method) const {
    const auto start = url.find("://");
    require(start != std::string::npos);
    const auto host = start + 3;
    const auto path = url.find('/', host);
    require(path != std::string::npos && path > host);
    // Reject escapes that would change the proxy route.
    if (url.find('%', path) != std::string::npos) {
      require(url.find("%00", path) == std::string::npos);
      const auto raw = crt::ByteCursorFromCString(url.c_str() + path);
      aws_byte_buf input{};
      input.allocator = crt::ApiAllocator();
      aws_byte_buf output = input;
      const bool decoded = aws_byte_buf_append_decoding_uri(&input, &raw) == 0;
      const auto bytes = aws_byte_cursor_from_buf(&input);
      const bool canonical =
          decoded &&
          aws_byte_buf_append_encoding_uri_path(&output, &bytes) == 0 &&
          aws_byte_cursor_eq_byte_buf(&raw, &output);
      aws_byte_buf_clean_up(&input);
      aws_byte_buf_clean_up(&output);
      require(canonical);
    }
    const auto request = std::make_shared<crt::Http::HttpRequest>();
    bool signedRequest = false;
    // Explicit credentials make the CRT signer complete synchronously.
    if (!*request || !request->SetMethod(crt::ByteCursorFromCString(method)) ||
        !request->SetPath(crt::ByteCursorFromCString(url.c_str() + path)) ||
        !request->AddHeader({
            .name = crt::ByteCursorFromCString("host"),
            .value =
                crt::ByteCursorFromStringView({url.data() + host, path - host}),
            .compression = {},
        }) ||
        !crt::Auth::Sigv4HttpRequestSigner{}.SignRequest(
            request, signing,
            [&](const auto&, int error) { signedRequest = error == 0; }) ||
        !signedRequest) {
      throw Failure{QDMI_ERROR_FATAL};
    }
    const auto result = request->GetPath();
    if (!result || result->len <= url.size() - path) {
      throw Failure{QDMI_ERROR_FATAL};
    }
    const auto value = crt::ByteCursorToStringView(*result);
    return url.substr(0, path).append(value.data(), value.size());
  }
};
} // namespace

std::string storageUrl(const StorageConfiguration& config,
                       const std::string& key) {
  return Signer(config).sign(config.endpoint + "/" + config.bucket + "/" + key,
                             "GET");
}

StorageSubmission prepareStorageSubmission(const StorageConfiguration& config) {
  const Signer signer(config);
  const crt::UUID uuid;
  if (!uuid) {
    throw Failure{QDMI_ERROR_FATAL};
  }
  const auto value = uuid.ToString();
  std::string id{value.data(), value.size()};
  const auto suffix = id + ".json";
  const auto input = "/" + config.bucket + "/input_" + suffix;
  const auto& service =
      config.serviceEndpoint.empty() ? config.endpoint : config.serviceEndpoint;
  return {
      .id = std::move(id),
      .inputPut = signer.sign(config.endpoint + input, "PUT"),
      .descriptors =
          std::array{
              std::pair{"input", signer.sign(service + input, "GET")},
              std::pair{"results", signer.sign(service + "/" + config.bucket +
                                                   "/results_" + suffix,
                                               "PUT")},
          },
  };
}
} // namespace ibm
