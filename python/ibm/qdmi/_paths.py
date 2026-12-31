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

"""Resolve installed native artifacts without loading the device."""

from __future__ import annotations

import sys
from importlib.metadata import distribution
from pathlib import Path

IBM_QDMI_DEVICE_ID = "ibm.default"
IBM_QDMI_PREFIX = "IBM"
_DATA = Path(str(distribution("ibm-qdmi").locate_file("ibm/qdmi/data"))).resolve()
IBM_QDMI_INCLUDE_DIR = _DATA / "include"
IBM_QDMI_CMAKE_DIR = _DATA / "share" / "cmake"

if sys.platform == "win32":
    _dll = _DATA / "bin" / "ibm-qdmi-device.dll"
    _mingw = _dll.with_name("libibm-qdmi-device.dll")
    IBM_QDMI_LIBRARY_PATH = _mingw if not _dll.is_file() and _mingw.is_file() else _dll
else:
    _suffix = "dylib" if sys.platform == "darwin" else "so"
    IBM_QDMI_LIBRARY_PATH = _DATA / "lib" / f"libibm-qdmi-device.{_suffix}"
IBM_QDMI_CATALOG_PATH = IBM_QDMI_LIBRARY_PATH.with_name("ibm-qdmi-device.qdmi.json")
