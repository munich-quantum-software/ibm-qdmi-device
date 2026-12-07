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

"""Named keyword arguments for this QDMI device."""

from typing import Final

__all__ = [
    "JOB_PARAMETER_DYNAMICAL_DECOUPLING",
    "JOB_PARAMETER_MAX_EXECUTION_TIME",
    "SESSION_PARAMETER_BACKEND",
    "SESSION_PARAMETER_INSTANCE_CRN",
    "SESSION_PARAMETER_REQUEST_TIMEOUT",
]

#: IBM backend name for the session.
SESSION_PARAMETER_BACKEND: Final = "custom1"

#: IBM Cloud instance CRN for the session.
SESSION_PARAMETER_INSTANCE_CRN: Final = "custom2"

#: HTTP request timeout as a decimal string in milliseconds.
SESSION_PARAMETER_REQUEST_TIMEOUT: Final = "custom3"

#: Maximum QPU execution time in seconds.
JOB_PARAMETER_MAX_EXECUTION_TIME: Final = "custom1"

#: JSON-encoded Sampler dynamical decoupling options.
JOB_PARAMETER_DYNAMICAL_DECOUPLING: Final = "custom2"
