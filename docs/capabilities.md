# Capabilities and limitations

Choose an [IBM backend](device_catalog.md). The
[local simulator](python_package.md#local-simulation) uses a snapshot of a fake
backend.

| QDMI capability      | Behavior                                                                                                                          |
| -------------------- | --------------------------------------------------------------------------------------------------------------------------------- |
| Metadata             | [Query the backend](api.md#query-behavior) for its configuration and calibration. Status and queue queries refresh availability.  |
| Sites and operations | Check physical qubits, gate placements, and allowed parameter ranges before submission.                                           |
| Calibration          | Use the backend snapshot for gate errors, durations, and qubit properties where available.                                        |
| Program formats      | Submit [OpenQASM 3 or QPY](api.md#jobs-and-results) to Sampler. [Executor](api.md#executor-extension) has its own payload format. |
| Batching             | Sampler circuits share a shot count. Results follow input order. IBM reports one status for the job.                              |
| Queue                | Check queue length on the backend. The position of an individual job is unavailable.                                              |
| Results              | Sampler returns shots and counts by program. Statevectors and probability arrays are unavailable.                                 |
| Job retrieval        | Save the IBM job ID. Use the same backend. Retrieval requires retained inputs and excludes private jobs.                          |
| Cancellation         | Request cancellation separately from waiting. A completed job keeps its results if it finishes first.                             |

## Interpret the results

IBM Sampler returns classical registers by name. The device uses their
declaration order and places the highest bit index on the left. For a two-bit
register with only bit 0 set, the key is `01`. Leading zeros and shot order are
preserved.

See
[Run and recover a job](https://mqt.readthedocs.io/projects/core/latest/qdmi/driver.html#run-and-recover-a-job)
for the MQT Core calls to wait, check the status, and reopen an existing job.
