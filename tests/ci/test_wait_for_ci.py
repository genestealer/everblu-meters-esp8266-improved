"""Tests for .github/scripts/wait_for_ci.py, the CI gate and release check.

The GitHub API, the clock and sleeping are all replaced, so these run in
milliseconds and need no network.
"""

from __future__ import annotations

import importlib.util
from pathlib import Path
import subprocess

import pytest

SCRIPT = Path(__file__).resolve().parents[2] / ".github" / "scripts" / "wait_for_ci.py"

OWN_ID = 100
OWN_NAME = "CI gate"


def _load():
    spec = importlib.util.spec_from_file_location("wait_for_ci", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


wait_for_ci = _load()


def run(
    name,
    workflow_id,
    *,
    status="completed",
    conclusion="success",
    created="2026-12-27T01:00:00Z",
    run_id=None,
):
    return {
        "id": run_id if run_id is not None else workflow_id * 10,
        "name": name,
        "workflow_id": workflow_id,
        "status": status,
        "conclusion": conclusion if status == "completed" else None,
        "created_at": created,
        "html_url": f"https://example.invalid/{name}",
    }


class FakeClock:
    def __init__(self):
        self.now = 0.0
        self.sleeps = 0

    def __call__(self):
        return self.now

    def sleep(self, seconds):
        self.now += seconds
        self.sleeps += 1


def check(responses, **kwargs):
    """Run wait() against a list of API responses, one per poll.

    An exception in the list is raised by that poll. The last response repeats.
    """
    clock = FakeClock()
    lines = []
    calls = iter(responses)
    last = [None]

    def fetch():
        try:
            response = next(calls)
            last[0] = response
        except StopIteration:
            response = last[0]
        if isinstance(response, Exception):
            raise response
        return response

    kwargs.setdefault("timeout", 600)
    kwargs.setdefault("interval", 30)
    kwargs.setdefault("wait_for_runs", 60)
    code = wait_for_ci.wait(
        fetch,
        own_id=OWN_ID,
        own_name=OWN_NAME,
        clock=clock,
        sleep=clock.sleep,
        out=lines.append,
        **kwargs,
    )
    return code, "\n".join(lines), clock


def test_every_run_passing_passes():
    code, output, _ = check([[run("Build", 1), run("Tests", 2)]])
    assert code == 0
    assert "Every workflow succeeded." in output


def test_a_failed_run_fails_and_names_it():
    code, output, _ = check([[run("Build", 1), run("Tests", 2, conclusion="failure")]])
    assert code == 1
    assert "FAIL  Tests (failure) https://example.invalid/Tests" in output


@pytest.mark.parametrize(
    "conclusion", ["cancelled", "timed_out", "action_required", "startup_failure", None]
)
def test_conclusions_other_than_success_fail(conclusion):
    code, _, _ = check([[run("Build", 1, conclusion=conclusion)]])
    assert code == 1


@pytest.mark.parametrize("conclusion", ["skipped", "neutral"])
def test_skipped_and_neutral_runs_pass(conclusion):
    code, _, _ = check([[run("Build", 1, conclusion=conclusion)]])
    assert code == 0


def test_a_newer_run_of_the_same_workflow_replaces_an_older_failure():
    runs = [
        run(
            "Build",
            1,
            conclusion="cancelled",
            created="2026-12-27T01:00:00Z",
            run_id=11,
        ),
        run(
            "Build", 1, conclusion="success", created="2026-12-27T01:05:00Z", run_id=12
        ),
    ]
    code, _, _ = check([runs])
    assert code == 0


def test_a_newer_failure_is_not_hidden_by_an_older_success():
    runs = [
        run(
            "Build", 1, conclusion="failure", created="2026-12-27T01:05:00Z", run_id=12
        ),
        run(
            "Build", 1, conclusion="success", created="2026-12-27T01:00:00Z", run_id=11
        ),
    ]
    code, _, _ = check([runs])
    assert code == 1


def test_the_calling_workflow_is_ignored_by_id_and_by_name():
    runs = [
        run("Build", 1),
        # This run itself, still in progress: waiting on it would never end.
        run("Something", 7, status="in_progress", run_id=OWN_ID),
        # An earlier run of the gate on the same commit.
        run(OWN_NAME, 8, conclusion="failure"),
    ]
    code, _, clock = check([runs])
    assert code == 0
    assert clock.sleeps == 0


def test_waits_for_runs_still_in_progress():
    pending = [run("Build", 1), run("Tests", 2, status="in_progress")]
    done = [run("Build", 1), run("Tests", 2)]
    code, output, clock = check([pending, pending, done])
    assert code == 0
    assert clock.sleeps == 2
    assert "Waiting for 1 workflow run(s):" in output


def test_times_out_while_a_run_is_still_going():
    pending = [run("Tests", 2, status="queued")]
    code, output, clock = check([pending], timeout=120, interval=30)
    assert code == 1
    assert "Timed out" in output
    assert clock.now >= 120


def test_no_runs_passes_by_default():
    code, output, clock = check([[]], wait_for_runs=60, interval=30)
    assert code == 0
    assert "nothing to wait for" in output
    assert clock.now >= 60


def test_no_runs_fails_when_runs_are_required():
    code, output, _ = check([[]], require_runs=True)
    assert code == 1
    assert "no CI result" in output


def test_runs_that_appear_late_are_still_checked():
    code, _, _ = check([[], [run("Build", 1, conclusion="failure")]], wait_for_runs=120)
    assert code == 1


def test_a_transient_api_error_is_retried():
    error = subprocess.CalledProcessError(1, "gh")
    code, _, _ = check([error, error, [run("Build", 1)]])
    assert code == 0


def test_three_failed_calls_in_a_row_are_retried():
    error = subprocess.CalledProcessError(1, "gh")
    code, _, _ = check([error, error, error, [run("Build", 1)]])
    assert code == 0


def test_four_failed_calls_in_a_row_fail():
    error = subprocess.CalledProcessError(1, "gh")
    code, _, _ = check([error, error, error, error, [run("Build", 1)]])
    assert code == 1


def test_failed_calls_spread_over_a_long_wait_do_not_add_up():
    error = subprocess.CalledProcessError(1, "gh")
    pending = [run("Tests", 2, status="in_progress")]
    done = [run("Tests", 2)]
    code, _, _ = check([error, error, error, pending, error, error, error, done])
    assert code == 0


def test_a_lasting_api_error_fails():
    error = subprocess.CalledProcessError(1, "gh")
    code, output, _ = check([error])
    assert code == 1
    assert "Could not read the workflow runs" in output
