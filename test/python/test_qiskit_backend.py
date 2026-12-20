# Copyright (c) 2026 Munich Quantum Software Company GmbH
# All rights reserved.
#
# Licensed under the Apache License v2.0 with LLVM Exceptions (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# https://llvm.org/LICENSE.txt
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
# WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. See the
# License for the specific language governing permissions and limitations under
# the License.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

"""Public Qiskit execution through the real installed MQT Core/native stack."""

from __future__ import annotations

from typing import TYPE_CHECKING
from unittest.mock import Mock

import numpy as np
import pytest
from mqt.core.mlir import TargetEnvironment, serialize_program
from mqt.core.plugins.qiskit.exceptions import CircuitValidationError, JobSubmissionError, UnsupportedOperationError
from mqt.core.qdmi import Device, ProgramFormat, builtin_driver
from offline_service import CRN
from qiskit import QuantumCircuit
from qiskit.circuit import Parameter
from qiskit.providers import JobStatus
from qiskit.quantum_info import Operator
from qiskit_service import open_backend, submitted_circuit

from ibm.qdmi import job_parameters
from ibm.qdmi import qiskit as adapter
from ibm.qdmi.constants import SessionParameter
from ibm.qdmi.qiskit import IBMBackend

if TYPE_CHECKING:
    from qiskit_service import Runtime


@pytest.mark.parametrize(
    ("dt", "pulse_alignment", "expected"),
    [(0.25, 32, 2.5e-10), (None, 32, None), (0, 32, None), ("0.25", 32, None), (0.25, 0, None)],
)
def test_backend_sampling_interval(runtime: Runtime, dt: object, pulse_alignment: int, expected: float | None) -> None:
    """Convert IBM's nanoseconds once and preserve support for incomplete metadata."""
    runtime.set_configuration("dt", dt)
    runtime.set_configuration(
        "timing_constraints",
        {"granularity": 16, "min_length": 64, "pulse_alignment": pulse_alignment, "acquire_alignment": 16},
    )
    backend = open_backend(runtime)
    if expected is None:
        assert backend.dt is None
    else:
        assert backend.dt == pytest.approx(expected)
        assert backend.target.durations().dt == backend.dt
        assert backend.target.granularity == 16
        assert backend.target.min_length == 64
        assert backend.target.pulse_alignment == 32
        assert backend.target.acquire_alignment == 16


@pytest.mark.parametrize(
    "raw", ["vendor data", '{"schema":"ibm.timing.v1"}', '{"schema":"ibm.timing.v1","dt":2.5e-10,"pulse_alignment":0}']
)
def test_backend_ignores_invalid_optional_timing(runtime: Runtime, monkeypatch: pytest.MonkeyPatch, raw: str) -> None:
    """Keep the ordinary target usable when the custom slot contains other data."""
    device = Mock(spec=Device)
    device.query_custom_property.return_value = raw
    monkeypatch.setattr(IBMBackend, "device", property(lambda _backend: device))
    backend = open_backend(runtime)
    assert backend.dt is None
    assert "x" in backend.target.operation_names


def test_direct_qdmi_dynamical_decoupling(runtime: Runtime) -> None:
    """Send the documented JSON string through MQT Core's direct job API."""
    backend = open_backend(runtime)
    program = 'OPENQASM 3; include "stdgates.inc"; qubit[5] q; bit[1] c; x q[4]; c[0] = measure q[4];'
    job = backend.device.submit_job(
        program,
        ProgramFormat.QASM3,
        num_shots=7,
        custom_parameters=job_parameters(
            max_execution_time=17, dynamical_decoupling={"enable": True, "sequence_type": "XpXm"}
        ),
    )
    job.wait(10)
    assert job.get_shots() == ["1"] * 7
    submitted = runtime.snapshot()["submissions"]
    assert len(submitted) == 1
    assert submitted[0]["cost"] == 17
    assert submitted[0]["params"]["options"]["dynamical_decoupling"]["enable"] is True
    assert submitted[0]["params"]["options"]["dynamical_decoupling"]["sequence_type"] == "XpXm"


