// A big or long task gets its own git worktree on branch agent/<name>, with its own dev-server ports, so it can't
// touch another agent's files, builds or servers. Settings: parallel-agents.json (see config.ts). Run from any folder
// of the repository.
//   node scripts/agents/worktree.ts new <name> "<task>"   create it: ports, copied secrets, linked folders, setup commands
//   node scripts/agents/worktree.ts finish <name>         rebase on the main branch, run the checks, fast-forward it
//   node scripts/agents/worktree.ts remove <name>         delete the worktree (and its branch once merged)
//   node scripts/agents/worktree.ts list
import { spawnSync } from "node:child_process";
import { cpSync, existsSync, lstatSync, mkdirSync, readFileSync, rmdirSync, rmSync, symlinkSync, unlinkSync, writeFileSync } from "node:fs";
import { basename, delimiter, dirname, join, resolve } from "node:path";
import { addClaim, checkName, describe, releaseClaim } from "./claim.ts";
import { type Command, config, git, isMain, mainBranch, mainFolder } from "./config.ts";

type Tree = { path: string; branch: string };
type Info = { name: string; slot: number; ports: Record<string, number> };

function fail(message: string): never {
  console.error(message);
  process.exit(1);
}

function run(command: Command, cwd: string): boolean {
  const c = typeof command === "string" ? { run: command } : command;
  const env: NodeJS.ProcessEnv = { ...process.env, ...c.env };
  // The shell finds the same node that runs this script, even where node isn't on PATH.
  const pathKey = Object.keys(env).find((k) => k.toLowerCase() === "path") ?? "PATH";
  env[pathKey] = `${dirname(process.execPath)}${delimiter}${env[pathKey] ?? ""}`;
  console.log(`> ${c.run}${c.cwd ? `  (in ${c.cwd})` : ""}`);
  return spawnSync(c.run, { cwd: join(cwd, c.cwd ?? "."), stdio: "inherit", shell: true, env }).status === 0;
}

const label = (command: Command) => (typeof command === "string" ? command : command.run);

