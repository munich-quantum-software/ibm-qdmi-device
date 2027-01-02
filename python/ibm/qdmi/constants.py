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

"""Names for IBM-specific slots that can be passed directly to MQT Core."""

from typing import Final

from mqt.core.qdmi import CustomJobParameter, CustomProperty, CustomSessionParameter
from mqt.core.qdmi import ProgramFormat as QDMIProgramFormat

__all__ = ["DeviceProperty", "JobParameter", "JobResult", "ProgramFormat", "SessionParameter"]


class SessionParameter:
    """IBM-specific QDMI session parameters."""

    #: IBM Cloud instance CRN for the session.
    INSTANCE_CRN: Final = CustomSessionParameter.CUSTOM2
    ACCESS_MODE: Final = CustomSessionParameter.CUSTOM4
    STORAGE_CONFIG: Final = CustomSessionParameter.CUSTOM5


class JobParameter:
    """IBM-specific QDMI job parameters."""

    #: Maximum QPU execution time in seconds.
    MAX_EXECUTION_TIME: Final = CustomJobParameter.CUSTOM1

    #: JSON-encoded Sampler dynamical decoupling options.
    DYNAMICAL_DECOUPLING: Final = CustomJobParameter.CUSTOM2


class DeviceProperty:
    """IBM-specific QDMI device properties."""

    #: Compiler payload capabilities as JSON.
    PAYLOAD_CAPABILITIES: Final = CustomProperty.CUSTOM3

    #: Backend timing metadata as JSON.
    TIMING: Final = CustomProperty.CUSTOM4


class ProgramFormat:
    """IBM-specific QDMI program formats."""

    #: IBM Executor request in JSON.
    EXECUTOR: Final = QDMIProgramFormat.CUSTOM1


class JobResult:
    """IBM-specific QDMI job results."""

    #: IBM Executor result in JSON.
    EXECUTOR: Final = CustomProperty.CUSTOM1
