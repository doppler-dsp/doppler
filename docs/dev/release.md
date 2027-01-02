---
description: "Versioning, tagging, and publishing"
---

# Release Checklist

Step-by-step process for cutting a doppler release.
Run these steps in order — each one is a gate for the next.

______________________________________________________________________

## 1. Confirm `main` is green and the tree is clean

`main`'s required CI already ran the full suite (`test-all`'s equivalent)
plus the docs build on every commit that landed there — step 5's PR merge
is the real correctness gate (see the callout below), and step 7's
`verify-ci` explicitly does **not** re-test, only confirms. Re-running
`make test-all` / `make docs` locally here just repeats work CI
already did on the exact same tree; skip it unless you have a specific
reason to distrust CI (a suspected environment-specific flake, or extra
confidence before an unusually disruptive release).

```sh
git status                    # nothing uncommitted
git checkout main && git pull  # sync to the latest green main
gh pr checks <last-merged-pr>  # spot-check CI was actually green, if in doubt
```

> [!TIP]
> **The release is the bump-only fast path.**
>
> A release PR skips the matrix only when everything else has already
> landed through its own PR. How changes are shaped and merged so that
> holds: [How We Work](workflow.md#6-release-the-bump-only-fast-path).

______________________________________________________________________

## 2. Check examples

If any gallery example scripts in `src/doppler/examples/` changed since the
last release, regenerate the plots:

```sh
git switch -c gallery/vX.Y.Z
make gallery
git add docs/assets/
git commit -m "docs: update gallery plots for vX.Y.Z"
```

**Run it at the same time as §2b, not before it.** A plots commit touches
only `docs/assets/`, which is not a perf-relevant path, so §2b can measure
`origin/main` while this renders. Both PRs land as one train ahead of the
release PR. Two rules keep that safe:

- **Render on a branch, and never on the bench box during its run.** §2b
    measures a detached `origin/main`, never local `main`. A plots commit
    left on local `main` was once measured (v0.57.0's set was stamped with
    a tree that never reached main). Rendering on the bench box mid-run
    would perturb its numbers, so use the second x86 box.
- **The render box is x86, the same one every release, and not the bench
    box.** The maintainer's notes say which it is, since more than one box
    has the same CPU. Before rendering, compare its `cc --version` with the
    compiler the last gallery commit names. Plots move with the toolchain. An
    aarch64 render moved 38 of 59 plots in one release. The first render on
    another x86 box (GCC 14) moved 26 plots that the one before it (GCC 16)
    had re-rendered pixel-identical one release earlier. Rendering on one
    box keeps a moved plot meaning moved code. A toolchain change on the
    render box (an OS reinstall, a compiler upgrade) breaks that once: say
    so in the next gallery PR, so its churn is not read as code.

If you added a new plot-generating script, add it to `GALLERY_SCRIPTS`
in the Makefile before running `make gallery`.

______________________________________________________________________

## 2a. When freshness asks for work that is not there

`make release-freshness-check` asks, per gallery script, whether the script
moved since the last tag while its own plot under `docs/assets/` did not, and
whether a perf-relevant path moved with no snapshot. It cannot see *what*
moved inside one, so a change confined to a platform this release does not
measure — Windows, for doppler's Linux-measured benchmarks and art — still
reads as stale. Nor can it tell a plot that re-rendered byte-identically from
one nobody rendered: neither leaves a diff, so the identical re-render is
waived in writing too.

Answer it in writing rather than with a re-render that changes nothing:
add `release-waivers/v<ver>.md` (repo root) with one line per item,

```text
- gallery: path/to/script.py -- why this needs no re-render
- benchmarks: native/inc/header.h -- why the numbers still describe the tree
```

Each line waives exactly that item, must carry at least the first words of
its reason on the same line as `--` (a line without one fails the gate by
name), and is **printed**
by the gate while it runs, so a skipped check lands in the release log. A
line that matches nothing stale fails the gate, so a waiver cannot outlive
its reason. `v0.55.0.md` is the worked example: four Windows-only items.

______________________________________________________________________

## 2b. Refresh the benchmarks page

The published [Benchmarks](../benchmarks.md) page is rendered from committed
snapshots under `benchmarks/published/v<ver>/` — **representative numbers
measured by hand on a real machine**, deliberately *not* from CI (shared
runners aren't hardware-representative). Each release is measured in **two
builds** so the page shows the from-source upside: **portable** (the wheel) and
**native** (`-DDOPPLER_NATIVE=ON`).

On the **same boxes** each release (so the history stays comparable), measure
both builds **interleaved** and publish. One box can measure the whole set,
or each box measures its own group of rows and the fragments are assembled;
`benchmarks/groups.toml` says which box owns which rows, and each pull
request's `make bench-labels-pr-check` holds its row counts, so a release
run finds them current (`make bench-groups-rows` rewrites them).

**Use every box with that CPU at the same time**, one group each. The one with
the threaded group has the shortest list, so `make threads-record`, when it is
due, goes there after it. Certification and other long runs go to machines
outside that set. On 2026-12-31 one box measured the whole set and then the
threads record, 1 h 08 and about 1 h 10, while the certification ran elsewhere.

**The set is measured in the bench image**, with `make ci-bench-preflight`
and `make ci-bench-interleaved`: the toolchain is then the image's, pinned by
digest, the same on every box. They run the host targets `bench-preflight`
and `bench-interleaved` inside the image, and the text below names those
where it says what a run does. A set measured in the image is comparable only
with sets measured in the same image digest, and not with one measured on a
host. The sets published before the image was used were measured on a host
(`doppler_meta.compiler` names its compiler), so the first set measured in
the image is not compared with the set before it.

**The whole method is one table and one command order:**
[A release set, end to end](contributing/benchmarking.md#a-release-set-end-to-end).
It covers the set measured by one box, as below, and the set measured by one
box per group and assembled. The rest of this step is the detail of a run.

**Set the box up with `make bench-ready` before its first run.** It installs
uv at `pyproject.toml`'s pin into a directory of its own, pulls the bench
image by digest and proves both
([Setting up a box](contributing/benchmarking.md#setting-up-a-box-make-bench-ready)).
Its prerequisites are docker running and network access to `ghcr.io` and
`astral.sh`; it refuses with a line that names what is missing. The image run
does not wait on it: the container installs its own pinned uv on every run.
The host targets `bench-preflight` and `bench-interleaved` do, and refuse on
a box that has no pin there.

**The host's own uv must be the pin for the commands after the run**
([#1940](https://github.com/doppler-dsp/doppler/issues/1940)).
`make bench-labels-fix` and `make bench-docs` run the uv on `PATH`, and a uv
other than `pyproject.toml`'s `[tool.uv] required-version` is refused (exit
status 2). `uv --version` must print what `make -s print-uv-version` does;
when it does not,
[Adding a Module](contributing/adding-a-module.md#prerequisites) has the
update for each way uv gets installed.

**Measure a commit that is already on `origin/main`.** The set stamps it as
`doppler_meta.commit`, a reader checks it out to reproduce the numbers, and
`make bench-commits-check` refuses one main cannot reach (#1322).
`bench-interleaved` says which commit it measures, and whether origin/main
has it, before and after the run.

**Measure from one clone per box, not a clone per release.** Each run
leaves its snapshot in the clone, untracked until its PR merges, and
`docs/benchmarks.md` modified. A clone per release kept every copy: 26
clones, about 10 GB, by 2026-10-14. In one clone, `git checkout` of the
next release commit refuses while the previous copy is there.
`make bench-preflight` clears it once origin/main has the same content,
compared the way `git status` compares (line endings converted). It
refuses, without touching anything, over any result main lacks or holds
differently, one staged and not committed, or a symlink: publish that
through its PR, or remove it.
`bench-interleaved` runs the same check first.

It also refuses an interpreter the last published set was not measured on
(#3648): the check reads `python_version` and `python_compiler` from the
newest set's `machine_info`, against the `.venv` the builds made, after the
builds and before the first pass. A deliberate change is named on the make
command, `make ci-bench-interleaved VERSION=X.Y.Z BENCH_PYTHON_CHANGE=1`, and
the set records it in `doppler_meta.interpreter_changed`.

The run also uses the interpreter `benchmarks/machines.toml` declares
(`[bench] python`). In the image the venv is built new on it in every run,
and the check above, against the builds' own venvs, is the one that can
refuse. On a host, a `.venv` on another patch is refused before anything is
measured. Either refusal lands in the log and the `.rc` below, so the wait
returns it. The
[benchmarking page](contributing/benchmarking.md#a-release-measured-on-several-boxes)
says how the declared interpreter is chosen and, on a host, how to rebuild a
venv.

First put the CPU
in a peak, repeatable state — the published `doppler_meta` records the governor
either way, but `powersave` understates the numbers:

```sh
sudo cpupower frequency-set -g performance   # peak, repeatable; quiesce other load

cd ~/doppler-bench                     # the box's one clone (any path)
make bench-ready                       # once per box: uv at the pin, the image
git fetch origin
make ci-bench-preflight                # clears the last release's outputs
git checkout --detach origin/main      # measure what main has
make ci-bench-interleaved VERSION=X.Y.Z  # in the bench image: builds
                                       # portable + native, runs the suite,
                                       # re-runs what moved, keeps the
                                       # per-bench best
make threads-record                    # ONLY when due (below): 90 min, box idle
make bench-labels-fix                  # delete label lines the new set retired
make bench-docs                        # render docs/benchmarks.md (two columns)
git switch -c bench/vX.Y.Z
git add benchmarks/ docs/benchmarks.md docs/guide/ example-projects/
git commit -m "docs: publish benchmarks for vX.Y.Z (<cpu>)"
```

**Ask whether the release is slower with `make bench-ab`, not by comparing two
sets.** Two sets were taken on different days, often on another kernel, and
rows move for that reason alone. So the last tag and this commit are measured
in turn from the start, on each box right after its group of the set:

<!-- docs-snippet: no-exec=measures two commits for a release on a bench box -->

```sh
last=vX.Y.Z                            # the last release's tag
new=$(git rev-parse origin/main)
group=box-a                            # this box's group of the set
for b in portable native; do           # builds both commits, then K=5 passes
  make bench-ab A=$last B=$new BUILD=$b GROUP=$group JSON=$b.json K=5
done
# a build with SLOWER rows once more, on those rows' benchmarks only
b=portable
rows="--c-only resamp"                 # for example; see below
make bench-ab A=$last B=$new BUILD=$b GROUP=$group CONFIRM=$b.json K=5 \
  BENCH_ARGS="$rows"
```

`rows` names every benchmark with a SLOWER row: `--c-only` and the components
for C rows, the `bench_*.py` paths for Python rows, and components and paths
without `--c-only` for both. One that is left out reads UNCHECKED, which fails.
`K` stays 5 because the verdict's error rates were measured at 5. The
comparison uses the interpreter `benchmarks/machines.toml` declares.

- **SLOWER in both runs, and over 3% by the median:** find the cause before the
    release. First run the new library with the last release's benchmark
    program: a changed program can slow its own rows
    ([#4287](https://github.com/doppler-dsp/doppler/issues/4287)).
- **SLOWER in both runs, 3% or less:** name the row and the figure in the note.
    Search for the cause only when the last release's note names the same row.
- **MISSING, UNPAIRED or UNCHECKED:** the comparison failed. A row has no
    partner or was not measured again: mend that and repeat it.
- **UNSETTLED with a median more than 5% slower:** one more run without
    `CONFIRM=`. If the row reads SLOWER there, treat it as one that did twice.
- **Anything else:** not slower. Do not run it again.

The figure is always the second run's median: the first one picked the row for
being slow, so it overstates.

On 2026-12-31 the sets were compared instead, and each row that differed was
run in turn afterwards, one after the other. That took four and a half hours
and found four rows slower by 1 to 2%.

The note is `benchmarks/published/vX.Y.Z/notes.md`. It also says which rows of
the page cannot be compared with the last set's, and why (a new kernel, a
changed benchmark program). `make bench-docs` puts it at the top of the page
for as long as the set is the newest.

On a host, `make bench-preflight` and `make bench-publish` run on the declared
bench interpreter (`[bench] python` in `benchmarks/machines.toml`), not the
dev one. Each refuses a `.venv` built on another interpreter, and the refusal
names the `UV_PYTHON` that rebuilds it.

**The small Arm board has a set of its own**, for the table on its example
project's page: doppler's building blocks up to `RateConverter`, in the
portable build, at the same commit as the set above.
It is measured on the board, which needs a C compiler, CMake and Python and
nothing else, and takes about 10 minutes after the build:

```sh
# on the board, in a clone, with nothing else running
git fetch origin && git checkout --detach <the commit measured above>
make bench-board VERSION=X.Y.Z   # writes build/bench-board/portable.json
```

Copy that file to `benchmarks/boards/cortex-a53/portable.json` in the
checkout of the `bench/vX.Y.Z` branch and run `make bench-docs` there, after
the published set is in place: the page's desktop column is the newest
published set's. Commit the file with the pages it changes: `make docs-check`
refuses a page that is not what the two files say, and
`make bench-commits-check` a file measured at a commit main does not have. The
text around the table says a few ratios in words, "5 times faster here": read
them against the new table.

`make threads-record` re-measures what a worker thread costs, for the tables
of [Threads](../guide/threads.md), at the same checked-out commit. It is
refused from a tree with edits to tracked files, which is why it runs before
`make bench-labels-fix` and `make bench-docs`. It is due **when something it is built from changed**:
`make release-freshness-check` refuses a tag whose record is older than a
change to the pool, to a header or script the run uses, or to a CMake file that
sets its flags, and carries any other record. It compares whole files, so a
line for another platform or another program counts too: waive such a change in
writing, `- threads: record -- <reason>`. A new compiler or kernel does not
make it due. The record names those it was measured with.

`make bench-docs` refuses until every row the new set publishes has a
label in `benchmarks/labels.toml` or a line in `benchmarks/.labels-exempt`
(the label gate, #2372), and each refusal says what to do. Two kinds are
routine at a release, and `make bench-labels-fix` clears both: a
`benchmarks/legacy-units.toml` entry whose row records its own unit now
(the first set measured after #2314 recorded every C row's unit, and the fix
deleted the whole file then), and an exempt line whose row the new
set no longer measures -- read the lines it prints, because a row missing
from this one set only (a Python bench whose broker was down) loses its
exempt line too, and needs a label when it comes back. A row the set
publishes for the first time needs
a label written, not an exempt line -- the exempt list only shrinks -- and
it should already have one: a new row is labelled in the PR that adds it,
where the gate holds the label as pending until a release measures the
row. CI holds that at PR time for every row a PR leg measures
(`make bench-labels-pr-check`, #2390). A Python row's unit is held there
too, from its source: `make lint` refuses a benchmark whose rate key is
not one the report reads (`bench_report.py --check-publish`,
[#3540](https://github.com/doppler-dsp/doppler/issues/3540)). A row no PR
leg runs and a mistyped pending label are the exceptions
([#3039](https://github.com/doppler-dsp/doppler/issues/3039)), and this is
where those first show. A label the new set was measured with but that names no row it
recorded is reported as dead: a retired row, or a mistyped ID.

The wait below has a 1 h cap (30 polls x 120 s), sized for one box measuring
its own group. It is about twice the longest group run measured: with the set
split over three boxes, the longest group took 27 min 43 s from launch to its
`.rc` in the bench image, with both builds at the K=3 pass limit (2026-12-13, at
`be611e432`; the time of each box is in
[#3691](https://github.com/doppler-dsp/doppler/issues/3691)). One box
measuring the whole set took 50 min 55 s the same day (`run_wall_s` 3037 s in
its timing file, three passes per build), which the hour covers with little to
spare: give that run 45 polls. Over ssh the run
is launched in the background, and it
leaves its outcome where a watcher can wait on it: the log
at `build-ci/bench-runs/X.Y.Z.log` and, written last, the exit code at
`build-ci/bench-runs/X.Y.Z.rc` -- on success and on every failure
([#2681](https://github.com/doppler-dsp/doppler/issues/2681)). A run started
on the host with `make bench-interleaved` writes the same two files under
`build/bench-runs/` in the checkout it ran from, so a watcher of that run
waits on `build/bench-runs/X.Y.Z.rc` instead. Wait on that
file, with a cap, never on the process: a remote `pgrep -f` matches the ssh shell that
carries its own pattern, so it never sees the run end -- a failed
release run once read "running" for hours that way. The
cap is for the one case no file can cover: a run killed outright writes
nothing. Beside them the run keeps `build-ci/bench-runs/vX.Y.Z-timing.json`,
rewritten after every pass: where each pass's time went, per C binary and
per Python file
([Benchmarking](contributing/benchmarking.md#where-the-time-in-a-pass-went)).

```sh
# The rm: an earlier attempt's .rc must not answer the first poll. The run
# removes it too, but only once its make has started.
ssh <box> 'bash -lc "cd ~/doppler-bench && \
  rm -f build-ci/bench-runs/X.Y.Z.rc && \
  (nohup make ci-bench-interleaved VERSION=X.Y.Z GROUP=<group> \
     >/dev/null 2>&1 &)"'
run=doppler-bench/build-ci/bench-runs/X.Y.Z   # relative to the box's $HOME
for _ in $(seq 30); do                      # 30 x 120 s = 1 h cap; see above
  ssh <box> "test -f $run.rc" && break
  sleep 120
done
# 0 = measured. No .rc after the cap: the run was killed (SIGKILL, OOM,
# reboot) before it could write one -- read where its log stopped.
ssh <box> "cat $run.rc || tail -20 $run.log"
```

If a set was measured on a branch head instead, it can be restamped after
the merge, but **only if that exact tree landed on main unchanged** (the
branch rebase-merged, so the measured commit lands as a commit of its own).
A squash-merge folds it into one commit with everything after it, leaves no
tree-identical commit, and the restamp refuses:

```sh
git fetch origin                     # the restamp matches against origin/main
make bench-restamp VERSION=X.Y.Z     # doppler_meta.commit -> main's tree twin
```

`bench-interleaved` builds both flavors in throwaway git worktrees and runs
the whole suite on both builds in pass 1. The build order alternates by pass:
odd passes run portable then native and even passes native then portable, so a row measured only in pass 1 is always sampled portable first. Each
later pass re-runs, for a build, only the units that own a row more than 5%
slower or more than 5% faster than its previous published number, or that has
no previous number. A row with none re-runs in every pass up to the cap,
because it has no band to leave. A row more than 5% faster than its previous
number also re-runs in every pass up to the cap: its kept minimum only falls,
so it never re-enters the band. Up to K passes run (default
3, the cap; `K=N` to override). It keeps each benchmark's lowest run over the
passes that measured it. Interleaving puts a pass's system drift on both
builds, but the order is not balanced for a row measured only once: that
row's portable sample is always taken first, its native sample after it.
The run ends with a summary of the regression candidates that are still more
than 5% slower after the last pass. The measurement (not the build) is
pinned to the CPU's **fastest core class**, read from `cpuinfo_max_freq`: on a
heterogeneous part an unpinned benchmark is bimodal — the same binary measured
3.5 µs on a Zen 5 core and 5.6 µs on a Zen 5c one. Min-of-K finds the fast
mode only when some pass lands there. A row measured in pass 1 alone has one
sample, and that sample is what is compared. The snapshot records the pinned CPUs and the page prints
them. Each snapshot is stamped with the
compiler + flags it read from `compile_commands.json`, so the page is
self-describing. Skip only if no perf-relevant code changed since the last
release.

______________________________________________________________________

> [!CAUTION]
> **`main` is protected — everything goes through a PR.**
>
> All changes to `main`, **including the release bump**, land via a pull
> request whose required `CI passed` check must be green. Never push
> to `main` directly, and never tag a commit that is not already on a green
> `main`. The release workflow (step 7) runs independently of CI and is *not*
> gated on it — so **the PR merge in step 5 is the real gate**. The tag only
> ever points at a commit those checks already passed.

## 3. Cut the release branch + bump the version

**One command does steps 3, 4 and 5's mechanics:**

```sh
git fetch origin
git switch bench/vX.Y.Z               # the branch with this release's data
git rebase origin/main
make release-pr VERSION=X.Y.Z RELEASE_BASE=bench/vX.Y.Z
```

The data measured for a release and its version number go out in **one pull
request**, so CI runs once and not once for each. `RELEASE_BASE` names the
branch the release starts from. It is refused unless it contains `origin/main`,
and it has to be the branch checked out, because the first questions are asked
of the checkout. With nothing measured, leave it out and start from `main`.

If the rebase brings in code that the benchmarks run, measure again: the checks
ask only whether the set is there. New certification data or a new threads
record makes CI run in full. The published benchmarks alone do not.

It first asks the tag-time questions that only the tree can answer: whether
benchmarks and the gallery are fresh for this version, and whether the notes
fit (sizes and entry lengths read from the fragments, BEFORE assembly empties
them). Then it branches off `RELEASE_BASE` (`origin/main` by default), bumps the five version sites,
promotes the changelog fragments and cuts the section, regenerates the
comparison links, checks the versions and that nothing is left unassembled,
sizes the body `release-notes.sh` will actually publish, commits, asks the
freshness question again of the commit it just made (the one the tag will
point at), pushes and opens the PR — so a merged, green release commit passes `make ship`'s own
checks without a surprise at the tag.
Read the sections below for what each part is doing and why — then review the
changelog prose it assembled, which is the one part no command can judge.

To drive it by hand instead (or to stop after the bump):

```sh
make release-branch VERSION=X.Y.Z   # branches chore/release-X.Y.Z, then bumps
```

`bump-version` updates **five files** atomically, from one declaration in
`scripts/version_sites.py` — there is no second list, and `version-check`
reads the same table:

| File                  | Field                        |
| --------------------- | ---------------------------- |
| `pyproject.toml`      | `version`                    |
| `ffi/rust/Cargo.toml` | `version`                    |
| `CMakeLists.txt`      | `project(doppler VERSION …)` |
| `bootstrap.toml`      | `[project] version`          |
| `just-makeit.toml`    | `[project] version`          |

(`uv.lock` is re-synced by the `uv lock` in the same command, and `CHANGELOG.md`
is prose you write in step 4 — neither is a probe.)

The last two joined on 2026-08-24, having never been bumped at all:
`bootstrap.toml` was frozen at `0.3.7` and `just-makeit.toml` at `0.1.0`, the
value it was given in the **initial commit**. Nothing read either, which is
why nothing noticed — `dp_doppler_version()` returns `DP_DOPPLER_VERSION`, stamped
by CMake from `PROJECT_VERSION`. `make version-check` now probes all five, so
a missed one is a red gate rather than a number nobody reads.

> [!WARNING]
> **Pre-releases are refused.**
>
> `make bump-version VERSION=1.2.3rc1` errors. CMake and Cargo reject the
> suffix, and `standard.mk`'s `version-check` requires every site to return
> the same string — so a pre-release bump used to produce a tree that could
> not pass `release.yml`'s own `verify-version` step. Supporting them needs a
> change in the vendored `standard.mk`
> ([just-buildit#30](https://github.com/just-buildit/just-buildit.github.io/issues/30));
> doppler has cut zero pre-releases.

> [!NOTE]
> **Why `bootstrap.toml` could not be bumped before.**
>
> Its bytes fed the CI image fingerprint, so moving the version demanded an
> image rebuild and a repin — every release, for a string no image layer
> reads. The shared CI image's source hash leaves out the `[project]`
> table ([#1765](https://github.com/doppler-dsp/doppler/issues/1765)), so
> the version travels freely and a rebuild still fires on any real change.
> See [Build Internals](build-internals.md).
>
> `just-makeit.toml`'s copy has a second reason to be right:
> [just-makeit#1141](https://github.com/just-buildit/just-makeit/issues/1141)
> is that `[project] version` reaches none of its four generated copies. When
> jm closes that, this value starts propagating outward — and `0.1.0` would
> have propagated into the three files that were correct.

## 4. Assemble the changelog

Entries are written as **fragments** under `changelog.d/` — one file per
change, which is what stopped `CHANGELOG.md` conflicting on every rebase — so
`## [Unreleased]` stays near-empty between releases and the release is where
they get promoted. This step did
not exist in this runbook until 2026-08-28, and its absence was not
theoretical: cutting from the old step 4 alone would have published the 5
entries already sitting under `[Unreleased]` and left 62 fragments on the
floor.

On the release branch:

```sh
make changelog-assemble VERSION=X.Y.Z   # promote, then cut the section
make docs-relink                        # comparison links from the headings
```

`changelog-assemble` promotes `changelog.d/` into `[Unreleased]` and **STAGES
the promotion** (the fragments are deleted but still tracked, so an unstaged
assemble makes the next `make lint` fail on paths that are gone). With
`VERSION=` it then renames `## [Unreleased]` → `## [X.Y.Z] — YYYY-MM-DD` and
opens a fresh empty `## [Unreleased]` above it.

That rename was a hand step until 2026-09-16, sitting immediately after a
command that had already edited the same file — and a hand step beside an
automated one is the half that rots. It refuses to cut a version that already
has a section, so a second run cannot open a duplicate.

**Writing the fragments is prose and stays prose.** Renaming a heading was
never prose; reviewing what the fragments *say* still is, and that review is
the reason the release is a PR.

> [!TIP]
> **You no longer write the comparison links.**
>
> `## [X.Y.Z]` is a markdown reference link, and without a matching
> `[X.Y.Z]: …` definition it renders as the literal text `[X.Y.Z]`. This
> step used to ask for that line by hand and nothing checked, so 0.43.0,
> 0.43.1 and 0.43.2 all shipped without one and there was no
> `[unreleased]:` definition at all ([#996][i996]).
>
> `scripts/gen_changelog_links.py` derives the whole block from the
> headings — `make docs-relink` writes it, and `make lint` fails on drift.
> On its first run it found seven more missing definitions nobody had
> noticed, and one link that chained `v0.4.1...v0.5.0` straight past 0.4.6.

## 5. Open the PR and merge it green (the gate)

```sh
git commit -am "chore: release vX.Y.Z"
git push -u origin HEAD
gh pr create --fill
gh pr merge --rebase   # (or --squash) ONLY once `CI passed` is green — never bypass it
```

The release tag will point at this merged commit, so CI passing here is what
makes the release safe.

**Check the docs walk by hand.** The release PR touches `pyproject.toml`, so the
`Docs walk (candidate)` workflow runs on it: every install path the docs name,
walked from a bare container against artifacts built from this tree (both
architectures). It is **not** in `CI passed` ([#2881](https://github.com/doppler-dsp/doppler/issues/2881)),
so a red run does not block the merge. Until it does, confirm both legs are
green before merging (`gh pr checks`, the two `Docs walk, candidate` rows);
`release.yml` runs the published face after the tag, and a failure there is a
shipped release.

The release PR is classified by content, not by path: `changes` answers
`src=false` only when every changed file is the version bump and nothing
else (`make ci-changes`). When it does, the heavy matrix its parent already
passed is skipped, and the cheap gates (lint, manifest drift, the CI-image
pin) still run. See [CI](ci.md#pull-requests).

**What is true today.** A release that moves a version written in a derived
form, such as doppler's package name `libdoppler-dsp0.85_0.85.0_amd64.deb`
(the ABI major.minor), is accepted as a bump only through
`CI_DERIVED_VERSION_TOKENS` in the Makefile. Its test replays this release's
package lines and asserts the skip. Until a release PR's own run shows the
skip, read the PR's `changes` answer (`make ci-changes BASE=<main>` on the
PR head) before assuming it. The full matrix ran on the
v0.85.0 release PR (#3220), and on the PR before this test landed (#3316),
which is tracked in #3317.

## 6. Tag merged main

```sh
git checkout main && git pull
make tag-release VERSION=X.Y.Z   # verifies on-main + in-sync, tags, pushes the tag
```

`tag-release` pushes **only the tag** (never `main`), which triggers the release
workflow. It refuses to run while any `changelog.d/` fragment is still
unassembled — step 4 is not optional, and the tag is the irreversible step.

> [!WARNING]
> **The tag push is irreversible.**
>
> Pushing the tag starts the release workflow and PyPI uploads begin. Because
> PyPI is independent of CI, the safety comes entirely from step 5 — only ever
> tag a commit whose `CI passed` check is already green on `main`.

**No pull request runs `release.yml`'s jobs**, so the first release after a
change to them or to an action they use is that change's first real run. Read
`git diff vLAST -- .github` before tagging, and watch the jobs it touches.

______________________________________________________________________

## 7. Release workflow (automatic)

The [`release.yml`](https://github.com/doppler-dsp/doppler/blob/main/.github/workflows/release.yml)
workflow runs these jobs in order:

```text
verify-version  ──  tag == pyproject == Cargo == CMakeLists == bootstrap == just-makeit
    │
    ├── verify-ci        ──  wait for the "CI passed" aggregator on the tagged SHA
    │                         (the merge to main already ran the full suite — we
    │                          do NOT re-test here, we confirm it was green)
    │
    ├── build-python     ──  manylinux_2_28 x86_64 + aarch64 wheels, one docker run per cp3x/arch
    ├── build-macos      ──  macOS arm64 wheels, `make wheel` per Python version
    ├── build-windows    ──  win_amd64 + win_arm64 wheels (clang-cl), `make wheel` per Python version
    ├── build-sdist      ──  source distribution (`make sdist`)
    ├── build-c-linux    ──  C library tarballs (linux-x86_64 + linux-aarch64, matrixed)
    ├── build-c-macos    ──  C library tarball (macos-arm64)
    └── build-c-windows  ──  C library zips (windows-x86_64 + windows-arm64, clang-cl)
          (all seven build-* jobs run in parallel, gated only on verify-version;
           every C archive is `make package-c-tarball VERSION=x.y.z`, which a
           developer can run before cutting a tag)

smoke-wheel      ──  install the cp312 wheel (Linux and Windows)            needs build-python, build-windows
    │                 + run deploy/validation/wfm_e2e.py
    │                 (smoke-tests the ARTIFACT, not the source tree)
wheel-tags       ──  every wheel is there, with a name pip would install     needs the wheel and sdist builds
    │
    ▼
publish-python   ──  PyPI (OIDC trusted publishing, no token needed)
    │                 needs verify-ci, smoke-wheel, wheel-tags, artifact-licenses
    │                 and all seven build-* jobs: nothing is public until all is built
    ├──────────────────────────────┐
    ▼                              ▼
publish-container                smoke-pypi  ──  install doppler-dsp==X.Y.Z FROM PyPI
    │  runtime, SDK + downstream     and run wfm_e2e.py, per platform x Python
    │  images per arch, pushed by
    │  digest (the runtime image
    │  pip-installs the just-
    │  published wheel, no rebuild)
    ▼
publish-container-merge  ──  multi-arch :X.Y.Z (+ :latest) tags for each image
    │                         (ghcr.io/doppler-dsp/doppler, -sdk, -downstream-jm),
    │                         smoked as a user would pull them
    ▼
github-release   ──  GitHub Release + auto-generated notes + wheel/C-archive attachments
    │                 (whose needs also name the build-* jobs, for their files)
    ├──────────────────────────────┐
    ▼                              ▼
smoke-c                          smoke-packages
  download the published C         install THIS arch's published .deb/.rpm
  archive (Linux x2, macOS,        in several distros (x86_64 + aarch64);
  Windows); find_package +         find_package + pkg-config from /usr
  pkg-config
```

The release pipeline **does not re-run the test suite** — the bump PR's merge
to `main` is the gate, so `release.yml` only *confirms* CI was green on the
tagged commit (`verify-ci` waits for the `ci-passed` aggregator job in `ci.yml`),
then builds, smoke-tests the built wheel, and publishes. This matches the
canonical `release-process` skill.

**How each wheel is actually built** (no `cibuildwheel` — `just-buildit` is a
minimal PEP 517 backend driving the whole thing):

1. **Linux (`build-python`)** — one `docker run` per `cp3x` × arch inside
    `quay.io/pypa/manylinux_2_28_x86_64` or `_aarch64` (arch picked by the job
    matrix), installing `cmake`/`pkg-config` (`fftw`/`zeromq` were dropped once
    the FFT was fully vendored and ZMQ was removed — see CHANGELOG) plus
    `numpy`/`uv`/`build`/`just-buildit`, then `python -m build --no-isolation  --wheel`. The aarch64 leg runs **natively** on a `ubuntu-24.04-arm` runner
    (free for public repos) — no QEMU or cross-toolchain anywhere.
1. **macOS (`build-macos`, a separate job)** — natively on a macOS arm64
    runner. `astral-sh/setup-uv` selects the Python, **`make install-deps`**
    installs the system deps (reads `bootstrap.toml`, the single source of truth for
    doppler's system deps), and **`make wheel`** (= `uv build --wheel`) drives
    the same `just-buildit` backend as the Linux leg — no hand-rolled `uv  venv` / `python -m build` bootstrap to drift from CI. The job pins
    `MACOSX_DEPLOYMENT_TARGET=11.0` and
    `_PYTHON_HOST_PLATFORM=macosx-11.0-arm64` so `delocate` tags the wheel
    `arm64`: cmake emits an arm64-only `.so` on this runner, and without the
    override `delocate` fails demanding the absent `x86_64` slice.
1. **Windows (`build-windows`)** — natively, x64 on a `windows-2025` runner
    and ARM64, from Python 3.11, on `windows-11-arm`,
    the same **`make wheel`** under the MSVC environment with clang-cl +
    Ninja (the Makefile's choice), the toolchain `ci.yml`'s Windows jobs use on every
    PR.
1. `just-buildit`'s backend (`make just-build` → cmake + pyext) assembles the
    wheel from the build's output dir, detects the platform tag from the `.so`
    suffix, and runs `auditwheel repair` (Linux, via `uvx`) / `delocate-wheel`
    (macOS) / `delvewheel repair` (Windows) to bundle shared-lib deps into
    the wheel — this is why the
    published wheel needs zero system packages to `pip install`. Each Linux
    wheel is then scanned for both a leaked `-march=native` (AVX/AVX-512 on
    x86_64) and a leaked `-mcpu=native` (SVE/SVE2 on aarch64) — see
    [Build Internals](build-internals.md#portability-gate) for both scans.

**`verify-version` checks** — it runs `make version-check VERSION=<tag>`, which
fails immediately if any probed file disagrees with the tag or with the others:

- `pyproject.toml`
- `ffi/rust/Cargo.toml`
- `CMakeLists.txt`
- `bootstrap.toml` (`[project] version`)
- `just-makeit.toml` (`[project] version`)

If it fails, bump the missed file manually, push a fixup commit on main, then re-tag.

**A container build that dies on `toomanyrequests` at a `FROM`** (either
`Rate exceeded` or `Data limit exceeded`, ECR Public's anonymous per-IP
limits): re-run the failed jobs. `publish-container` builds on buildx's
container driver, which pulls inside BuildKit's own container, out of
`scripts/stock-pull.sh`'s reach. So its first step, `make stock-registry`,
fetches each FROM's manifest through the helper, pulling nothing. That step
retries a rate limit and falls back to `STOCK_MIRROR` on a quota, and the
builds then pull from whichever registry it needed (#2572). A refusal that begins
between the probe and the build still fails the build. Re-running the
failed jobs probes again. Before that step existed, two releases in a row
lost an image job this way after PyPI had published (#1982).

______________________________________________________________________

## 8. Verify the release

**`make ship` already did this** — there is nothing to type here, which is the
point. This step used to be a hand-run `pip install` in a scratch venv, and a
runbook step reports nothing when it is skipped.

Two gates cover it now:

- **`smoke-pypi`** (`release.yml`, after `publish-python`) installs
    `doppler-dsp==X.Y.Z` **from PyPI** and runs the full `wfm_e2e.py` against
    it, once per platform wheel (Linux x86_64 and aarch64, win_amd64,
    win_arm64, macOS arm64) **and per supported Python**, read from `pyproject.toml`'s
    classifiers. It installs a wheel only, never the sdist, so a wheel pip
    would skip fails the leg instead of quietly building from source
    ([#1817](https://github.com/doppler-dsp/doppler/issues/1817)). The
    install retries itself while PyPI's index catches up with the publish
    ([#1394](https://github.com/doppler-dsp/doppler/issues/1394)).
    `smoke-wheel` installs a *local file* before the upload, so this is the
    only thing in the release that exercises the index — the C library had
    `smoke-c` doing exactly this and the wheel did not
    ([#1347](https://github.com/doppler-dsp/doppler/issues/1347)).
- **`release-watch.sh`** (the watch half of `make ship`) confirms PyPI serves
    the version and that `latest` has caught up, and that the GitHub Release is
    published, non-draft, with notes and its assets attached.

Neither is a substitute for a look at the
[GitHub Release page](https://github.com/doppler-dsp/doppler/releases): the
asset check counts archives and names none, so confirming that the five C
library archives (three tarballs, and the Windows x86_64 and arm64 zips) are
present is still worth ten seconds of your eyes. The wheels need none: `make ship` ends in
`make release-wheel-tags`, which holds PyPI and the GitHub Release to the whole
set, by name (`WHEEL_PLATFORMS` in `scripts/python_versions.py`, times
`pyproject.toml`'s Pythons).

To re-run the published-wheel check by hand — against any released version,
which is what makes it rehearsable before touching the script.
`SMOKE_PYTHON=3.N` installs into a venv on that Python, so the wheel tested is
that Python's, as one `smoke-pypi` leg does:

```sh
make release-smoke-pypi VERSION=X.Y.Z
make release-smoke-pypi VERSION=X.Y.Z SMOKE_PYTHON=3.13
```

______________________________________________________________________

## Version conventions

Doppler uses plain [Semantic Versioning](https://semver.org) —
`MAJOR.MINOR.PATCH`, which read positionally is **`BREAKING.FEATURE.PATCH`**:

| Position  | Bumps on                                              |
| --------- | ----------------------------------------------------- |
| **MAJOR** | a backward-**incompatible** (breaking) API change     |
| **MINOR** | a new, backward-**compatible** feature / module / API |
| **PATCH** | a backward-compatible bug fix or small additive tweak |

Stable `X.Y.Z` releases only — no alpha/beta/rc suffixes. `main` stays at the
last released version between releases (no post-release dev bump).

### Pre-1.0 (where we are)

The **MAJOR** digit stays `0` until we commit to a stable public API and cut
`1.0.0`, and that has a consequence sharper than it first looks.
[SemVer §4](https://semver.org/#spec-item-4) says of `0.y.z`: *"Anything MAY
change at any time. The public API SHOULD NOT be considered stable."* So the
words "backward compatible" in the table above **do not apply pre-1.0** — the
qualifier presupposes a stable public API, and there isn't one yet. There is no
such thing as a backward-compatible-or-not `0.y.z` release.

Which leaves exactly two questions:

| Increment       | Pre-1.0 meaning                |
| --------------- | ------------------------------ |
| **MINOR** (`Y`) | the release adds functionality |
| **PATCH** (`Z`) | the release only fixes bugs    |
| **MAJOR** (`X`) | unused before `1.0.0`          |

**Breaking changes do not affect the version.** They are not a tiebreaker, not
an escalation, and not a reason to hesitate over the bump: `0.y.z` has already
told users the API is unstable. A release that breaks every signature in the
library and adds one feature is a MINOR; one that breaks the same signatures
and only fixes bugs is a PATCH. The whole obligation is to **say so in a
`### Breaking` section of `CHANGELOG.md`**, which `github-release` publishes
verbatim as the release notes.

Worked examples: 0.6.0 (waveform generator), 0.7.0 (`read_iq`), 0.8.0 (the
Python composer subsystem), and 0.9.0 (the `timing` pacing/timestamping
subsystem) are all **feature** bumps. A bug-fix-only release off 0.8.0 would
have been 0.8.1.

A release can be a feature bump *and* carry breakage: the one that added
`wfm.Reader.header` and `dp_wfm_kw_check_standard()` also changed 38 C kernel
signatures. It took the FEATURE digit because it added functionality — the
breakage went under `### Breaking` in the changelog and had no bearing on
which digit moved.

> [!WARNING]
> **Don't hand-type the version you are about to release.**
>
> `scripts/check_version_strings.py` greps hand-owned docs for the literal
> version in `pyproject.toml` and fires at *introduction* time. Naming the
> next version here would pass today and then fail **the release bump PR
> itself**, once `pyproject.toml` catches up. Describe releases by what they
> contained, not by their number — historical numbers (0.8.0 above) are
> fine, because they never match the current one.

> [!NOTE]
> **Authoritative record.**
>
> `CHANGELOG.md` in the repository root is the source of truth for what each
> version changed.

[i996]: https://github.com/doppler-dsp/doppler/issues/996
