---
file_format: mystnb
kernelspec:
  name: python3
language_info:
  name: python
---

<!-- rumdl-disable MD041 -->
(api-status)=

# Native device usage

## Native interface

The library implements the IBM-prefixed QDMI 1.4.1 device interface: device
lifecycle, sessions, metadata queries, and jobs. Supported program formats are
OpenQASM 3, QPY, and the [Executor extension](api.md#executor-extension).
Child-device enumeration is unsupported.

The {doc}`C/C++ API reference <c-cpp-api>` covers the device interface. The
[QDMI reference](https://munich-quantum-software-stack.github.io/QDMI/v1.4.1/)
covers the client interface and shared types.

<!-- rumdl-disable MD033 -->
- <a href="cpp/ibm-qdmi-device_2constants_8h.html">IBM constants</a>
- <a href="cpp/diagnostics_8h.html">Diagnostics</a>
<!-- rumdl-enable MD033 -->

## Session configuration

[Configure IBM Cloud credentials and select a backend](configuration.md#session-configuration)
before initializing a session. The [device catalogue](device_catalog.md) lists
the available IDs.

For on-premises deployments, see [Quantum System](#quantum-system-api).

### Quantum System API

Set `IBM_QDMI_DEVICE_SESSION_PARAMETER_ACCESS_MODE` (`CUSTOM4`) to
`quantum-system`. Set the backend, service identifier (`INSTANCE_CRN`), API key
or key file, API root and full IAM token URL explicitly. Cloud environment
defaults do not apply. Requests use the deployment's default API version. The
service identifier need not be a cloud CRN.

Set `IBM_QDMI_DEVICE_SESSION_PARAMETER_STORAGE_CONFIG` (`CUSTOM5`) to the path
of a private UTF-8 JSON file with these fields.

| Field                      | Meaning                                              |
| -------------------------- | ---------------------------------------------------- |
| `endpoint`                 | S3-compatible endpoint reachable from the client.    |
| `bucket`                   | Existing bucket; the device does not create buckets. |
| `region`                   | Region used for S3 signing.                          |
| `access_key`, `secret_key` | Credentials supplied by the administrator.           |
| `session_token`            | Optional token for temporary S3 credentials.         |
| `service_endpoint`         | Optional S3 endpoint reachable from the QPU service. |

The device snapshots the file during session initialization. Keep it outside
version control and restrict its permissions. Credentials and signed URLs are
never exposed through device diagnostics. Signing uses the credentials in this
file. Production endpoints require HTTPS. HTTP is restricted to loopback
testing. Use canonical URL paths. The signer rejects escapes that change the
path, such as an encoded slash.

The device uploads Sampler parameters, submits storage descriptors, and reads
results through S3. Objects use `input_<job-id>.json` and
`results_<job-id>.json`. Retrieval expects this naming convention. Presigned
URLs last 24 hours. Temporary credentials may expire sooner. Keep the URLs and
credentials valid throughout queueing and execution. Storage must remain
available through retrieval. Configure bucket lifecycle rules for retention;
freeing a QDMI handle deletes neither jobs nor objects.

Quantum System mode supports OpenQASM 3 and QPY 17 Sampler jobs. Executor is
unsupported and rejected before storage access. Backend status uses the
service's backend details; queue length is unsupported. Cloud program formats,
queue queries, and execution behavior remain unchanged.

## Query behavior

Initialization reads backend configuration and calibration properties into a
session snapshot. Site and operation handles remain stable until that session is
freed and cannot be used with another session. Create a new session for a fresh
calibration snapshot. Status and queue queries fetch current backend status.

| Queries                      | Behavior                                                                                                                               |
| ---------------------------- | -------------------------------------------------------------------------------------------------------------------------------------- |
| Device name/version          | IBM backend name/version.                                                                                                              |
| Library version              | Version of the QDMI library used to build the device.                                                                                  |
| Qubit count, sites, coupling | Physical indices and directed pairs from backend configuration.                                                                        |
| Operations                   | Basis gates and advertised `measure`, `reset`, and `delay`. Configuration and calibration provide signatures and physical site tuples. |
| T1, T2, gate duration        | Rounded to the nearest femtosecond. Duration unit `fs`, scale factor `1`.                                                              |
| Gate fidelity                | `1 - gate_error`, where IBM reports a finite error in `[0, 1]`.                                                                        |
| Device status                | `OFFLINE` when unavailable; otherwise `BUSY` for a nonempty queue and `IDLE` for an empty queue. Missing availability is unsupported.  |
| Queue length                 | Nonnegative number of queued jobs.                                                                                                     |

`QDMI_DEVICE_PROPERTY_ISFULLYCONNECTED` reports whether the configuration
couples every ordered pair of distinct sites.
`QDMI_OPERATION_PROPERTY_ISAPPLICABLEEVERYWHERE` reports whether a one- or
two-qubit gate supports every ordered tuple after excluding non-operational
qubits and gates. When supported, `if_else` is applicable everywhere.
Instructions inside its branches follow their own applicability constraints.
Clients can query the coupling map and operation site tuples for ordered
operands and calibration.

Measurement calibration uses `readout_length` and `1 - readout_error` from qubit
properties. Site-dependent duration and fidelity require a supported ordered
site tuple. Configuration tuples take precedence over calibration tuples;
contradictions fail initialization. No connectivity is inferred from gate names.
Calibration flags that mark a qubit or gate as non-operational exclude its
operation tuples and calibrations. Physical site indices, the qubit count, and
the configuration coupling map remain available. Absent operational flags do not
exclude tuples. Calibration values describe the reported gate calibration, not a
parameter-dependent model. Missing optional values, unknown units, negative
durations, overflow, and invalid fidelities return `QDMI_ERROR_NOTSUPPORTED`,
never fabricated zero values. A missing calibration endpoint (HTTP 404) permits
initialization without those optional values. Malformed structural metadata
fails initialization.

`IBM_QDMI_DEVICE_PROPERTY_TIMING` (`QDMI_DEVICE_PROPERTY_CUSTOM4`) returns a
null-terminated JSON object with schema `ibm.timing.v1` and the sampling
interval `dt` in seconds. When IBM reports them, `granularity`, `min_length`,
`pulse_alignment`, and `acquire_alignment` are positive integers in samples. The
query returns `QDMI_ERROR_NOTSUPPORTED` if the sampling interval is missing or
any reported timing value is invalid.

Query `QDMI_OPERATION_PROPERTY_PARAMETERDOMAIN` for the angles a native gate
supports. When the backend advertises fractional RZZ, it supports angles from 0
to π/2 radians, inclusive. For other operations, the query returns
`QDMI_ERROR_NOTSUPPORTED` and clients treat their numeric parameters as
unrestricted. See the
[IBM Runtime SDK's angle bounds](https://github.com/Qiskit/qiskit-ibm-runtime/blob/0.50.0/qiskit_ibm_runtime/utils/backend_converter.py).

Queries honor the QDMI size-query contract. Insufficient output buffers and
invalid arguments return `QDMI_ERROR_INVALIDARGUMENT`. Uninitialized-session
queries return `QDMI_ERROR_BADSTATE`. HTTP authentication failures map to
`QDMI_ERROR_PERMISSIONDENIED`, a missing backend to `QDMI_ERROR_NOTFOUND`,
request deadlines to `QDMI_ERROR_TIMEOUT`, allocation failures to
`QDMI_ERROR_OUTOFMEM`, and other transport/server/parsing failures to
`QDMI_ERROR_FATAL`. Errors never include raw server responses or credentials.

Include `ibm-qdmi-device/diagnostics.h` and call
`IBM_QDMI_device_last_diagnostic()` immediately after a failed call for its
fixed diagnostic category. It describes the last QDMI call on the current
thread; successful calls reset it to `NONE`. Categories distinguish transport,
rate limits, service errors, failed jobs, and internal errors without exposing
server text or credentials. The diagnostic query sends no request.

The supported backend response shapes follow the
[IBM backend API](https://quantum.cloud.ibm.com/docs/en/api/qiskit-runtime-rest/tags/backends).
Other QDMI properties return `QDMI_ERROR_NOTSUPPORTED`.

## Query example

This C++ function accepts configuration supplied by its caller. Calling it
contacts IBM and requires authorization. Keep credentials out of source files.
The function owns the device lifecycle; free every session before finalization.

```cpp
#include <ibm-qdmi-device/constants.h>
#include <ibm_qdmi/device.h>

#include <cstring>

int queryQubitCount(const char *apiKey, const char *crn, const char *backend,
                    size_t *qubits) {
  if (!apiKey || !crn || !backend || !qubits) {
    return QDMI_ERROR_INVALIDARGUMENT;
  }
  int result = IBM_QDMI_device_initialize();
  if (result != QDMI_SUCCESS) {
    return result;
  }
  IBM_QDMI_Device_Session session = nullptr;
  result = IBM_QDMI_device_session_alloc(&session);
  const auto set = [&](QDMI_Device_Session_Parameter parameter,
                       const char *text) {
    if (result == QDMI_SUCCESS) {
      result = IBM_QDMI_device_session_set_parameter(
          session, parameter, std::strlen(text) + 1, text);
    }
  };
  set(QDMI_DEVICE_SESSION_PARAMETER_TOKEN, apiKey);
  set(IBM_QDMI_DEVICE_SESSION_PARAMETER_INSTANCE_CRN, crn);
  set(QDMI_DEVICE_SESSION_PARAMETER_BACKEND, backend);
  if (result == QDMI_SUCCESS) {
    result = IBM_QDMI_device_session_init(session);
  }
  if (result == QDMI_SUCCESS) {
    result = IBM_QDMI_device_session_query_device_property(
        session, QDMI_DEVICE_PROPERTY_QUBITSNUM, sizeof(*qubits), qubits, nullptr);
  }
  IBM_QDMI_device_session_free(session);
  const int finalized = IBM_QDMI_device_finalize();
  return result == QDMI_SUCCESS ? finalized : result;
}
```

## Jobs and results

`IBM_QDMI_device_job_set_programs` accepts an ordered list of programs with a
common format and shot count. Each text size includes exactly one final null
byte. The setter validates and copies the complete list atomically; rejection
preserves the previous programs and format. Pass a nonzero count and a null
program pointer to probe support with the current job parameters.

OpenQASM and QPY shots default to 1,024 and must be positive. The number of
programs times the shot count must not exceed
[IBM's 10-million-execution limit](https://quantum.cloud.ibm.com/docs/en/guides/job-limits).
Setting programs or changing shots beyond this limit returns
`QDMI_ERROR_NOTSUPPORTED` without changing the configuration.

The custom `IBM_QDMI_DEVICE_JOB_PARAMETER_MAX_EXECUTION_TIME` parameter takes a
`uint64_t` number of seconds from 1 through 10,800, defaulting to 60. This
bounds QPU execution time, not queue or wall-clock time. A null parameter value
probes support without changing configuration.

Submit valid, bound OpenQASM 3 compiled for the backend's native operations and
physical qubit indices. MQT Core's compiler and Qiskit adapter prepare programs.
The device supplies missing ECR/RZZ definitions for OpenQASM import. These
definitions use built-in gates and need no include file. Authored gate
definitions and includes remain unchanged. IBM validates instructions; the
device reads classical declarations to reconstruct results in declaration order.

Declare all classical output bits at the top level with fixed, positive sizes:
`bit[n] name;`, `bit name;`, or `creg name[n];`. Register names must be
distinct. Every declared classical register contributes to the result. Explicit
`output` qualifiers are unsupported, as in Qiskit's OpenQASM importer. Scoped
classical declarations, parameter inputs, annotations, pragmas, and includes
other than `stdgates.inc` are unsupported because they can hide or change the
output layout.

(qpy-programs)=

For `QDMI_PROGRAM_FORMAT_QPY`, pass raw QPY 17 bytes with exact sizes and no
null terminator. Each program contains one bound circuit compiled for the
backend's physical qubits. Classical registers must partition its bits in
declaration order; loose bits, overlapping registers, and standalone classical
variables are unsupported. IBM returns samples by register name, so the device
reads their order and widths to assemble QDMI bitstrings. Qiskit and IBM
validate instructions and the remaining file contents.

The device handles compression and base64 encoding. Retrieval restores the raw
QPY bytes; `job_get_program` reports their exact size. For an open `device`:

```{code-cell} ipython3
:tags: [skip-execution]

from pathlib import Path
from mqt.core.qdmi import Job, ProgramFormat

program = Path("compiled.qpy").read_bytes()
job = device.submit_job(program, ProgramFormat.QPY, num_shots=128)
print(job.id, flush=True)
if job.wait(timeout=60) and job.check() == Job.Status.DONE:
    counts = job.get_counts()
    original = job.get_program(bytes)
```

See [Qiskit execution](qiskit.md#compile-and-execute) for conditional circuits.

Each OpenQASM or QPY submission creates one Sampler V2 job with an ordered
circuit list and classified measurements. Twirling is disabled; dynamical
decoupling is disabled by default and can be configured
[per job](#dynamical-decoupling). Submission is never automatically retried,
including after an authentication failure or a lost response. A failed
submission freezes the handle for resubmission. A Quantum System job retains its
ID when the service may have accepted it, such as after a lost response, an
unexpected 2xx response, or a 5xx error. Check or cancel the known job ID
through the same handle before creating a replacement.

Job ID, format, shots, and program count
(`QDMI_DEVICE_JOB_PROPERTY_PROGRAMSNUM`) are queryable.
`IBM_QDMI_device_job_get_program` retrieves the original bytes at a zero-based
program index. For a retrieved remote job, OpenQASM includes any declarations
added for transport. Size queries use a null output buffer. An unset supported
property returns `QDMI_ERROR_BADSTATE`; queue position returns
`QDMI_ERROR_NOTSUPPORTED`. A job retains its session resources; freeing a
session or job handle does not cancel a remote job. Free every job and session
before device finalization.

`job_check` polls once. `job_wait` accepts a timeout in seconds, with zero
meaning no overall deadline. The deadline includes authentication and HTTP
requests. Timeout leaves the remote job active; cancellation is a separate
request. Waiting succeeds when a job finishes, is canceled, or fails. Call
`job_check` after waiting to distinguish these states. Cancellation racing with
completion returns `QDMI_ERROR_INVALIDARGUMENT` and preserves the completed
state.

`IBM_QDMI_device_job_get_results` selects a program by its zero-based input
index. Sampler results contain comma-separated binary shots, comma-separated
histogram keys, and a matching `size_t` count array. Strings include their
terminating null byte. Bits follow classical declaration order, with the highest
bit index on the left. Leading zeros and shot order are preserved. Results of
unfinished, canceled, or failed jobs return `QDMI_ERROR_BADSTATE`. Results not
yet available after completion return `QDMI_ERROR_BADSTATE`; malformed results
fail rather than fabricating counts. Completed results are cached. Statevectors
and probabilities are unsupported. IBM reports aggregate outcomes; indexed
program status returns `QDMI_ERROR_NOTSUPPORTED`.

Retrieval by job ID creates a read-only local handle without resubmitting. It
requires the same backend and retained input parameters. Sampler retrieval
restores ordered plain-JSON circuit lists with a common shot count and each
program's classical register layout. Executor retrieval supports the v2.0
extension described below. Private jobs are unsupported. See the
[IBM jobs API](https://quantum.cloud.ibm.com/docs/en/api/qiskit-runtime-rest/tags/jobs).

### Dynamical decoupling

Set `IBM_QDMI_DEVICE_JOB_PARAMETER_DYNAMICAL_DECOUPLING` (job `CUSTOM2`) before
submission to configure IBM Runtime's dynamical decoupling. Its value is a
null-terminated JSON object; include the terminator in `size`.

| Field                      | Accepted values           | Default    |
| -------------------------- | ------------------------- | ---------- |
| `enable`                   | JSON boolean              | `false`    |
| `sequence_type`            | `"XX"`, `"XpXm"`, `"XY4"` | `"XX"`     |
| `extra_slack_distribution` | `"middle"`, `"edges"`     | `"middle"` |
| `scheduling_method`        | `"alap"`, `"asap"`        | `"alap"`   |
| `skip_reset_qubits`        | JSON boolean              | `false`    |

These defaults follow IBM's [dynamical-decoupling options]. Each assignment
replaces the previous object and fills omitted fields with these defaults. An
empty object resets all options. A null pointer probes support. Invalid options
return `QDMI_ERROR_INVALIDARGUMENT` without changing configuration. Options are
frozen after submission starts and on retrieved jobs.

For a configurable native job:

```cpp
const char options[] = R"({"enable":true,"sequence_type":"XpXm"})";
const int status = IBM_QDMI_device_job_set_parameter(
    job, IBM_QDMI_DEVICE_JOB_PARAMETER_DYNAMICAL_DECOUPLING,
    sizeof(options), options);
```

Use `ibm.qdmi.job_parameters` to encode the options. This example assumes an
authenticated IBM `device` and a native, bound OpenQASM 3 `program`. Submission
creates a paid job and requires an authorized backend and budget:

```{code-cell} ipython3
:tags: [skip-execution]

from mqt.core.qdmi import ProgramFormat

from ibm.qdmi import job_parameters

job = device.submit_job(
    program,
    ProgramFormat.QASM3,
    num_shots=128,
    custom_parameters=job_parameters(max_execution_time=60, dynamical_decoupling={"enable": True, "sequence_type": "XpXm"}),
)
job.wait(900)
shots = job.get_shots()
```

Use `ibm.qdmi.open_device(backend_name=..., instance_crn=...)` to select a
backend and instance. The helper passes the name as `backend` and the instance
as `SessionParameter.INSTANCE_CRN` in MQT Core's `custom_parameters` mapping.
The job helper encodes seconds as a native `uint64_t` and decoupling options as
JSON. Omitted values leave native defaults in effect. IBM validates
compatibility with the selected backend and circuit. Service rejection follows
the normal submission error contract and is never retried.

[dynamical-decoupling options]: https://quantum.cloud.ibm.com/docs/en/api/qiskit-ibm-runtime/options-dynamical-decoupling-options

## Python package

See the [Python package guide](python_package.md) for installed paths, package
metadata, and the information CLI. To run a program,
[choose your SDK](index.md#choose-your-sdk).

### Executor extension

`IBM_QDMI_PROGRAM_FORMAT_EXECUTOR` aliases `QDMI_PROGRAM_FORMAT_CUSTOM1`. Pass
it to `IBM_QDMI_device_job_set_programs` with exactly one null-terminated
Executor v2.0 **params object**, rather than a complete REST job request. It
contains `schema_version`, `quantum_program`, and optional `options`. The native
device validates the envelope, positive shot count, and nonempty item list;
IBM's encoder and service validate circuit and samplex contents.

`quantum_program.shots` supplies `SHOTSNUM`. Setting the separate `SHOTSNUM`
parameter or the Sampler dynamical-decoupling parameter is unsupported for this
format. Selecting Executor after setting those parameters is also unsupported.
The maximum-execution-time parameter applies to both formats.

Read `IBM_QDMI_JOB_RESULT_EXECUTOR` (`QDMI_JOB_RESULT_CUSTOM1`) to obtain the
null-terminated result JSON. Size queries include the terminating null byte. The
device caches the complete result, including tensor encodings and metadata.
Standard shots and histogram result queries return `QDMI_ERROR_NOTSUPPORTED` for
Executor jobs. The custom result is unsupported for Sampler jobs. Job status,
waiting, cancellation, and retrieval by ID use the standard QDMI API.

### Compiler payload capabilities

Device property `CUSTOM3` returns `mqt.payload-capabilities.v1` JSON. It reports
the sample period `dt` in seconds when timing is available. On backends with
`if_else`, it also reports forward branching with one nesting level,
register-equality conditions of at most 32 bits, and unitary branch bodies. MQT
Core applies these limits during compilation and native serialization, including
QPY submission. If neither timing nor branching is available, the property
returns `NOTSUPPORTED`.

Python clients can query this property with
`DeviceProperty.PAYLOAD_CAPABILITIES` from `ibm.qdmi.constants`. The module also
exposes `DeviceProperty.TIMING`, `ProgramFormat.EXECUTOR` and
`JobResult.EXECUTOR`. Its `SessionParameter` and `JobParameter` aliases are MQT
Core enum members.
