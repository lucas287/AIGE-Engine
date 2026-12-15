from pathlib import Path

import pytest
from fastapi.testclient import TestClient

from app import main
from app import build_runner


client = TestClient(main.app)


def _setup_build_project(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    engine = workspace / "demo" / "engine"
    build = engine / "build"
    build.mkdir(parents=True)
    (engine / "CMakeLists.txt").write_text("cmake_minimum_required(VERSION 3.24)\n", encoding="utf-8")
    (build / "CMakeCache.txt").write_text(
        f"CMAKE_HOME_DIRECTORY:INTERNAL={engine.resolve()}\n"
        "CMAKE_GENERATOR:INTERNAL=Ninja\n",
        encoding="utf-8",
    )
    monkeypatch.setattr(build_runner, "WORKSPACE", workspace)
    monkeypatch.setattr(build_runner, "AUDIT", tmp_path / "audit.jsonl")
    monkeypatch.setattr(build_runner.shutil, "which", lambda name: f"/usr/bin/{name}")
    return workspace, engine, build


def test_build_preview_is_dry_run(tmp_path, monkeypatch):
    _, _, build = _setup_build_project(tmp_path, monkeypatch)
    monkeypatch.setattr(build_runner, "_run_fixed_command", lambda *args: pytest.fail("preview must not execute"))

    response = client.get("/api/projects/demo/build-preview")

    assert response.status_code == 200
    body = response.json()
    assert body["status"] == "preview_only"
    assert body["approval_required"] is True
    assert body["shell_access"] == "disabled"
    assert body["build_directory"] == str(build.resolve())
    assert [step["name"] for step in body["steps"]] == ["build", "tests"]


def test_build_requires_explicit_confirmation(tmp_path, monkeypatch):
    _setup_build_project(tmp_path, monkeypatch)
    monkeypatch.setattr(build_runner, "_run_fixed_command", lambda *args: pytest.fail("must not execute"))

    response = client.post("/api/projects/demo/build", json={"confirm": False})

    assert response.status_code == 400


def test_approved_build_runs_only_fixed_build_and_test_commands(tmp_path, monkeypatch):
    _, _, build = _setup_build_project(tmp_path, monkeypatch)
    calls = []

    def fake_run(command, cwd, timeout):
        calls.append((command, cwd, timeout))
        return {"status": "success", "exit_code": 0, "duration_seconds": 0.01,
                "output": "ok", "truncated": False}

    monkeypatch.setattr(build_runner, "_run_fixed_command", fake_run)
    response = client.post("/api/projects/demo/build", json={"confirm": True})

    assert response.status_code == 200
    assert response.json()["status"] == "success"
    assert response.json()["steps"][0]["diagnostics"] == []
    assert [call[0][1] for call in calls] == ["--build", "--test-dir"]
    assert calls[0][0] == ["/usr/bin/cmake", "--build", str(build.resolve()),
                            "--config", "Release", "--parallel", "2"]
    assert calls[1][0] == ["/usr/bin/ctest", "--test-dir", str(build.resolve()),
                            "-C", "Release", "--output-on-failure", "--timeout", "90"]
    assert all(call[1].name == "demo" for call in calls)


def test_tests_are_skipped_when_build_fails(tmp_path, monkeypatch):
    _setup_build_project(tmp_path, monkeypatch)
    calls = []

    def fake_run(command, cwd, timeout):
        calls.append(command)
        return {"status": "failed", "exit_code": 1, "duration_seconds": 0.01,
                "output": "compile error", "truncated": False}

    monkeypatch.setattr(build_runner, "_run_fixed_command", fake_run)
    response = client.post("/api/projects/demo/build", json={"confirm": True})

    assert response.status_code == 200
    assert response.json()["status"] == "failed"
    assert len(calls) == 1
    assert response.json()["steps"][1]["status"] == "skipped"


def test_build_rejects_unconfigured_cache_source(tmp_path, monkeypatch):
    _, engine, build = _setup_build_project(tmp_path, monkeypatch)
    (build / "CMakeCache.txt").write_text(
        "CMAKE_HOME_DIRECTORY:INTERNAL=/outside/source\n"
        "CMAKE_GENERATOR:INTERNAL=Ninja\n",
        encoding="utf-8",
    )

    response = client.get("/api/projects/demo/build-preview")

    assert response.status_code == 409


def test_build_rejects_symlinked_build_directory(tmp_path, monkeypatch):
    workspace, engine, build = _setup_build_project(tmp_path, monkeypatch)
    outside = tmp_path / "outside"
    outside.mkdir()
    (build / "CMakeCache.txt").unlink()
    build.rmdir()
    try:
        build.symlink_to(outside, target_is_directory=True)
    except (OSError, NotImplementedError):
        pytest.skip("Symlinks are unavailable in this environment")

    response = client.get("/api/projects/demo/build-preview")

    assert response.status_code == 422



def test_project_root_symlink_is_rejected(tmp_path, monkeypatch):
    workspace = tmp_path / "workspace"
    workspace.mkdir()
    outside = tmp_path / "outside"
    outside.mkdir()
    try:
        (workspace / "demo").symlink_to(outside, target_is_directory=True)
    except (OSError, NotImplementedError):
        pytest.skip("Symlinks are unavailable in this environment")
    monkeypatch.setattr(build_runner, "WORKSPACE", workspace)
    monkeypatch.setattr(build_runner, "AUDIT", tmp_path / "audit.jsonl")
    response = client.get("/api/projects/demo/build-preview")
    assert response.status_code == 422


def test_build_result_includes_parsed_compiler_errors(tmp_path, monkeypatch):
    _setup_build_project(tmp_path, monkeypatch)
    def fake_run(command, cwd, timeout):
        return {"status": "failed", "exit_code": 1, "duration_seconds": 0.01,
                "output": "src\\Player.cpp(12,3): error C2065: 'speed' undeclared",
                "truncated": False}
    monkeypatch.setattr(build_runner, "_run_fixed_command", fake_run)
    response = client.post("/api/projects/demo/build", json={"confirm": True})
    diagnostic = response.json()["steps"][0]["diagnostics"][0]
    assert diagnostic["tool"] == "msvc"
    assert diagnostic["code"] == "C2065"
    assert diagnostic["line"] == 12
