// preToolUse hook: asks the owner before an agent runs a git command that could take in or throw away another
// session's uncommitted work. Reads the Copilot payload (toolArgs) and the VS Code one (tool_input). Prints {} to let
// everything else through, and never exits non-zero, because the harness denies the tool call when a preToolUse hook fails.
import { readFileSync } from "node:fs";
import { isMain } from "./config.ts";

const WHOLE_TREE = new Set([".", ":/", "*", ":/*"]);

function shortFlags(args: string[], letters: string): boolean {
  return args.some((a) => /^-[a-zA-Z]+$/.test(a) && [...letters].some((l) => a.includes(l)));
}

export function risk(sub: string, args: string[]): string | null {
  const has = (...flags: string[]) => args.some((a) => flags.includes(a));
  const wholeTree = args.some((a) => WHOLE_TREE.has(a));
  switch (sub) {
    case "add":
      if (has("--all", "--update") || shortFlags(args, "Au") || wholeTree)
        return "stages every change in the tree, including other sessions' work. Stage only your own files.";
      break;
    case "commit":
      if (has("--all") || shortFlags(args, "a"))
        return "commits every tracked change, including other sessions' work. Stage your own files and commit those.";
      break;
    case "reset":
      if (has("--hard", "--merge", "--keep")) return "discards uncommitted changes, which may be another session's work.";
      break;
    case "checkout":
      if (has("--force") || shortFlags(args, "f") || wholeTree) return "overwrites uncommitted changes, which may be another session's work.";
      break;
    case "switch":
      if (has("--force", "--discard-changes") || shortFlags(args, "f"))
        return "discards uncommitted changes, which may be another session's work.";
      break;
    case "restore":
      if (wholeTree) return "restores the whole tree, discarding uncommitted changes that may be another session's work.";
      break;
    case "clean":
      if (!has("--dry-run") && !shortFlags(args, "n")) return "deletes untracked files, which may be another session's new files.";
      break;
    case "stash":
      if (!["list", "show"].includes(args[0] ?? "")) return "moves or drops uncommitted changes, which may be another session's work.";
      break;
    case "push":
      return "publishes commits to a shared remote.";
    case "worktree":
      if (args[0] === "remove" && (has("--force") || shortFlags(args, "f")))
        return "force-removes a worktree, losing its uncommitted work. Use node scripts/agents/worktree.ts remove <name>.";
      break;
    case "branch":
      if (shortFlags(args, "D") || ((has("--delete") || shortFlags(args, "d")) && (has("--force") || shortFlags(args, "f"))))
        return "deletes a branch even if it isn't merged.";
      break;
  }
  return null;
}

// Global options that take a separate value, e.g. git -c user.name="X" commit.
const GLOBAL_WITH_VALUE = new Set(["-c", "-C", "--git-dir", "--work-tree", "--namespace", "--exec-path"]);

export function check(command: string): string | null {
  for (const segment of command.split(/;|&&|\|\||\||\r?\n/)) {
    const tokens = segment.match(/(?:[^\s"']+|"[^"]*"|'[^']*')+/g) ?? [];
    const g = tokens.findIndex((t) => /^(?:&\s*)?(?:.*[\\/])?git(?:\.exe)?$/i.test(t.replace(/["']/g, "")));
    if (g < 0) continue;
    let i = g + 1;
    while (i < tokens.length && tokens[i].startsWith("-")) i += GLOBAL_WITH_VALUE.has(tokens[i]) ? 2 : 1;
    const sub = tokens[i];
    if (!sub) continue;
    const reason = risk(sub, tokens.slice(i + 1).map((t) => t.replace(/^["']|["']$/g, "")));
    if (reason) return `git ${sub}: ${reason}`;
  }
  return null;
}

export function decide(payload: string, env: NodeJS.ProcessEnv = process.env): object {
  // Copilot cloud agent jobs run alone in a throwaway sandbox, and there "ask" counts as "deny".
  if (env.COPILOT_AGENT_PROMPT !== undefined) return {};
  try {
    const event = JSON.parse(payload);
    let args = event.toolArgs ?? event.tool_input;
    if (typeof args === "string") args = JSON.parse(args);
    const command = args?.command;
    const reason = typeof command === "string" ? check(command) : null;
    if (!reason) return {};
    const message = `git-guard (AGENTS.md): ${reason}`;
    return {
      permissionDecision: "ask",
      permissionDecisionReason: message,
      hookSpecificOutput: { hookEventName: "PreToolUse", permissionDecision: "ask", permissionDecisionReason: message },
    };
  } catch {
    return {};
  }
}

if (isMain(import.meta.url)) {
  let input = "";
  try {
    input = readFileSync(0, "utf8");
  } catch {
    // no payload: let it through
  }
  process.stdout.write(JSON.stringify(decide(input)));
}
