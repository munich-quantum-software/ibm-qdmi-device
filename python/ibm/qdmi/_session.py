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
from typing import TYPE_CHECKING

from . import IBM_QDMI_DEVICE_ID

if TYPE_CHECKING:
    from mqt.core.typing import QDMISessionParameters


def session_parameters(
    *,
    device_id: str = IBM_QDMI_DEVICE_ID,
    backend_name: str | None = None,
    api_key: str | None = None,
    instance_crn: str | None = None,
    base_url: str | None = None,
    auth_url: str | None = None,
    request_timeout_ms: int | None = None,
    access_mode: str | None = None,
    storage_config: str | None = None,
) -> QDMISessionParameters:
    """Map explicit connection overrides to QDMI session parameters.

    Returns:
        Explicit overrides; native session initialization resolves omitted values.
    """
    parameters: QDMISessionParameters = {
        "token": api_key,
        "custom2": instance_crn,
        "custom1": backend_name,
        "base_url": base_url,
        "auth_url": auth_url,
    }
    if access_mode is not None:
        parameters["custom4"] = access_mode
    if storage_config is not None:
        parameters["custom5"] = storage_config

    selected = backend_name
    if selected is None and device_id == IBM_QDMI_DEVICE_ID:
        selected = os.getenv("IBM_QUANTUM_BACKEND")
    remote = any(value is not None for key, value in parameters.items() if key != "custom1")
    if selected is not None and selected.startswith("fake_") and not remote:
        from .mock import connection  # ruff: ignore[import-outside-top-level]

        parameters = connection(selected)
    parameters["request_timeout_ms"] = request_timeout_ms
    return parameters
