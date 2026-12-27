// Shared helpers for the parallel-agents scripts. Project settings live in parallel-agents.json at the repository root:
//   mainBranch    branch that worktrees merge into and deploys come from (default: main, else master)
//   worktreeRoot  where worktrees go, relative to the main folder (default: ../<folder>-wt)
//   ports         base dev-server ports, e.g. { "web": 5173 }; worktree n gets base + 10n, saved in its .worktree.json
//   copy          git-ignored files copied into each new worktree (secrets such as .env)
//   link          git-ignored large folders linked (never copied) into each new worktree
//   setup         commands run in a new worktree (install, build, local database)
//   check         commands `worktree.ts finish` runs before merging (typecheck, tests)
// A command is a string run by the shell, or { "run": "...", "cwd": "sub/folder", "env": { "KEY": "value" } }.
import { execFileSync } from "node:child_process";
import { existsSync, readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

export type Command = string | { run: string; cwd?: string; env?: Record<string, string> };
export type Config = {
  mainBranch?: string;
  worktreeRoot?: string;
  ports?: Record<string, number>;
  copy?: string[];
  link?: string[];
  setup?: Command[];
  check?: Command[];
};

export const git = (cwd: string, ...args: string[]): string => execFileSync("git", args, { cwd, encoding: "utf8" }).trim();

/** The main folder (the one holding .git), whichever worktree or subfolder this runs from. */
export function mainFolder(cwd = process.cwd()): string {
  return dirname(git(cwd, "rev-parse", "--path-format=absolute", "--git-common-dir"));
}

export function config(root: string): Config {
  const file = join(root, "parallel-agents.json");
  return existsSync(file) ? (JSON.parse(readFileSync(file, "utf8")) as Config) : {};
}

export function mainBranch(root: string, cfg = config(root)): string {
  if (cfg.mainBranch) return cfg.mainBranch;
  for (const branch of ["main", "master"]) {
    try {
      execFileSync("git", ["rev-parse", "--verify", "--quiet", `refs/heads/${branch}`], { cwd: root, stdio: "ignore" });
      return branch;
    } catch {
      // try the next name
    }
  }
  return git(root, "rev-parse", "--abbrev-ref", "HEAD");
}

/** True when the file at `url` is the script node was started with (import.meta.main needs Node 24.2+). */
export function isMain(url: string): boolean {
  return !!process.argv[1] && resolve(process.argv[1]) === fileURLToPath(url);
}
