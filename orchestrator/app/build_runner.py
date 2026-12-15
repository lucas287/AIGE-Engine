"""Fixed-command, human-approved CMake build/test runner for AIGE projects."""
from datetime import datetime, timezone
from pathlib import Path
import json
import os
import shutil
import subprocess
import threading
import time
from uuid import uuid4

from .diagnostics import parse_diagnostics
from fastapi import APIRouter, HTTPException
from pydantic import BaseModel

router = APIRouter()
BASE = Path(__file__).resolve().parents[2]
WORKSPACE = Path(os.getenv("AIGE_WORKSPACE", str(BASE / "projects"))).resolve()
TASKS = BASE / "tasks"
AUDIT = BASE / "audit.jsonl"
MAX_LOG_BYTES = 65536
BUILD_TIMEOUT_SECONDS = 180
TEST_TIMEOUT_SECONDS = 90


class BuildApprovalRequest(BaseModel):
    confirm: bool = False


def _audit(event: dict) -> None:
    AUDIT.parent.mkdir(parents=True, exist_ok=True)
    record = {"time": datetime.now(timezone.utc).isoformat(), **event}
    with AUDIT.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps(record, ensure_ascii=False) + "\n")


def _project_root(project: str) -> Path:
    import re
    if not re.fullmatch(r"[a-zA-Z0-9_-]{1,64}", project):
        raise HTTPException(status_code=400, detail="Invalid project name")
    candidate = WORKSPACE / project
    if candidate.is_symlink():
        raise HTTPException(status_code=422, detail="Project directory must not be a symbolic link")
    root = candidate.resolve()
    if root == WORKSPACE or WORKSPACE not in root.parents or not root.is_dir():
        raise HTTPException(status_code=404, detail="Project not found")
    return root


def _preflight(project: str) -> tuple[Path, Path, str, str]:
    root = _project_root(project)
    engine_dir = root / "engine"
    build_dir = engine_dir / "build"
    cmake_lists = engine_dir / "CMakeLists.txt"
    cache = build_dir / "CMakeCache.txt"

    for candidate in (engine_dir, cmake_lists, build_dir, cache):
        if candidate.is_symlink():
            raise HTTPException(status_code=422, detail="Build paths must not contain symbolic links")
    if not engine_dir.is_dir() or not cmake_lists.is_file():
        raise HTTPException(status_code=422, detail="Expected engine/CMakeLists.txt was not found")
    if not build_dir.is_dir() or not cache.is_file():
        raise HTTPException(status_code=409, detail="Build directory is not configured; configure it manually in the trusted local environment first")

    try:
        cache_text = cache.read_text(encoding="utf-8", errors="replace")
    except OSError as exc:
        raise HTTPException(status_code=422, detail="CMake cache could not be read") from exc
    expected_source = engine_dir.resolve()
    source_line = next((line for line in cache_text.splitlines() if line.startswith("CMAKE_HOME_DIRECTORY:INTERNAL=")), "")
    configured_source = source_line.partition("=")[2]
    if not configured_source or Path(configured_source).resolve() != expected_source:
        raise HTTPException(status_code=409, detail="CMake cache points to a different source directory")
    generator_line = next((line for line in cache_text.splitlines() if line.startswith("CMAKE_GENERATOR:INTERNAL=")), "")
    generator = generator_line.partition("=")[2]
    if not generator:
        raise HTTPException(status_code=409, detail="CMake generator is missing from the cache")

    cmake = shutil.which("cmake")
    ctest = shutil.which("ctest")
    if not cmake or not ctest:
        raise HTTPException(status_code=503, detail="CMake and CTest must be available in the Orchestrator PATH")
    # Resolve and verify the build directory again after checking its components.
    resolved_build = build_dir.resolve()
    if root.resolve() not in resolved_build.parents:
        raise HTTPException(status_code=422, detail="Build directory escapes the project")
    return root, resolved_build, cmake, ctest


