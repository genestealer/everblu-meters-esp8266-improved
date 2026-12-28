"""Wait for the other GitHub Actions workflow runs on a commit, then report.

    python3 wait_for_ci.py <commit sha> <event> [--require-runs]

<event> is the triggering event to look at (pull_request for the CI gate, push
for a release). Only the latest run of each workflow counts, so a run cancelled
or superseded by a newer one on the same commit (for example after a re-run, or
when a draft is marked ready) does not decide the result. The calling workflow
is ignored. Exits 0 when every run succeeded (or was skipped or neutral) and 1
otherwise.

If no runs appear within WAIT_FOR_RUNS_SECONDS (default 120) there is nothing to
check: that passes, unless --require-runs is given. WAIT_TIMEOUT_MINUTES
(default 60) and WAIT_INTERVAL_SECONDS (default 30) tune the polling.

Uses the gh CLI, so GH_TOKEN needs actions: read. GITHUB_REPOSITORY,
GITHUB_RUN_ID and GITHUB_WORKFLOW come from Actions.
"""

from __future__ import annotations

import argparse
from collections.abc import Callable
import json
import os
import subprocess
import sys
import time

PASSING = {"success", "skipped", "neutral"}

# A failed API call is retried this many times before the check gives up.
FETCH_RETRIES = 3


def fetch_runs(repo: str, sha: str, event: str) -> list[dict]:
    result = subprocess.run(
        [
            "gh",
            "api",
            "--paginate",
            f"repos/{repo}/actions/runs?head_sha={sha}&event={event}&per_page=100",
            "--jq",
            ".workflow_runs[] | tojson",
        ],
        check=True,
        # gh's own error (for example HTTP 403 or 404) goes straight to the log.
        stdout=subprocess.PIPE,
        text=True,
    )
    return [json.loads(line) for line in result.stdout.splitlines() if line.strip()]


def latest_runs(runs: list[dict], own_id: int, own_name: str) -> list[dict]:
    """The newest run of each workflow, leaving out the calling workflow."""
    latest: dict[int, dict] = {}
    for run in runs:
        if run["id"] == own_id or run["name"] == own_name:
            continue
        key = run["workflow_id"]
        if key not in latest or run["created_at"] > latest[key]["created_at"]:
            latest[key] = run
    return sorted(latest.values(), key=lambda r: r["name"])


def wait(
    fetch: Callable[[], list[dict]],
    *,
    own_id: int,
    own_name: str,
    require_runs: bool = False,
    timeout: float = 3600,
    interval: float = 30,
    wait_for_runs: float = 120,
    clock: Callable[[], float] = time.monotonic,
    sleep: Callable[[float], None] = time.sleep,
    out: Callable[[str], None] = print,
) -> int:
    start = clock()
    errors = 0
    while True:
        try:
            runs = latest_runs(fetch(), own_id, own_name)
            errors = 0
        except (subprocess.CalledProcessError, OSError, ValueError) as err:
            errors += 1
            if errors > FETCH_RETRIES:
                out(f"Could not read the workflow runs: {err}")
                return 1
            out(
                f"Could not read the workflow runs ({err}); trying again in {interval:g}s."
            )
            sleep(interval)
            continue

        elapsed = clock() - start

        if not runs:
            if elapsed >= wait_for_runs:
                if require_runs:
                    out(
                        "No other workflow runs on this commit, so there is no CI result to check."
                    )
                    return 1
                out("No other workflow runs on this commit; nothing to wait for.")
                return 0
            out(f"No workflow runs yet; checking again in {interval:g}s.")
            sleep(interval)
            continue

        pending = [r for r in runs if r["status"] != "completed"]
        if not pending:
            break

        if elapsed >= timeout:
            out(f"Timed out after {timeout / 60:g} minutes. Still running:")
            for run in pending:
                out(f"  {run['name']} ({run['status']}) {run['html_url']}")
            return 1

        out(f"Waiting for {len(pending)} workflow run(s):")
        for run in pending:
            out(f"  {run['name']} ({run['status']})")
        sleep(interval)

    failed = False
    out("Workflow runs:")
    for run in runs:
        conclusion = run["conclusion"] or ""
        if conclusion in PASSING:
            out(f"  PASS  {run['name']} ({conclusion})")
        else:
            out(f"  FAIL  {run['name']} ({conclusion}) {run['html_url']}")
            failed = True

    if failed:
        out(
            "At least one workflow did not succeed. After re-running it, re-run this check too."
        )
        return 1
    out("Every workflow succeeded.")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("sha")
    parser.add_argument("event")
    parser.add_argument(
        "--require-runs",
        action="store_true",
        help="fail when no other workflow ran on the commit",
    )
    args = parser.parse_args()

    repo = os.environ["GITHUB_REPOSITORY"]

    def out(line: str) -> None:
        print(line, flush=True)

    return wait(
        lambda: fetch_runs(repo, args.sha, args.event),
        own_id=int(os.environ.get("GITHUB_RUN_ID", "0")),
        own_name=os.environ.get("GITHUB_WORKFLOW", ""),
        require_runs=args.require_runs,
        timeout=float(os.environ.get("WAIT_TIMEOUT_MINUTES", "60")) * 60,
        interval=float(os.environ.get("WAIT_INTERVAL_SECONDS", "30")),
        wait_for_runs=float(os.environ.get("WAIT_FOR_RUNS_SECONDS", "120")),
        out=out,
    )


if __name__ == "__main__":
    sys.exit(main())
