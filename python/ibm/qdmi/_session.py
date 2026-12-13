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

"""IBM session settings shared by the Python adapters."""

from __future__ import annotations

import os
from typing import TYPE_CHECKING, TypedDict

from ._paths import IBM_QDMI_DEVICE_ID

if TYPE_CHECKING:
    from typing import Unpack

    from mqt.core.qdmi import Device
    from mqt.core.typing import QDMISessionParameters


class SessionOptions(TypedDict, total=False):
    """Connection settings accepted by the IBM adapters."""

    backend_name: str | None
    api_key: str | None
    instance_crn: str | None
    base_url: str | None
    auth_url: str | None
    request_timeout_ms: int | None


def open_device(device_id: str = IBM_QDMI_DEVICE_ID, **session: Unpack[SessionOptions]) -> Device:
    """Open an IBM device using explicit overrides or native session defaults.

    Args:
        device_id: Installed IBM catalogue ID.
        **session: Set ``backend_name``, ``api_key`` and ``instance_crn`` to override
            the catalogue and environment. Use ``request_timeout_ms`` for the
            per-request timeout. Only override ``base_url`` and ``auth_url``
            with trusted API and IAM endpoints.

    Returns:
        The selected device. A fake backend without remote overrides runs locally.
    """
    from mqt.core.qdmi import builtin_driver  # ruff: ignore[import-outside-top-level] - MQT Core is optional.

    return builtin_driver.open_device(device_id, **session_parameters(device_id=device_id, **session))


def session_parameters(
    *,
    device_id: str = IBM_QDMI_DEVICE_ID,
    backend_name: str | None = None,
    api_key: str | None = None,
    instance_crn: str | None = None,
    base_url: str | None = None,
    auth_url: str | None = None,
    request_timeout_ms: int | None = None,
) -> QDMISessionParameters:
    """Map explicit connection overrides to QDMI session parameters.

    Returns:
        Explicit overrides; native session initialization resolves omitted values.
    """
    from .constants import SessionParameter  # ruff: ignore[import-outside-top-level] - MQT Core is optional.

    selected = backend_name
    if selected is None and device_id == IBM_QDMI_DEVICE_ID:
        selected = os.getenv("IBM_QUANTUM_BACKEND")
    remote = any(value is not None for value in (api_key, instance_crn, base_url, auth_url))
    if selected is not None and selected.startswith("fake_") and not remote:
        from .mock import connection  # ruff: ignore[import-outside-top-level]

        parameters = connection(selected)
        parameters["request_timeout_ms"] = request_timeout_ms
        return parameters
    return {
        "token": api_key,
        "base_url": base_url,
        "auth_url": auth_url,
        "request_timeout_ms": request_timeout_ms,
        "custom_parameters": {
            slot: value
            for slot, value in ((SessionParameter.BACKEND, backend_name), (SessionParameter.INSTANCE_CRN, instance_crn))
            if value is not None
        },
    }
