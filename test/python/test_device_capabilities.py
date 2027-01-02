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

"""Public Qiskit execution through the real installed MQT Core/native stack."""

from __future__ import annotations

from collections import Counter
from typing import TYPE_CHECKING

import pytest
from mqt.core.mlir import CompilerTarget
from mqt.core.plugins.qiskit.job import QDMIJob
from qiskit import QuantumCircuit, transpile
from qiskit.circuit import Gate, Parameter
from qiskit_service import open_backend, submitted_circuit

if TYPE_CHECKING:
    from qiskit_service import Runtime


def test_metadata_target_and_transpilation(runtime: Runtime) -> None:
    """Target properties use physical sites, signatures, and seconds."""
    backend = open_backend(runtime)
    assert backend.num_qubits == 5
    assert backend.device.is_fully_connected() is False
    operations = {operation.name(): operation for operation in backend.device.operations()}
    assert operations["sx"].is_applicable_everywhere() is True
    assert operations["measure"].is_applicable_everywhere() is True
    assert operations["cx"].is_applicable_everywhere() is False
    assert operations["if_else"].is_applicable_everywhere() is True
    basis = CompilerTarget.from_device(backend.device).synthesis_basis
    assert basis is not None
    assert basis.entangler is not None
    assert basis.entangler.gate is CompilerTarget.GateKind.CX
    assert set(backend.target["sx"]) == {None}
    assert set(backend.target.operation_names) == {
        "x",
        "sx",
        "rz",
        "cx",
        "measure",
        "reset",
        "delay",
        "barrier",
        "if_else",
    }
    assert set(backend.target["cx"]) == {(0, 1), (1, 2), (2, 3), (3, 4)}
    assert backend.target["cx"][0, 1].duration == pytest.approx(35.5555e-9, abs=1e-15)
    assert backend.target["cx"][0, 1].error == pytest.approx(0.02)
    assert backend.target["measure"][4,].duration == pytest.approx(1.5e-6)
    assert backend.target["measure"][4,].error == pytest.approx(0.02)
    circuit = QuantumCircuit(2, 2, name="physical-bell", metadata={"experiment": 7})
    circuit.h(0)
    circuit.cx(0, 1)
    circuit.measure([0, 1], [1, 0])
    compiled = transpile(circuit, backend, initial_layout=[3, 4], optimization_level=0, seed_transpiler=2)
    job = backend.run(compiled, shots=128, memory=True)
    assert isinstance(job, QDMIJob)
    result = job.result()
    assert result.results is not None
    assert result.results[0].header["name"] == "physical-bell"
    assert result.results[0].header["metadata"] == {"experiment": 7}
    assert Counter(result.get_memory()) == result.get_counts()
    assert set(result.get_counts()) == {"00", "11"}
    source = runtime.snapshot()["submissions"][0]["params"]["pubs"][0][0]
    emitted = submitted_circuit(source)
    assert emitted.num_qubits == 5
    entangler = next(item for item in emitted.data if item.operation.name == "cx")
    assert [emitted.find_bit(bit).index for bit in entangler.qubits] == [3, 4]
    assert runtime.snapshot()["submissions"][0]["cost"] == 60
    assert runtime.snapshot()["submissions"][0]["params"]["support_qiskit"] is False


def test_repeated_measurement_calibration_opens_backend(runtime: Runtime) -> None:
    """IBM's qubit and gate readout records describe one target calibration."""
    runtime.set_properties({
        "qubits": [
            [
                {"name": "readout_error", "value": 0.02},
                {"name": "readout_length", "value": 1.5, "unit": "us"},
            ]
            for _ in range(5)
        ],
        "gates": [
            {
                "gate": "measure",
                "qubits": [site],
                "parameters": [
                    {"name": "gate_error", "value": 0.02},
                    {"name": "gate_length", "value": 1.5, "unit": "us"},
                ],
            }
            for site in range(5)
        ],
    })
    backend = open_backend(runtime)
    assert backend.target["measure"][4,].duration == pytest.approx(1.5e-6)
    assert backend.target["measure"][4,].error == pytest.approx(0.02)


def test_native_signature_and_empty_loci_are_preserved(runtime: Runtime) -> None:
    """Nonstandard signatures remain opaque, while empty loci stay unavailable."""
    gates = runtime.snapshot()["configuration"]["gates"]
    gates[0]["parameters"] = ["unexpected"]
    gates[1]["coupling_map"] = []
    runtime.set_configuration("gates", gates)
    backend = open_backend(runtime)
    native_x = backend.target.operation_from_name("x")
    assert type(native_x) is Gate
    assert native_x.num_qubits == 1
    assert len(native_x.params) == 1
    assert isinstance(native_x.params[0], Parameter)
    assert "sx" not in backend.target.operation_names
    assert "measure" in backend.target.operation_names
