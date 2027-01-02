# Configuration

Set `IBM_QUANTUM_API_KEY` to your IBM Cloud API key and
`IBM_QUANTUM_INSTANCE_CRN` to the cloud resource name of your IBM Quantum
instance. Choose a [backend](device_catalog.md) available to that instance. To
work without an account, use a
[local fake backend](python_package.md#local-simulation).

## Session configuration

The repository's `.env.example` lists connection variables and optional client
settings. The device reads process environment values; it does not load `.env`
files.

### Reuse a session

Open a backend once and set a 30-second timeout for each HTTP request. Opening
the session reads backend metadata. The
[QPU execution limit](api.md#jobs-and-results) applies to each job and excludes
queue time.

```python
from ibm.qdmi import job_parameters, open_device

device = open_device("ibm.berlin", request_timeout_ms=30_000)
parameters = job_parameters(max_execution_time=120)
```

With
[MQT Core's status snapshot API](https://github.com/munich-quantum-toolkit/core/pull/4226),
one backend status request supplies both observations. A missing field is
`None`. A queue length of zero means the queue is empty.

```python
snapshot = device.status_snapshot()
print(snapshot.status, snapshot.queue_length)
```

To get counts in program order for a gate circuit or
[a supported QIR program](https://mqt.readthedocs.io/projects/core/latest/mlir/mqt_compiler_collection.html#compile-a-qir-program),
call
[`sample(circuit, target=device, custom_parameters=parameters)`](https://mqt.readthedocs.io/projects/core/latest/mlir/target_compilation.html#python)
from `mqt.core.mlir`. You can also
[reuse `device` and `parameters`](https://mqt.readthedocs.io/projects/core/latest/qdmi/driver.html#reuse-a-device-across-sdks)
with MQT Core's generic Qiskit and PennyLane adapters and the standard CUDA-Q
wheel. For a local session, use `open_device(backend_name="fake_manila")` with
the
[mock extra](python_package.md#local-simulation).

### Native session parameters

Include `ibm_qdmi/device.h` and `ibm-qdmi-device/constants.h`. Set parameters
before initializing a session. Strings include the terminating null byte in
`size`; embedded null bytes are rejected. A null value checks support without
changing a parameter. Successful initialization freezes configuration. Failed
initialization leaves the session configurable and safe to free.

| Parameter                                        | Value                                                                                                       |
| ------------------------------------------------ | ----------------------------------------------------------------------------------------------------------- |
| `QDMI_DEVICE_SESSION_PARAMETER_TOKEN`            | IBM Cloud API key, not an IAM bearer token; otherwise use an explicit key file, then `IBM_QUANTUM_API_KEY`. |
| `QDMI_DEVICE_SESSION_PARAMETER_AUTHFILE`         | Optional UTF-8 path to a file containing only the API key.                                                  |
| `QDMI_DEVICE_SESSION_PARAMETER_BACKEND`          | Backend name. Defaults to `IBM_QUANTUM_BACKEND`.                                                            |
| `IBM_QDMI_DEVICE_SESSION_PARAMETER_INSTANCE_CRN` | Instance CRN; defaults to `IBM_QUANTUM_INSTANCE_CRN`; aliases session `CUSTOM2`.                            |
| `QDMI_DEVICE_SESSION_PARAMETER_REQUESTTIMEOUT`   | Positive `uint64_t` in milliseconds from 1 through 2,147,483,647; default `30000`.                          |
| `QDMI_DEVICE_SESSION_PARAMETER_BASEURL`          | Optional API root ending in `/api`, without `/v1`. Defaults from the CRN region.                            |
| `QDMI_DEVICE_SESSION_PARAMETER_AUTHURL`          | Optional full IAM token endpoint; defaults to `https://iam.cloud.ibm.com/identity/token`.                   |

The IBM adapters accept `request_timeout_ms` directly. When you select a device
by ID in a generic adapter, use
[MQT Core's session settings](https://mqt.readthedocs.io/projects/core/latest/qdmi/driver.html#set-session-parameters).

Default API roots are `https://quantum.cloud.ibm.com/api` for `us-east` and
`https://eu-de.quantum.cloud.ibm.com/api` for `eu-de`. Other regions require an
explicit root. Custom endpoints must use HTTPS; HTTP is accepted only for
`localhost`, `127.0.0.1`, and `[::1]` loopback tests. Certificate verification
stays enabled, and redirects are not followed. Configure only trusted endpoints.
The API key, backend name, and instance CRN must resolve to nonempty values.
Explicit parameters take precedence over environment values, including an
explicit empty value, which fails validation. Defaults are read during session
initialization. A failed attempt does not freeze them; an initialized session
retains its configuration when the environment changes.

Credential precedence is explicit token, explicit key file, then
`IBM_QUANTUM_API_KEY`. A selected invalid or unreadable file never falls back to
environment credentials. Files contain one raw UTF-8 key, optionally followed by
LF or CRLF. Empty content, embedded newlines, and null bytes are rejected; other
whitespace is preserved. Files are read during initialization. Unreadable files
return `QDMI_ERROR_PERMISSIONDENIED`; malformed content or an empty path returns
`QDMI_ERROR_INVALIDARGUMENT`. Saved Qiskit accounts are not read.

The API key is exchanged at IAM. Backend requests use the resulting bearer
token, `Service-CRN`, and `IBM-API-Version: 2026-04-15`. Tokens and their expiry
belong to individual sessions. Refresh occurs before expiry and once after an
HTTP 401; the authenticated GET is retried once. GET requests retry temporary
connection failures and HTTP 429, 500, 502, 503, and 504 responses at most
twice. Retries wait 100 then 200 milliseconds, or longer when `Retry-After`
requires it. Authentication, requests, and backoff share the configured timeout,
which defaults to 30 seconds. A shorter job-wait deadline takes precedence.
Retries stop when the next delay cannot fit within that budget. POST requests,
including IAM exchanges, job submission, and cancellation, are never retried.
See
[IBM authentication](https://quantum.cloud.ibm.com/docs/en/guides/cloud-setup-rest-api).

Requests on different jobs and independent queries can run concurrently.
Operations on one job and IAM refresh within a session are serialized. Job-wait
deadlines include lock and authentication waits.