def test_named_job_options(runtime: Runtime) -> None:
    """Apply backend defaults, persistent settings and per-run overrides to the native job."""
    backend = IBMBackend(device=open_backend(runtime).device, max_execution_time=42)
    backend.set_options(dynamical_decoupling={"enable": True})
    circuit = QuantumCircuit(1, 1)
    circuit.measure(0, 0)
    backend.run(circuit, shots=2, max_execution_time=12, dynamical_decoupling={}).result()
    backend.run(circuit, shots=2).result()
    first, second = runtime.snapshot()["submissions"]
    assert [first["cost"], second["cost"]] == [12, 42]
    assert first["params"]["options"]["dynamical_decoupling"]["enable"] is False
    assert second["params"]["options"]["dynamical_decoupling"]["enable"] is True


@pytest.mark.parametrize("limit", [0, -1, True, 1.5, 10801])
def test_invalid_execution_limit(runtime: Runtime, limit: object) -> None:
    """Reject invalid time limits before a submission."""
    backend = open_backend(runtime)
    circuit = QuantumCircuit(1, 1)
    circuit.measure(0, 0)
    with pytest.raises(CircuitValidationError, match="max_execution_time"):
        backend.run(circuit, max_execution_time=limit)
    assert not runtime.snapshot()["submissions"]


@pytest.mark.parametrize("options", ['{"enable": true}', {1: "XX"}, {"enable": float("nan")}])
def test_invalid_decoupling_options(runtime: Runtime, options: object) -> None:
    """Reject malformed dynamical decoupling settings before submission."""
    backend = open_backend(runtime)
    circuit = QuantumCircuit(1, 1)
    circuit.measure(0, 0)
    with pytest.raises(CircuitValidationError):
        backend.run(circuit, dynamical_decoupling=options)
    assert not runtime.snapshot()["submissions"]


@pytest.mark.parametrize("standard_include", [False, True])
def test_native_compiler_qasm_import(runtime: Runtime, *, standard_include: bool) -> None:
    """ECR/RZZ declarations preserve qubit placement and measurement results."""
    config = runtime.snapshot()["configuration"]
    runtime.set_configuration("basis_gates", [*config["basis_gates"], "ecr", "rzz"])
    runtime.set_configuration(
        "gates",
        [
            *config["gates"],
            {"name": "ecr", "parameters": [], "coupling_map": [[3, 4]]},
            {"name": "rzz", "parameters": ["theta"], "coupling_map": [[3, 4]]},
        ],
    )
    backend = open_backend(runtime)
    circuit = QuantumCircuit(5, 4)
    circuit.x(4)
    circuit.ecr(3, 4)
    circuit.rzz(0.25, 3, 4)
    circuit.measure([3, 4, 3], [0, 2, 3])
    program = serialize_program(
        circuit, target=TargetEnvironment.from_device(backend.device, program_format=ProgramFormat.QASM3)
    )
    assert isinstance(program.payload, str)
    assert 'include "stdgates.inc";' in program.payload
    assert "gate ecr" not in program.payload
    assert "$3" in program.payload
    assert "$4" in program.payload
    source = program.payload
    if not standard_include:
        source = source.replace('include "stdgates.inc";', "").replace("x $4;", "U(pi,0,pi) $4;")
    job = backend.device.submit_job(source, program.program_format, num_shots=16)
    assert job.wait(10)
    source = runtime.snapshot()["submissions"][0]["params"]["pubs"][0][0]
    emitted = submitted_circuit(source)
    emitted.remove_final_measurements()
    circuit.remove_final_measurements()
    np.testing.assert_allclose(
        Operator(emitted).data,
        Operator(circuit).data,
        atol=1e-12,
    )
    assert program.result_layout is not None
    shots = job.get_shots()
    assert len(shots) == 16
    for raw in shots:
        decoded = program.result_layout.decode_bits(raw)
        assert len(decoded) == 4
        assert decoded[2] == "0"
        assert decoded[0] == decoded[3]


@pytest.mark.parametrize("shots", [0, -1, True, 1.5])
def test_invalid_shots_submit_nothing(runtime: Runtime, shots: object) -> None:
    """Invalid shots never reach the native submission endpoint."""
    backend = open_backend(runtime)
    circuit = QuantumCircuit(1, 1)
    circuit.measure(0, 0)
    with pytest.raises(CircuitValidationError):
        backend.run(circuit, shots=shots)
    assert not runtime.snapshot()["submissions"]


