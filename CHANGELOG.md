<!-- Entries in each category are sorted by merge time, with the latest PRs appearing first. -->

# Changelog

All notable changes to this project will be documented in this file.

The format is based on a mixture of [Keep a Changelog] and [Common Changelog].
This project adheres to [Semantic Versioning], with the exception that minor
releases may include breaking changes.

## [Unreleased]

### Added

- ✨ Connect to IBM Quantum System through native QDMI, Qiskit and PennyLane
  with S3 storage and offline simulator checks ([#153], [#154], [#155], [#156],
  [#157]) ([**@marcelwa**])

## [1.2.0] - 2026-12-22

### Added

- 📦 Add the `cudaq` extra for CUDA-Q and the `mqt-core` extra for direct QDMI
  access ([#176]) ([**@burgholzer**])
- ✨ Support PennyLane 2 alongside PennyLane Classic ([#168])
  ([**@burgholzer**])
- ✨ Expose typed aliases for custom QDMI values in Python. Use `open_device`
  and `job_parameters` to configure sessions and jobs. Pass `max_execution_time`
  and `dynamical_decoupling` directly in Qiskit ([#151]) ([**@marcelwa**])
- 📦 Ship installable C++ archives for Linux, macOS, and Windows with GitHub
  Releases ([#138]) ([**@marcelwa**], [**@denialhaag**])
- ✨ Report full connectivity and operation applicability through standard QDMI
  properties ([#148]) ([**@burgholzer**])
- 🧪 Run the shared QDMI device conformance tests with an offline fixture
  ([#84]) ([**@marcelwa**], [**@burgholzer**])
- ✨ Expose native delays and femtosecond calibration through QDMI. The Qiskit
  target supplies timing for Executor Sampler and Estimator dynamical
  decoupling. Submit scheduled circuits with literal delays through
  `backend.run()` ([#117], [#125]) ([**@marcelwa**], [**@burgholzer**])
- ✨ Expose IBM Runtime's client-side Sampler and Estimator through the native
  Executor path ([#107]) ([**@marcelwa**])

### Changed

- 💥 Use `IBMDevice("ibm.berlin", wires=2)` or
  `qp.device("ibm.berlin", wires=2)` in place of `IBMBerlinDevice`. The same
  applies to Aachen. Pass wire labels or counts with `wires=` ([#176])
  ([**@burgholzer**])
- 💥 Reject conflicting device IDs and session settings when reusing an open
  device in Qiskit or PennyLane. Pass only `device=` to keep its settings
  ([#176]) ([**@burgholzer**])
- 💥 Select the backend with the standard QDMI `BACKEND` session parameter
  instead of the custom selector ([#152]) ([**@marcelwa**], [**@burgholzer**])
- 💥 In PennyLane, pass `max_execution_time` and `dynamical_decoupling` in place
  of the raw `job_parameters` mapping ([#151]) ([**@marcelwa**])
- ♻️ Return zero for unwritten OpenQASM output bits in the local mock with MQT
  Core 4.3 ([#151]) ([**@marcelwa**])
- 💥 Set HTTP request timeouts in milliseconds. Use
  `QDMI_DEVICE_SESSION_PARAMETER_REQUESTTIMEOUT` with a `uint64_t` in C or
  `request_timeout_ms` in Python ([#150]) ([**@burgholzer**])
- ⬆️ Require MQT Core 4.3.0 or later for the Python integrations ([#142])
  ([**@burgholzer**])
- 💥 Replace operation `CUSTOM2` with `QDMI_OPERATION_PROPERTY_PARAMETERDOMAIN`
  for fractional RZZ angles ([#142]) ([**@burgholzer**])
- ⬆️ Update [munich-quantum-toolkit/workflows] to `v3.1.1` ([#139], [#177])
  ([**@denialhaag**])
- ⬆️ Support Qiskit IBM Runtime 0.50, 0.51, and 0.52 with the `executor` and
  `mock` extras. Local execution validates bound circuits against the selected
  device and reports unsupported Executor options ([#126]) ([**@burgholzer**])
- ⚡ Reduce submission overhead for scheduled Executor circuits and skip
  downloading program inputs when polling job status. Local sampling decodes
  each distinct outcome once across repeated shots ([#126]) ([**@burgholzer**])
- ⬆️ Require CMake 3.28 or newer for source builds ([#128])
  ([**@denialhaag**])

### Fixed

- 🐛 Report the IBM sample period to the MQT Core compiler ([#186])
  ([**@burgholzer**])
- 🐛 Reject custom execution caps and nondefault simulator options in the Python
  Executor adapter ([#117]) ([**@burgholzer**])

## [1.1.1] - 2026-11-15

### Changed

- ⬆️ Update MQT Core to 4.2.1 ([#113]) ([**@marcelwa**], [**@burgholzer**])
- ⬆️ Require Python 3.11.5 or newer ([#113]) ([**@burgholzer**])

## [1.1.0] - 2026-11-10

### Added

- ✨ Advertise conditional payload capabilities through device `CUSTOM3` when
  the backend supports `if_else` ([#94]) ([**@burgholzer**])
- ✨ Expose fractional RZZ angle bounds through an experimental QDMI operation
  property consumed by MQT Core ([#94]) ([**@burgholzer**])
- ✨ Run official Runtime fake backends through native QDMI without IBM Cloud
  access using `IBMBackend(backend_name="fake_manila")` and `ibm-qdmi[mock]`
  ([#72]) ([**@marcelwa**], [**@burgholzer**])
- ✨ Support binary QPY 17 submission and retrieval ([#71]) ([**@marcelwa**],
  [**@burgholzer**])
- ✨ Support measurement-based `if_else` conditions through QPY and OpenQASM 3
  ([#71]) ([**@marcelwa**], [**@burgholzer**])

### Changed

- ⬆️ Update MQT Core to 4.2.0 ([#108]) ([**@denialhaag**])
- ♻️ Use MQSC Orchestrator for Slurm deployment and monitoring, and remove
  duplicated offloading code and application examples ([#92], [#108])
  ([**@burgholzer**], [**@denialhaag**])
- ♻️ Parse mock OpenQASM with MQT Core and require initialized classical outputs
  ([#102]) ([**@burgholzer**])
- ⚡ Run metadata CI in parallel with offline checks using a lightweight test
  environment ([#101]) ([**@burgholzer**])
- ⬆️ Support Qiskit IBM Runtime 0.50 and 0.51 for Executor encoding and result
  decoding ([#98]) ([**@burgholzer**])
- 💥 Report non-finite circuit parameters as MQT Core `TranslationError`
  exceptions ([#94]) ([**@burgholzer**])
- ♻️ Use MQT Core for PennyLane compilation and result decoding ([#94])
  ([**@burgholzer**])
- ♻️ Prefer MQT Core's QPY serializer for Qiskit circuits ([#71])
  ([**@marcelwa**], [**@burgholzer**])
- ♻️ Limit native OpenQASM parsing to classical result layout extraction ([#71])
  ([**@burgholzer**])
- 🧪 Use MQT Core's decision-diagram simulator for offline execution tests
  ([#71]) ([**@burgholzer**])
- ♻️ Simplify native dependency setup with CPR 1.15.1 and GoogleTest 1.18.0
  ([#92]) ([**@burgholzer**])
- 📝 Consolidate usage and development guidance and publish the native API
  directly with Doxygen ([#92]) ([**@burgholzer**])
- 🔧 Simplify package license metadata and configuration ([#92])
  ([**@burgholzer**])
- 👷 Run hardware checks independently on explicit requests after fresh offline
  validation ([#92]) ([**@burgholzer**])
- 👷 Run selected Python sessions for draft PRs and the full range when ready
  for review ([#92]) ([**@burgholzer**])
- 👷 Separate native coverage from Python test coverage uploads ([#92])
  ([**@burgholzer**])
- 👷 Use Clang 23 to lint whole changed files on PRs and all files on `main`
  ([#92]) ([**@burgholzer**])
- 👷 Use shared native CI workflows with MSVC on Windows and one check aggregate
  ([#92]) ([**@burgholzer**])
- 👷 Check IBM metadata automatically in trusted CI ([#92])
  ([**@burgholzer**])
- ⬆️ Update the Python certificate bundle to 2026.10.19 ([#82])
  ([**@marcelwa**])

### Fixed

- 🐛 Preserve authored OpenQASM gate definitions and includes when supplying
  missing ECR/RZZ definitions ([#94]) ([**@burgholzer**])
- 🐛 Reject explicit OpenQASM output qualifiers that the Runtime importer does
  not support ([#94]) ([**@burgholzer**])
- 🐛 Build Windows Debug binaries with embedded debug information ([#92])
  ([**@burgholzer**])
- 🐛 Use the PennyLane adapter without requiring Qiskit ([#92])
  ([**@burgholzer**])
- 🐛 Select OpenSSL 3 when building Linux wheels ([#92])
  ([**@burgholzer**])
- 🐛 Create the documentation output directory before running Doxygen ([#92])
  ([**@burgholzer**])
- 🐛 Reserve static TLS space for PySCF in chemistry tests ([#80])
  ([**@marcelwa**])

## [1.0.0] - 2026-10-14

### Added

- ✨ Add a QDMI Slurm guide and an offline cluster smoke test ([#62])
  ([**@flowerthrower**], [**@burgholzer**])

### Changed

- ⬆️ Update MQT Core to 4.1.1 with installed manifest discovery ([#66])
  ([**@marcelwa**], [**@denialhaag**])
- ⬆️ Update QDMI to 1.4.0 with native multi-program jobs, indexed results, and
  export control ([#66]) ([**@marcelwa**], [**@denialhaag**])
- 👷 Enable testing on Python 3.15 ([#63]) ([**@denialhaag**])

### Fixed

- 🐛 Select calibrated layouts for live quantum checks ([#66])
  ([**@marcelwa**])
- 🐛 Enforce Sampler execution limits and consistent QDMI credential precedence
  ([#66]) ([**@burgholzer**])

## [0.1.1] - 2026-10-06

### Changed

- 📝 Document installation from PyPI, keep source builds as an alternative, and
  list the supported wheel platforms ([#60]) ([**@marcelwa**])

### Fixed

- 🐛 Ship license texts for libcurl, cpr, nlohmann/json, and OpenSSL bundled in
  binary wheels, and declare them in the package license metadata ([#59])
  ([**@marcelwa**])

- 🐛 Use absolute links in the README so its logo and links render on PyPI
  ([#59]) ([**@marcelwa**])

## [0.1.0] - 2026-10-05

_This is the initial release of the IBM QDMI Device._

### Added

- 🎉 Initial release. See the [documentation] for features and usage
  ([**@marcelwa**])

<!-- PR links (sorted by PR number in descending order) -->

[#186]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/186
[#177]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/177
[#176]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/176
[#168]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/168
[#152]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/152
[#157]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/157
[#156]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/156
[#155]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/155
[#154]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/154
[#153]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/153
[#151]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/151
[#150]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/150
[#148]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/148
[#142]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/142
[#139]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/139
[#138]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/138
[#128]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/128
[#126]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/126
[#125]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/125
[#117]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/117
[#113]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/113
[#108]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/108
[#107]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/107
[#102]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/102
[#101]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/101
[#98]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/98
[#94]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/94
[#92]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/92
[#84]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/84
[#82]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/82
[#80]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/80
[#72]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/72
[#71]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/71
[#66]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/66
[#63]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/63
[#62]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/62
[#60]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/60
[#59]: https://github.com/munich-quantum-software/ibm-qdmi-device/pull/59

<!-- Version links -->

[unreleased]: https://github.com/munich-quantum-software/ibm-qdmi-device/compare/v1.2.0...HEAD
[1.2.0]: https://github.com/munich-quantum-software/ibm-qdmi-device/releases/tag/v1.2.0
[1.1.1]: https://github.com/munich-quantum-software/ibm-qdmi-device/releases/tag/v1.1.1
[1.1.0]: https://github.com/munich-quantum-software/ibm-qdmi-device/releases/tag/v1.1.0
[1.0.0]: https://github.com/munich-quantum-software/ibm-qdmi-device/releases/tag/v1.0.0
[0.1.1]: https://github.com/munich-quantum-software/ibm-qdmi-device/releases/tag/v0.1.1
[0.1.0]: https://github.com/munich-quantum-software/ibm-qdmi-device/releases/tag/v0.1.0

<!-- Contributor -->

[**@burgholzer**]: https://github.com/burgholzer
[**@denialhaag**]: https://github.com/denialhaag
[**@flowerthrower**]: https://github.com/flowerthrower
[**@marcelwa**]: https://github.com/marcelwa

<!-- General links -->

[Keep a Changelog]: https://keepachangelog.com/en/1.1.0/
[Common Changelog]: https://common-changelog.org/
[Semantic Versioning]: https://semver.org/spec/v2.0.0.html
[munich-quantum-toolkit/workflows]: https://github.com/munich-quantum-toolkit/workflows
[documentation]: https://ibm-qdmi-device.readthedocs.io/latest/
