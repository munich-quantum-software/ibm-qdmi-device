# IBM QDMI Device Agent Guide

Follow the [contribution guide](docs/contributing.md) and any scoped
`AGENTS.md`. Use [development and testing](docs/development.md) for commands and
[capabilities](docs/capabilities.md) for supported behavior. Document
IBM-specific setup here. Link to MQT Core for shared QDMI, framework and Slurm
workflows. Keep SPANK and cluster applications outside this repository.

## Scope and design

- Inspect the working tree and preserve unrelated changes. Keep reviews and
  audits read-only unless changes are requested. Complete authorized work
  through validation. If blocked, finish independent checks and report the gap.
- Trace a real caller through the QDMI API, IBM request and response, and result
  retrieval. Preserve released contracts and deliberate limits. Check whether a
  constraint comes only from a fixture or an unreleased design.
- Prevent unnecessary work at its source before adding a check, adapter or
  cache. Reuse C++20 and MQT Core facilities. Check each consumer in isolation
  for unnecessary headers, libraries and optional imports.
- After a substantial change, revisit the largest remaining cost or complexity.
  Test the strongest simpler alternative with a real caller. Continue within
  scope while a feasible check could materially change the decision.

## IBM contracts

- Preserve the QDMI C ABI, `IBM_` prefix and installed
  [device IDs](docs/device_catalog.md). Never let C++ exceptions cross the C
  boundary. Honor size queries, null checks, handle validation and status codes.
  Jobs retain session resources until freed. Never retry submissions
  automatically. Freeing a handle does not cancel a remote job.
- Keep program handling in `src/` within the [native API](docs/api.md). Extract
  result layouts and supply missing OpenQASM ECR/RZZ definitions. Preserve
  authored gates, includes, stored program bytes and exact QPY sizes. Leave
  compilation and routing to callers such as MQT Core, and instruction
  validation to Qiskit and IBM. Keep physical qubit indices intact. Reassemble
  Sampler results in register declaration order, highest bit on the left. Retain
  leading zeros, program order and shot order through retrieval.
- Preserve the `ibm.qdmi` namespace in `python/ibm/qdmi/` and the catalogue
  template in `cmake/`. Reuse MQT Core's backend, job and primitives. Keep
  discovery, framework imports and package information commands offline.
- Use C++ casts, `///` for Doxygen at declarations, `//` for implementation
  comments and Google-style Python docstrings. Fix Ruff and ty findings at the
  source. Keep suppressions narrow and justified. Preserve Apache-2.0 WITH
  LLVM-exception and inherited copyright and license notices.

## Offline validation

- Extend tests for changed behavior or concrete regressions. Use synthetic
  fixtures and independently derived results. Before removing tests, identify
  which remaining assertions protect each failure, ordering and lifetime
  guarantee. Never use QPU time to improve coverage.
- Use `uv sync --locked --only-group dev` for dependencies. Separate native,
  wheel, documentation and installed-consumer builds under `build/`. Run package
  builds sequentially. Keep generated output out of commits.
- Use the `release` CMake preset for configure, build and CTest. Run
  `ctest --preset release -R DeviceConformance` for the shared suite and
  `cmake -P test/install.cmake` for the installed consumer. Run
  `uvx nox -s integration-tests` separately from framework tests. This session
  owns device initialization and checks the installed ABI over loopback HTTP.
- Start with `uvx nox -s tests-3.14 -- <path>`. Use `uvx nox -s tests minimums`
  for the matrix. Keep Runtime dependencies out of the shared test group.
  Feature sessions install the relevant extras. Exercise official fake-device
  metadata with ideal MQT Core simulation in regular tests.
- Measure performance claims on comparable end-to-end workloads, including an
  independent case and one that could regress. Report the baseline, variation
  and output quality. Keep experiments outside the repository.
- Run `uvx nox -s lint` after each batch of changes. For C++ changes, reproduce
  the [shared Clang linter](.github/workflows/ci.yml) on every line of each
  changed file. Report existing diagnostics. Inspect formatter edits and rerun
  affected checks.

## Live IBM access

- Keep local checks offline unless authorized. Skip `live` and `quantum` tests
  before reading credentials unless explicitly enabled. `--run-live` enables
  [metadata](docs/development.md#live-ibm-metadata) only. CI checks Berlin and
  Aachen on same-repository PRs, merge queues and `main`. Forks receive no
  credentials.
- Follow the [hardware gate](docs/development.md#gated-quantum-execution).
  Require a fresh, explicitly authorized `live-tests.yml` dispatch on `main`
  with `suite=quantum`. Only the hardware step uses `--run-quantum`. Ordinary
  CI, labels and reruns never authorize execution. Test the native device and
  the same candidate wheel offline first.
- Run Berlin then Aachen, one job per backend, two programs of 64 shots each and
  at most 60 seconds of QPU execution per job. Limit waits to one hour per
  backend. Confine credentials to the final live test step in the `ibm-quantum`
  environment.
- Use fixed diagnostic categories. Never print, log, store or commit
  credentials, account identifiers, private backend details, raw responses,
  topology or calibration snapshots. Never upload hardware results or job IDs.
  Reproduce failures with synthetic fixtures.
- Preserve shared CI workflows, change detection and the single `🚦 Check`
  aggregate. Keep hardware triggers separate. Do not add check-history lookups,
  artifact reuse or custom workflow-expression harnesses. Retain required
  pre-commit.ci and Read the Docs checks.

## Documentation and contributions

- Explain current behavior in established terms. Keep prompts and review history
  out of public text. Change generated files at their source and shared
  templates in the owning repository. Build documentation with
  `uvx nox --non-interactive -s docs`. Mark cells requiring credentials or Slurm
  with `:tags: [skip-execution]`.
- Group related user-visible changes in `CHANGELOG.md`. Once the PR exists, end
  each entry with its PR and all contributor links, e.g.
  `([#123]) ([**@username**])`, without a period. Define links at the bottom.
- Start focused commits with a gitmoji and an imperative subject. Aim for 50
  characters, maximum 72. Sign commits and annotated tags. Verify each commit
  with `git verify-commit HEAD` before pushing. Never bypass signing. Preserve
  human attribution. Use `Assisted-by` for AI, never `Co-authored-by`.
- Require explicit authorization to push, publish, merge or expand scope. Start
  every agent-authored or agent-edited public text body with
  `🤖 *AI text below* 🤖`. Titles and commit messages are exempt. Follow the
  [PR template](.github/pull_request_template.md), describe AI assistance, apply
  appropriate labels and use the requested assignee. Never invent checklist
  items or attest to human review. Do not work on `good first issue` tasks or
  post repetitive reviews.
- Inspect the final diff and status. After an authorized push, verify the remote
  head. Report local, live and hosted checks for that revision, including gaps.
  Never count queued or earlier runs as passes. Monitor CI only on request.
