#!/usr/bin/env bash
# Wait for the other GitHub Actions workflow runs on a commit to finish, then
# exit non-zero if any of them did not succeed.
#
#   wait-for-ci.sh <commit sha> <event>
#
# <event> is the triggering event to look at (pull_request for the CI gate,
# push for a release). Only the latest run of each workflow counts, so a run
# cancelled by a newer one on the same commit (for example when a draft is
# marked ready) does not fail the check. The calling workflow is ignored.
#
# Needs GH_TOKEN with actions: read, plus GITHUB_REPOSITORY, GITHUB_RUN_ID and
# GITHUB_WORKFLOW, which Actions sets. WAIT_TIMEOUT_MINUTES (default 60) and
# WAIT_INTERVAL_SECONDS (default 30) tune the polling. If no runs appear within
# WAIT_FOR_RUNS_SECONDS (default 120) there is nothing to check and it passes.

set -euo pipefail

sha="${1:?commit sha required}"
event="${2:?event required}"
timeout_minutes="${WAIT_TIMEOUT_MINUTES:-60}"
interval="${WAIT_INTERVAL_SECONDS:-30}"
wait_for_runs="${WAIT_FOR_RUNS_SECONDS:-120}"

start=$(date +%s)
deadline=$((start + timeout_minutes * 60))

# One tab-separated line per workflow (name, status, conclusion, url) for the
# latest run of each workflow, excluding this one. --paginate prints one run
# per line across every page, so the grouping happens afterwards in Python,
# which every hosted runner has.
latest_runs() {
  gh api --paginate \
    "repos/${GITHUB_REPOSITORY}/actions/runs?head_sha=${sha}&event=${event}&per_page=100" \
    --jq '.workflow_runs[] | tojson' |
    python3 -c '
import json, os, sys
own_id = int(os.environ.get("GITHUB_RUN_ID", "0"))
own_name = os.environ.get("GITHUB_WORKFLOW", "")
latest = {}
for line in sys.stdin:
    line = line.strip()
    if not line:
        continue
    run = json.loads(line)
    if run["id"] == own_id or run["name"] == own_name:
        continue
    key = run["workflow_id"]
    if key not in latest or run["created_at"] > latest[key]["created_at"]:
        latest[key] = run
for run in sorted(latest.values(), key=lambda r: r["name"]):
    print("\t".join([run["name"], run["status"], run["conclusion"] or "", run["html_url"]]))
'
}

while true; do
  runs="$(latest_runs)"
  now=$(date +%s)

  if [ -z "$runs" ]; then
    if [ $((now - start)) -ge "$wait_for_runs" ]; then
      echo "No other workflow runs for ${sha} (${event}); nothing to wait for."
      exit 0
    fi
    echo "No workflow runs yet for ${sha}; checking again in ${interval}s."
    sleep "$interval"
    continue
  fi

  pending="$(printf '%s\n' "$runs" | awk -F'\t' '$2 != "completed"')"
  if [ -z "$pending" ]; then
    break
  fi

  if [ "$now" -ge "$deadline" ]; then
    echo "Timed out after ${timeout_minutes} minutes. Still running:"
    printf '%s\n' "$pending" | awk -F'\t' '{ printf "  %s (%s) %s\n", $1, $2, $4 }'
    exit 1
  fi

  echo "Waiting for $(printf '%s\n' "$pending" | wc -l | tr -d ' ') workflow run(s):"
  printf '%s\n' "$pending" | awk -F'\t' '{ printf "  %s (%s)\n", $1, $2 }'
  sleep "$interval"
done

failed=0
echo "Workflow runs for ${sha} (${event}):"
while IFS=$'\t' read -r name _status conclusion url; do
  case "$conclusion" in
    success | skipped | neutral)
      echo "  PASS  ${name} (${conclusion})"
      ;;
    *)
      echo "  FAIL  ${name} (${conclusion}) ${url}"
      failed=1
      ;;
  esac
done <<< "$runs"

if [ "$failed" -ne 0 ]; then
  echo "At least one workflow did not succeed. After re-running it, re-run this check too."
  exit 1
fi
echo "Every workflow succeeded."
