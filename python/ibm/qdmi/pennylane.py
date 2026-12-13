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

try:
    from mqt.core.plugins.pennylane import PennyLaneConfigurationError
    from mqt.core.plugins.pennylane.device import QDMIDevice
except ImportError as error:
    msg = "Install 'ibm-qdmi[pennylane]' to use IBMDevice."
    raise ImportError(msg) from error

from . import IBM_QDMI_DEVICE_ID, job_parameters
from ._session import session_parameters

if TYPE_CHECKING:
    from collections.abc import Hashable, Mapping, Sequence

    from mqt.core.qdmi import Device

__all__ = ["IBMAachenDevice", "IBMBerlinDevice", "IBMDevice"]


class IBMDevice(QDMIDevice):
    """Run finite-shot PennyLane programs on IBM Quantum Platform.

    Args:
        wires: Qubit labels or number of qubits. MQT Core maps these labels to
            device qubits during compilation. Defaults to all backend qubits.
        device_id: Catalogue ID; defaults to the entry point's stable IBM ID.
        device: An already-open device, exclusive with connection overrides.
        backend_name: Backend override; otherwise use environment or catalogue defaults.
        api_key: IBM Cloud API key; defaults to ``IBM_QUANTUM_API_KEY``.
        instance_crn: Instance CRN; defaults to ``IBM_QUANTUM_INSTANCE_CRN``.
        base_url: Trusted API endpoint override, principally for loopback tests.
        auth_url: Trusted IAM endpoint override, principally for loopback tests.
        request_timeout_ms: Timeout in milliseconds for each transport request.
        max_execution_time: QPU execution time limit in seconds.
        dynamical_decoupling: IBM Sampler dynamical decoupling options.
    """

    qdmi_device_id: ClassVar[str] = IBM_QDMI_DEVICE_ID

    def __init__(
        self,
        wires: int | Sequence[Hashable] | None = None,
        *,
        device_id: str | None = None,
        device: Device | None = None,
        backend_name: str | None = None,
        api_key: str | None = None,
        instance_crn: str | None = None,
        base_url: str | None = None,
        auth_url: str | None = None,
        request_timeout_ms: int | None = None,
        max_execution_time: int | None = None,
        dynamical_decoupling: Mapping[str, object] | None = None,
    ) -> None:
        """Open the selected IBM session.

        Raises:
            PennyLaneConfigurationError: Invalid job options or conflicting connection overrides.
        """
        try:
            parameters = job_parameters(
                max_execution_time=max_execution_time, dynamical_decoupling=dynamical_decoupling
            )
        except (TypeError, ValueError) as error:
            raise PennyLaneConfigurationError(str(error)) from error
        session = None
        if device is None:
            if device_id is None:
                device_id = self.qdmi_device_id
            session = session_parameters(
                device_id=device_id,
                backend_name=backend_name,
                api_key=api_key,
                instance_crn=instance_crn,
                base_url=base_url,
                auth_url=auth_url,
                request_timeout_ms=request_timeout_ms,
            )
        elif any(
            value is not None
            for value in (device_id, backend_name, api_key, instance_crn, base_url, auth_url, request_timeout_ms)
        ):
            msg = "An already-open device is exclusive with connection overrides."
            raise PennyLaneConfigurationError(msg)
        super().__init__(device_id, wires=wires, device=device, session_parameters=session, job_parameters=parameters)


class IBMBerlinDevice(IBMDevice):
    """PennyLane entry point for the packaged Berlin backend."""

    qdmi_device_id = "ibm.berlin"


class IBMAachenDevice(IBMDevice):
    """PennyLane entry point for the packaged Aachen backend."""

    qdmi_device_id = "ibm.aachen"
