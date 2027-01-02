---
name: review-pr
description: Review a pull request locally with an independent review agent instead of requesting a Copilot review on GitHub. Use when the user asks to review a PR, review PR #N, check a PR before merging or get a second opinion on a branch.
---

# Review a PR locally

**Origin:** written for this repository on 2026-12-26. Copilot reviews on GitHub use a separate budget, so this replaces them. The review method is [code-review-and-quality](../code-review-and-quality/SKILL.md); this skill adds independence (a fresh agent that never saw the code being written) and this repo's checks. On 2027-01-01 three ideas from Anthropic's `code-review` and `pr-review-toolkit` plugins ([anthropics/claude-plugins-official](https://github.com/anthropics/claude-plugins-official), Apache-2.0) were added in our own words: a fresh agent confirms each finding, a history check and a silent-failure check. The same day, after Copilot on GitHub found two bugs in #283 that the local review missed (an intermittent miss before a safeguard and a Unity assertion that truncated MHz to an integer), the review also got the agent type, the intermittent-miss and assertion checks, mutations of new tests and a comparison with GitHub's comments.

The main agent never reviews the PR itself. It starts a review agent, then checks what comes back.

## 1. Collect the PR facts

```powershell
gh pr view N -R genestealer/everblu-meters-esp8266-improved --json number,title,body,baseRefName,headRefName,headRefOid
```

Note the base branch, the head SHA and the main checkout path. Run `git status --short` in the main checkout and keep the output: step 3 compares it after the review. For a follow-up review, also note the head SHA the last review covered. Also note the local tool paths (PlatformIO, GCC and the Python environment that has pytest and esphome) from the "Local environment" section of `private-notes/project-notes.md`, if it exists. Nothing else from the conversation or the notes goes to the review agent.

## 2. Start the review agent

Call the subagent tool with the `general-purpose` agent type and the prompt below, filled in. Read-only types such as `explore` and `code-review` cannot create a worktree or run tests, and a review without its test runs is incomplete. Pass nothing about who wrote the change or why it is believed correct. If the author was this model, consider choosing a different model for the review agent.

Always use this template, including for commits pushed after an earlier review (diff only the new commits). Never write a shorter prompt of your own.

**Large PRs:** one agent spread over a big diff skims. On the 9,400-line v3.6.0 release diff, one agent found one of Copilot's five code bugs; five area agents in parallel found four of the five, all five of its doc errors and several real bugs Copilot missed. If the diff is over about 800 changed lines or 30 files, start one review agent per area, in parallel, each with its own worktree name (`review-pr<N>-a1` and so on). Add a line to the prompt: "Your area: <files>. Read other files only for context. Report findings in your area only." Suggested areas:

1. `ESPHOME/components/everblu_meter/` and `src/adapters/` ESPHome code, including every `#ifdef USE_API` and non-API path.
2. `src/services/meter_reader.*`, `schedule_manager.*` and `meter_clock.*`: every state flag through stop, cancel, failure, retry and reboot.
3. `src/services/frequency_manager.*`, `storage_abstraction.*` and `src/core/`: storage keys and order, ESP8266 and ESP32.
4. `src/main.cpp` and `src/adapters/` MQTT code.
5. Docs: README files, `docs/`, `ESPHOME/docs/`, `include/private.example.h`, `CHANGELOG.md` and `release_notes/`. Check every behaviour claim against the code.

Merge the reports, dropping duplicates, before step 3.

````text
Review pull request #<N> in genestealer/everblu-meters-esp8266-improved.
Base: <base branch>. Head: <head SHA>. Title: <title>.
<Follow-up review only: "Review only the commits after <last reviewed SHA>.">
PR description:
<body>

You are a reviewer. Do not edit the PR's files, commit, push, comment on GitHub or merge.
Do not open private-notes/, chat transcripts, other PRs' reviews or this PR's reviews and comments on GitHub, even though AGENTS.md says to read the notes: they record earlier review results and would bias this review.

Setup
1. From the main checkout at <path>, run: git fetch origin; git worktree add --detach "$env:TEMP\review-pr<N>" <head SHA>
2. In that worktree confirm `git status --short` is empty and `git rev-parse HEAD` is <head SHA>.
3. Diff against the merge base: git diff --stat origin/<base>...<head SHA>, then read the diff by area. Follow-up review: git diff <last reviewed SHA> <head SHA> instead, then read the changed files in full. Large diffs: src/ and ESPHOME/components/ first, then tests, then docs, CHANGELOG.md and release_notes/.
4. To build firmware, copy include/private.example.h to include/private.h in the worktree (it is git-ignored).
5. Run commands in a terminal of your own. Other review agents may be running at the same time; never answer a prompt you did not cause.
6. Change files only inside your worktree, never in the main checkout. In PowerShell, [IO.File] and other .NET methods resolve a relative path against the process directory, which may be the main checkout, not against Set-Location. Pass absolute paths inside the worktree. If you change a file outside it by mistake, restore it and say so in the report.

Method
Follow .github/skills/code-review-and-quality/SKILL.md and AGENTS.md. Review every changed file, docs included. Ignore web-only items (N+1 queries, pagination, npm).

Repo checks (do all of them)
1. Claims: every statement about behaviour in docs, README files, CHANGELOG.md, release_notes/ and the PR description must match the code at the head. Check each against the source and report mismatches.
2. Both builds: code in src/ runs in the MQTT firmware (src/main.cpp) and in the ESPHome component. Check each #ifdef path that the change touches (USE_API and without it, USE_ESPHOME, ESP8266 and ESP32).
3. ESP8266: no std:: threading; watch RAM. ESPHome preferences on ESP8266 get flash slots in first-use order, so a change to which keys are read, or in what order, can move saved values.
4. State: for every flag, counter or state the change adds or alters, find every place that sets, clears and reads it, including stop, cancel, failure, retry, timeout and reboot. Radio reads fail at random, so also trace a run where one read misses once, especially the read just before a safeguard or fallback, not only runs where every read passes or every read fails.
5. ESPHOME-release/ is generated from ESPHOME/components/everblu_meter/ and src/. Flag any change made only there.
6. Added text: UK English, no em dashes, no Oxford commas.
7. Silent failures: for every error path the change adds or alters (no reply, bad CRC or length, timeout, SPI or storage failure, MQTT publish, parse error), check that the failure is logged and reaches the user (the ESPHome status or Last Error sensor, the MQTT status topic). Report a fallback that hides it: a default or stale value published as a fresh reading, a function that returns success after a failure, an ignored return value or a retry with no limit.
8. History: for the conditions, guards, timeouts and constants the change deletes or rewrites in src/ and ESPHOME/components/, run git log -L <start>,<end>:<file> origin/<base> and read the commits that added them, with their CHANGELOG.md entries and linked issues. Report a change that removes a fix for a reported bug or a workaround without saying why.
9. Tests: every new or changed assertion must be able to fail. Unity's plain TEST_ASSERT_EQUAL, TEST_ASSERT_GREATER_* and TEST_ASSERT_LESS_* macros (without a _FLOAT or _DOUBLE suffix) compare as integers, so float values such as MHz are truncated (433.82 and 433.79 both become 433). Floats need TEST_ASSERT_FLOAT_WITHIN, a _FLOAT macro or TEST_ASSERT_TRUE(a >= b).

Evidence
- Run the host tests for the areas changed, for example `pio test -e native -f test_native_meter_reader`. Tool paths: <PlatformIO, GCC and Python (pytest, esphome) paths, or "on PATH">.
- For up to five conditions the change adds, invert one, run the relevant suite, then restore with `git checkout -- <file>`. A mutation that stays green is a finding.
- For up to five new tests, break the behaviour the test's name says it checks (for example, reverse the direction it compares), run it, then restore. A test that still passes is a finding.
- Some tools rewrite files (markdownlint-fix, ruff --fix, clang-format -i, the release prepare script). After running one, restore with `git checkout -- .` in the worktree and confirm `git status --short` is empty. The git-guard hook asks before `git checkout -- .`; that prompt is caused by you, so wait for the answer.
- Save each run's output to "$env:TEMP\review-pr<N>-<name>.txt" and quote its summary line. Never report a run whose log you did not read.

Report
1. Verdict: approve, or request changes.
2. Findings, most important first. Each has a severity (Critical, Required, Optional, Nit, FYI), a file and line at the head, what is wrong, the evidence (a code quote or test output) and a suggested fix. Say whether it was introduced by this PR or already existed.
3. Claims checked and found correct, in one line each.
4. Commands run, with their log paths.
5. Confirm you read and followed .github/skills/code-review-and-quality/SKILL.md, and list which of its steps you applied.
Zero findings is a valid result. Do not invent one.

Finally remove the worktree: git worktree remove "$env:TEMP\review-pr<N>" (without --force: git-ignored files such as include/private.h and .pio do not stop it). If it refuses because of changes, restore them with git checkout -- . first. If it fails with "Filename too long" or "Permission denied", delete the folder with cmd /c "rd /s /q \\?\<full path>", clear the read-only attribute on .git\worktrees\review-pr<N> in the main checkout, delete that folder and run git worktree prune.
````

## 3. Check the report before showing it

The review agent can be wrong, and an agent has reported tests as passed that never ran. For each finding:

1. For every Critical, Required or Optional finding, start a fresh verification agent with the template below, one per finding, in parallel. It gets only that finding, not the verdict or the other findings, so it judges the claim from the code. Drop a finding it refutes with a code quote. Check Nit and FYI findings yourself.
2. For each finding still left, open the cited file and line at the head SHA and confirm the problem is real. Drop what you cannot confirm. Say how many findings were dropped, and how many of those a verification agent refuted.
3. Read the PR's reviews and inline comments on GitHub: `gh pr view N -R genestealer/everblu-meters-esp8266-improved --json reviews` and `gh api repos/genestealer/everblu-meters-esp8266-improved/pulls/N/comments`. Copilot still reviews some PRs there. Check each point the local review did not raise in the same way as items 1 and 2, and keep the confirmed ones as a separate "found on GitHub only" list.
4. For each test or mutation result, open its log file. Drop results without a log.
5. Confirm the worktrees were removed (`git worktree list`). Leftover `.git/worktrees/<name>` folders are usually read-only rather than locked: clear the attribute, delete them and run `git worktree prune`.
6. Run `git status --short` in the main checkout and compare it with the output from section 1. A review agent once wrote a mutation into the main checkout through a relative path. If anything changed, find out what and tell the user before doing anything else.
7. If the report does not confirm it followed `code-review-and-quality` (report item 5), or lists no steps, run the review again.

Verification agent prompt (fill in; never shorten):

````text
Check one finding from a review of pull request #<N> in genestealer/everblu-meters-esp8266-improved.
Base: <base branch>. Head: <head SHA>. Title: <title>.
PR description:
<body>

Finding (<severity>) at <file>:<line>: <what is wrong>
Evidence given: <code quote or test output>

You are checking one claim, not reviewing the PR. Do not edit files, create worktrees, run builds, commit or comment on GitHub. Do not open private-notes/ or chat transcripts.
From the main checkout at <path>, read the code at the head with git show <head SHA>:<file> and git grep -n <pattern> <head SHA>. Follow callers, callees and #ifdef paths as far as you need. Compare with git show origin/<base>:<file> to see whether this PR introduced it.
Reply with:
1. Confirmed, refuted or unsure.
2. Introduced by this PR, or already there.
3. One or two sentences of reasoning, with the file, line and quoted code that settle it.
Say refuted only when you can quote code that shows the finding is wrong.
````

## 4. Report to the user

Lead with the verdict and the next action. Then the confirmed findings by severity, with file links, and the "found on GitHub only" list. Post nothing to GitHub unless asked.
