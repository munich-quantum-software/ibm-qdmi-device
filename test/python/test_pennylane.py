# Copyright (c) 2026 - 2027 Munich Quantum Software Company GmbH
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

"""PennyLane regression tests through the installed IBM library and loopback API."""

from __future__ import annotations

import math
import os
import subprocess
import sys
from importlib.util import find_spec
from typing import TYPE_CHECKING, cast
from unittest.mock import Mock

import numpy as np
import pytest

if TYPE_CHECKING or find_spec("pennylane2") is not None:
    import pennylane2 as qml
    from pennylane2.core import QuantumScript

    INTERFACE = "jax"
else:
    import pennylane as qml
    from pennylane.tape import QuantumScript

    INTERFACE = "autograd"

from mqt.core import ddsim
from mqt.core.plugins.pennylane import (
    PennyLaneConfigurationError,
    PennyLaneExecutionError,
    PennyLaneTranslationError,
    PennyLaneValidationError,
)
from offline_service import CRN
from qiskit import QuantumCircuit
from qiskit.quantum_info import Operator as QiskitOperator
from qiskit_service import submitted_circuit

from ibm.qdmi import mock
from ibm.qdmi.pennylane import IBMDevice

if TYPE_CHECKING:
    from collections.abc import Hashable, Sequence
    from types import ModuleType

    from qiskit_service import Runtime

# PennyLane 2 registers Operator2 with Operator at runtime.
ops = cast("ModuleType", qml.ops)


def open_device(runtime: Runtime, wires: int | Sequence[Hashable] = 2) -> IBMDevice:
    """Open a fresh PennyLane session against the loopback service.

    Returns:
        The public IBM PennyLane device.
    """
    url = runtime.snapshot()["url"]
    return IBMDevice(
        wires=wires,
        backend_name="ibm_test",
        api_key="synthetic-key",
        instance_crn=CRN,
        base_url=url,
        auth_url=url + "/auth",
    )


def test_invalid_session_is_a_configuration_error(monkeypatch: pytest.MonkeyPatch) -> None:
    """Report a failed IBM session through the PennyLane adapter."""
    opened = Mock(side_effect=RuntimeError("Unknown IBM backend"))
    monkeypatch.setattr("mqt.core.qdmi.builtin_driver.open_device", opened)
    with pytest.raises(PennyLaneConfigurationError, match="Unknown IBM backend"):
        IBMDevice(backend_name="unknown")


def test_named_job_options(runtime: Runtime) -> None:
    """Forward IBM Sampler settings through a PennyLane device."""
    device = IBMDevice(
        device=open_device(runtime).qdmi_device, wires=1, max_execution_time=18, dynamical_decoupling={"enable": True}
    )

    @qml.qnode(device, shots=3)
    def circuit() -> qml.measurements.MeasurementProcess:
        qml.X(0)
        return qml.sample(wires=0)

    circuit()
    request = runtime.snapshot()["submissions"][0]
    assert request["cost"] == 18
    assert request["params"]["options"]["dynamical_decoupling"]["enable"] is True


def configure_entangler(runtime: Runtime, name: str) -> None:
    """Replace CX with one native entangler on the directed synthetic chain."""
    config = runtime.snapshot()["configuration"]
    gates = [gate for gate in config["gates"] if gate["name"] != "cx"]
    gates.append({
        "name": name,
        "parameters": ["theta"] if name == "rzz" else [],
        "coupling_map": config["coupling_map"],
    })
    runtime.set_configuration("gates", gates)
    runtime.set_configuration("basis_gates", ["x", "sx", "rz", name])


@pytest.mark.parametrize("wires", [2, ["control", "target"], [4, 2]])
def test_subset_wires_and_measurement_order(runtime: Runtime, wires: int | list[str] | list[int]) -> None:
    """Samples follow the requested qubit order after compilation."""
    device = open_device(runtime, wires)
    first, second = device.wires

    @qml.qnode(device, shots=7)
    def circuit() -> qml.measurements.MeasurementProcess:
        qml.X(first)
        return qml.sample(wires=[second, first])

    np.testing.assert_array_equal(circuit(), [[0, 1]] * 7)
    source = runtime.snapshot()["submissions"][0]["params"]["pubs"][0][0]
    emitted = submitted_circuit(source)
    assert emitted.num_clbits == 1
    assert emitted.count_ops() == {"x": 1, "measure": 1}
    assert all(emitted.find_bit(item.qubits[0]).index == 0 for item in emitted.data)
    assert device.submitted_jobs == 1


