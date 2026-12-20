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

CUDA-Q accepts string job options, so you cannot pass IBM's integer
`max_execution_time` through `job_custom1`. You can pass
[dynamical decoupling options](api.md#dynamical-decoupling) as JSON with
`job_custom2='{"enable":true}'` on backends that support them.

## Run locally

With the standard CUDA-Q wheel, you can run the same kernel without an IBM
account. Keep the definition of `flip` above and replace the target selection
and sampling calls with the following.

```python
from ibm.qdmi.mock import connection

set_target("ibm.default", session_parameters=connection("fake_manila"))
counts = cudaq.sample(flip, shots_count=100)
print(dict(counts.items()))
```

The [local simulator](python_package.md#local-simulation) uses the connectivity
of the fake backend and samples without noise. All 100 shots should give `1`.

## Set a request timeout

With the standard CUDA-Q wheel, you can limit each request to 30 seconds.

```python
set_target("ibm.berlin", session_parameters={"request_timeout_ms": 30_000})
```

With the native QDMI target, set the timeout in the device manifest. See
[CUDA-Q in MQT Core](https://mqt.readthedocs.io/projects/core/latest/qdmi/cudaq.html#set-session-and-job-parameters)
for session and job parameters.
