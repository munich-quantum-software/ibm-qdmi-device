# IBM Quantum on Slurm

Request the resource that matches the device your application opens. For
example, if your site uses catalogue IDs as Slurm licenses and your program
selects `ibm.berlin`, run it with

```console
srun --partition=quantum --licenses=ibm.berlin python my_job.py
```

Check the partition and resource names with your site. Running a program that
submits a job to IBM Quantum can incur charges.

## Prepare the cluster

For Slurm deployments, follow
[MQSC Orchestrator's deployment guide](https://github.com/munich-quantum-software/orchestrator/blob/main/docs/deployment.md).
Install `ibm-qdmi` in the workload environment on quantum access nodes and use
its QDMI catalogue IDs, such as `ibm.berlin`, as Slurm resource names.

Supply `IBM_QUANTUM_API_KEY` and `IBM_QUANTUM_INSTANCE_CRN` through the site's
credential mechanism, or use a private `auth-file` readable by the job user.
Keep credentials out of Slurm configuration and job scripts. Slurm controls
local access; IBM queues, quotas, and charges still apply.
