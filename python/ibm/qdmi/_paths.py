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

"""Resolve installed native artifacts without loading the device."""

from __future__ import annotations

import sys
from importlib.metadata import distribution
from pathlib import Path


def library_path(data: Path, platform: str) -> Path:
    """Return the expected library path, allowing for the MinGW DLL prefix."""
    if platform == "win32":
        dll = data / "bin" / "ibm-qdmi-device.dll"
        mingw = dll.with_name("libibm-qdmi-device.dll")
        return mingw if not dll.is_file() and mingw.is_file() else dll
    suffix = "dylib" if platform == "darwin" else "so"
    return data / "lib" / f"libibm-qdmi-device.{suffix}"


IBM_QDMI_DEVICE_ID = "ibm.default"
IBM_QDMI_PREFIX = "IBM"
_DATA = Path(str(distribution("ibm-qdmi").locate_file("ibm/qdmi/data"))).resolve()
IBM_QDMI_INCLUDE_DIR = _DATA / "include"
IBM_QDMI_CMAKE_DIR = _DATA / "share" / "cmake"
IBM_QDMI_LIBRARY_PATH = library_path(_DATA, sys.platform)
IBM_QDMI_CATALOG_PATH = IBM_QDMI_LIBRARY_PATH.with_name("ibm-qdmi-device.qdmi.json")
