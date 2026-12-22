# whetc — Design (a DSA practice platform; core in C)

Status: DRAFT, awaiting approval. Date: 2026-12-22.

## Intent and why

A self-hostable, LeetCode-style practice platform whose core is written in C.
Primary user: the author, who wants to practice DSA consistently ("preserving my
sanity") and has had trouble staying motivated. Secondary users: a group of
friends on the author's own Linux server. Longer term: pilot in the author's
college, then other colleges.

Why build it: existing tools are paywalled (the good ones), single-language,
or don't teach *why* a structure is built the way it is. This one is
language-agnostic for solving, C-first for teaching, self-hosted, and
motivation-aware (spaced repetition, streaks, heatmap; no nagging).

## Goals

- Solve problems in **any language** with a stdin/stdout judge; Haskell and others
  are config, not code.
- Teaching content in C: every problem has a C reference solution plus a
  "why this way / what the code does" write-up.
- Spaced repetition decides what to practice today.
- Terminal-themed, themeable (tokyonight first; anime/custom themes via config).
- Visible debugging: a failed test can be re-run under a debugger/sanitizer with
  raw terminal output shown; gdb/lldb/pdb setup notes ship as content.
- Architecture that scales from one laptop to a class: server, evaluators,
  clients, with a job queue between them.
- Formal verification (Frama-C/ACSL) of the project's own C reference solutions,
  as an experiment in whether verification is mature enough to be useful.
- A public static site (Hugo, GitHub Pages) that shows people why it helps.

## Non-goals (for v0.1)

Accounts, web UI, mobile apps, Kubernetes/Helm, WASM execution, VS Code
extension, AI coach, tree-sitter hardcoding analysis, multi-node evaluators,
Windows or macOS *server* builds.

## Anti-goals

- A platform that is architecturally impressive but not fun to open daily.
- Dependencies that make "clone and `make`" fail. Allowed: libc, SQLite, a C compiler.
- Pretending static analysis proves cheating, or that formal verification replaces tests.
- A live remote shell on the server (security).

## Constraints

- Core and server in **C**. Server builds for **Linux only**, x86_64 and arm64
  (Raspberry Pi homelab is a supported target). The local bundle and TUI run on
  Linux and macOS. **Windows:** no native build and no desktop GUI (code signing
  and installers are out of scope); Windows users use the web UI (PWA) or WSL for
  the TUI. A native Windows TUI (ConPTY + VT sequences, as Neovim does) can be
  revisited later.
- **Core languages** (officially supported, tested in CI): C, C++, Java, Python,
  Haskell, Rust, JavaScript and TypeScript (Node). Assembly (x86-64, ARM64, MIPS)
  is a teaching track, not a judged "language" in v0.1. Any other language is a
  config entry.
- Judge contract is stdin/stdout (Codeforces/Kattis style). Function-signature
  stubs (LeetCode style) are a later generator layered on top, not a rewrite.
- Untrusted-code isolation (namespaces/cgroups/seccomp) is Linux-only and is
  *not* v0.1 work: v0.1 runs trusted, your own code, on your own machine.
- Problem statements must not be copied from copyrighted sources (e.g. LeetCode).
  Write original problems; link to others. Check licences (CSES, Kattis, AoC,
  Project Euler) before reusing anything.

## Approaches considered

Execution model:
- **A. Native stdin/stdout subprocess judge** — chosen. Small, debuggable, any
  language via a few lines of config; compilers/sanitizers/debuggers work normally.
- B. LeetCode-style signatures with per-language harnesses — more pleasant to
  solve but a harness per problem per language; deferred as a generator over A.
- C. WASM/WASI runtime — sandboxed and runs in browser/iOS, but needs a WASM
  toolchain per language and debugging is poor. Deferred; slots in as a second
  execution backend because the contract is identical.

Deployment:
- **Rootless Podman + compose/Quadlet** first; Kubernetes/Helm only when a real
  multi-node need appears. Server stateless and evaluators pull-based so that
  move is cheap.

Repo layout:
- **Monorepo** — chosen (one maintainer, shared formats, atomic cross-cutting
  commits). `problems/` may split out later if outside contributors or licensing demand it.

Debugging:
- Local client: bundled debugger access via **DAP** (gdb on Linux, lldb on macOS).
  Server: post-mortem only (sanitizer/trace output), no live shell.

## Architecture

```
 Clients (TUI → web → mobile → VS Code)
        │  HTTP/JSON API (same API for local bundle and server)
        ▼
 Server (C): problems, submissions, results, SRS, heatmap data
        │  job queue (SQLite-backed in v0.x)
        ▼
 Evaluators (C): pull a job, compile/launch the solution, feed tests,
                 enforce limits, report verdict + output
```

- Submit enqueues and returns immediately; evaluators pull at their own pace;
  queue is bounded; per-user rate limits; every job has a timeout. This is the
  fix for "college judge crashed at the deadline".
- **Local bundle** (Linux/macOS): server + one evaluator in one process, loopback,
  no auth. **Server install** (Linux): accounts, separate evaluator processes.
  Same API, so mobile apps just take a server URL; reach a home machine through
  Tailscale or a tunnel (we do not build a reverse proxy).
- v0.1 does the judge as a library behind this job interface, run in-process.

## Problem format

```
problems/<slug>/
  meta.toml        id, title, difficulty, tags, time/mem limits, source/licence
  statement.md
  tests/NN.in NN.out   (some marked hidden)
  ref/solution.c       reference solution, ACSL-annotated where verified
  why.md               why it is built this way, what the code does
```

Languages are declared in `languages.toml`: compile command, run command, file
extension, optional debug command. Adding Haskell/Python/Rust is a config entry.

## Roadmap

- **v0.1 — local prototype (this spec):** `whetc` binary: problem loader, native
  judge, C + Python solving, SQLite storage, SM-2 spaced repetition, `whetc today`,
  terminal heatmap + streak, good-looking themed TUI (tokyonight + theme file),
  debug-on-failure (ASan output shown; gdb/lldb/pdb notes), ~8–10 original
  problems with C references and `why.md`, Frama-C proof of 2 reference
  solutions run in CI, Hugo site skeleton + landing page, zsh/bash completions
  for `whetc`. (Nothing is migrated from the old repo.)
- v0.2 — server/evaluator split, queue, web UI, accounts, Podman compose; Linux.
- v0.3 — mobile client + tunnel docs; pilot with friends; install script on the site.
- v0.4 — Frama-C "prove it" track; tree-sitter pattern flagging; hidden/generated tests.
- v0.5+ — Helm/autoscaling, VS Code extension (via DAP), AI coach for hard
  problems, college pilot, WASM backend, function-signature stub generator.

## Decisions made by the author

C core; Linux-only server; stdin/stdout judge first; WASM later; coding happens
on laptop/browser (mobile is for review/scheduling); monorepo; Hugo for the
site; Frama-C for reference solutions, tests remain the judge; bundled debugger
for local client only; roadmap items (VS Code, k8s) are not v1.

## Calls made by the designer (reject any)

- TUI: hand-rolled ANSI truecolor + termios, not ncurses, so themes get full colour.
- Storage: SQLite (only third-party dependency in v0.1).
- SRS algorithm: SM-2 in v0.1 (simple); FSRS later.
- No reminders or push notifications (author decision: Anki-style, the app waits).
- Shell completions (zsh and bash) for `whetc` subcommands, problem slugs and
  language names ship in v0.1; fish later.
- Theme format: a single TOML file; tokyonight shipped, anime themes as community files.
- Build: plain Makefile, `cc`, no CMake.

## Additional calls made by the designer after builder review (reject any)

- **Repo:** a brand-new repo (public). The current `DSA-in-C` repo is ignored
  and nothing from it is migrated; the author may delete it. Work starts in the
  new repo in the next session; roadmap items become GitHub issues there.
- **Licence (decided by author): MIT for all code**, chosen for easy college
  adoption (accepting that someone could host a closed-source fork). Problems and
  write-ups: designer's recommendation is **CC BY-SA 4.0** (separate from the code
  licence; author to confirm or pick another).