@pytest.mark.parametrize("invalid", ["gate", "sites", "unbound", "unmeasured"])
def test_entire_batch_validated_before_submission(runtime: Runtime, invalid: str) -> None:
    """A later invalid circuit prevents even the first batch submission."""
    backend = open_backend(runtime)
    valid = QuantumCircuit(2, 2)
    valid.measure([0, 1], [0, 1])
    circuit = QuantumCircuit(2, 2)
    if invalid == "gate":
        circuit.h(0)
    elif invalid == "sites":
        circuit.cx(1, 0)
    elif invalid == "unbound":
        circuit.rz(Parameter("theta"), 0)
    if invalid != "unmeasured":
        circuit.measure([0, 1], [0, 1])
    with pytest.raises((CircuitValidationError, UnsupportedOperationError)):
        backend.run([valid, circuit])
    assert not runtime.snapshot()["submissions"]


def test_multi_program_submission_and_indexed_results(runtime: Runtime) -> None:
    """Distinct circuits share one request and retain their input order."""
    backend = open_backend(runtime)
    zero = QuantumCircuit(1, 1, name="zero", metadata={"index": 0})
    zero.measure(0, 0)
    one = QuantumCircuit(1, 1, name="one", metadata={"index": 1})
    one.x(0)
    one.measure(0, 0)
    job = backend.run([zero, one], shots=4, memory=True)
    result = job.result()
    assert result.get_counts(0) == {"0": 4}
    assert result.get_counts(1) == {"1": 4}
    results = result.results
    assert results is not None
    assert results[0].header["metadata"] == {"index": 0}
    assert results[1].header["metadata"] == {"index": 1}
    submissions = runtime.snapshot()["submissions"]
    assert len(submissions) == 1
    assert len(submissions[0]["params"]["pubs"]) == 2
    retrieved = open_backend(runtime).device.retrieve_job_by_id(job.job_id())
    assert retrieved.get_shots(0) == ["0"] * 4
    assert retrieved.get_shots(1) == ["1"] * 4


def test_failed_multi_program_submission_is_not_retried(runtime: Runtime) -> None:
    """An uncertain native submission never creates a replacement execution."""
    backend = open_backend(runtime)
    circuit = QuantumCircuit(1, 1)
    circuit.measure(0, 0)
    runtime.set_state("Queued", 1)
    with pytest.raises(JobSubmissionError):
        backend.run([circuit, circuit], shots=4)
    assert len(runtime.snapshot()["submissions"]) == 1
    assert not runtime.snapshot()["cancellations"]


def test_status_cancellation_and_retrieval(runtime: Runtime) -> None:
    """Job state and genuine results remain accessible through a fresh session."""
    backend = open_backend(runtime)
    circuit = QuantumCircuit(1, 1)
    circuit.x(0)
    circuit.measure(0, 0)
    runtime.set_state("Queued", 0)
    job = backend.run(circuit, shots=4, memory=True)
    assert job.status() == JobStatus.QUEUED
    assert job.cancel()
    assert job.status() == JobStatus.CANCELLED
    runtime.set_state("Completed", 0)
    job = backend.run(circuit, shots=4, memory=True)
    fresh = open_backend(runtime)
    retrieved = fresh.device.retrieve_job_by_id(job.job_id())
    assert retrieved.get_shots() == job.result().get_memory()
    assert len(runtime.snapshot()["submissions"]) == 2


@pytest.mark.parametrize("use_environment", [False, True])
def test_session_overrides_and_existing_device(monkeypatch: pytest.MonkeyPatch, *, use_environment: bool) -> None:
    """Forward explicit overrides and leave environment defaults to the native device."""
    device = Mock(spec=Device)
    opened = Mock(return_value=device)
    initialized = Mock(return_value=None)
    monkeypatch.setattr(builtin_driver, "open_device", opened)
    monkeypatch.setattr(adapter.QDMIBackend, "__init__", initialized)
    monkeypatch.setenv("IBM_QUANTUM_API_KEY", "synthetic-key" if use_environment else "wrong-key")
    monkeypatch.setenv("IBM_QUANTUM_INSTANCE_CRN", CRN if use_environment else "wrong-crn")
    monkeypatch.setenv("IBM_QUANTUM_BACKEND", "ibm_test" if use_environment else "wrong-backend")
    IBMBackend(
        base_url="http://127.0.0.1:1",
        auth_url="http://127.0.0.1:1/auth",
        request_timeout_ms=750,
        api_key=None if use_environment else "synthetic-key",
        instance_crn=None if use_environment else CRN,
        backend_name=None if use_environment else "ibm_test",
    )
    opened.assert_called_once_with(
        "ibm.default",
        token=None if use_environment else "synthetic-key",
        backend=None if use_environment else "ibm_test",
        custom_parameters=None if use_environment else {SessionParameter.INSTANCE_CRN: CRN},
        base_url="http://127.0.0.1:1",
        auth_url="http://127.0.0.1:1/auth",
        request_timeout_ms=750,
    )
    assert initialized.call_args.kwargs["device"] is device
    IBMBackend(device=device)
    assert initialized.call_args.kwargs["device"] is device
    assert opened.call_count == 1
    with pytest.raises(ValueError, match="different device ID"):
        IBMBackend("ibm.berlin", device=device)
    with pytest.raises(ValueError, match="session"):
        IBMBackend(device=device, api_key="")


