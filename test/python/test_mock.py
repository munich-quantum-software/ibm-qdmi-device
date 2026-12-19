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

"""Official Runtime fakes exercised through the installed native QDMI device."""

from __future__ import annotations

import json
import subprocess
import sys
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from http.client import HTTPConnection
from io import BytesIO
from typing import Literal
from unittest.mock import Mock
from urllib.parse import urlsplit

import numpy as np
import pennylane as qml
import pytest

pytest.importorskip("qiskit_ibm_runtime")

from mqt.core.mlir import OutputFormat, compile_program
from mqt.core.qdmi import Job, ProgramFormat, builtin_driver
from mqt.core.qdmi.builtin_driver import open_device
from qiskit import QuantumCircuit, qpy, transpile
from qiskit.circuit import ClassicalRegister, Delay, Parameter, QuantumRegister
from qiskit.primitives import BitArray, PrimitiveResult, SamplerPubResult
from qiskit.quantum_info import SparsePauliOp
from qiskit_ibm_runtime import QuantumProgram
from qiskit_ibm_runtime.fake_provider import FakeManilaV2
from qiskit_ibm_runtime.options_models.executor import ExecutorOptions
from qiskit_ibm_runtime.results import QuantumProgramResult
from samplomatic import build
from samplomatic.transpiler import generate_boxing_pass_manager

from ibm import qdmi
from ibm.qdmi.constants import SessionParameter
from ibm.qdmi.mock import connection
from ibm.qdmi.pennylane import IBMDevice
from ibm.qdmi.qiskit import IBMBackend


def test_mock_round_trip_without_cloud_credentials(monkeypatch: pytest.MonkeyPatch) -> None:
    """A named fake runs real circuits and supports retrieval through another session."""
    monkeypatch.setenv("IBM_QUANTUM_API_KEY", "must-not-be-used")
    monkeypatch.setenv("IBM_QUANTUM_INSTANCE_CRN", "must-not-be-used")
    backend = IBMBackend(backend_name="fake_manila")
    assert backend.num_qubits == 5
    circuit = QuantumCircuit(2)
    circuit.h(0)
    circuit.cx(0, 1)
    circuit.measure_all()
    compiled = transpile(circuit, backend, seed_transpiler=7)
    job = backend.run([compiled, compiled], shots=64, memory=True)
    result = job.result()
    for index in range(2):
        assert sum(result.get_counts(index).values()) == 64
        assert dict(Counter(result.get_memory(index))) == result.get_counts(index)
        assert set(result.get_counts(index)) == {"00", "11"}
    fresh = IBMBackend(backend_name="fake_manila")
    retrieved = fresh.device.retrieve_job_by_id(job.job_id())
    assert retrieved.program_format == ProgramFormat.QPY
    assert retrieved.get_shots(0) == result.get_memory(0)


@pytest.mark.parametrize("name", ["x", "custom_x"])
def test_mock_checks_native_names_after_qasm_declarations(name: str) -> None:
    """Standard definitions become native instructions; other names fail."""
    backend = IBMBackend(backend_name="fake_manila")
    source = f"OPENQASM 3; gate {name} a {{ U(pi,0,pi) a; }} bit[1] c; {name} $0; c[0] = measure $0;"
    job = backend.device.submit_job(source, ProgramFormat.QASM3, num_shots=4)
    job.wait(10)
    if name == "x":
        assert job.get_shots() == ["1"] * 4
    else:
        assert job.check() == Job.Status.FAILED


@pytest.mark.parametrize("initialized", [True, False])
def test_qasm_classical_outputs_default_to_zero(*, initialized: bool) -> None:
    """MQT compatibility mode returns zero for both explicit and unwritten bits."""
    backend = IBMBackend(backend_name="fake_manila")
    declaration = 'bit[2] c; c = "00";' if initialized else "bit[2] c;"
    source = f'OPENQASM 3; include "stdgates.inc"; {declaration} x $0; c[1] = measure $0;'
    job = backend.device.submit_job(source, ProgramFormat.QASM3, num_shots=4)
    assert job.wait(10)
    assert job.check() == Job.Status.DONE
    assert job.get_shots() == ["10"] * 4


def test_unknown_fake_fails_locally() -> None:
    """A misspelled fake cannot fall through to hardware."""
    with pytest.raises(ValueError, match="Unknown fake backend"):
        IBMBackend(backend_name="fake_does_not_exist")


