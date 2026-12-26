---
file_format: mystnb
kernelspec:
  name: python3
language_info:
  name: python
---

# Qiskit

Use `IBMBackend` to run a circuit locally with a fake backend or submit it to
IBM Quantum.

## Install

```console
uv pip install "ibm-qdmi[qiskit]"
```

You can [run locally](#run-locally) without an IBM account. Connecting to a
remote backend reads its metadata. Submitting a job to IBM Quantum can incur
charges.

## Select a backend

Supply `IBM_QUANTUM_API_KEY` and `IBM_QUANTUM_INSTANCE_CRN` through the process
environment or a secret manager. Keep their values out of source code.

```{code-cell} ipython3
from ibm.qdmi.qiskit import IBMBackend
```

```{code-cell} ipython3
:tags: [skip-execution]

backend = IBMBackend("ibm.berlin")
# Alternatively: IBMBackend("ibm.aachen")
# Generic selection: IBMBackend(backend_name="ibm_berlin")
```

Concrete catalogue entries select their named backend. The generic `ibm.default`
entry requires `backend_name`, an administrator's catalogue setting, or
`IBM_QUANTUM_BACKEND`. Explicit connection arguments override catalogue settings
and environment defaults. For credential precedence and trusted endpoint
overrides, see [session configuration](configuration.md#session-configuration).

If you have
[MQT Core session settings](https://mqt.readthedocs.io/projects/core/latest/qdmi/driver.html#set-session-parameters),
use `IBMBackend.from_device_id(device_id, session_parameters=settings)`. To
[reuse an open device](configuration.md#reuse-a-session), pass
`IBMBackend(device=device)` and omit the connection settings.

In both cases, `backend.device_id` identifies the open device. With the
[Executor extra](#optional-executor-primitive), call `backend.executor()` to run
a quantum program.

For [Quantum System](api.md#quantum-system-api), pass
`access_mode="quantum-system"` and `storage_config` to `IBMBackend` or
PennyLane's `IBMDevice`. Set `backend_name`, `api_key`, `instance_crn`,
`base_url` and `auth_url` explicitly.

### Run locally

Install the mock extra to follow the examples below without submitting jobs to
IBM Quantum.

```console
uv pip install 'ibm-qdmi[mock]'
```

```{code-cell} ipython3
backend = IBMBackend(backend_name="fake_manila")
```

This selects a [local simulator](python_package.md#local-simulation) with the
connectivity of the Manila backend. It requires no IBM account.

## Compile and execute

The following examples use the local `fake_manila` backend selected above.
Replace it with a remote backend only if you intend to submit paid jobs.

```{code-cell} ipython3
from qiskit import QuantumCircuit

bell = QuantumCircuit(2, 2, name="bell", metadata={"experiment": "example"})
bell.h(0)
bell.cx(0, 1)
bell.measure([0, 1], [0, 1])
compiled = backend.compile(bell)
job = backend.run(compiled, shots=128, memory=True)
result = job.result()
counts = result.get_counts()
shots = result.get_memory()
print(counts)
```

Cloud and Quantum System sessions use QPY for native circuits. Quantum System
supports Sampler jobs. Executor and Executor-backed primitives require Cloud.
Direct QDMI submissions also accept OpenQASM 3 with physical qubit indices. See
[MQT Core's Qiskit guide](https://mqt.readthedocs.io/projects/core/latest/qdmi/qdmi_backend.html#track-jobs)
for register ordering, shared classical bits, and result metadata.

`run()` validates and serializes native instructions; it does not compile or
route them. Qiskit's `transpile(circuit, backend)` uses the same target as the
Executor primitives, including native `delay` on devices that advertise it.

Submit scheduled circuits with literal delays through `backend.run()`. Qiskit
converts numeric SI durations to backend ticks during transpilation.

```{code-cell} ipython3
from qiskit import QuantumCircuit, transpile

circuit = QuantumCircuit(1, 1)
circuit.x(0)
circuit.delay(32, 0, unit="ns")
circuit.measure(0, 0)
scheduled = transpile(circuit, backend, scheduling_method="alap")
job = backend.run(scheduled, shots=128, memory=True)
shots = job.result().get_memory()
```

Backends advertising `if_else` support conditional execution through QPY and
OpenQASM 3. Conditions compare one classical bit or a register of at most 32
bits with an integer. Both branches preserve physical qubit mappings:

```{code-cell} ipython3
circuit = QuantumCircuit(2, 2)
circuit.h(0)
circuit.measure(0, 0)
with circuit.if_test((circuit.clbits[0], True)):
    circuit.x(1)
circuit.measure(1, 1)
compiled = backend.compile(circuit)
counts = backend.run(compiled, shots=128).result().get_counts()
```

Ideal samples are `00` and `11`. Nested conditionals, measurements or resets
inside branches, loops, switches, classical expressions, and `Store` are
unsupported. The whole batch is validated before submission. See IBM's
[dynamic-circuit limits](https://quantum.cloud.ibm.com/docs/en/guides/execute-dynamic-circuits#quantum-compute-limitations).

`shots` must be positive and defaults to 1,024. Set `memory=True` to retrieve
ordered samples, including leading zeros. Compatible circuits share one Sampler
V2 job with a default 60-second QPU execution cap, independent of queue time.
Set `max_execution_time` in [seconds](api.md#jobs-and-results) and
`dynamical_decoupling` as an [options mapping](api.md#dynamical-decoupling) on
`IBMBackend` or with `backend.set_options`. Pass either option to `backend.run`
to override it for one submission. These settings apply to Sampler jobs
submitted through the backend. Executor uses its own options.

For retrieval, use `backend.device.retrieve_job_by_id(identifier)` with the
original backend and IBM instance. Retrieval submits no new work and returns a
native QDMI job. Remote inputs do not retain Python circuit names or metadata.
Timeouts and freeing local handles do not cancel remote jobs; cancel explicitly
when abandoning pending work. See
[native job contracts](api.md#jobs-and-results).

## Use Qiskit primitives

Use `backend.sampler()` to collect individual shots and `backend.estimator()` to
estimate observables. Request a Qiskit circuit when compiling for a primitive.
The default `backend.compile` returns a program for `backend.run`.

```{code-cell} ipython3
from mqt.core.mlir import OutputFormat

native = backend.compile(bell, output=OutputFormat.QISKIT)
result = backend.sampler().run([native], shots=128).result()[0]
print(result.join_data().get_counts())
```

See
[MQT Core's Qiskit guide](https://mqt.readthedocs.io/projects/core/latest/qdmi/qdmi_backend.html#use-qiskit-primitives)
for observable layouts and result handling. Each expanded native job has its own
execution cap. Agree on a total budget before running parameter sweeps or
observable sets. IBM Runtime sessions, batching modes, mitigation controls, and
provider-specific Runtime primitives are outside this interface.

## Optional Executor primitive

Install `ibm-qdmi[executor]` to submit IBM `QuantumProgram` objects through the
same native QDMI session. Executor uses the beta v2.0 schema and IBM Runtime's
encoder and decoder. Reuse the native circuit above. Pass IBM's
[ExecutorOptions](https://quantum.cloud.ibm.com/docs/api/qiskit-ibm-runtime/options-models-executor-options)
to `backend.executor(options=...)` to configure supported execution options.

```{code-cell} ipython3
from qiskit_ibm_runtime import QuantumProgram

program = QuantumProgram(shots=128)
program.append_circuit_item(native)
executor = backend.executor()
job = executor.run(program)
result = job.result(timeout=300)
samples = result[0][native.cregs[0].name]
```

Prepare circuits for the selected backend before adding circuit or Samplomatic
samplex items. Results use IBM's native representation, including dimensions,
register names, and correction metadata. Apply measurement-twirling corrections
explicitly; the adapter does not convert results into counts.

`job.status()` returns a QDMI job status. `job.cancel()` cancels the remote job.
Retrieve a job with `executor.retrieve_job(job.job_id())`, including from a
fresh backend session. A result timeout raises `TimeoutError` and leaves the
remote job active; cancel it explicitly when needed.

This path submits independent jobs. Runtime session/batch contexts and the
`local_mode` option are unsupported; use a fake backend for local simulation.
The Python adapter rejects nondefault environment and simulator options before
submission. It uses the native 60-second execution cap and requires
`max_execution_time` to remain unset. Native callers can set the cap through the
custom job parameter. Execution and experimental payload options are encoded by
IBM's library and validated by the service. Shots come from the program and
apply to every configuration, not to the program's total workload.

## Executor-backed Sampler and Estimator

Install `ibm-qdmi[executor]` to use IBM Runtime's client-side primitives with
your `IBMBackend`. Use `executor_sampler()` for counts and
`executor_estimator()` for expectation values. Both accept compiled Qiskit
circuits and use the backend's existing QDMI session.

This example samples a Bell circuit and estimates its `ZZ` expectation value.
Add measurements for the Sampler. For the Estimator, apply the compiled
circuit's layout to the observable so it acts on the right physical qubits.

```{code-cell} ipython3
from qiskit import QuantumCircuit
from qiskit.quantum_info import SparsePauliOp

bell = QuantumCircuit(2)
bell.h(0)
bell.cx(0, 1)
measured = bell.measure_all(inplace=False)
sample_isa, estimate_isa = backend.compile([measured, bell], output=OutputFormat.QISKIT)

sampler = backend.executor_sampler()
sample = sampler.run([sample_isa], shots=128).result(timeout=300)[0]
counts = sample.join_data().get_counts()

estimator = backend.executor_estimator(options={"resilience_level": 0})
observable = SparsePauliOp("ZZ").apply_layout(estimate_isa.layout)
estimate = estimator.run([(estimate_isa, observable)], precision=0.125).result(timeout=300)[0]
expectation_value = estimate.data.evs
```

On a fake backend, the counts contain only `00` and `11`, and the expectation
value is `1.0`. `join_data()` combines all classical registers in circuit order.
For counts from one register, use `sample.data[register_name].get_counts()`.

Pass a dictionary or an IBM Runtime options model as `options`. Leave
`max_execution_time` unset to use the 60-second QPU cap. To enable dynamical
decoupling, set `sampler.options.dynamical_decoupling.enable = True` (or the
same option on the Estimator). Runtime uses the backend's sampling interval and
gate durations to schedule the pulses. This requires a backend with timing and
delay instructions and a circuit without control flow.

The example disables Estimator error mitigation with `resilience_level=0`. For
mitigation options and methods that require a separate noise learning job, see
[IBM's client-side Estimator guide](https://quantum.cloud.ibm.com/docs/en/api/qiskit-ibm-runtime/executor-estimator).
