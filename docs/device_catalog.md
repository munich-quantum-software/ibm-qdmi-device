# Device catalogue

Choose an ID for a backend available to your IBM Quantum instance.
[Configure your API key and instance CRN](configuration.md) before opening it.
Opening a remote backend reads metadata. Submitting a job can incur charges.

| Device ID     | Backend                                                        |
| ------------- | -------------------------------------------------------------- |
| `ibm.berlin`  | `ibm_berlin`                                                   |
| `ibm.aachen`  | `ibm_aachen`                                                   |
| `ibm.default` | Set `IBM_QUANTUM_BACKEND` or pass the backend name explicitly. |

The named entries supply only the backend name. To use another backend, select
`ibm.default` and set `backend` in MQT Core or `backend_name` in the IBM Python
adapters. [Local simulation](python_package.md#local-simulation) uses a fake
backend and needs no IBM Cloud credentials.
