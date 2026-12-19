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

"""Check the published aliases against the MQT Core values they name."""

from mqt.core.qdmi import CustomJobParameter, CustomProperty, CustomSessionParameter
from mqt.core.qdmi import ProgramFormat as QDMIProgramFormat

from ibm.qdmi import constants


def test_custom_aliases() -> None:
    """Check that the provider aliases are MQT Core enum members."""
    assert constants.SessionParameter.BACKEND is CustomSessionParameter.CUSTOM1
    assert constants.SessionParameter.INSTANCE_CRN is CustomSessionParameter.CUSTOM2
    assert constants.JobParameter.MAX_EXECUTION_TIME is CustomJobParameter.CUSTOM1
    assert constants.JobParameter.DYNAMICAL_DECOUPLING is CustomJobParameter.CUSTOM2
    assert constants.DeviceProperty.PAYLOAD_CAPABILITIES is CustomProperty.CUSTOM3
    assert constants.DeviceProperty.TIMING is CustomProperty.CUSTOM4
    assert constants.ProgramFormat.EXECUTOR is QDMIProgramFormat.CUSTOM1
    assert constants.JobResult.EXECUTOR is CustomProperty.CUSTOM1