def test_fake_connection_overrides_select_remote_service(monkeypatch: pytest.MonkeyPatch) -> None:
    """An explicit endpoint can serve a fake-prefixed backend remotely."""
    opened = Mock()
    monkeypatch.setattr(builtin_driver, "open_device", opened)
    qdmi.open_device(backend_name="fake_lagos", base_url="http://127.0.0.1:8290")
    parameters = opened.call_args.kwargs
    assert parameters["custom_parameters"] == {SessionParameter.BACKEND: "fake_lagos"}
    assert parameters["base_url"] == "http://127.0.0.1:8290"


def test_mock_metadata_and_environment_selection(monkeypatch: pytest.MonkeyPatch) -> None:
    """The generic environment selector uses official metadata without IAM access."""
    monkeypatch.setenv("IBM_QUANTUM_BACKEND", "fake_manila")
    backend = IBMBackend()
    official = FakeManilaV2()
    assert backend.num_qubits == official.num_qubits
    assert backend.coupling_map is not None
    assert set(backend.coupling_map.get_edges()) == set(official.coupling_map.get_edges())
    assert {"x", "sx", "rz", "cx", "measure"} <= set(backend.target.operation_names)


def test_register_order_binding_and_primitives() -> None:
    """Native sampling preserves unequal registers and binds parameter sweeps."""
    backend = IBMBackend(backend_name="fake_manila")
    qubits = QuantumRegister(2)
    left = ClassicalRegister(1, "left")
    right = ClassicalRegister(2, "right")
    circuit = QuantumCircuit(qubits, left, right)
    theta = Parameter("theta")
    circuit.rx(theta, 0)
    circuit.measure(0, right[1])
    circuit.measure(1, left[0])
    compiled = transpile(circuit, backend, seed_transpiler=7)
    result = backend.run([compiled, compiled], parameter_values=[{theta: 0}, {theta: np.pi}], shots=128).result()
    assert result.get_counts(0) == {"00 0": 128}
    assert result.get_counts(1) == {"10 0": 128}
    sampler_result = backend.sampler().run([compiled.assign_parameters({theta: 0})], shots=16).result()
    joint = sampler_result[0].join_data()
    assert isinstance(joint, BitArray)
    assert sum(joint.get_counts().values()) == 16
    observable = SparsePauliOp("Z")
    one = QuantumCircuit(1)
    compiled_one = transpile(one, backend, seed_transpiler=7)
    estimator_result = (
        backend.estimator().run([(compiled_one, observable.apply_layout(compiled_one.layout))], precision=0.1).result()
    )
    assert float(estimator_result[0].data["evs"]) == pytest.approx(1)


def test_executor_simulates_circuit_and_samplex_items() -> None:
    """Executor runs real parameterized items and preserves shaped correction arrays."""
    circuit = QuantumCircuit(1, 1)
    circuit.rz(Parameter("theta"), 0)
    circuit.measure(0, 0)
    program = QuantumProgram(shots=8, passthrough_data={"experiment": "local"})
    arguments = np.array([[0.0], [np.pi / 2]])
    program.append_circuit_item(circuit, circuit_arguments=arguments)
    boxed = generate_boxing_pass_manager(enable_gates=False, enable_measures=True).run(circuit)
    template, samplex = build(boxed)
    program.append_samplex_item(
        template, samplex=samplex, samplex_arguments={"parameter_values": arguments}, shape=(2, 2)
    )
    backend = IBMBackend(backend_name="fake_manila")
    executor = backend.executor()
    job = executor.run(program)
    result = job.result(timeout=30)
    assert isinstance(result, QuantumProgramResult)
    assert result[0]["c"].shape == (2, 8, 1)
    assert result[1]["c"].shape == (2, 2, 8, 1)
    assert "measurement_flips.c" in result[1]
    assert result.passthrough_data == {"experiment": "local"}
    stored = backend.device.retrieve_job_by_id(job.job_id()).get_program()
    assert json.loads(stored)["quantum_program"]["passthrough_data"] == {"experiment": "local"}
    retrieved = IBMBackend(backend_name="fake_manila").executor().retrieve_job(job.job_id()).result(timeout=30)
    np.testing.assert_array_equal(retrieved[1]["c"], result[1]["c"])


def test_mock_pennylane() -> None:
    """Framework helpers share the same native mock selection."""
    device = IBMDevice(wires=1, backend_name="fake_manila")

    @qml.qnode(device, shots=128)
    def circuit() -> qml.measurements.MeasurementProcess:
        qml.PauliX(0)
        return qml.sample(wires=0)

    assert np.all(circuit() == 1)


