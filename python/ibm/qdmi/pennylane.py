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

"""PennyLane execution through the native IBM QDMI device."""

from __future__ import annotations

from functools import partial
from typing import TYPE_CHECKING

from mqt.core.plugins.pennylane.device import QDMIDevice
from mqt.core.plugins.pennylane.exceptions import PennyLaneConfigurationError

from . import job_parameters
from ._session import resolve_device

if TYPE_CHECKING:
    from collections.abc import Hashable, Mapping, Sequence
    from typing import Unpack

    from mqt.core.qdmi import Device

    from . import SessionOptions

__all__ = ["IBMDevice"]


class IBMDevice(QDMIDevice):
    """Run finite-shot PennyLane programs on IBM Quantum Platform.

    Args:
        device_id: Stable ID from the installed IBM catalogue.
        wires: Qubit labels or number of qubits. MQT Core maps these labels to
            device qubits during compilation. Defaults to all backend qubits.
        device: An open IBM device. Its ID must match any selected catalogue entry.
        max_execution_time: QPU execution time limit in seconds.
        dynamical_decoupling: IBM Sampler dynamical decoupling options.
        **session: Connection settings accepted by :func:`ibm.qdmi.open_device`.
    """

    def __init__(
        self,
        device_id: str | None = None,
        wires: int | Sequence[Hashable] | None = None,
        *,
        device: Device | None = None,
        max_execution_time: int | None = None,
        dynamical_decoupling: Mapping[str, object] | None = None,
        **session: Unpack[SessionOptions],
    ) -> None:
        """Open the selected IBM session.

        Raises:
            PennyLaneConfigurationError: Invalid job options or conflicting connection overrides.
        """
        try:
            parameters = job_parameters(
                max_execution_time=max_execution_time, dynamical_decoupling=dynamical_decoupling
            )
            device = resolve_device(device_id, device, session)
        except (IndexError, RuntimeError, TypeError, ValueError) as error:
            raise PennyLaneConfigurationError(str(error)) from error
        super().__init__(device=device, wires=wires, job_parameters=parameters)


# PennyLane calls the entry point without passing the selected plugin name.
_berlin = partial(IBMDevice, "ibm.berlin")
_aachen = partial(IBMDevice, "ibm.aachen")
