---
file_format: mystnb
kernelspec:
  name: python3
language_info:
  name: python
---

# PennyLane

Use the [catalogue ID](device_catalog.md) as the PennyLane device name. To
select another backend, use `ibm.default` and pass its name to
{py:class}`~ibm.qdmi.pennylane.IBMDevice` with `backend_name`.

## Install

For PennyLane 2, use CPython 3.12–3.14 without free threading. Check
[platform support](https://mqt.readthedocs.io/projects/core/latest/qdmi/pennylane_device.html#supported-platforms-and-pennylane-classic)
before installing the extra.

```console
uv pip install "ibm-qdmi[pennylane2]"
```

For PennyLane Classic, install `ibm-qdmi[pennylane]` and use
`import pennylane as qp`. Both versions use the same device names.

## Configure a device

Set `IBM_QUANTUM_API_KEY` and `IBM_QUANTUM_INSTANCE_CRN` as described in
[session configuration](configuration.md#session-configuration). The generic
`ibm.default` device also requires `IBM_QUANTUM_BACKEND` or an explicit
`backend_name`. Concrete catalogue IDs keep their backend selection unless
`backend_name` is supplied.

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
authentication file takes precedence over `IBM_QUANTUM_API_KEY`.

To [reuse an open session](configuration.md#reuse-a-session), pass the QDMI
device to `qp.device("ibm.default", device=opened_device, wires=2)`. You can
also use its catalogue ID as the plugin name. Omit connection settings when
reusing a device.

For
[compilation options](https://mqt.readthedocs.io/projects/core/latest/qdmi/pennylane_device.html#compiler-options-and-compiled-programs)
or
[job parameters shared across SDKs](https://mqt.readthedocs.io/projects/core/latest/qdmi/driver.html#reuse-a-device-across-sdks),
use MQT Core's generic plugin,
`qp.device("mqt.qdmi", device=opened_device, wires=2)`.

To run locally without an IBM account, add `mock` to your PennyLane extra (for
example, `ibm-qdmi[pennylane2,mock]`) and use
`qp.device("ibm.default", backend_name="fake_manila", wires=2)`. See the
[local simulator limits](python_package.md#local-simulation).

## Run a QNode

```{code-cell} ipython3
:tags: [skip-execution]

@qp.qnode(device, shots=1000)
def circuit():
    qp.X(0)
    return qp.counts(wires=[0, 1])


# On ibm.berlin, this call submits a paid quantum job.
print(circuit())
```

On the local simulator, all 1,000 shots give `10`. On hardware, noise can change
the counts. MQT Core maps wires to physical qubits using the backend's gate
placements and parameter ranges, including fractional RZZ bounds.

## Execution options

The adapter runs finite-shot QNodes. Pass `max_execution_time` in seconds and
`dynamical_decoupling` as a mapping to `IBMDevice` or `qp.device`. See the
[native API](api.md) for submission limits and the execution-time cap, and the
[MQT Core PennyLane guide](https://mqt.readthedocs.io/projects/core/latest/qdmi/pennylane_device.html)
for measurements, differentiation, batches, failures, and local simulation.
