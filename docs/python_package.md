---
file_format: mystnb
kernelspec:
  name: python3
language_info:
  name: python
---

# Python package

[Install `ibm-qdmi`](installation.md) in the environment where you run your
application.

## Command-line interface

The base package includes `ibm-qdmi`. You can check the installation without an
SDK, credentials or a device session.

```console
ibm-qdmi --version
ibm-qdmi --catalog_path
```

## Installed paths

Use `ibm-qdmi` or `python -m ibm.qdmi` with one of these options.

| Option           | Python constant in `ibm.qdmi`              | What you get            |
| ---------------- | ------------------------------------------ | ----------------------- |
| `--catalog_path` | {py:data}`~ibm.qdmi.IBM_QDMI_CATALOG_PATH` | Device manifest         |
| `--lib_path`     | {py:data}`~ibm.qdmi.IBM_QDMI_LIBRARY_PATH` | Native library          |
| `--include_dir`  | {py:data}`~ibm.qdmi.IBM_QDMI_INCLUDE_DIR`  | C and C++ headers       |
| `--cmake_dir`    | {py:data}`~ibm.qdmi.IBM_QDMI_CMAKE_DIR`    | CMake package directory |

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

See [device discovery](installation.md#device-discovery) for catalogue entries
and MQT Core configuration.

## Local simulation

Use `backend_name="fake_manila"` to run locally without an IBM account. The
`mock` extra includes Qiskit. For other SDKs, combine the extras.

| SDK                                                  | Install for local simulation |
| ---------------------------------------------------- | ---------------------------- |
| [Qiskit](qiskit.md#run-locally)                      | `ibm-qdmi[mock]`             |
| [PennyLane 2](pennylane.md#configure-a-device)       | `ibm-qdmi[pennylane2,mock]`  |
| [PennyLane Classic](pennylane.md#configure-a-device) | `ibm-qdmi[pennylane,mock]`   |
| [CUDA-Q](cudaq.md#run-locally)                       | `ibm-qdmi[cudaq,mock]`       |

The local simulator uses IBM Runtime's bundled
[fake device snapshots](https://quantum.cloud.ibm.com/docs/en/api/qiskit-ibm-runtime/fake-provider)
and runs QPY or OpenQASM 3 Sampler jobs and Executor programs through the
installed native device. The same transpilation, Sampler, Estimator, and
Executor interfaces work locally without an IBM account.

For `ibm.default`, `ibm.qdmi.open_device` and the IBM Qiskit and PennyLane
adapters also read `IBM_QUANTUM_BACKEND=fake_manila`. Unknown fake names fail
locally. Explicit credentials or endpoint URLs select a remote service. For MQT
Core's generic adapters and the standard CUDA-Q wheel,
[pass the open device](configuration.md#reuse-a-session) to use the local
simulator.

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