@pytest.mark.parametrize(
    ("identifier", "backend"),
    [
        ("ibm.default", "ibm_test"),
        ("ibm.berlin", "ibm_berlin"),
        ("ibm.aachen", "ibm_aachen"),
    ],
)
def test_catalogue_entrypoints(
    runtime: Runtime, monkeypatch: pytest.MonkeyPatch, identifier: str, backend: str
) -> None:
    """PennyLane resolves all installed stable IDs and honors concrete defaults."""
    runtime.set_configuration("backend_name", backend)
    monkeypatch.setenv("IBM_QUANTUM_BACKEND", "ibm_test")
    url = runtime.snapshot()["url"]
    device = qml.device(
        identifier, wires=1, api_key="synthetic-key", instance_crn=CRN, base_url=url, auth_url=url + "/auth"
    )
    assert isinstance(device, IBMDevice)
    assert device.device_id == identifier
    reused = qml.device(identifier, device=device.qdmi_device, wires=1)
    assert reused.qdmi_device is device.qdmi_device
    assert device.qdmi_device.name() == backend
    assert not runtime.snapshot()["submissions"]


def test_concrete_catalogue_device_ignores_generic_mock_selector(monkeypatch: pytest.MonkeyPatch) -> None:
    """A generic fake selector cannot replace a concrete catalogue device."""
    monkeypatch.setenv("IBM_QUANTUM_BACKEND", "fake_manila")
    opened = Mock(return_value=ddsim.open_device(num_qubits=1))
    connection = Mock(side_effect=AssertionError("Concrete device selected a mock"))
    monkeypatch.setattr("mqt.core.qdmi.builtin_driver.open_device", opened)
    monkeypatch.setattr(mock, "connection", connection)
    device = qml.device("ibm.berlin", wires=1)
    assert device.qdmi_device is opened.return_value
    assert opened.call_args.args == ("ibm.berlin",)
    connection.assert_not_called()


@pytest.mark.parametrize("use_environment", [False, True])
def test_session_overrides_and_existing_device(
    runtime: Runtime, monkeypatch: pytest.MonkeyPatch, *, use_environment: bool
) -> None:
    """Explicit connection values take precedence and an open device is exclusive."""
    monkeypatch.setenv("IBM_QUANTUM_API_KEY", "synthetic-key" if use_environment else "wrong-key")
    monkeypatch.setenv("IBM_QUANTUM_INSTANCE_CRN", CRN if use_environment else "wrong-crn")
    monkeypatch.setenv("IBM_QUANTUM_BACKEND", "ibm_test" if use_environment else "wrong-backend")
    url = runtime.snapshot()["url"]
    original = IBMDevice(wires=2, base_url=url, auth_url=url + "/auth") if use_environment else open_device(runtime)
    adapted = IBMDevice(device=original.qdmi_device, wires=["a", "b"])
    assert adapted.qdmi_device is original.qdmi_device
    with pytest.raises(PennyLaneConfigurationError, match="different device ID"):
        qml.device("ibm.berlin", device=original.qdmi_device)
    with pytest.raises(PennyLaneConfigurationError, match="session"):
        IBMDevice(device=original.qdmi_device, backend_name="ibm_test")
    assert all("wrong-key" not in body.decode() for _, _, body in runtime.snapshot()["requests"])


def test_sampled_measurements(runtime: Runtime) -> None:
    """Counts, probabilities, expectations, and variances share the sample decoder."""
    device = open_device(runtime)

    @qml.qnode(device, shots=11)
    def circuit() -> tuple[qml.measurements.MeasurementProcess, ...]:
        qml.X(0)
        return qml.counts(wires=[0, 1]), qml.probs(wires=[1, 0]), qml.expval(ops.Z(0)), qml.var(ops.Z(1))

    counts, probabilities, expectation, variance = circuit()
    assert counts == {"10": 11}
    np.testing.assert_array_equal(probabilities, [0, 1, 0, 0])
    assert expectation == -1
    assert variance == 0


def test_shot_vectors(runtime: Runtime) -> None:
    """Equal shot-vector partitions share a job and retain ordered results."""
    device = open_device(runtime, 1)

    @qml.qnode(device, shots=[5, (3, 2)])
    def circuit() -> qml.measurements.MeasurementProcess:
        qml.X(0)
        return qml.counts(wires=0)

    assert circuit() == ({"1": 5}, {"1": 3}, {"1": 3})
    submissions = runtime.snapshot()["submissions"]
    assert [[pub[2] for pub in request["params"]["pubs"]] for request in submissions] == [[5], [3, 3]]


