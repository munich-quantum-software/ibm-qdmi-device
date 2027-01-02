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

"""Exercise discovery through the installed driver and relocated artifacts."""

# Subprocess arguments are fixed test code and synthetic fixture values.
# ruff: file-ignore[subprocess-without-shell-equals-true]

from __future__ import annotations

import importlib.metadata
import json
import os
import shutil
import subprocess
import sys
import sysconfig
from importlib.metadata import distribution
from pathlib import Path
from typing import TYPE_CHECKING
from urllib.parse import parse_qs

import pytest
from offline_service import CRN
from qiskit_service import configure

from ibm import qdmi
from ibm.qdmi.__main__ import main

if TYPE_CHECKING:
    from offline_service import Service


def test_quantum_system_session(service: Service, tmp_path: Path) -> None:
    """Open the native device through the shared session options."""
    storage = tmp_path / "storage.json"
    storage.write_text(
        json.dumps({
            "endpoint": service.url,
            "bucket": "synthetic",
            "region": "us-east-1",
            "access_key": "synthetic",
            "secret_key": "synthetic",
        }),
        encoding="utf-8",
    )
    device = qdmi.open_device(
        backend_name="ibm_test",
        api_key="synthetic-key",
        instance_crn="local",
        base_url=service.url,
        auth_url=service.url + "/auth",
        access_mode="quantum-system",
        storage_config=str(storage),
        request_timeout_ms=5000,
    )
    assert device.name() == "ibm_test"


def test_adapter_credential_precedence(service: Service, tmp_path: Path) -> None:
    """Direct QDMI and both adapters share native credential precedence."""
    configure(service)
    key_file = tmp_path / "api-key"
    key_file.write_text("synthetic-site-key", encoding="utf-8")
    catalogue = {
        "schema-version": 1,
        "qdmi": {
            "devices": [
                {
                    "id": "ibm.berlin",
                    "session": {
                        "auth-file": str(key_file),
                        "backend": "ibm_test",
                        "custom2": CRN,
                        "base-url": service.url,
                        "auth-url": service.url + "/auth",
                    },
                }
            ]
        },
    }
    script = """
from mqt.core.qdmi import builtin_driver
from ibm.qdmi.qiskit import IBMBackend
from ibm.qdmi.pennylane import IBMDevice
sessions = [builtin_driver.open_device('ibm.berlin'),
            IBMBackend('ibm.berlin'), IBMDevice(device_id='ibm.berlin', wires=2),
            IBMBackend('ibm.berlin', api_key='synthetic-explicit-key')]
"""
    env = {key: value for key, value in os.environ.items() if not key.startswith("MQT_CORE_QDMI_CONFIG_")}
    env.update(
        MQT_CORE_QDMI_CONFIG_JSON=json.dumps(catalogue),
        IBM_QUANTUM_API_KEY="synthetic-environment-key",
        IBM_QUANTUM_INSTANCE_CRN="invalid-environment-crn",
    )
    result = subprocess.run(
        [sys.executable, "-c", script], check=False, capture_output=True, text=True, env=env, timeout=30
    )
    assert result.returncode == 0, result.stderr
    keys = [parse_qs(body.decode())["apikey"] for path, _, body in service.requests if path.endswith("/auth")]
    assert keys == [["synthetic-site-key"]] * 3 + [["synthetic-explicit-key"]]


@pytest.mark.parametrize("device_id", ["ibm.default", "ibm.berlin", "ibm.aachen"])
def test_relocated_driver(device_id: str, service: Service, tmp_path: Path) -> None:
    """The real MQT Core driver opens each entry after library relocation."""
    # Wheel repair can put dependencies beside the Python package. Preserve the
    # distribution's relative layout so the loader's relative paths still work.
    destination = tmp_path / "runtime"
    package = distribution("ibm-qdmi")
    root = Path(str(package.locate_file(""))).resolve()
    assert package.files is not None
    for file in package.files:
        if file.is_absolute() or ".." in file.parts:
            continue  # Installed CLI launchers are outside the runtime payload.
        target = destination / file
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(str(package.locate_file(file)), target)
    catalogue = destination / qdmi.IBM_QDMI_CATALOG_PATH.relative_to(root)
    entries = json.loads(catalogue.read_text(encoding="utf-8"))["qdmi"]["devices"]
    entry = next(item for item in entries if item["id"] == device_id)
    assert entry["prefix"] == "IBM"
    assert (catalogue.parent / entry["library"]).is_file()
    backend = entry.get("session", {}).get("backend", "ibm_test")
    service.data["configuration"]["backend_name"] = backend
    script = """
import sys
from mqt.core.qdmi import builtin_driver
assert set(('ibm.default', 'ibm.berlin', 'ibm.aachen')) <= set(builtin_driver.registered_device_ids())
from ibm.qdmi.constants import SessionParameter
options = {SessionParameter.INSTANCE_CRN: 'crn:v1:bluemix:public:quantum-computing:us-east:a:instance::'}
backend = 'ibm_test' if sys.argv[1] == 'ibm.default' else None
device = builtin_driver.open_device(sys.argv[1], base_url=sys.argv[2], token='synthetic-key',
                                    auth_url=sys.argv[2] + '/auth', backend=backend, custom_parameters=options)
assert device.name() == sys.argv[3]
assert len(device.sites()) == 2
assert {operation.name() for operation in device.operations()} == {'x', 'rz', 'cx'}
print('installed driver passed')
"""
    env = {key: value for key, value in os.environ.items() if not key.startswith("MQT_CORE_QDMI_CONFIG_")}
    env["MQT_CORE_QDMI_CONFIG_FILE"] = str(catalogue)
    result = subprocess.run(
        [sys.executable, "-c", script, device_id, service.url, backend],
        check=False,
        capture_output=True,
        text=True,
        env=env,
        timeout=30,
    )
    assert result.returncode == 0, result.stderr
    assert result.stdout.strip() == "installed driver passed"
    assert service.requests
    assert all("127.0.0.1" in headers["Host"] for _, headers, _ in service.requests)


