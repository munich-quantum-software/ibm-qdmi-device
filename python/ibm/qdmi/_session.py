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

"""IBM session settings shared by the Python adapters."""

from __future__ import annotations

import os
from typing import TYPE_CHECKING, TypedDict

from ._paths import IBM_QDMI_DEVICE_ID

if TYPE_CHECKING:
    from mqt.core.qdmi import Device


class SessionOptions(TypedDict, total=False):
    """Connection settings accepted by the IBM adapters."""

    backend_name: str | None
    api_key: str | None
    instance_crn: str | None
    base_url: str | None
    auth_url: str | None
    request_timeout_ms: int | None


def open_device(
    device_id: str = IBM_QDMI_DEVICE_ID,
    *,
    backend_name: str | None = None,
    api_key: str | None = None,
    instance_crn: str | None = None,
    base_url: str | None = None,
    auth_url: str | None = None,
    request_timeout_ms: int | None = None,
) -> Device:
    """Open an IBM device session through MQT Core.

    Args:
        device_id: Installed IBM catalogue ID.
        backend_name: Backend to select. A fake backend runs locally unless
            you supply credentials or an endpoint.
        api_key: IBM Cloud API key.
        instance_crn: IBM Quantum instance CRN.
        base_url: Trusted IBM Quantum API endpoint.
        auth_url: Trusted IBM Cloud IAM endpoint.
        request_timeout_ms: Timeout in milliseconds for each HTTP request.

    Returns:
        The selected IBM device.
    """
    from mqt.core.qdmi import builtin_driver  # ruff: ignore[import-outside-top-level] - MQT Core is optional.

    from .constants import SessionParameter  # ruff: ignore[import-outside-top-level] - MQT Core is optional.

    selected = backend_name
    if selected is None and device_id == IBM_QDMI_DEVICE_ID:
        selected = os.getenv("IBM_QUANTUM_BACKEND")
    remote = any(value is not None for value in (api_key, instance_crn, base_url, auth_url))
    if selected is not None and selected.startswith("fake_") and not remote:
        from .mock import connection  # ruff: ignore[import-outside-top-level]

        parameters = connection(selected)
        parameters["request_timeout_ms"] = request_timeout_ms
        return builtin_driver.open_device(device_id, **parameters)
    return builtin_driver.open_device(
        device_id,
        token=api_key,
        base_url=base_url,
        auth_url=auth_url,
        request_timeout_ms=request_timeout_ms,
        backend=backend_name,
        custom_parameters=None if instance_crn is None else {SessionParameter.INSTANCE_CRN: instance_crn},
    )


def resolve_device(device_id: str | None, device: Device | None, session: SessionOptions) -> Device:
    """Open or reuse a device for an SDK adapter.

    Returns:
        The selected QDMI device.

    Raises:
        ValueError: If the ID or session settings conflict with an open device.
    """
    if device is None:
        return open_device(IBM_QDMI_DEVICE_ID if device_id is None else device_id, **session)
    if (device_id is not None and device_id != device.id) or any(value is not None for value in session.values()):
        msg = "An already-open device cannot be combined with a different device ID or session settings."
        raise ValueError(msg)
    return device
