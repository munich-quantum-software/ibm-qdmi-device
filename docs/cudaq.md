# CUDA-Q

Use `set_target("ibm.berlin")` from MQT Core 4.3 to select the Berlin QPU on IBM
Quantum. Then call `cudaq.sample` to run your kernel.

## Install

```console
uv pip install ibm-qdmi "mqt-core[cudaq]>=4.3"
```

Set `IBM_QUANTUM_API_KEY` and `IBM_QUANTUM_INSTANCE_CRN` as described in
[session configuration](configuration.md#session-configuration). Choose a
backend available to your instance, such as `ibm.berlin` or `ibm.aachen`.

## Sample a kernel

Running this example submits a job to IBM Quantum and can incur charges. The
kernel flips one qubit and measures it. Expect most of the 100 shots to give `1`
on hardware.

```python
import cudaq
from mqt.core.plugins.cudaq import set_target


@cudaq.kernel
def flip():
    q = cudaq.qubit()
    x(q)
    mz(q)


set_target("ibm.berlin")
counts = cudaq.sample(flip, shots_count=100)
print(dict(counts.items()))
```

## Configure the job

For a backend without a dedicated catalogue entry, select `ibm.default` and set
`IBM_QUANTUM_BACKEND` to its IBM backend name. The device submits a
[Sampler job](api.md#jobs-and-results). The default 60-second QPU execution
limit excludes queue time.

CUDA-Q accepts string job options, so you cannot pass IBM's integer
`max_execution_time` through `job_custom1`. You can pass
[dynamical decoupling options](api.md#dynamical-decoupling) as JSON with
`job_custom2='{"enable":true}'` on backends that support them.

CUDA-Q selects a registered device by ID. To try IBM's local fake backends
without an account, use the [Qiskit mock](qiskit.md#run-locally) or
[PennyLane](pennylane.md).

For a per-request timeout, use MQT Core's
[session settings](https://mqt.readthedocs.io/projects/core/latest/qdmi/driver.html#set-session-parameters).
See
[CUDA-Q in MQT Core](https://mqt.readthedocs.io/projects/core/latest/qdmi/cudaq.html)
for supported platforms, measurement order, and the native QDMI target.