def _run_fixed_command(command: list[str], cwd: Path, timeout: int) -> dict:
    started = time.monotonic()
    captured = bytearray()
    truncated = False

    try:
        process = subprocess.Popen(
            command,
            cwd=str(cwd),
            stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            shell=False,
            close_fds=True,
            creationflags=(subprocess.CREATE_NEW_PROCESS_GROUP if os.name == "nt" else 0),
            start_new_session=(os.name != "nt"),
        )
    except OSError as exc:
        return {"status": "error", "exit_code": None, "duration_seconds": round(time.monotonic() - started, 3),
                "output": f"Could not start approved tool: {exc}", "truncated": False}

    def drain_output():
        nonlocal truncated
        assert process.stdout is not None
        while True:
            chunk = process.stdout.read(4096)
            if not chunk:
                break
            remaining = MAX_LOG_BYTES - len(captured)
            if remaining > 0:
                captured.extend(chunk[:remaining])
            if len(chunk) > remaining:
                truncated = True

    reader = threading.Thread(target=drain_output, daemon=True)
    reader.start()
    timed_out = False
    try:
        process.wait(timeout=timeout)
    except subprocess.TimeoutExpired:
        timed_out = True
        if os.name == "nt":
            try:
                subprocess.run(["taskkill", "/PID", str(process.pid), "/T", "/F"],
                               stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                               stderr=subprocess.DEVNULL, timeout=10, check=False, shell=False)
            except (OSError, subprocess.TimeoutExpired):
                process.kill()
        else:
            import signal
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        process.wait()
    reader.join(timeout=5)
    if process.stdout:
        process.stdout.close()

    output = captured.decode("utf-8", errors="replace")
    if timed_out:
        status = "timeout"
    elif process.returncode == 0:
        status = "success"
    else:
        status = "failed"
    return {
        "status": status,
        "exit_code": process.returncode,
        "duration_seconds": round(time.monotonic() - started, 3),
        "output": output,
        "truncated": truncated,
    }


@router.get("/api/projects/{project}/build-preview")
def build_preview(project: str):
    root, build_dir, cmake, ctest = _preflight(project)
    commands = [
        [cmake, "--build", str(build_dir), "--config", "Release", "--parallel", "2"],
        [ctest, "--test-dir", str(build_dir), "-C", "Release", "--output-on-failure", "--timeout", str(TEST_TIMEOUT_SECONDS)],
    ]
    _audit({"event": "build_preview_created", "project": project})
    return {
        "project": project,
        "status": "preview_only",
        "source_directory": str((root / "engine").resolve()),
        "build_directory": str(build_dir),
        "generator": _generator(build_dir),
        "steps": [
            {"name": "build", "executable": Path(commands[0][0]).name,
             "arguments": commands[0][1:], "timeout_seconds": BUILD_TIMEOUT_SECONDS},
            {"name": "tests", "executable": Path(commands[1][0]).name,
             "arguments": commands[1][1:], "timeout_seconds": TEST_TIMEOUT_SECONDS},
        ],
        "approval_required": True,
        "shell_access": "disabled",
        "note": "Preview only. No process was started and no project files were changed.",
    }


def _generator(build_dir: Path) -> str:
    cache = (build_dir / "CMakeCache.txt").read_text(encoding="utf-8", errors="replace")
    line = next((item for item in cache.splitlines() if item.startswith("CMAKE_GENERATOR:INTERNAL=")), "")
    return line.partition("=")[2]


@router.post("/api/projects/{project}/build")
def run_build(project: str, request: BuildApprovalRequest):
    if request.confirm is not True:
        raise HTTPException(status_code=400, detail="Explicit confirmation is required")
    root, build_dir, cmake, ctest = _preflight(project)
    build_command = [cmake, "--build", str(build_dir), "--config", "Release", "--parallel", "2"]
    test_command = [ctest, "--test-dir", str(build_dir), "-C", "Release",
                    "--output-on-failure", "--timeout", str(TEST_TIMEOUT_SECONDS)]

    run_id = f"build-{uuid4().hex}"
    started_at = datetime.now(timezone.utc).isoformat()
    _audit({"event": "build_started", "run_id": run_id, "project": project,
            "approved": True, "commands": ["cmake --build <validated-build-dir> --config Release --parallel 2",
                                           "ctest --test-dir <validated-build-dir> -C Release --output-on-failure"]})
    build_result = _run_fixed_command(build_command, root, BUILD_TIMEOUT_SECONDS)
    steps = [{"name": "build", **build_result}]
    if build_result["status"] == "success":
        test_result = _run_fixed_command(test_command, root, TEST_TIMEOUT_SECONDS)
        steps.append({"name": "tests", **test_result})
    else:
        steps.append({"name": "tests", "status": "skipped", "reason": "Build did not complete successfully"})

    overall = "success" if all(item["status"] == "success" for item in steps) else "failed"
    if any(item["status"] == "timeout" for item in steps):
        overall = "timeout"
    result = {
        "run_id": run_id,
        "project": project,
        "status": overall,
        "started_at": started_at,
        "steps": [{**item, "diagnostics": parse_diagnostics(item.get("output", ""))}
                  if item.get("output") else {**item, "diagnostics": []} for item in steps],
        "log_limit_bytes_per_step": MAX_LOG_BYTES,
        "note": "Only fixed CMake build and CTest commands were run. No arbitrary shell command was accepted.",
    }
    _audit({"event": "build_finished", "run_id": run_id, "project": project, "status": overall,
            "steps": [{"name": item["name"], "status": item["status"], "exit_code": item.get("exit_code")} for item in steps]})
    return result
