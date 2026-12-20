# CUDA-Q

Use `set_target("ibm.berlin")` from MQT Core 4.3 to select the Berlin QPU on IBM
Quantum. Then call `cudaq.sample` to run your kernel.

## Install

Check
[CUDA-Q platform support](https://mqt.readthedocs.io/projects/core/latest/qdmi/cudaq.html#install)
before installing the extra.

```console
uv pip install "ibm-qdmi[cudaq]"
```

To [run locally](#run-locally), install `ibm-qdmi[cudaq,mock]` instead. For
hardware, set `IBM_QUANTUM_API_KEY` and `IBM_QUANTUM_INSTANCE_CRN` as described
in [session configuration](configuration.md#session-configuration). Choose a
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

With the standard wheel, use the
[IBM session and job parameters](configuration.md#reuse-a-session) to set the
execution limit. In the example above, replace the target selection with
`set_target(device, job_parameters=parameters)`.

For [dynamical decoupling](api.md#dynamical-decoupling), use the same helper.
This example works with both CUDA-Q targets on supported backends.

```python
from ibm.qdmi import job_parameters

parameters = job_parameters(dynamical_decoupling={"enable": True})
set_target("ibm.berlin", job_parameters=parameters)
```

The native target accepts only string values. It cannot pass IBM's binary
`max_execution_time` parameter.

## Run locally

With the standard CUDA-Q wheel, you can run the same kernel without an IBM
account. Keep the definition of `flip` above and replace the target selection
and sampling calls with the following.

```python
from ibm.qdmi import open_device

device = open_device(backend_name="fake_manila")
set_target(device)
counts = cudaq.sample(flip, shots_count=100)
print(dict(counts.items()))
```

The [local simulator](python_package.md#local-simulation) uses the connectivity
of the fake backend and samples without noise. All 100 shots should give `1`.

## Set a request timeout

With the standard wheel, set `request_timeout_ms` when you
[open the device](configuration.md#reuse-a-session) or pass it in
[`session_parameters`](https://mqt.readthedocs.io/projects/core/latest/qdmi/cudaq.html#set-session-and-job-parameters)
when selecting a device by ID. The native target reads the timeout from the
device manifest.
