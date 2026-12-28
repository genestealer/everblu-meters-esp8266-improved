// Run: node --test scripts/agents/git-guard.test.ts
import assert from "node:assert/strict";
import { test } from "node:test";
import { check, decide } from "./git-guard.ts";

const payload = (command: string) => JSON.stringify({ toolArgs: { command } });

test("force branch deletes ask, in any flag form", () => {
  for (const command of ["git branch -D x", "git branch -df x", "git branch -fd x", "git branch -d -f x", "git branch --delete --force x"]) {
    assert.match(check(command) ?? "", /deletes a branch/, command);
  }
});

test("safe branch commands pass", () => {
  for (const command of ["git branch -d x", "git branch -f x HEAD", "git branch --list", "git branch -vv"]) {
    assert.equal(check(command), null, command);
  }
});

test("asks locally and steps aside in a Copilot cloud agent job", () => {
  assert.equal((decide(payload("git add -A"), {}) as { permissionDecision?: string }).permissionDecision, "ask");
  assert.deepEqual(decide(payload("git add -A"), { COPILOT_AGENT_PROMPT: "fix the bug" }), {});
});