- **No push notifications.** Anki-style: the app waits for the user; `whetc today`
  and the TUI home screen show what is due. Optional local-only reminders and
  Android notifications are a someday item, not planned.
- **Install:** the website offers a one-line install for each platform
  (`curl ... | sh` for Linux/macOS on x86_64 and arm64, with versioned GitHub
  release binaries, published checksums and a short readable script). Windows: no
  native build for now; its line points to the web UI or WSL. A native Windows build
  comes later.
- **Background images/sixel/kitty graphics:** accepted by the author as a later
  theme feature.
- **Shared scheduler:** the SM-2 scheduler is a small pure C library with shared
  test vectors. The TUI links it natively; the web UI/PWA uses the same library
  compiled to WASM; mobile calls it through FFI or the same WASM. This avoids
  separate scheduler rewrites drifting apart. Sync stays easy because the review
  log is append-only.
- **TUI (decided by author):** full-screen interactive TUI launched by typing the
  binary name; the same binary has CLI subcommands (`stats`, `today`, `problems`,
  `schedule`, `solve`...). Terminal handling is hand-rolled (termios + ANSI
  truecolor with 256-colour fallback), not ncurses. Discoverability is required:
  `?` shows all keys, a which-key style hint bar shows next keys (like LazyVim),
  and there is a command palette. Themes set colours; an option keeps the
  terminal's own background (transparency). Background *images* are only possible
  via terminal graphics protocols (kitty/sixel) or the web UI; deferred.
