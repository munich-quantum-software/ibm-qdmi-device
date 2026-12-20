# Troubleshooting

## I can't find the device

[Check the installation](installation.md#check-the-installation) in the Python
environment where you run your application. Compare the path from
`ibm-qdmi --catalog_path` with the entry for `ibm-qdmi` in
[MQT Core's list of installed manifests](https://mqt.readthedocs.io/projects/core/latest/qdmi/configuration.html#installed-device-manifests).

If the paths differ, run `python -m ibm.qdmi --catalog_path` with the
interpreter you use for your application. If the package is missing, install it
in that environment. If the paths match but the device ID is missing, check for
[configuration overrides](https://mqt.readthedocs.io/projects/core/latest/qdmi/configuration.html#discovery-and-precedence).
Start a new process after changing the configuration.

## I can't open a session

Check the [instance CRN and API key](configuration.md#session-configuration). A
configured key file takes precedence over the environment. Saved Qiskit accounts
are not read.

## My job timed out

Use the [job ID and original backend](api.md#jobs-and-results). A wait timeout
leaves the job active. The QPU execution limit excludes queue time.

[Reopen the job](https://mqt.readthedocs.io/projects/core/latest/qdmi/driver.html#run-and-recover-a-job)
to check its status. If submission failed before you received an ID, check the
provider's job history before trying again. Submitting again could duplicate the
work.

## My counts look reversed

Check the declaration order and widths of the classical registers. Compare a
shot with only one bit set against the
[result ordering example](capabilities.md#interpret-the-results).

## A query returns `QDMI_ERROR_NOTSUPPORTED`

You can query queue length, but IBM does not report the position of an
individual job. Check the [supported capabilities](capabilities.md) before
relying on an optional property.

## Report a problem

[Contact support](support.md) with the package versions, platform, and a minimal
example. Remove credentials, account identifiers, and private service responses.