def test_parameter_shift_gradient(runtime: Runtime) -> None:
    """Bound parameter-shift circuits execute through the native basis."""
    device = open_device(runtime, 1)

    @qml.qnode(device, shots=31, diff_method="parameter-shift")
    def circuit(theta: float) -> qml.measurements.ExpectationMP:
        qml.RY(theta, 0)
        return qml.expval(ops.Z(0))

    theta = qml.math.array(math.pi / 2, like=INTERFACE)
    assert qml.grad(circuit)(theta) == pytest.approx(-1)
    pubs = [pub for request in runtime.snapshot()["submissions"] for pub in request["params"]["pubs"]]
    assert len(pubs) >= 2
    assert all(pub[2] == 31 for pub in pubs)


@pytest.mark.parametrize("name", ["ecr", "rzz"])
def test_native_gates_survive_serialization(runtime: Runtime, name: str) -> None:
    """Native ECR and RZZ retain their names and ordered placements."""
    config = runtime.snapshot()["configuration"]
    config["gates"].append({
        "name": name,
        "parameters": ["theta"] if name == "rzz" else [],
        "coupling_map": config["coupling_map"],
    })
    runtime.set_configuration("gates", config["gates"])
    runtime.set_configuration("basis_gates", [*config["basis_gates"], name])
    device = open_device(runtime)

    @qml.qnode(device, shots=32)
    def circuit() -> qml.measurements.MeasurementProcess:
        if name == "ecr":
            qml.ECR([0, 1])
        else:
            qml.SX(0)
            qml.IsingZZ(math.pi / 4, [0, 1])
            qml.SX(0)
        return qml.counts(wires=[0, 1])

    assert sum(circuit().values()) == 32
    source = runtime.snapshot()["submissions"][0]["params"]["pubs"][0][0]
    emitted = submitted_circuit(source)
    gates = [item for item in emitted.data if item.operation.name == name]
    assert gates
    assert all([emitted.find_bit(bit).index for bit in item.qubits] == [0, 1] for item in gates)


def test_invalid_batch_submits_nothing(runtime: Runtime) -> None:
    """A later nonfinite gate parameter is rejected before the first submission."""
    device = open_device(runtime)
    valid = QuantumScript([ops.X(0)], [qml.sample(wires=[0, 1])], shots=3)
    invalid = QuantumScript([ops.RX(float("nan"), 0)], [qml.sample(wires=[0, 1])], shots=3)
    with pytest.raises(PennyLaneTranslationError, match="finite"):
        device.execute((valid, invalid))
    assert not runtime.snapshot()["submissions"]


def test_failed_batch_retains_previous_jobs_for_cancellation(runtime: Runtime) -> None:
    """A failed second submission retains the first for explicit cancellation."""
    device = open_device(runtime, 1)
    tapes = tuple(QuantumScript([ops.X(0)], [qml.sample(wires=0)], shots=shots) for shots in (3, 4, 5))
    runtime.set_state("Queued", 2)
    with pytest.raises(PennyLaneExecutionError) as error:
        device.execute(tapes)
    assert len(runtime.snapshot()["submissions"]) == 2
    assert error.value.job is not None
    assert not error.value.job.cancel()
    assert runtime.snapshot()["cancellations"] == ["synthetic-1"]
    assert len(runtime.snapshot()["submissions"]) == 2


def test_analytic_execution_submits_nothing(runtime: Runtime) -> None:
    """Analytic measurements fail before any quantum job is submitted."""
    device = open_device(runtime, 1)

    @qml.qnode(device)
    def circuit() -> qml.measurements.MeasurementProcess:
        return qml.expval(ops.Z(0))

    with pytest.raises(PennyLaneValidationError, match="finite"):
        circuit()
    assert not runtime.snapshot()["submissions"]


def test_mock_pennylane() -> None:
    """Framework helpers share the same native mock selection."""
    pytest.importorskip("qiskit_ibm_runtime")
    device = qml.device("ibm.default", wires=1, backend_name="fake_manila")

    @qml.qnode(device, shots=128)
    def circuit() -> qml.measurements.MeasurementProcess:
        qml.PauliX(0)
        return qml.sample(wires=0)

    assert np.all(circuit() == 1)