- **SRS lives on the client, Anki-style:** scheduling is a deterministic function
  over an append-only review log. Clients keep their own log and sync the log
  (merge by timestamp) with the server, which uses it for heatmaps and backups.
- **v0.1 done means:** from a fresh clone, `make` builds `whetc`; the author can
  list problems, solve one in C and one in Python, see pass/fail/timeout/crash
  verdicts, see a failing test re-run under AddressSanitizer with the output
  shown, see `whetc today` pick reviews via SM-2, and see the heatmap/streak.
- **Frama-C is required in v0.1 (author decision, 2026-12-22):** proofs of the app's own pure code run in CI. Start with a short toolchain spike (opam + Alt-Ergo/Z3 on Linux). Author decided it also applies to *the
  platform's own C code*, not only reference solutions. Verify only pure modules
  (SM-2 scheduler, review-log merge, ring-buffer/job queue logic, output comparison, streak counting); anything doing I/O stays tested conventionally. Candidate
  reference proofs: binary search and an array routine, not pointer-heavy lists.

## Content structure (author's input, designer's shaping)

- **Learn:** onboarding plus a short per-language "course" (primer) for each core
  language: toolchain setup, I/O idioms, how to run and debug.
- **Practice:** the problem bank, sortable by difficulty, tag and language.
- **Specials:** language-specific sets (e.g. 99 Haskell problems) that appear only
  for relevant languages. Where we can't redistribute the statements, store a link
  and ship our own checkers (`source = "link-only"` in `meta.toml`).
- **Assembly track:** small MIPS/ARM64/x86-64 exercises (run under QEMU user-mode
  or a tiny emulator) and an **asm viewer for C** (compile with `-g -S`, map source
  lines to instructions). Not v0.1; asm viewer is a v0.2 candidate.
- **Problem kits:** per-language helper libraries that parse standard input
  formats into Graph/Tree/List structures, so users solve the algorithm instead of
  re-designing the data structure in each language. Kits for C and Python first.
- **Stress testing:** `whetc stress` runs a generator, a brute-force solution and the
  user's solution until they disagree, then shrinks the input. v0.2.
- **Codeforces helper (no AI help in this mode):** import samples via the
  Competitive Companion browser extension (it posts to a local port), run tests
  locally, and open the Codeforces submit page. We do not automate submission
  (scraping/captcha/terms). v0.3+.
- TypeScript: the TypeScript compiler API and tree-sitter are both available for
  later pattern analysis.
- **Problems:** the designer writes 8–10 original problems (arrays, strings,
  hashing, stacks/queues, linked list, binary search, sorting, trees, graph BFS),
  each with tests, a C reference and `why.md`. The author reviews them.
- **Platforms:** Linux x86_64 and Apple Silicon macOS; Python 3.12+; lldb on
  macOS, gdb on Linux. macOS memory limits are best-effort in v0.1 (trusted code).
- **Visible debugging in v0.1:** re-run the failing test with sanitizers and show
  the output, plus gdb/lldb/pdb setup notes. DAP integration is deferred to v0.5.
- **Name:** `whetc` (author's choice; free on GitHub as of 2026-12-22). Binary
  and repo name. MIT for code; problem-content licence (CC BY-SA 4.0
  recommended) to be confirmed before any public release.

## Decisions added 2026-12-22 (second pass)

- TOML: vendor `cktan/tomlc17` (MIT) instead of writing a parser. SQLite is vendored too (copied in, pinned, updated by hand).
- SRS: SM-2 with integer math in v0.1; FSRS in v0.2 as a `scheduler` setting with default weights (no C implementation exists; port the formulas and check against py-fsrs/rs-fsrs vectors).
- Types: named struct tags with PascalCase typedefs (`Problem`, `Sm2State`), no `_t` suffix.
- TUI animations are in v0.1 (spinner, verdict fade, AC burst, heatmap fade-in, transitions), switchable off.
- Race-condition tests are required wherever processes share state (SQLite, work dirs, signals).
- Documentation is a deliverable: header comments enforced by `make docs-check`, ARCHITECTURE, CONTRIBUTING, ADRs, man page, site docs.
- Later (issues, not v0.1): problem authoring interface and question bank (topic tags, language-specific sets, college track), Frama-C "learn formal verification" track, native Windows.
- Hugo site uses a custom theme (neon accents on dark, bun.sh-like but college-professional).
- Every plan task becomes a GitHub issue under milestone v0.1.0.

## Open questions

- Problem-content licence (see above).
- Scope (confirmed by author): v0.1 proves C and Python end to end; the other
  core languages follow as config + CI jobs.

Status: APPROVED by the author on 2026-12-22 as a low-fidelity baseline; may be
revised before implementation starts.

## Left to the builder

Directory layout inside `core/`, test framework for the C core, exact TOML
subset parser, SM-2 parameters, Hugo theme choice, CI configuration.