@pytest.mark.parametrize(("device_id", "backend_name"), [("ibm.berlin", "ibm_berlin"), ("ibm.aachen", "ibm_aachen")])
def test_concrete_catalogue_selection(
    runtime: Runtime, monkeypatch: pytest.MonkeyPatch, device_id: str, backend_name: str
) -> None:
    """Concrete IDs select their backend despite the generic environment default."""
    monkeypatch.setenv("IBM_QUANTUM_BACKEND", "wrong-backend")
    runtime.set_configuration("backend_name", backend_name)
    url = runtime.snapshot()["url"]
    backend = IBMBackend(device_id, api_key="synthetic-key", instance_crn=CRN, base_url=url, auth_url=url + "/auth")
    assert backend.device.name() == backend_name
    assert backend.device_id == device_id
    assert any(f"/backends/{backend_name}/configuration" in path for path, _, _ in runtime.snapshot()["requests"])


def test_generic_selection_required(runtime: Runtime, monkeypatch: pytest.MonkeyPatch) -> None:
    """Missing backend selection fails before authentication or metadata access."""
    monkeypatch.delenv("IBM_QUANTUM_BACKEND", raising=False)
    url = runtime.snapshot()["url"]
    with pytest.raises(ValueError, match="Allocating QDMI session"):
        IBMBackend(api_key="synthetic-key", instance_crn=CRN, base_url=url, auth_url=url + "/auth")
    assert not runtime.snapshot()["requests"]


def test_compiled_zero_output_rejects_whole_batch(runtime: Runtime) -> None:
    """A zero-output compiled artifact prevents submission of the entire batch."""
    backend = open_backend(runtime)
    unmeasured = QuantumCircuit(1)
    unmeasured.x(0)
    program = serialize_program(unmeasured, target=TargetEnvironment.from_device(backend.device))
    assert not isinstance(program, list)
    measured = QuantumCircuit(1, 1)
    measured.measure(0, 0)
    with pytest.raises(CircuitValidationError, match="measured output"):
        backend.run([measured, program], shots=2)
    assert not runtime.snapshot()["submissions"]


@pytest.mark.parametrize("classical_width", [0, 2])
def test_compile_requires_measurement(runtime: Runtime, classical_width: int) -> None:
    """Compilation enforces the same measurement requirement as native run."""
    backend = open_backend(runtime)
    circuit = QuantumCircuit(1, classical_width)
    circuit.x(0)
    with pytest.raises(CircuitValidationError, match="At least one measurement"):
        backend.compile(circuit)
    assert not runtime.snapshot()["submissions"]


def test_run_materializes_generator_once(runtime: Runtime) -> None:
    """A generator survives provider validation and reaches shared submission."""
    backend = open_backend(runtime)
    circuit = QuantumCircuit(1, 1)
    circuit.x(0)
    circuit.measure(0, 0)
    result = backend.run((circuit for _ in range(2)), shots=4).result()
    assert result.get_counts() == [{"1": 4}, {"1": 4}]


def test_fractional_backend_omits_branching(runtime: Runtime) -> None:
    """Backend metadata must advertise if_else before exposing control flow."""
    config = runtime.snapshot()["configuration"]
    runtime.set_configuration(
        "supported_instructions", [name for name in config["supported_instructions"] if name != "if_else"]
    )
    backend = open_backend(runtime)
    assert "if_else" not in backend.target.operation_names
