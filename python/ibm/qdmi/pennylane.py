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

"""PennyLane execution through the native IBM QDMI device."""

from __future__ import annotations

from typing import TYPE_CHECKING, ClassVar

from mqt.core.plugins.pennylane.device import QDMIDevice
from mqt.core.plugins.pennylane.exceptions import PennyLaneConfigurationError

from . import IBM_QDMI_DEVICE_ID, job_parameters, open_device

if TYPE_CHECKING:
    from collections.abc import Hashable, Mapping, Sequence
    from typing import Unpack

    from mqt.core.qdmi import Device

    from . import SessionOptions

__all__ = ["IBMAachenDevice", "IBMBerlinDevice", "IBMDevice"]


class IBMDevice(QDMIDevice):
    """Run finite-shot PennyLane programs on IBM Quantum Platform.

    Args:
        wires: Qubit labels or number of qubits. MQT Core maps these labels to
            device qubits during compilation. Defaults to all backend qubits.
        device_id: Catalogue ID; defaults to the entry point's stable IBM ID.
        device: An already-open device, exclusive with connection overrides.
        max_execution_time: QPU execution time limit in seconds.
        dynamical_decoupling: IBM Sampler dynamical decoupling options.
        **session: Connection settings accepted by :func:`ibm.qdmi.open_device`.
    """

    qdmi_device_id: ClassVar[str] = IBM_QDMI_DEVICE_ID

    def __init__(
        self,
        wires: int | Sequence[Hashable] | None = None,
        *,
        device_id: str | None = None,
        device: Device | None = None,
        max_execution_time: int | None = None,
        dynamical_decoupling: Mapping[str, object] | None = None,
        **session: Unpack[SessionOptions],
    ) -> None:
        """Open the selected IBM session.

        Raises:
            PennyLaneConfigurationError: Invalid job options or conflicting connection overrides.
        """
        if device is not None and (device_id is not None or any(value is not None for value in session.values())):
            msg = "An already-open device is exclusive with connection overrides."
            raise PennyLaneConfigurationError(msg)
        try:
            parameters = job_parameters(
                max_execution_time=max_execution_time, dynamical_decoupling=dynamical_decoupling
            )
            if device is None:
                device = open_device(self.qdmi_device_id if device_id is None else device_id, **session)
        except (IndexError, RuntimeError, TypeError, ValueError) as error:
            raise PennyLaneConfigurationError(str(error)) from error
        super().__init__(device=device, wires=wires, job_parameters=parameters)


class IBMBerlinDevice(IBMDevice):
    """PennyLane entry point for the packaged Berlin backend."""

    qdmi_device_id = "ibm.berlin"


class IBMAachenDevice(IBMDevice):
    """PennyLane entry point for the packaged Aachen backend."""

    qdmi_device_id = "ibm.aachen"
