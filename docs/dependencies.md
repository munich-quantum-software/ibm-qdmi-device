# Dependencies

Versions below follow
[CMake](https://github.com/munich-quantum-software/ibm-qdmi-device/blob/main/cmake/ExternalDependencies.cmake)
and
[pyproject.toml](https://github.com/munich-quantum-software/ibm-qdmi-device/blob/main/pyproject.toml).
`uv.lock` records the resolved Python environment. The `executor` and `mock`
extras support Qiskit IBM Runtime `>=0.50,<0.53`.

## Runtime dependencies

CPR, zlib-ng, nlohmann/json, and AWS Common Runtime are compiled into the device
library. curl is linked statically on Linux and Windows; macOS uses the system
library. QDMI supplies interface headers, including the generated IBM
declarations installed with the development package; no QDMI driver library is
linked into the device.

| Dependency        | Version                         | License                        | Purpose                        |
| :---------------- | :------------------------------ | :----------------------------- | :----------------------------- |
| [AWS CRT for C++] | 0.35.3                          | Apache-2.0                     | S3 query signing               |
| [QDMI]            | 1.4.1                           | Apache-2.0 WITH LLVM-exception | Device interface and headers   |
| [nlohmann/json]   | 3.12.0                          | MIT                            | JSON parsing and serialization |
| [CPR]             | 1.15.1                          | MIT                            | C++ HTTP client                |
| [curl]            | 8.23.0; system version on macOS | curl                           | HTTP transport                 |
| [zlib-ng]         | 2.3.3                           | Zlib                           | QPY compression                |
| [OpenSSL]         | ≥3; Linux                       | Apache-2.0                     | TLS                            |

Linux wheels bundle OpenSSL; native builds use the installed OpenSSL development
package. Windows uses Schannel and macOS uses system curl's TLS implementation.
Updating a bundled library requires rebuilding the wheel.

## Optional Python integrations

The base package requires Python 3.11.5 or later and has no Python runtime
dependencies. [Choose your SDK](index.md#choose-your-sdk) for installation
instructions and examples.

| Extra        | Dependencies                            | Purpose                                             |
| ------------ | --------------------------------------- | --------------------------------------------------- |
| `mqt-core`   | [MQT Core] 4.3                          | Open devices and submit QDMI jobs directly          |
| `qiskit`     | [MQT Core] with Qiskit                  | Run circuits and use Qiskit primitives              |
| `pennylane2` | [MQT Core] with PennyLane 2             | Run finite-shot QNodes                              |
| `pennylane`  | [MQT Core] with PennyLane Classic       | Run finite-shot QNodes                              |
| `cudaq`      | [MQT Core] with CUDA-Q                  | Sample kernels                                      |
| `executor`   | `qiskit` extra and [Qiskit IBM Runtime] | Executor encoding                                   |
| `mock`       | `executor` extra                        | Local simulation with official fake-device metadata |

## Build dependencies

Native builds require a C++20 compiler, CMake 3.28 or newer, and Git. Linux
builds also require OpenSSL development headers. Python packaging uses
`scikit-build-core`; building the documentation uses Sphinx and Doxygen. The
`build`, `test`, and `docs` dependency groups install tools for their respective
tasks. See [source installation](installation.md#building-from-source) and
[development](development.md) for commands.

[AWS CRT for C++]: https://github.com/awslabs/aws-crt-cpp
[CPR]: https://github.com/libcpr/cpr
[curl]: https://curl.se/
[MQT Core]: https://mqt.readthedocs.io/projects/core/latest/qdmi/index.html
[nlohmann/json]: https://github.com/nlohmann/json
[OpenSSL]: https://openssl-library.org/
[QDMI]: https://github.com/Munich-Quantum-Software-Stack/qdmi
[Qiskit IBM Runtime]: https://github.com/Qiskit/qiskit-ibm-runtime
[zlib-ng]: https://github.com/zlib-ng/zlib-ng
