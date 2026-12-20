---
file_format: mystnb
kernelspec:
  name: python3
language_info:
  name: python
---

# Python package

The `ibm-qdmi` distribution provides the `ibm.qdmi` namespace and bundles the
native library, device catalogue, headers, and CMake configuration. Install it
from PyPI with `uv pip install ibm-qdmi`; see
[installation](installation.md#python-package) for extras and supported
platforms. Importing the package does not load a device or contact IBM.

## Installed paths

Use the exported `pathlib.Path` constants to locate installed files:

| Constant                                   | Installed resource          |
| :----------------------------------------- | :-------------------------- |
| {py:data}`~ibm.qdmi.IBM_QDMI_LIBRARY_PATH` | Native shared library       |
| {py:data}`~ibm.qdmi.IBM_QDMI_CATALOG_PATH` | QDMI device catalogue       |
| {py:data}`~ibm.qdmi.IBM_QDMI_INCLUDE_DIR`  | Public headers              |
| {py:data}`~ibm.qdmi.IBM_QDMI_CMAKE_DIR`    | CMake package configuration |

The package also exports {py:data}`~ibm.qdmi.IBM_QDMI_DEVICE_ID` and
{py:data}`~ibm.qdmi.IBM_QDMI_PREFIX`. The generated
{doc}`Python API <python-api/ibm/qdmi/index>` documents these exports and the
optional framework adapters.

```{code-cell} ipython3
import importlib.metadata

from ibm.qdmi import IBM_QDMI_CATALOG_PATH, IBM_QDMI_LIBRARY_PATH

print(importlib.metadata.version("ibm-qdmi"))
print(IBM_QDMI_LIBRARY_PATH)
print(IBM_QDMI_CATALOG_PATH)
```

## Command-line interface

Inspect the installed package without opening a session:

```console
ibm-qdmi --version
ibm-qdmi --lib_path
ibm-qdmi --catalog_path
ibm-qdmi --include_dir
ibm-qdmi --cmake_dir
```

`python -m ibm.qdmi` accepts the same options. See
[device discovery](installation.md#device-discovery) for catalogue entries and
MQT Core configuration.

## Local simulation

Install `ibm-qdmi[mock]` and pass `backend_name="fake_manila"` to `IBMBackend`
or `IBMDevice`. The [Qiskit](qiskit.md#run-locally) and
[PennyLane](pennylane.md#configure-a-device) guides show both calls. With
[CUDA-Q](cudaq.md#run-locally), pass the device returned by
`open_device(backend_name="fake_manila")` to `set_target`.

The local simulator uses IBM Runtime's bundled
[fake device snapshots](https://quantum.cloud.ibm.com/docs/en/api/qiskit-ibm-runtime/fake-provider)
and runs QPY or OpenQASM 3 Sampler jobs and Executor programs through the
installed native device. The same transpilation, Sampler, Estimator, and
Executor interfaces work locally without an IBM account.
`IBM_QUANTUM_BACKEND=fake_manila` also selects a fake for `ibm.default`;
explicit connection settings instead select a remote service. Unknown fake names
fail locally.

The mock parses OpenQASM 3 in MQT Core's default compatibility mode. Unwritten
classical output bits read as zero. Assign every output bit explicitly when
targeting other execution environments.

Fake metadata supplies connectivity and calibration properties; MQT Core samples
ideal circuits without noise. Use small workloads: simulation can grow
exponentially with circuit size. The mock rejects server-side Sampler decoupling
and twirling. Literal delays advance the circuit without changing its ideal
state. The mock checks circuits against the selected device’s instruction set
and rejects nonliteral delays. Executor jobs on the mock require per-shot qubit
initialization and cannot return scheduler timing or stretch values. The mock
returns classified Executor measurements. Requests are limited to 16 MiB.
Pending jobs can be cancelled; running simulations finish normally. One loopback
service per fake stays alive until process exit, so another backend object can
retrieve its jobs. The service binds to `127.0.0.1` with a temporary credential;
include that address in `no_proxy` if an HTTP proxy is configured.

## Framework integrations

[Choose your SDK](index.md#choose-your-sdk) to run a circuit with Qiskit,
execute a PennyLane QNode, or sample a CUDA-Q kernel.
