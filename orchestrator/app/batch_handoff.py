"""Strict verification of the native Editor's completed V2 batch handoff.

This module is intentionally read-only. It does not publish plans, advance a
batch, or infer success from a missing marker; callers must still request an
explicit approval before publishing the next handoff.
"""
from pathlib import Path
import re


_DIGEST = re.compile(r"[0-9a-f]{64}")
_TASK_ID = re.compile(r"task-[0-9a-f]{32}")
_BATCH_ID = re.compile(r"batch-[0-9a-f]{32}")


def _read_regular_file(path: Path) -> str:
    if path.is_symlink() or not path.is_file():
        raise ValueError(f"Expected a regular file: {path.name}")
    try:
        return path.read_text(encoding="utf-8")
    except (OSError, UnicodeError) as exc:
        raise ValueError(f"Could not read {path.name}") from exc


def parse_batch_journal(contents: str) -> dict:
    """Parse the exact eight-line native V1 batch journal format."""
    lines = contents.splitlines()
    if len(lines) != 8 or lines[0] != "AIGE_BATCH_JOURNAL_V1":
        raise ValueError("Malformed batch journal")
    state, task_id, batch_id = lines[1:4]
    if state not in {"applying", "completed"}:
        raise ValueError("Invalid batch journal state")
    if not _TASK_ID.fullmatch(task_id) or not _BATCH_ID.fullmatch(batch_id):
        raise ValueError("Invalid batch journal identity")
    try:
        batch_index, batch_count, action_count = map(int, lines[4:7])
    except ValueError as exc:
        raise ValueError("Invalid batch journal counters") from exc
    if (not 1 <= batch_count <= 1000 or not 1 <= batch_index <= batch_count
            or not 1 <= action_count <= 100):
        raise ValueError("Batch journal counters are outside supported limits")
    digest = lines[7]
    if not _DIGEST.fullmatch(digest):
        raise ValueError("Invalid batch journal content digest")
    return {
        "state": state,
        "task_id": task_id,
        "batch_id": batch_id,
        "batch_index": batch_index,
        "batch_count": batch_count,
        "action_count": action_count,
        "content_sha256": digest,
    }


def parse_v2_receipt(contents: str) -> dict:
    """Parse the exact five-line content-bound native V2 receipt format."""
    lines = contents.splitlines()
    if len(lines) != 5 or lines[0] != "AIGE_RESULT_V2" or lines[2] != "applied":
        raise ValueError("Malformed V2 execution receipt")
    task_id = lines[1]
    if not _TASK_ID.fullmatch(task_id):
        raise ValueError("Invalid receipt task identity")
    try:
        action_count = int(lines[3])
    except ValueError as exc:
        raise ValueError("Invalid receipt action count") from exc
    if not 1 <= action_count <= 100 or not _DIGEST.fullmatch(lines[4]):
        raise ValueError("Invalid receipt count or digest")
    return {
        "task_id": task_id,
        "action_count": action_count,
        "content_sha256": lines[4],
    }


def verify_completed_batch(ai_directory: Path, *, task_id: str, batch_id: str,
                           batch_index: int, batch_count: int, action_count: int,
                           content_sha256: str) -> dict:
    """Verify journal + V2 receipt and absence of unresolved Editor handoff files.

    A successful result proves only that the Editor published a matching
    completed journal and content-bound receipt. It does not claim exactly-once
    execution or authorize the next batch by itself.
    """
    if (not _TASK_ID.fullmatch(task_id) or not _BATCH_ID.fullmatch(batch_id)
            or not _DIGEST.fullmatch(content_sha256)):
        return {"verified": False, "reason": "invalid_expected_identity"}
    if (type(batch_index) is not int or type(batch_count) is not int
            or type(action_count) is not int or not 1 <= batch_count <= 1000
            or not 1 <= batch_index <= batch_count or not 1 <= action_count <= 100):
        return {"verified": False, "reason": "invalid_expected_counters"}

    try:
        directory = ai_directory.resolve(strict=True)
        if not directory.is_dir():
            raise ValueError("AI handoff path is not a directory")
        for marker in ("approved.plan", "approved.plan.processing", "approved.plan.rejected"):
            candidate = directory / marker
            if candidate.exists() or candidate.is_symlink():
                return {"verified": False, "reason": "handoff_not_idle"}
        journal = parse_batch_journal(_read_regular_file(directory / "batch.journal"))
        receipt = parse_v2_receipt(_read_regular_file(directory / "last_result.txt"))
    except (OSError, ValueError) as exc:
        return {"verified": False, "reason": str(exc)}

    expected_journal = {
        "state": "completed",
        "task_id": task_id,
        "batch_id": batch_id,
        "batch_index": batch_index,
        "batch_count": batch_count,
        "action_count": action_count,
        "content_sha256": content_sha256,
    }
    if journal != expected_journal:
        return {"verified": False, "reason": "journal_mismatch"}
    if receipt != {
        "task_id": task_id,
        "action_count": action_count,
        "content_sha256": content_sha256,
    }:
        return {"verified": False, "reason": "receipt_mismatch"}
    return {
        "verified": True,
        "reason": "completed_receipt_and_journal_match",
        "batch_index": batch_index,
        "batch_count": batch_count,
        "action_count": action_count,
    }