def test_offline_imports() -> None:
    """Base imports stay lightweight and optional imports never open connections."""
    script = """
import socket
import sys
import ibm.qdmi
assert 'pennylane' not in sys.modules and 'pennylane2' not in sys.modules
assert 'qiskit' not in sys.modules
assert 'mqt.core' not in sys.modules
def reject_connection(*args, **kwargs):
    raise AssertionError('Import attempted a network connection')
socket.socket.connect = reject_connection
import ibm.qdmi.pennylane
assert 'ibm.qdmi.mock' not in sys.modules
assert 'qiskit' not in sys.modules
"""
    env = {
        key: value for key, value in os.environ.items() if not key.startswith(("IBM_QUANTUM_", "MQT_CORE_QDMI_CONFIG_"))
    }
    result = subprocess.run(  # ruff: ignore[subprocess-without-shell-equals-true] -- fixed offline import script
        [sys.executable, "-c", script],
        env=env,
        capture_output=True,
        text=True,
        check=False,
        timeout=30,
    )
    assert result.returncode == 0, result.stderr


@pytest.mark.parametrize("entangler", ["cx", "cz", "ecr"])
def test_qaoa_decomposition(runtime: Runtime, entangler: str) -> None:
    """Ordinary QAOA gates compile to IBM's basis with matching probabilities."""
    configure_entangler(runtime, entangler)
    device = open_device(runtime)

    def circuit() -> qml.measurements.ProbabilityMP:
        qml.Hadamard(0)
        qml.Hadamard(1)
        qml.IsingZZ(0.74, wires=[0, 1])
        qml.RX(0.42, 0)
        qml.RX(0.42, 1)
        return qml.probs(wires=[0, 1])

    # Only Classic exposes a global decomposition switch.
    enabled_graph = getattr(qml.decomposition, "enabled_graph", None)
    graph_before = enabled_graph() if enabled_graph else None
    observed = qml.QNode(circuit, device, shots=1024)()
    expected = qml.QNode(circuit, qml.device("default.qubit", wires=2))()
    np.testing.assert_allclose(observed, expected, atol=0.04)
    if enabled_graph:
        assert enabled_graph() == graph_before
    source = runtime.snapshot()["submissions"][0]["params"]["pubs"][0][0]
    emitted = submitted_circuit(source)
    assert "sx" in emitted.count_ops()
    gates = [item for item in emitted.data if item.operation.name == entangler]
    assert gates
    assert all([emitted.find_bit(bit).index for bit in item.qubits] == [0, 1] for item in gates)


@pytest.mark.parametrize("entangler", ["cz", "ecr", "rzz"])
def test_cnot_native_synthesis(runtime: Runtime, entangler: str) -> None:
    """Bell samples and X correlations verify amplitude and relative phase."""
    configure_entangler(runtime, entangler)
    device = open_device(runtime, ["control", "target"])

    @qml.qnode(device, shots=128)
    def circuit() -> tuple[qml.measurements.CountsMP, qml.measurements.ExpectationMP]:
        qml.Hadamard("control")
        qml.CNOT(["control", "target"])
        qml.IsingZZ(0.2, ["control", "target"])
        return qml.counts(wires=["control", "target"]), qml.expval(ops.X("control") @ ops.X("target"))

    counts, correlation = circuit()
    assert set(counts) == {"00", "11"}
    assert sum(counts.values()) == 128
    assert correlation == 1
    for request in runtime.snapshot()["submissions"]:
        for source, _, _ in request["params"]["pubs"]:
            emitted = submitted_circuit(source)
            assert set(emitted.count_ops()) <= {"x", "sx", "rz", entangler, "measure"}


@pytest.mark.parametrize("entangler", ["cz", "ecr"])
def test_synthesized_cnot_preserves_directed_placement(runtime: Runtime, entangler: str) -> None:
    """Compile either CNOT direction into advertised native placements."""
    configure_entangler(runtime, entangler)
    device = open_device(runtime)
    tapes = tuple(
        QuantumScript([ops.X(0), ops.CNOT(wires)], [qml.sample(wires=[0, 1])], shots=3) for wires in ([0, 1], [1, 0])
    )
    forward, reverse = device.execute(tapes)
    np.testing.assert_array_equal(forward, [[1, 1]] * 3)
    np.testing.assert_array_equal(reverse, [[1, 0]] * 3)
    allowed = runtime.snapshot()["configuration"]["coupling_map"]
    for request in runtime.snapshot()["submissions"]:
        for source, _, _ in request["params"]["pubs"]:
            emitted = submitted_circuit(source)
            for item in emitted.data:
                if item.operation.name == entangler:
                    assert [emitted.find_bit(wire).index for wire in item.qubits] in allowed


