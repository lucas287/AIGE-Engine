from pathlib import Path

import pytest

from app.batch_handoff import (
    parse_batch_journal,
    parse_v2_receipt,
    verify_completed_batch,
)


TASK = "task-" + "a" * 32
BATCH = "batch-" + "b" * 32
DIGEST = "c" * 64


def journal(state="completed", digest=DIGEST):
    return (
        "AIGE_BATCH_JOURNAL_V1\n"
        f"{state}\n{TASK}\n{BATCH}\n2\n3\n7\n{digest}\n"
    )


def receipt(digest=DIGEST, task_id=TASK, count=7):
    return f"AIGE_RESULT_V2\n{task_id}\napplied\n{count}\n{digest}\n"


def test_parse_batch_journal_accepts_completed_identity():
    parsed = parse_batch_journal(journal())
    assert parsed == {
        "state": "completed",
        "task_id": TASK,
        "batch_id": BATCH,
        "batch_index": 2,
        "batch_count": 3,
        "action_count": 7,
        "content_sha256": DIGEST,
    }


@pytest.mark.parametrize("contents", [
    "AIGE_BATCH_JOURNAL_V1\ncompleted\n",
    journal(state="unknown"),
    journal(digest="not-a-sha256"),
    journal().replace("\n2\n3\n7\n", "\n4\n3\n7\n"),
    journal().replace("\n7\n", "\n101\n"),
    journal().replace(TASK, "task-invalid"),
])
def test_parse_batch_journal_rejects_malformed_or_out_of_range_data(contents):
    with pytest.raises(ValueError):
        parse_batch_journal(contents)


def test_parse_v2_receipt_accepts_exact_content_bound_receipt():
    assert parse_v2_receipt(receipt()) == {
        "task_id": TASK,
        "action_count": 7,
        "content_sha256": DIGEST,
    }


@pytest.mark.parametrize("contents", [
    "AIGE_RESULT_V1\n" + TASK + "\napplied\n7\n",
    receipt(digest="x" * 64),
    receipt(count=0),
    receipt(task_id="task-invalid"),
    receipt() + "unexpected\n",
])
def test_parse_v2_receipt_rejects_legacy_or_malformed_receipts(contents):
    with pytest.raises(ValueError):
        parse_v2_receipt(contents)


def _write_completed_handoff(directory: Path):
    directory.mkdir(parents=True)
    (directory / "batch.journal").write_text(journal(), encoding="utf-8")
    (directory / "last_result.txt").write_text(receipt(), encoding="utf-8")


def test_verify_completed_batch_requires_matching_journal_and_receipt(tmp_path):
    ai_dir = tmp_path / ".aige" / "ai"
    _write_completed_handoff(ai_dir)

    result = verify_completed_batch(
        ai_dir, task_id=TASK, batch_id=BATCH, batch_index=2,
        batch_count=3, action_count=7, content_sha256=DIGEST,
    )
    assert result["verified"] is True
    assert result["batch_index"] == 2
    assert result["batch_count"] == 3


@pytest.mark.parametrize("kwargs", [
    {"batch_index": 1},
    {"batch_id": "batch-" + "d" * 32},
    {"action_count": 8},
    {"content_sha256": "d" * 64},
])
def test_verify_completed_batch_rejects_mismatched_expected_identity(tmp_path, kwargs):
    ai_dir = tmp_path / "ai"
    _write_completed_handoff(ai_dir)
    expected = {
        "task_id": TASK, "batch_id": BATCH, "batch_index": 2,
        "batch_count": 3, "action_count": 7, "content_sha256": DIGEST,
    }
    expected.update(kwargs)
    result = verify_completed_batch(ai_dir, **expected)
    assert result["verified"] is False


def test_verify_completed_batch_rejects_applying_journal(tmp_path):
    ai_dir = tmp_path / "ai"
    ai_dir.mkdir()
    (ai_dir / "batch.journal").write_text(journal(state="applying"), encoding="utf-8")
    (ai_dir / "last_result.txt").write_text(receipt(), encoding="utf-8")

    result = verify_completed_batch(
        ai_dir, task_id=TASK, batch_id=BATCH, batch_index=2,
        batch_count=3, action_count=7, content_sha256=DIGEST,
    )
    assert result == {"verified": False, "reason": "journal_mismatch"}


@pytest.mark.parametrize("marker", [
    "approved.plan", "approved.plan.processing", "approved.plan.rejected",
])
def test_verify_completed_batch_rejects_non_idle_editor_handoff(tmp_path, marker):
    ai_dir = tmp_path / "ai"
    _write_completed_handoff(ai_dir)
    (ai_dir / marker).write_text("pending", encoding="utf-8")

    result = verify_completed_batch(
        ai_dir, task_id=TASK, batch_id=BATCH, batch_index=2,
        batch_count=3, action_count=7, content_sha256=DIGEST,
    )
    assert result == {"verified": False, "reason": "handoff_not_idle"}


def test_verify_completed_batch_rejects_missing_or_symlinked_receipt(tmp_path):
    ai_dir = tmp_path / "ai"
    _write_completed_handoff(ai_dir)
    (ai_dir / "last_result.txt").unlink()

    result = verify_completed_batch(
        ai_dir, task_id=TASK, batch_id=BATCH, batch_index=2,
        batch_count=3, action_count=7, content_sha256=DIGEST,
    )
    assert result["verified"] is False
