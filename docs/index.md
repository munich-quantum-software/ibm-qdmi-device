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
[session configuration](configuration.md#session-configuration). Choose a
backend available to your instance, such as `ibm.berlin` or `ibm.aachen`.

| SDK                       | What you can do                                                       |
| ------------------------- | --------------------------------------------------------------------- |
| [Qiskit](qiskit.md)       | Run circuits on a local fake backend or use IBM Sampler and Executor. |
| [PennyLane](pennylane.md) | Run finite-shot QNodes and configure dynamical decoupling.            |
| [CUDA-Q](cudaq.md)        | Sample a kernel locally or on IBM hardware.                           |

To try your SDK locally without an account, follow the
[MQT Core 4.3 SDK guides](https://mqt.readthedocs.io/projects/core/latest/qdmi/index.html#sdk-adapters)
and run the Bell circuit on the DDSIM simulator. If you already have an open IBM
device, you can [reuse its session](configuration.md#reuse-a-session) when
switching SDKs.

## Where to start

| I want to…                                   | Start here                                      |
| -------------------------------------------- | ----------------------------------------------- |
| Install the Python package or native library | [Installation](installation.md)                 |
| Set up an IBM Quantum instance               | [Configuration](configuration.md)               |
| Choose a backend                             | [Device catalogue](device_catalog.md)           |
| Check supported inputs and results           | [Capabilities and limitations](capabilities.md) |
| Locate the installed files                   | [Python package](python_package.md)             |
| Submit a job and retrieve results            | [Native device usage](api.md)                   |
| Diagnose a failure or recover a job          | [Troubleshooting](troubleshooting.md)           |
| Run a job on a cluster                       | [Slurm integration](slurm.md)                   |
| Build and test the provider                  | [Development and testing](development.md)       |
| Contribute a change                          | [Contributing](contributing.md)                 |

<!-- rumdl-disable MD040 -->

```{toctree}
:maxdepth: 1
:caption: User Guide

installation
Configuration <configuration>
Device catalogue <device_catalog>
qiskit
pennylane
cudaq
python_package
Native device usage <api>
capabilities
slurm
troubleshooting
```

```{toctree}
:maxdepth: 1
:caption: Developer Guide

dependencies
Development and testing <development>
contributing
```

```{toctree}
:maxdepth: 1
:caption: API reference

C/C++ API reference <c-cpp-api>
Python API reference <python-api/ibm/qdmi/index>
```

```{toctree}
:maxdepth: 1
:caption: Project information

CHANGELOG
support
security
```

<!-- rumdl-enable MD040 -->
