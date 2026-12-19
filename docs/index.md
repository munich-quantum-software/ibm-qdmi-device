# IBM QDMI Device

**IBM QDMI Device** connects IBM Quantum Platform to the
[Quantum Device Management Interface (QDMI)](https://github.com/Munich-Quantum-Software-Stack/QDMI).
It lets applications query backends and run quantum circuits through a shared
device interface.

The C++20 library handles API-key authentication, calibration queries, and the
job lifecycle. It accepts QPY and OpenQASM 3 circuits and returns ordered shots
and histograms.

Use
[MQSC Orchestrator](https://github.com/munich-quantum-software/orchestrator)
for Slurm integration. This documentation covers IBM configuration and device
behavior.

## Choose your SDK

You can [try a fake backend locally](python_package.md#local-simulation) without
an IBM account. For hardware, set `IBM_QUANTUM_API_KEY` and
`IBM_QUANTUM_INSTANCE_CRN` as described in
[session configuration](api.md#session-configuration). Choose a backend
available to your instance, such as `ibm.berlin` or `ibm.aachen`.

| SDK                       | What you can do                                                       |
| ------------------------- | --------------------------------------------------------------------- |
| [Qiskit](qiskit.md)       | Run circuits on a local fake backend or use IBM Sampler and Executor. |
| [PennyLane](pennylane.md) | Run finite-shot QNodes and configure dynamical decoupling.            |
| [CUDA-Q](cudaq.md)        | Sample a kernel on a backend available to your IBM instance.          |

To try your SDK locally without an account, follow the
[MQT Core 4.3 SDK guides](https://mqt.readthedocs.io/projects/core/latest/qdmi/index.html#sdk-adapters)
and run the Bell circuit on the DDSIM simulator.

## Where to start

| I want to…                                   | Start here                            |
| :------------------------------------------- | :------------------------------------ |
| Install the native library or Python package | [Installation](installation.md)       |
| Configure native sessions and manage jobs    | [Usage guide](api.md)                 |
| Locate installed files and discover devices  | [Python package](python_package.md)   |
| Build and test the project                   | [Development](development.md)         |
| Contribute a change                          | [Contributing](contributing.md)       |

<!-- rumdl-disable MD040 -->

```{toctree}
:maxdepth: 1
:caption: User Guide

installation
qiskit
pennylane
cudaq
Usage guide <api>
python_package
CHANGELOG
```

```{toctree}
:maxdepth: 1
:caption: Developer Guide

dependencies
development
contributing
support
security
```

```{toctree}
:maxdepth: 1
:caption: API reference

C/C++ API reference <c-cpp-api>
Python API reference <python-api/ibm/qdmi/index>
```

<!-- rumdl-enable MD040 -->
