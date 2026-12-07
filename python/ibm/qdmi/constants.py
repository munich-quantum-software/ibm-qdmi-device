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

"""Aliases for IBM-specific QDMI values.

Parameter aliases name keyword arguments for MQT Core. Format, property, and
result aliases are MQT Core enum members.
"""

from typing import Final

from mqt.core.qdmi import CustomProperty, ProgramFormat

__all__ = [
    "DEVICE_PROPERTY_PAYLOAD_CAPABILITIES",
    "DEVICE_PROPERTY_TIMING",
    "JOB_PARAMETER_DYNAMICAL_DECOUPLING",
    "JOB_PARAMETER_MAX_EXECUTION_TIME",
    "JOB_RESULT_EXECUTOR",
    "PROGRAM_FORMAT_EXECUTOR",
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

#: Compiler payload capabilities as JSON.
DEVICE_PROPERTY_PAYLOAD_CAPABILITIES: Final = CustomProperty.CUSTOM3

#: Backend timing metadata as JSON.
DEVICE_PROPERTY_TIMING: Final = CustomProperty.CUSTOM4

#: IBM Executor request in JSON.
PROGRAM_FORMAT_EXECUTOR: Final = ProgramFormat.CUSTOM1

#: IBM Executor result in JSON.
JOB_RESULT_EXECUTOR: Final = CustomProperty.CUSTOM1