def test_executor_sampler() -> None:
    """Sample a parameter sweep through native Executor and decode its counts."""
    backend = IBMBackend(backend_name="fake_manila")
    theta = Parameter("theta")
    circuit = QuantumCircuit(1)
    circuit.rx(theta, 0)
    circuit.measure_all()
    compiled = compile_program(circuit, target=backend.device, output=OutputFormat.QISKIT)
    sampler = backend.executor_sampler(options={"twirling": {"enable_gates": False, "enable_measure": True}})
    job = sampler.run([(compiled, {(theta.name,): [[0.0], [np.pi]]})], shots=64)
    result = job.result(timeout=30)
    assert job.done()
    assert isinstance(result, PrimitiveResult)
    assert result[0].data.meas.get_counts(0) == {"0": 64}
    assert result[0].data.meas.get_counts(1) == {"1": 64}


def test_executor_estimator() -> None:
    """Estimate observables through native Executor and decode expectation values."""
    backend = IBMBackend(backend_name="fake_manila")
    circuit = QuantumCircuit(2)
    circuit.h(0)
    circuit.cx(0, 1)
    compiled = compile_program(circuit, target=backend.device, output=OutputFormat.QISKIT)
    observables = [SparsePauliOp(pauli).apply_layout(compiled.layout) for pauli in ("ZZ", "XX")]
    estimator = backend.executor_estimator(options={"resilience_level": 0})
    result = estimator.run([(compiled, observables)], precision=0.125).result(timeout=None)
    assert isinstance(result, PrimitiveResult)
    np.testing.assert_allclose(result[0].data.evs, [1, 1])


def test_backend_run_preserves_scheduled_delay() -> None:
    """Submit a timed ISA circuit through the native Sampler transport."""
    backend = IBMBackend(backend_name="fake_manila")
    circuit = QuantumCircuit(1, 1)
    circuit.x(0)
    circuit.delay(32, 0, unit="ns")
    circuit.measure(0, 0)
    compiled = transpile(circuit, backend, initial_layout=[2], optimization_level=0)
    job = backend.run(compiled, shots=4, memory=True)
    assert job.result().get_memory() == ["1"] * 4
    submitted = backend.device.retrieve_job_by_id(job.job_id())
    assert submitted.program_format == ProgramFormat.QPY
    (restored,) = qpy.load(BytesIO(submitted.get_program(bytes)))
    (emitted_delay,) = restored.get_instructions("delay")
    assert emitted_delay.operation == Delay(144)
    assert restored.find_bit(emitted_delay.qubits[0]).index == 2


def test_executor_dynamical_decoupling_on_fake_backend() -> None:
    """Run scheduled Executor circuits on the ideal simulator."""
    backend = IBMBackend(backend_name="fake_manila")
    circuit = QuantumCircuit(1)
    circuit.x(0)
    circuit.delay(1024, 0)
    dd = {"enable": True}
    sampler = backend.executor_sampler(options={"dynamical_decoupling": dd})
    measured = circuit.copy()
    measured.measure_all()
    sample = sampler.run([measured], shots=8).result(timeout=30)[0]
    assert isinstance(sample, SamplerPubResult)
    assert sample.join_data().get_counts() == {"1": 8}

    estimator = backend.executor_estimator(options={"dynamical_decoupling": dd, "resilience_level": 0})
    estimate = estimator.run([(circuit, SparsePauliOp("Z"))], precision=0.5).result(timeout=30)[0]
    np.testing.assert_allclose(estimate.data.evs, -1.0)


@pytest.mark.parametrize(
    ("meas_level", "execution"),
    [
        ("avg_kerneled", {}),
        ("classified", {"init_qubits": False}),
        ("classified", {"scheduler_timing": True}),
        ("classified", {"stretch_values": True}),
    ],
)
def test_executor_mock_rejects_unsupported_execution(
    meas_level: Literal["avg_kerneled", "classified"], execution: dict[str, bool]
) -> None:
    """Fail jobs whose requested results or shot initialization the mock cannot provide."""
    backend = IBMBackend(backend_name="fake_manila")
    circuit = QuantumCircuit(1, 1)
    circuit.measure(0, 0)
    program = QuantumProgram(shots=4, meas_level=meas_level)
    program.append_circuit_item(circuit)
    options = ExecutorOptions.model_validate({"execution": execution})
    job = backend.executor(options=options).run(program)

    with pytest.raises(RuntimeError):
        job.result(timeout=30)
    assert job.status() == Job.Status.FAILED


def test_mock_concurrent_sessions() -> None:
    """Independent native sessions share one service without losing job identity."""

    def run(index: int) -> tuple[str, int]:
        backend = IBMBackend(backend_name="fake_manila")
        circuit = QuantumCircuit(1, 1)
        circuit.measure(0, 0)
        job = backend.run(circuit, shots=8 + index)
        return job.job_id(), sum(job.result().get_counts().values())

    with ThreadPoolExecutor(max_workers=2) as pool:
        results = list(pool.map(run, range(2)))
    assert len({identifier for identifier, _ in results}) == 2
    assert [shots for _, shots in results] == [8, 9]


