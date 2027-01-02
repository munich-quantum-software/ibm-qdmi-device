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

"""Encode IBM job settings for MQT Core."""

from __future__ import annotations

import json
import struct
from collections.abc import Mapping
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from mqt.core.qdmi import CustomJobParameter

__all__ = ["job_parameters"]


def job_parameters(
    *, max_execution_time: int | None = None, dynamical_decoupling: Mapping[str, object] | None = None
) -> dict[CustomJobParameter, bytes | str]:
    """Build IBM job parameters for direct submission or an SDK adapter.

    Args:
        max_execution_time: QPU time limit in seconds, from 1 to 10800.
        dynamical_decoupling: IBM Sampler options. An empty object resets the defaults.

    Returns:
        The encoded mapping with absent options omitted.

    Raises:
        ValueError: If the time limit is invalid or an option is not finite.
        TypeError: If the options are not a string-keyed JSON object.
    """
    if max_execution_time is None and dynamical_decoupling is None:
        return {}

    from .constants import JobParameter  # ruff: ignore[import-outside-top-level] - MQT Core is optional.

    parameters: dict[CustomJobParameter, bytes | str] = {}
    if max_execution_time is not None:
        if (
            isinstance(max_execution_time, bool)
            or not isinstance(max_execution_time, int)
            or not 1 <= max_execution_time <= 10800
        ):
            msg = "max_execution_time must be an integer from 1 to 10800 seconds."
            raise ValueError(msg)
        # The device reads a native uint64_t. MQT Core sends Python integers as C++ int.
        parameters[JobParameter.MAX_EXECUTION_TIME] = struct.pack("=Q", max_execution_time)
    if dynamical_decoupling is not None:
        if not isinstance(dynamical_decoupling, Mapping) or not all(isinstance(k, str) for k in dynamical_decoupling):
            msg = "dynamical_decoupling must be a string-keyed mapping."
            raise TypeError(msg)
        parameters[JobParameter.DYNAMICAL_DECOUPLING] = json.dumps(dict(dynamical_decoupling), allow_nan=False)
    return parameters
