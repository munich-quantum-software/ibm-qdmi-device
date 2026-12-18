---
file_format: mystnb
kernelspec:
  name: python3
language_info:
  name: python
---

# PennyLane integration

{py:class}`~ibm.qdmi.pennylane.IBMDevice` uses MQT Core's PennyLane adapter for
compilation, job orchestration, and sample decoding. It provides `ibm.default`,
`ibm.berlin`, and `ibm.aachen` as PennyLane device names.

## Install

The PennyLane 2 beta requires a standard CPython 3.12–3.14 build on a
[platform supported by MQT Core](https://mqt.readthedocs.io/projects/core/latest/qdmi/pennylane_device.html#install).

```console
uv pip install "ibm-qdmi[pennylane2]"
```

For PennyLane Classic, install `ibm-qdmi[pennylane]` and use
`import pennylane as qp`. Both SDKs use the same device names. If both are
installed, import the SDK you want before loading the device. Restart the Python
process to switch SDKs.

## Configure a device

Set `IBM_QUANTUM_API_KEY` and `IBM_QUANTUM_INSTANCE_CRN` as described in
[backend configuration](qiskit.md#select-a-backend). The generic `ibm.default`
device also requires `IBM_QUANTUM_BACKEND` or an explicit `backend_name`.
Concrete catalogue IDs keep their backend selection unless `backend_name` is
supplied.

```{code-cell} ipython3
import pennylane2 as qp
```

```{code-cell} ipython3
:tags: [skip-execution]

# Device construction reads IBM metadata.
device = qp.device("ibm.berlin", wires=2)
```

Supply `api_key`, `instance_crn`, and `backend_name` to override connection
settings. Omitted arguments use the native session configuration; a configured
authentication file takes precedence over `IBM_QUANTUM_API_KEY`. See
[session configuration](api.md#session-configuration).

`IBMDevice(device=opened_device, wires=2)` adapts an open QDMI device and
rejects connection overrides. Imports do not open a session or submit work.

## Run a QNode

```{code-cell} ipython3
:tags: [skip-execution]

@qp.qnode(device, shots=1000)
def circuit():
    qp.X(0)
    return qp.counts(wires=[0, 1])


# This call submits a paid quantum job.
counts = circuit()
```

The `wires` argument labels the circuit's qubits. MQT Core maps them to backend
qubits and returns samples in the order requested by each measurement. The
compiler uses the advertised gate placements and parameter ranges, including
fractional RZZ bounds.

## Supported scope

The adapter runs finite-shot QNodes. Pass `max_execution_time` in seconds and
`dynamical_decoupling` as a mapping to `IBMDevice` or `qml.device`. For raw
`job_parameters` mappings, use MQT Core's generic `QDMIDevice`. See the
[native API](api.md) for submission limits and the execution-time cap, and the
[MQT Core PennyLane guide](https://mqt.readthedocs.io/projects/core/latest/qdmi/pennylane_device.html)
for measurements, differentiation, batches, failures, and local simulation.
