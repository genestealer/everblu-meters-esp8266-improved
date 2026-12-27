// Who is working on what, so agents sharing this repository keep off each other's files. Claims live in
// <git common dir>/agent-claims: shared by every worktree of the repository and never committed.
//   node scripts/agents/claim.ts                                   list the claims
//   node scripts/agents/claim.ts add <name> "<task>" [files or folders...]
//   node scripts/agents/claim.ts release <name>
//   node scripts/agents/claim.ts hook                              JSON for the sessionStart hook
import { existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { git, isMain } from "./config.ts";

export type Claim = { name: string; task: string; paths: string[]; where: string; at: string };

const dir = () => join(git(process.cwd(), "rev-parse", "--path-format=absolute", "--git-common-dir"), "agent-claims");

export function checkName(name: string | undefined): string {
  if (!name || !/^[a-z0-9][a-z0-9-]{0,30}$/.test(name)) {
    console.error("Name: lower-case letters, digits and dashes, at most 31 characters, e.g. login-form.");
    process.exit(1);
  }
  return name;
}

export function claims(): Claim[] {
  const d = dir();
  if (!existsSync(d)) return [];
  return readdirSync(d)
    .filter((f) => f.endsWith(".json"))
    .map((f) => JSON.parse(readFileSync(join(d, f), "utf8")) as Claim)
    .sort((a, b) => a.at.localeCompare(b.at));
}

const normalise = (p: string): string => {
  const n = p.replace(/\\/g, "/").replace(/^(\.\/)+/, "").replace(/\/+$/, "");
  return process.platform === "win32" ? n.toLowerCase() : n;
};
const covers = (a: string, b: string): boolean => a === "" || a === "." || a === b || b.startsWith(`${a}/`);

/** Pairs of paths where one claim's file or folder contains, or is, the other's. */
export function overlaps(mine: string[], theirs: string[]): string[] {
  const found: string[] = [];
  for (const a of mine) {
    for (const b of theirs) {
      const [x, y] = [normalise(a), normalise(b)];
      if (covers(x, y) || covers(y, x)) found.push(a === b ? a : `${a} ~ ${b}`);
    }
  }
  return found;
}

/** Saves the claim and returns the other claims it overlaps. */
export function addClaim(
  name: string,
  task: string,
  paths: string[],
  where = git(process.cwd(), "rev-parse", "--show-toplevel"),
): { claim: Claim; paths: string[] }[] {
  const clashes = claims()
    .filter((c) => c.name !== name)
    .map((c) => ({ claim: c, paths: overlaps(paths, c.paths) }))
    .filter((c) => c.paths.length);
  mkdirSync(dir(), { recursive: true });
  const claim: Claim = { name, task, paths, where, at: new Date().toISOString() };
  writeFileSync(join(dir(), `${name}.json`), JSON.stringify(claim, null, 2) + "\n");
  return clashes;
}

export function releaseClaim(name: string): void {
  rmSync(join(dir(), `${name}.json`), { force: true });
}

export function describe(list = claims()): string {
  return list
    .map((c) => {
      const hours = (Date.now() - Date.parse(c.at)) / 3_600_000;
      const age = hours < 1 ? `${Math.round(hours * 60)} min ago` : `${Math.round(hours)} h ago${hours > 24 ? " (stale?)" : ""}`;
      const paths = c.paths.length ? ` [${c.paths.join(", ")}]` : "";
      return `- ${c.name}: ${c.task}${paths} in ${c.where}, ${age}`;
    })
    .join("\n");
}

if (isMain(import.meta.url)) {
  const [cmd = "list", name, task, ...paths] = process.argv.slice(2);
  if (cmd === "hook") {
    let out: object = {};
    try {
      const list = claims();
      if (list.length) {
        const context = `Other agents may be working in this repo now (node scripts/agents/claim.ts):\n${describe(list)}\nAvoid their files and areas; if you need one, ask the owner. Claim your own area before editing (see AGENTS.md).`;
        out = { additionalContext: context, hookSpecificOutput: { hookEventName: "SessionStart", additionalContext: context } };
      }
    } catch {
      out = {};
    }
    process.stdout.write(JSON.stringify(out));
  } else if (cmd === "add") {
    if (!task) {
      console.error('Usage: node scripts/agents/claim.ts add <name> "<task>" [files or folders...]');
      process.exit(1);
    }
    const clashes = addClaim(checkName(name), task, paths);
    console.log(`Claimed ${name}. Release it with: node scripts/agents/claim.ts release ${name}`);
    for (const c of clashes) console.log(`Warning: overlaps ${c.claim.name} (${c.claim.task}): ${c.paths.join(", ")}`);
    if (clashes.length) console.log("Don't edit the overlapping files until the owner agrees or that claim is released.");
  } else if (cmd === "release") {
    releaseClaim(checkName(name));
    console.log(`Released ${name}.`);
  } else if (cmd === "list") {
    console.log(describe() || "No claims.");
  } else {
    console.error("Commands: list, add, release, hook");
    process.exit(1);
  }
}