if (isMain(import.meta.url)) {
  const main = mainFolder();
  const cfg = config(main);
  const trunk = mainBranch(main, cfg);
  const base = resolve(main, cfg.worktreeRoot ?? join("..", `${basename(main)}-wt`));

  const trees = (): Tree[] =>
    git(main, "worktree", "list", "--porcelain")
      .split(/\r?\n\r?\n/)
      .map((block) => ({
        path: resolve(/^worktree (.+)$/m.exec(block)?.[1] ?? ""),
        branch: /^branch refs\/heads\/(.+)$/m.exec(block)?.[1] ?? "(detached)",
      }));
  const info = (path: string): Info | null => {
    const file = join(path, ".worktree.json");
    return existsSync(file) ? (JSON.parse(readFileSync(file, "utf8")) as Info) : null;
  };
  const find = (name: string): Tree =>
    trees().find((t) => t.branch === `agent/${name}`) ?? fail(`No worktree on branch agent/${name}. See: node scripts/agents/worktree.ts list`);
  const dirty = (path: string) => git(path, "status", "--porcelain");
  const portList = (ports: Record<string, number>) =>
    Object.entries(ports)
      .map(([k, v]) => `${k} :${v}`)
      .join(", ");

  const [cmd = "list", rawName, task] = process.argv.slice(2);

  if (cmd === "list") {
    for (const t of trees()) {
      const ports = info(t.path)?.ports ?? cfg.ports ?? {};
      console.log(`${t.path}  ${t.branch}${Object.keys(ports).length ? `  ${portList(ports)}` : ""}`);
    }
    console.log(`\nClaims:\n${describe() || "none"}`);
  } else if (cmd === "new") {
    const name = checkName(rawName);
    if (!task) fail('Usage: node scripts/agents/worktree.ts new <name> "<task>"');
    const path = join(base, name);
    if (existsSync(path)) fail(`${path} already exists.`);
    if (spawnSync("git", ["check-ignore", "-q", ".worktree.json"], { cwd: main }).status !== 0) {
      fail("Add .worktree.json to .gitignore first (each worktree keeps its ports there).");
    }
    const used = new Set(trees().map((t) => info(t.path)?.slot));
    let slot = 1;
    while (used.has(slot)) slot++;
    const ports = Object.fromEntries(Object.entries(cfg.ports ?? {}).map(([k, v]) => [k, v + 10 * slot]));

    mkdirSync(base, { recursive: true });
    git(main, "worktree", "add", "-b", `agent/${name}`, path, trunk);
    for (const rel of cfg.copy ?? []) {
      if (!existsSync(join(main, rel))) continue;
      mkdirSync(dirname(join(path, rel)), { recursive: true });
      cpSync(join(main, rel), join(path, rel), { recursive: true });
    }
    for (const rel of cfg.link ?? []) {
      if (!existsSync(join(main, rel)) || existsSync(join(path, rel))) continue;
      mkdirSync(dirname(join(path, rel)), { recursive: true });
      symlinkSync(join(main, rel), join(path, rel), process.platform === "win32" ? "junction" : "dir");
    }
    writeFileSync(join(path, ".worktree.json"), JSON.stringify({ name, slot, ports }, null, 2) + "\n");
    addClaim(name, task, [], path);

    for (const command of cfg.setup ?? []) {
      if (!run(command, path)) fail(`Setup failed in ${path}: ${label(command)}. Fix it there, or: node scripts/agents/worktree.ts remove ${name}`);
    }
    console.log(`\nReady: ${path} on branch agent/${name}`);
    if (Object.keys(ports).length) console.log(`Dev ports there: ${portList(ports)}`);
    console.log(`Open it in its own window: code -n "${path}"`);
  } else if (cmd === "finish") {
    const name = checkName(rawName);
    const tree = find(name);
    const changes = dirty(tree.path);
    if (changes) fail(`Commit or remove these first (in ${tree.path}):\n${changes}`);
    if (git(main, "rev-parse", "--abbrev-ref", "HEAD") !== trunk) fail(`${main} isn't on ${trunk}.`);
    if (spawnSync("git", ["rebase", trunk], { cwd: tree.path, stdio: "inherit" }).status !== 0) {
      fail(`The rebase stopped on conflicts. In ${tree.path}: fix them (git status), git add the files, git rebase --continue, then run finish again.`);
    }
    for (const command of cfg.check ?? []) {
      if (!run(command, tree.path)) fail(`Check failed in ${tree.path}: ${label(command)}. Fix it there and run finish again.`);
    }
    if (spawnSync("git", ["merge", "--ff-only", `agent/${name}`], { cwd: main, stdio: "inherit" }).status !== 0) {
      fail(`${trunk} couldn't fast-forward: someone committed meanwhile, or uncommitted changes in the main folder touch the same files. Run finish again.`);
    }
    console.log(`\n${trunk} now includes agent/${name}. Deploy from ${main} if needed, then: node scripts/agents/worktree.ts remove ${name}`);
  } else if (cmd === "remove") {
    const name = checkName(rawName);
    const tree = find(name);
    if (tree.path === resolve(main)) fail("That's the main folder.");
    const changes = dirty(tree.path);
    if (changes) fail(`Not removing: ${tree.path} has uncommitted changes:\n${changes}`);
    // Unlink linked folders first, so nothing can delete the real ones through the link.
    for (const rel of cfg.link ?? []) {
      const link = join(tree.path, rel);
      let isLink = false;
      try {
        isLink = lstatSync(link).isSymbolicLink();
      } catch {
        continue;
      }
      if (!isLink) continue;
      try {
        unlinkSync(link);
      } catch {
        rmdirSync(link);
      }
      if (existsSync(link)) fail(`${link} is still there; remove the link by hand (it points to ${join(main, rel)}).`);
    }
    git(main, "worktree", "remove", tree.path);
    // git can leave empty folders behind (node_modules and the like).
    if (existsSync(tree.path)) rmSync(tree.path, { recursive: true, force: true });
    const merged = git(main, "branch", "--merged", trunk, "--list", `agent/${name}`);
    if (merged) git(main, "branch", "-d", `agent/${name}`);
    releaseClaim(name);
    console.log(`Removed ${tree.path}.${merged ? ` Deleted the merged branch agent/${name}.` : ` Kept branch agent/${name}: it isn't merged into ${trunk}.`}`);
  } else {
    fail("Commands: list, new, finish, remove");
  }
}
