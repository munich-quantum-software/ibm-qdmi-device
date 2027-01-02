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

"""Verify the installed package, including its native artifacts."""

from __future__ import annotations

import ctypes
import sys
from importlib import resources
from typing import TYPE_CHECKING

from ibm import qdmi
from ibm.qdmi._paths import library_path  # ruff: ignore[import-private-name] Test DLL selection on every host.

if TYPE_CHECKING:
    from pathlib import Path


def test_installed_artifacts() -> None:
    """Wheels include typing information, headers, and CMake exports."""
    package = resources.files(qdmi)
    assert package.joinpath("py.typed").is_file()
    data = package.joinpath("data")
    assert data.joinpath("include", "ibm-qdmi-device", "constants.h").is_file()
    for header in ("device.h", "constants.h", "types.h", "export.h"):
        assert data.joinpath("include", "ibm_qdmi", header).is_file()
    for name in ("config", "config-version", "targets"):
        assert data.joinpath("share", "cmake", "ibm-qdmi-device", f"ibm-qdmi-device-{name}.cmake").is_file()


def test_native_library_loads() -> None:
    """The packaged library can be loaded without a backend SDK."""
    data = resources.files(qdmi).joinpath("data")
    library = qdmi.IBM_QDMI_LIBRARY_PATH
    if sys.platform == "win32":
        names = {"ibm-qdmi-device.dll", "libibm-qdmi-device.dll"}
        assert [path for path in data.joinpath("bin").iterdir() if path.name in names] == [library]
    else:
        suffix = "dylib" if sys.platform == "darwin" else "so"
        assert library == data.joinpath("lib", f"libibm-qdmi-device.{suffix}")
    native = ctypes.CDLL(str(library))
    assert callable(native.IBM_QDMI_device_initialize)


def test_windows_library_path(tmp_path: Path) -> None:
    """Prefer the standard DLL and use the MinGW name only when available."""
    dll = tmp_path / "bin" / "ibm-qdmi-device.dll"
    mingw = dll.with_name("libibm-qdmi-device.dll")
    assert library_path(tmp_path, "win32") == dll
    dll.parent.mkdir()
    mingw.touch()
    assert library_path(tmp_path, "win32") == mingw
    dll.touch()
    assert library_path(tmp_path, "win32") == dll