def test_executor_failure_and_cancellation() -> None:
    """Simulator errors fail native jobs; cancellation follows the real local job state."""
    backend = IBMBackend(backend_name="fake_manila")
    circuit = QuantumCircuit(1, 1)
    circuit.h(0)  # Simulatable, but outside Fake Manila's native gate set.
    circuit.measure(0, 0)
    program = QuantumProgram(shots=8)
    program.append_circuit_item(circuit)
    job = backend.executor().run(program)
    with pytest.raises(RuntimeError):
        job.result(timeout=30)
    assert job.status() == Job.Status.FAILED
    valid = QuantumCircuit(1, 1)
    valid.measure(0, 0)
    sampler = backend.run(valid, shots=8)
    if sampler.cancel():
        assert sampler.cancelled()
    else:
        assert sum(sampler.result().get_counts().values()) == 8


def test_local_http_validation() -> None:
    """The loopback boundary rejects malformed requests and unknown resources."""
    parameters = connection("fake_manila")
    token = parameters["token"]
    assert token is not None
    endpoint = urlsplit(parameters["base_url"])
    source = 'OPENQASM 3; include "stdgates.inc"; qubit[1] q; bit[1] c; c[0] = measure q[0];'
    params = {"version": 2, "support_qiskit": False, "pubs": [[source, None, 4]]}
    request = {"backend": "fake_manila", "program_id": "sampler", "params": params}
    cases = [
        ("POST", "/auth", {}, {}, 401),
        ("POST", "/v1/jobs", {**request, "backend": "wrong"}, {}, 400),
        ("POST", "/v1/jobs", {**request, "program_id": "unknown"}, {}, 400),
        ("POST", "/v1/jobs", {**request, "params": {**params, "version": 1}}, {}, 400),
        ("POST", "/v1/jobs", {**request, "params": {**params, "pubs": []}}, {}, 400),
        ("POST", "/v1/jobs", {**request, "params": {**params, "pubs": [[source, None, True]]}}, {}, 400),
        ("POST", "/v1/jobs", {**request, "params": {**params, "pubs": [[{}, None, 4]]}}, {}, 400),
        (
            "POST",
            "/v1/jobs",
            {**request, "params": {**params, "options": {"dynamical_decoupling": {"enable": True}}}},
            {},
            400,
        ),
        ("GET", "/v1/jobs/unknown", {}, {}, 404),
        ("GET", "/unknown", {}, {"Authorization": "wrong"}, 401),
        ("POST", "/v1/jobs", {}, {"Content-Length": str(16 * 1024 * 1024 + 1)}, 413),
    ]
    for method, path, payload, extra_headers, expected in cases:
        client = HTTPConnection("127.0.0.1", endpoint.port, timeout=10)
        try:
            client.request(
                method,
                path,
                body=json.dumps(payload),
                headers={
                    "Authorization": "Bearer " + token,
                    **extra_headers,
                },
            )
            response = client.getresponse()
            assert response.status == expected, path
            response.read()
        finally:
            client.close()


@pytest.mark.parametrize("width", [1, 8, 65])
def test_register_widths(width: int) -> None:
    """Native results preserve high bits, byte boundaries and leading zeros."""
    backend = IBMBackend(backend_name="fake_manila")
    circuit = QuantumCircuit(1, width)
    circuit.x(0)
    circuit.measure(0, width - 1)
    assert backend.run(circuit, shots=4).result().get_counts() == {"1" + "0" * (width - 1): 4}


def test_standalone_service() -> None:
    """Native clients can use the standalone service's printed session settings."""
    process = subprocess.Popen(
        [sys.executable, "-m", "ibm.qdmi.mock", "--backend-name", "fake_manila"],
        stdout=subprocess.PIPE,
        text=True,
    )
    try:
        assert process.stdout is not None
        parameters = json.loads(process.stdout.readline())
        parameters["custom_parameters"] = {
            SessionParameter.BACKEND: parameters.pop("custom1"),
            SessionParameter.INSTANCE_CRN: parameters.pop("custom2"),
        }
        backend = IBMBackend(device=open_device("ibm.default", **parameters))
        circuit = QuantumCircuit(1, 1)
        circuit.measure(0, 0)
        assert backend.run(circuit, shots=8).result().get_counts() == {"0": 8}
    finally:
        process.terminate()
        process.wait(timeout=10)
        if process.stdout is not None:
            process.stdout.close()