@pytest.mark.parametrize(
    "angle",
    [
        -9 * math.pi / 4,
        -math.pi,
        -3 * math.pi / 4,
        -math.pi / 2,
        -math.pi / 4,
        -1e-12,
        0,
        1e-12,
        math.pi / 4,
        math.pi / 2,
        3 * math.pi / 4,
        math.pi,
        2 * math.pi,
        9 * math.pi / 4,
    ],
)
def test_native_rzz_angle_folding(runtime: Runtime, angle: float) -> None:
    """Folding RZZ angles preserves readout across signs, quadrants, and periods."""
    configure_entangler(runtime, "rzz")
    device = open_device(runtime)
    # A terminal RZZ cannot change computational basis counts and may be removed.
    tape = QuantumScript(
        [ops.SX(0), ops.SX(1), ops.IsingZZ(angle, [0, 1]), ops.SX(0), ops.SX(1)],
        [qml.sample(wires=[0, 1])],
        shots=1,
    )
    device.execute(tape)
    source = runtime.snapshot()["submissions"][0]["params"]["pubs"][0][0]
    emitted = submitted_circuit(source)
    assert set(emitted.count_ops()) <= {"x", "sx", "rz", "rzz", "measure"}
    for instruction in emitted.data:
        if instruction.operation.name == "rzz":
            assert 0 <= float(instruction.operation.params[0]) <= math.pi / 2
    expected = QuantumCircuit(emitted.num_qubits)
    expected.sx([0, 1])
    expected.rzz(angle, 0, 1)
    expected.sx([0, 1])
    emitted.remove_final_measurements()
    # Readout agrees for every input exactly when the two unitaries
    # differ only by a phase per output basis state.
    difference = QiskitOperator(emitted).data @ QiskitOperator(expected).data.conj().T
    np.testing.assert_allclose(np.abs(difference), np.eye(len(difference)), atol=1e-10)


def test_native_rzz_parameter_shift_gradient(runtime: Runtime) -> None:
    """Gradient shifts use calibrated RZZ angles and preserve the derivative."""
    configure_entangler(runtime, "rzz")
    device = open_device(runtime)

    @qml.qnode(device, shots=4096, diff_method="parameter-shift")
    def circuit(theta: float) -> qml.measurements.ExpectationMP:
        qml.Hadamard(0)
        qml.Hadamard(1)
        qml.IsingZZ(theta, [0, 1])
        return qml.expval(ops.X(0))

    theta = qml.math.array(math.pi / 4, like=INTERFACE)
    assert qml.grad(circuit)(theta) == pytest.approx(-math.sin(theta), abs=0.04)
    pubs = [pub for request in runtime.snapshot()["submissions"] for pub in request["params"]["pubs"]]
    assert len(pubs) >= 2
    assert all(pub[2] == 4096 for pub in pubs)
    for source, _, _ in pubs:
        emitted = submitted_circuit(source)
        angles = [float(item.operation.params[0]) for item in emitted.data if item.operation.name == "rzz"]
        assert angles
        assert all(0 < angle <= math.pi / 2 for angle in angles)


def test_partial_gate_support(runtime: Runtime) -> None:
    """Compile with partial gate support while preserving its physical placements."""
    configure_entangler(runtime, "rzz")
    config = runtime.snapshot()["configuration"]
    for gate in config["gates"]:
        if gate["name"] == "x":
            gate["coupling_map"] = [[i] for i in range(1, 5)]
    runtime.set_configuration("gates", config["gates"])
    device = open_device(runtime)
    assert not runtime.snapshot()["submissions"]

    @qml.qnode(device, shots=7)
    def circuit() -> qml.measurements.SampleMP:
        qml.X(0)
        return qml.sample(wires=[0])

    np.testing.assert_array_equal(circuit(), [[1]] * 7)
    source = runtime.snapshot()["submissions"][0]["params"]["pubs"][0][0]
    emitted = submitted_circuit(source)
    for instruction in emitted.data:
        if instruction.operation.name == "x":
            assert emitted.find_bit(instruction.qubits[0]).index in range(1, 5)


def test_noncommuting_observables(runtime: Runtime) -> None:
    """Observable basis changes use the same native synthesis as user gates."""
    device = open_device(runtime, 1)

    @qml.qnode(device, shots=1024)
    def circuit() -> tuple[qml.measurements.ExpectationMP, qml.measurements.ExpectationMP]:
        qml.RY(math.pi / 2, 0)
        return qml.expval(ops.X(0)), qml.expval(ops.Y(0))

    np.testing.assert_allclose(circuit(), [1, 0], atol=0.1)
    submissions = runtime.snapshot()["submissions"]
    assert len(submissions) == 1
    assert [pub[2] for pub in submissions[0]["params"]["pubs"]] == [1024, 1024]