@pytest.mark.parametrize(
    ("option", "expected"),
    [
        ("--include_dir", qdmi.IBM_QDMI_INCLUDE_DIR),
        ("--cmake_dir", qdmi.IBM_QDMI_CMAKE_DIR),
        ("--lib_path", qdmi.IBM_QDMI_LIBRARY_PATH),
        ("--catalog_path", qdmi.IBM_QDMI_CATALOG_PATH),
    ],
)
def test_information_cli(
    option: str, expected: Path, monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]
) -> None:
    """Print only the requested path."""
    monkeypatch.setattr(sys, "argv", ["ibm-qdmi", option])
    main()
    assert capsys.readouterr().out.strip() == str(expected)


def test_cli_help(monkeypatch: pytest.MonkeyPatch, capsys: pytest.CaptureFixture[str]) -> None:
    """Show the available options when called without arguments."""
    monkeypatch.setattr(sys, "argv", ["ibm-qdmi"])
    main()
    assert "--catalog_path" in capsys.readouterr().out


def test_cli_exclusive_paths(monkeypatch: pytest.MonkeyPatch) -> None:
    """Reject requests for more than one path."""
    monkeypatch.setattr(sys, "argv", ["ibm-qdmi", "--include_dir", "--lib_path"])
    with pytest.raises(SystemExit) as exc:
        main()
    assert exc.value.code == 2


def test_installed_cli_entry_points() -> None:
    """Both installed launchers report the package version."""
    executable = Path(sysconfig.get_path("scripts")) / ("ibm-qdmi.exe" if sys.platform == "win32" else "ibm-qdmi")
    assert executable.is_file()
    for command in ([sys.executable, "-m", "ibm.qdmi"], [str(executable)]):
        result = subprocess.run([*command, "--version"], check=True, capture_output=True, text=True, timeout=10)
        assert result.stdout.strip() == importlib.metadata.version("ibm-qdmi")


def test_import_needs_no_optional_dependencies() -> None:
    """The base package and its CLI never import a quantum framework or driver."""
    script = """
import sys
class BlockFrameworks:
    def find_spec(self, fullname, path=None, target=None):
        if fullname.split('.')[0] in {'mqt', 'qiskit'}:
            raise AssertionError('base import loaded an optional dependency')
sys.meta_path.insert(0, BlockFrameworks())
from ibm import qdmi
from ibm.qdmi import __main__, open_device, job_parameters
assert callable(open_device)
assert job_parameters() == {}
assert qdmi.IBM_QDMI_LIBRARY_PATH.is_file()
assert qdmi.IBM_QDMI_CATALOG_PATH.is_file()
assert qdmi.IBM_QDMI_INCLUDE_DIR.is_dir()
assert qdmi.IBM_QDMI_CMAKE_DIR.is_dir()
assert qdmi.IBM_QDMI_DEVICE_ID == 'ibm.default'
assert qdmi.IBM_QDMI_PREFIX == 'IBM'
"""
    subprocess.run([sys.executable, "-c", script], check=True, capture_output=True, timeout=10)


def test_qiskit_import_opens_no_session() -> None:
    """Importing the optional adapter neither reads IBM credentials nor opens a device."""
    script = """
import os
from mqt.core.qdmi import builtin_driver
class GuardedEnvironment(dict):
    def get(self, key, default=None):
        if key.startswith('IBM_QUANTUM_'):
            raise AssertionError('credential read during import')
        return super().get(key, default)
def blocked(*args, **kwargs):
    raise AssertionError('device opened during import')
builtin_driver.open_device = blocked
os.environ = GuardedEnvironment(os.environ)
from ibm.qdmi.qiskit import IBMBackend
assert IBMBackend is not None
"""
    subprocess.run([sys.executable, "-c", script], check=True, capture_output=True, timeout=10)


def test_installed_manifest_discovery_is_offline() -> None:
    """Discover stable IDs without importing the provider or loading its library."""
    script = """
import sys
class BlockProvider:
    def find_spec(self, fullname, path=None, target=None):
        if fullname == 'ibm' or fullname.startswith('ibm.'):
            raise AssertionError('discovery imported the provider')
sys.meta_path.insert(0, BlockProvider())
from mqt.core.qdmi import builtin_driver
assert {'ibm.default', 'ibm.berlin', 'ibm.aachen'} <= set(builtin_driver.registered_device_ids())
"""
    subprocess.run([sys.executable, "-c", script], check=True, capture_output=True, timeout=30)
