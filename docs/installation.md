# Installation

## Python package

The base package requires Python 3.11.5 or later. Choose
[Qiskit](qiskit.md#install), [PennyLane](pennylane.md#install), or
[CUDA-Q](cudaq.md#install) to check platform support and install your SDK, the
provider, and MQT Core 4.3 in one command.

For direct access to QDMI from Python, install the `mqt-core` extra.

```console
uv pip install "ibm-qdmi[mqt-core]"
```

If you only need the native library, headers, CMake files, and device catalogue,
install `ibm-qdmi` without extras.

To [simulate a backend locally](python_package.md#local-simulation), add `mock`
to your SDK extras. The mock already includes the Qiskit extra.

The `executor` extra adds `qiskit-ibm-runtime` for
[Executor programs](qiskit.md#optional-executor-primitive). See the
[dependency overview](dependencies.md) for native libraries and Python extras.

Prebuilt wheels are available for Linux (x86_64, aarch64; glibc 2.28 or newer),
macOS (arm64, 13 or newer), and Windows (x86_64, ARM64). On other platforms, the
installer builds the source distribution, which requires the
[build tools](#building-from-source).

## Check the installation

Run `ibm-qdmi --catalog_path` to locate the installed
[device catalogue](device_catalog.md). This works with the base package.

With MQT Core 4.3 in the same environment, you can also list device IDs without
credentials or network access.

```console
mqt-core compile --qdmi-list-devices
```

If you see `ibm.berlin`, the driver found the device definition.
[Configure access](configuration.md) before opening a remote session. If the ID
is missing, see [Troubleshooting](troubleshooting.md).

## Native package

The wheel includes the headers and CMake package configuration. C and C++
projects can build against an installed wheel by passing
`-DCMAKE_PREFIX_PATH="$(ibm-qdmi --cmake_dir)"` to CMake.

## Prebuilt C++ device

Download the archive for your operating system and CPU from the [Releases page]
and extract `ibm-qdmi-device_*.tar.gz`. To configure your project, set
`CMAKE_PREFIX_PATH` to the extracted `ibm-qdmi-device/` directory.

```cmake
find_package(ibm-qdmi-device CONFIG REQUIRED)
target_link_libraries(my-application PRIVATE ibm-qdmi-device::ibm-qdmi-device)
```

On Windows, add the archive's `bin/` directory to `PATH` before running your
application. Linux archives require glibc 2.28 or newer, and macOS archives
require macOS 13.3 or newer.

## Building from source

Building requires a C++20 compiler, CMake 3.28 or newer, Git, and Python 3.11.5
or newer for Python packaging. Linux builds require OpenSSL development headers.
Dependency downloads need network access.

Clone the repository and build the native package:

```console
git clone https://github.com/munich-quantum-software/ibm-qdmi-device.git
cd ibm-qdmi-device
cmake -S . -B build/native -DCMAKE_BUILD_TYPE=Release -DBUILD_IBM_QDMI_TESTS=OFF
cmake --build build/native --config Release
cmake --install build/native --config Release --prefix build/install/prefix
```

The `ibm-qdmi-device_Runtime` component installs the shared library and device
catalogue. The `ibm-qdmi-device_Development` component installs headers, link
artifacts, and CMake package configuration. Install both to build a downstream
consumer.

Consumers use `find_package(ibm-qdmi-device CONFIG REQUIRED)` and link
`ibm-qdmi-device::ibm-qdmi-device`. Set `CMAKE_PREFIX_PATH` to the installation
prefix. Headers use the `ibm_qdmi/` include directory.

The exported target carries `QDMI_DEVICE_ID`, `QDMI_DEVICE_PREFIX`, and
`QDMI_MANIFEST_NAME` properties. See the [usage guide](api.md) for the supported
interface and a query example.

To install from a checkout, replace `ibm-qdmi` in the installation command with
`.` and keep the extras you need. For example, to use CUDA-Q:

```console
uv venv
uv pip install ".[cudaq]"
```

## TLS certificates

Linux clients discover the host CA bundle on Debian/Ubuntu, RHEL, SUSE, and
Alpine. Install the distribution's `ca-certificates` package if it is missing.
Other platforms retain libcurl's default trust configuration.

For a private CA or nonstandard location, set `CURL_CA_BUNDLE` to a PEM bundle.
`SSL_CERT_FILE` is used when `CURL_CA_BUNDLE` is unset or empty. Invalid
explicit paths fail requests; certificate and hostname verification remain
enabled. These settings apply to both native and Python clients.

## Device discovery

The relocatable `ibm-qdmi-device.qdmi.json` [catalogue](device_catalog.md) lives
beside the shared library. It contains no credentials.

MQT Core discovers the installed catalogue automatically in Python. For a native
installation outside the driver’s search paths, set `MQT_CORE_QDMI_CONFIG_FILE`
to the catalogue path before opening the first device. The driver resolves the
library relative to that file. Move the catalogue and library together when
relocating a native installation.

`ibm-qdmi --catalog_path` prints the installed catalogue path without loading a
device or contacting IBM. See the
[information CLI](python_package.md#command-line-interface) for the remaining
options and the equivalent `python -m ibm.qdmi` interface.

See [IBM Quantum on Slurm](slurm.md) for cluster deployments.

See [development](development.md) for wheel and source-distribution checks.

## MQT Core integration

To use MQT Core's C++ wrapper,
[build MQT Core from source](https://mqt.readthedocs.io/projects/core/latest/installation.html#integrating-mqt-core-into-your-project)
and install the `Development` component. For an existing executable target
`my_app`, copy the driver, device library, and manifest together.

```cmake
find_package(mqt-core 4.3 CONFIG REQUIRED COMPONENTS Development)
find_package(ibm-qdmi-device CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE MQT::CoreQDMI)
mqt_copy_qdmi_runtime(my_app ibm-qdmi-device::ibm-qdmi-device)
```

See
[native applications](https://mqt.readthedocs.io/projects/core/latest/qdmi/configuration.html#native-applications)
for driver discovery and runtime files.

[Releases page]: https://github.com/munich-quantum-software/ibm-qdmi-device/releases
