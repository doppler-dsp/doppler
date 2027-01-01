---
description: "Running and interpreting benchmark results"
---

# Benchmarking

doppler benchmarks run through a single command, `make bench`. It runs
`just-makeit bench` at the version the project pins, which builds the
project, runs the C and Python benchmark suites, trims the raw
per-iteration data, and writes dated JSON snapshots to
`benchmarks/history/`.

Which target answers which question:

| question                          | target                                                            |
| --------------------------------- | ----------------------------------------------------------------- |
| how fast is this tree, here, now  | `make bench` (all, a `GROUP=` or a `ROW=`)                        |
| is commit B slower than commit A  | [`make bench-ab`](#comparing-two-commits-make-bench-ab)           |
| what does a release publish       | [a release set, end to end](#a-release-set-end-to-end)            |
| where did a pass's time go        | [the timing record](#where-the-time-in-a-pass-went)               |
| does a row answer at two floors   | [`make bench-levels`](#levels-the-rows-that-answer-at-two-floors) |
| what does watching an object cost | `validate_dp_tlm_cost`, below                                     |
| what does a short call cost       | `validate_resample_call_length`, below                            |

`native/validation/dp_tlm_cost.c` prints
[the guide's table](../../guide/telemetry.md#cost): every object that reports,
unwatched and at each decimation and cadence, taking turns in one process. Run
it after a change to `dp_tlm` or to an object's rows, and copy the table. It
gives no verdict on a commit. Whether an object got slower, watched or not, is
`make bench-ab`'s to say, on the object's own rows.

`native/validation/resample_call_length.c` prints what the half-band
decimators, the interpolator and `MpskReceiver` cost an input sample for calls
of 1 to 4,096 samples, the receiver in tenths of a sample a symbol from 4 to 8.
The rows of `make bench` are long calls only. Run it after a change to their
delay lines or to the receiver's front end, with more than one compiler.

______________________________________________________________________

## Quick start

```sh
make bench                                  # C + Python
make bench BENCH_ARGS="--c-only"            # C benchmarks only
make bench BENCH_ARGS="--c-only fir conv"   # these C components only
make bench BENCH_ARGS="--python-only"       # Python benchmarks only
make bench BENCH_ARGS="--tag v1.2.3"        # label the snapshot (default: UTC timestamp)
```

`BENCH_ARGS` is handed to `just-makeit bench` as written. A component name
filters the C side only, so name `--c-only` with it, or the whole Python
suite runs beside the narrowed C snapshot.

Each run prints a stats table per side — with a Δ column versus the most
recent earlier snapshot. The Python side also gets a live `throughput`
summary from pytest's own terminal output (one `module::case: N MSa/s`
line per benchmark that sets `extra_info["MSa_s"]`, see below) — useful
for a quick eyeball scan before waiting on the full trimmed-snapshot diff.
Each run also writes:

```text
benchmarks/history/<tag>.json     # Python (pytest-benchmark schema)
benchmarks/history/<tag>-c.json   # C (jm_bench, merged across components)
```

`<tag>` defaults to a sortable UTC timestamp (e.g. `20260519T120000Z`);
pass `--tag` to use a version or label instead.

`make bench-interleaved` copies each pass's raw snapshots out of its build
worktrees as the pass finishes, because the worktrees are removed at the end of
the run. A pass writes `<tag>.json` for its Python side and `<tag>-c.json` for
its C side, and only the sides it ran: a Python-only re-run writes only the
first, a C-only re-run only the second. Only the files a pass wrote are copied.

Where they go:

- a grouped run: `build/bench-runs/v<ver>/<group>/raw/<build>/`, beside the
    group's fragment;
- an ungrouped run: `build/bench-runs/v<ver>-raw/<build>/`.

`<build>` is `portable` or `native`. A run clears the raw directory it writes
after its builds and checks have passed, just before pass 1, so a launch
refused before that leaves
an earlier copy in place. A pass that fails inside its bench run stops the run
before its copy, so that pass's files are absent; every pass that completed is
kept.

The timing record and the raw copies are the per-pass records. The timing
record holds each pass's units and timings; the raw copies hold the snapshots.
The fragments hold only the minimum over the passes.

A raw file records the machine's hostname (`node` in its machine info), so it
never enters a published set: only the fragment's four files are assembled.

### Running a group, or one row

Every benchmark belongs to exactly one **group**, listed in
`benchmarks/groups.toml`. A unit is a C component (its name is the
positional filter `--c-only` takes) or a Python bench file (its repo path).
The gate `make lint` runs (`scripts/check_bench_groups.py`, inside
`bench-coverage-check`) fails a unit in no group, a unit in two, and an
entry for a bench that no longer exists, each with the command that fixes
it. It checks membership only.

```sh
make bench GROUP=box-a                     # one group's C components and Python files
make bench ROW='c:wfm_reader::blue seek'   # one published row id
```

The same selection for a PR, with placeholder refs (not runnable as written):

```text
make bench-ab A=<ref> B=<ref> GROUP=box-a
```

What narrows, and what does not, today: a GROUP narrows both sides. The C
side narrows exactly, by component, and a Python selection runs only its
files (jm's file filter, just-buildit/just-makeit#3047). jm has no row
filter yet (doppler-dsp/doppler#3680): a ROW runs its whole component binary or Python file and reports
only that row. The output says which. `scripts/bench_select.py` is the one
place to change when the row filter ships.

`make bench-ab` with `GROUP=` or `ROW=` judges only that selection's rows
(#3663). Its passes run as `make bench` runs them, so each pass runs the
selection's components and files; but the missing-row check, the verdicts, the table, the JSON and
the exit code see only the rows the selection owns. The output says how many
rows the passes measured and how many were judged, and a selection that
judges none fails. `CONFIRM=` refuses a first run taken with another
selection.

`rows` and `wall_s` in `groups.toml` are generated from one recorded pass
(`make bench-groups RECORD=build/bench-runs/v<ver>-timing.json`), and the
`[meta]` table names the record. A GROUP run that measures a different row
count than `rows` says so and names the regenerate command.

`rows_c` beside it is the group's C rows, and `rows` minus `rows_c` its Python
rows, so a pull request's CI holds each count in the leg that lists that suite
(`make bench-labels-pr-check`): a row added or removed without its count is
refused there, not after a group run has measured a pass (#3766). The fix needs
no timing record: list both suites untimed (`make bench-run-check`, then
`make test-python BENCH_ROWS=1`), then `make bench-groups-rows` rewrites `rows`
and `rows_c` from those listings and keeps `wall_s` and membership.

`make lint` holds the same counts without running anything: each measured row
has a line in `labels.toml` or `.labels-exempt`, so those lines, counted by
group, are the rows. That catches a merge of two branches that each raised one
count alike, which git takes without a conflict and which leaves the total
short. A branch that removes a row marks its label `retired = true`: the label
stays until a release is published without the row, and is not counted. On a
row that is still measured the mark is refused (`make bench-labels-pr-check`).

`make bench-rx-threads` is not part of any group and records nothing: it prints
the `AsyncDsssReceiver` search at several thread counts, wall and CPU time, back
to back and at a live stream's pace
([how to read it](../../guide/threads.md#one-receivers-search)).

A row change refreshes without moving a unit: `make bench-groups RECORD=<timing.json> KEEP=1` keeps the committed membership and recomputes `rows`, `wall_s` and
`[meta]`. It refuses, changing nothing, when a unit in the tree is in no group,
a group lists a unit the tree no longer has, a recorded row has no owner, or the
record never timed a listed unit. A full regenerate (no `KEEP=1`) packs every
unit again by cost, with no memory of the last placement, so it can move units
between boxes; that is a declared clean break, not a side effect of a row change.

Where the groups go on real machines: a group's name is its machine label,
and the label is neutral (`box-a`, `box-b`, `box-c`). `GROUP=box-a` says
which rows that box measures. A hostname is never written to a tracked
file: which real box took a label is known to the person who ran it and to
nothing committed. A release measured this way is
[assembled from its groups' fragments](#a-release-measured-on-several-boxes).

Placement is by measured cost, longest-processing-time packing, with the
declared exceptions in `benchmarks/group_pins.toml` (each with its reason).
A pin with `exclusive = true` gives its machine to its pinned units alone;
the threaded rows use that.

### Trimmed snapshots

pytest-benchmark records every individual timing sample in `stats.data`
— left in, a single run bloats the JSON to 100+ MB. `just-makeit bench`
drops those raw arrays (`stats.data` / `runtimes`) before writing,
keeping only the summary statistics. A snapshot is then a few tens of
KB — small enough to commit.

______________________________________________________________________

## Python benchmarks

Python benchmarks use [pytest-benchmark](https://pytest-benchmark.readthedocs.io/).
Each module keeps its benchmarks under `src/doppler/<module>/benchmarks/`:

```text
src/doppler/accumulator/benchmarks/bench_acc_f32.py
src/doppler/accumulator/benchmarks/bench_acc_cf64.py
src/doppler/filter/benchmarks/bench_fir.py
...
```

`just-makeit bench` discovers all bench files under `src/`, runs them
via `pytest --benchmark-only` in the project's own virtualenv, and saves
a dated JSON snapshot. Each `test_*` function is one entry in the JSON
with full summary stats (min, max, mean, stddev, median, IQR, ops).

### Testing them vs timing them

These files are exercised by **both** targets, answering different questions:

| target              | what it does with `src/doppler/*/benchmarks/`                                         |
| ------------------- | ------------------------------------------------------------------------------------- |
| `make test-python`  | runs them as **tests** — `--benchmark-disable`, under xdist, no timing                |
| `make bench-python` | **times** them — serially, because a timing taken on eight busy cores is not a timing |

So a broken benchmark script fails in the test run, where it should, and a
number is only ever produced when you asked for one.

`--benchmark-disable` is explicit rather than relied upon: pytest-benchmark
*also* disables itself whenever xdist is active, which would make the test
run's behaviour depend on `-n auto` — and `PYTEST_ARGS="-n 0"` is a supported
override, under which timing would quietly switch back on. (`-p no:benchmark`
is the wrong knob: it removes the fixture, and every benchmark test errors
with "fixture 'benchmark' not found".)

This used to be one target doing both — a second, serial pass inside
`make test-python`. In CI that was **139 s of a 268 s step on all six Python
versions**, timing code on a shared runner and discarding the numbers.
Runner timings are not trustworthy anyway; that is what
[#543](https://github.com/doppler-dsp/doppler/issues/543) deleted
`perf-regression.yml` over, and why `make bench-interleaved` exists.

### Writing a Python benchmark

```text
"""Benchmark for MyType."""
import numpy as np
import pytest
from doppler.mymod import MyType

BLOCK = 1_048_576


@pytest.fixture(scope="module")
def obj():
    return MyType(BLOCK)


@pytest.fixture(scope="module")
def x():
    return np.ones(BLOCK, dtype=np.complex64)


def test_bench_execute_cf32(benchmark, obj, x):
    benchmark(obj.execute_cf32, x)
    if benchmark.stats:
        benchmark.extra_info["MSa_s"] = BLOCK / benchmark.stats["mean"] / 1e6
```

Name each test `test_bench_<case>` — `test_bench_execute_cf32`,
`test_bench_steps_64k`, etc. Case names are **not** module-qualified (every
`bench_*.py` draws from the same small vocabulary), so identifiability
across the full suite comes from the *filename*, not the test name:
`conftest.py`'s `pytest_terminal_summary` hook and `scripts/bench_report.py`
both derive a `module::case` label from the pytest fullname (stripping
`bench_`/`test_bench_` from the file/function names) when printing results,
so `bench_fir.py::test_bench_execute` shows up as `fir::execute`. Set
`benchmark.extra_info["MSa_s"]` (samples processed / mean time, in millions)
when throughput is the metric worth summarizing — it feeds both that
`module::case` terminal summary and the `docs/benchmarks.md` table.

______________________________________________________________________

## C benchmarks

C benchmarks are standalone executables that write JSON directly to
disk. `just-makeit bench` builds every **component's**
`bench_<component>_core` executable, runs each one, collects the JSON it
writes, and merges them into one combined `-c.json` snapshot.

"Component" here means every `bench_<x>_core` target CMake builds,
whether or not `objects/*.toml` declares it — see
[Benchmarks that are not jm components](#benchmarks-that-are-not-jm-components)
directly below.

### Benchmarks that are not jm components

Three kinds of benchmark get no bench target from jm, so theirs is
registered by hand in a CMakeLists:

- a **`c_deps` entry** — hand-owned C a module links (`conv`, `rs`,
    `ccsds_tm`, `resamp`, `timing`);
- a **function-only module** — one whose surface is free functions, with
    no object of its own (`mpsk`, `ber`, `snr`, `util`, `detection`);
- an **object whose component CMakeLists is hand-written** — `spectrogram`,
    which composes PSD's per-frame kernel and the ring's framed face.

`jm bench` runs them anyway: since
[just-makeit#1023](https://github.com/just-buildit/just-makeit/issues/1023)
it discovers every built bench target by scan, and doppler carries no
runner of its own. Before that shipped, four of them — `util`, `timing`,
`hbdecim`, `resamp` — were compiled by every build and run by nothing for
months, appearing in no published snapshot. Name the ones you want with
`BENCH_ARGS`, and add `--c-only`: component names filter the C side only,
and the whole Python suite would otherwise run beside them.

```sh
make bench BENCH_ARGS="--c-only conv rs"
```

A filtered run cannot become a release's numbers by either publish path.
`make bench-publish` and `make bench-interleaved` both refuse a C snapshot
that lacks any of the tree's `native/benchmarks/**/bench_*_core.c` (a bench
that crashed records nothing, so this catches that too), and
`make bench-interleaved` refuses a set `BENCH_ARGS` before it builds,
because its inner `make bench` runs would inherit it. It also refuses
while the clone holds a result origin/main lacks, after clearing the
outputs main already has: `make bench-preflight`, which the
[release procedure](../release.md#2b-refresh-the-benchmarks-page) runs
before checking out the commit to measure.

A group run (`make bench-interleaved GROUP=<g>`) writes a fragment, not a
set, so it skips the release's clean-outputs step. Its refusals, in order:
an unknown group or a group that selects no rows, before any build; a
`BENCH_ARGS` setting; a machine that is not ready (`machine_not_ready`: the
governor, the platform profile, or the 1-minute load). After both builds it
refuses (`check_interpreters`) if the two builds' interpreters differ, or if
either differs from the newest published set; with no published set yet, it
checks only that the two builds agree. Then `fragment_toolchain`
refuses if the two builds named different compilers, since a fragment names
one compiler for its four files. Once it passes those checks it clears the
group's earlier fragment, every `*.json` in `build/bench-runs/v<ver>/<g>/`. A
run that then fails leaves no fragment. A refusal before that point leaves
the earlier fragment in place.

A release is also refused on a different interpreter. `make bench-interleaved`
checks the `.venv` its builds made, and `make bench-publish` checks the
snapshot it stamps, against the newest published set's `machine_info`
(`python_version` and `python_compiler`, the two fields pytest-benchmark
records). A difference refuses, naming both. To publish the change on
purpose, add `BENCH_PYTHON_CHANGE=1` to the make command, and the set records
it as `doppler_meta.interpreter_changed` (#3648).

**How many are not jm components is printed by the gate, not written here.**
`make bench-coverage-check` counts them from the tree on every run and says
so in its OK line; a tally copied into this page would go stale the first
time a benchmark is added, which is exactly how the numbers in the section
below came to be wrong.

What `scripts/check_bench_coverage.py` (on `make lint`) holds is
everything checkable without running them: each has a CMake target, records
a measurement, and writes its JSON under the name a collector opens. That
last one is not a formality — see below.

### A benchmark writing under the wrong name

`jm_bench_write_json(&b, "X")` writes `bench_X_core.json`, and jm's
collector opens `bench_<component>_core.json`. Pass the wrong `X` and the
binary builds, runs, prints a perfectly good table, and its JSON is never
found — `_collect_c` does `if not jf.exists(): continue`.

Four files had this. Two were in the never-run set above, so it had never
had a chance to surface. **The other two were live**: `bench_awgn_core.c`
passed `"bench_awgn_core"` and `bench_wfm_synth_core.c` passed `"synth"`,
so `awgn` and `wfm_synth` were measured on every `make bench` and appear in
no published snapshot. Both are fixed, and rule 4 of the gate is what keeps
them fixed.

### A benchmark that records nothing

The reciprocal failure, and the more common one. `jm apply` scaffolds
`bench_<component>_core.c` for every object, and the scaffold is a
`main()` with a `TODO` and no `jm_bench_add` call — for a component whose
`_create()` takes arrays (`fir`, `HalfbandDecimator`) jm cannot generate
the timing loop and leaves a `/* TODO: _create(...) */` placeholder
instead. **A scaffold that is never filled in writes
`"benchmarks": []`**, so its component silently vanishes from the
snapshot while the file, the target and the `jm bench` run all exist.

Thirty were in that state when
[#891](https://github.com/doppler-dsp/doppler/issues/891) was filed.
**`HOLLOW_ALLOW` is now empty**, so every benchmark in the tree records
something. The ratchet stays, and stays enforced, because an empty set is
what keeps it that way: the gate fails on a benchmark that stops
recording, and adding a name back has to be argued for.

The last ten off it were the library's hottest kernels — `fir`, `fft`,
`nco`, `ddc`, `ddcr`, `corr`, `fft2d`, `detector`, `detector2d`,
`hbdecim_q15` — and they had survived because their kernels already reach
`docs/benchmarks.md` through a Python benchmark, so the empty C file cost
a row rather than the measurement. What that row is worth is the face
where per-call overhead is not folded into the number, which is where the
questions a signature cannot answer live: what a complex tap costs over a
real one at the same length, what the one-sample-at-a-time form a closed
loop is obliged to use costs over a block call, whether a 2-D transform is
priced by its bin count or its shape.

`jm bench` does say when a benchmark records nothing —

```
bench_fir_core: recorded 0 measurements -- this target measures nothing.
  EMPTY   bench_fir_core: no measurements recorded
```

— but it warns rather than fails, in a long log, from a target that runs
occasionally by design. So `check_bench_coverage.py` fails `make lint` on
a benchmark that calls `jm_bench_write_json` and never records.

**Write the question down, not just the loop.** A row that reports one
number for one configuration is a fact nobody can act on. Every benchmark
here opens by naming something the API does not tell a caller and closes
by answering it in a printed comparison, which is also why the
configurations are interleaved rather than run back to back: the output is
a ratio, and a ratio is only worth reading when both halves saw the same
machine. Some of those answers are *no* — the detector's chunk size and
the ring buffer's wrap position both turn out to cost nothing, and a
measured "this is free" is a result a caller can design against. Write the
prediction into the file, and if the measurement refutes it, correct the
file rather than the reading.

### How they work

Each `bench_<component>_core.c` uses the header-only `jm_bench.h` library
(at `native/benchmarks/jm_bench.h`). The pattern is:

1. **Allocate** input/output buffers and create the DSP object.
1. **Warm up** — run a few iterations before timing starts.
1. **Time** — outer loop of `ITERATIONS` independent rounds; inner loop
    of `BENCH_N` calls; `jm_bench_now_ns()` around the inner loop, and
    `jm_bench_elapsed_sec()` between the two reads. The clock lives in
    `jm_bench.h` once, so it ports once: the `bench-timer` gate refuses a
    private `clock_gettime` in `native/benchmarks`.
1. **Record** — `jm_bench_add_unit()` stores the per-round elapsed times
    and names what one round counted: its `iters` units of `unit`.
1. **Write JSON** — `jm_bench_write_json()` computes stats, writes
    `bench_<component>_core.json` to the current working directory, and
    frees the rows.

<!-- docs-snippet: skip=template scaffold (placeholder <component> token), not compilable -->

```c
#include "<component>/<component>_core.h"
#include "jm_bench.h"
#include <stdio.h>
#include <stdlib.h>

#define BENCH_N    65536
#define ITERATIONS 200

int main(void) {
    comp_state_t *obj = comp_create(/* defaults */);
    float _Complex in[BENCH_N];
    /* ... fill in ... */

    jm_bench_t bench = {0};
    double times[ITERATIONS];

    /* warmup */
    for (int i = 0; i < 16; i++) comp_step(obj, in[0]);

    for (int r = 0; r < ITERATIONS; r++) {
        uint64_t t0 = jm_bench_now_ns();
        for (int i = 0; i < BENCH_N; i++)
            comp_step(obj, in[i]);
        uint64_t t1 = jm_bench_now_ns();
        times[r] = jm_bench_elapsed_sec(t0, t1);
    }
    jm_bench_add_unit(&bench, "step", times, ITERATIONS, BENCH_N,
                      JM_BENCH_SAMPLE);

    jm_bench_write_json(&bench, "comp");
    comp_destroy(obj);
    return 0;
}
```

### jm_bench.h API

All functions are `static` (header-only, no link dependency).

<!-- docs-snippet: skip=API signature listing, not a compilable usage example -->

```c
/* Record ITERATIONS timing samples for one benchmark entry.
 *   name   — display name, e.g. "step" or "execute[block=1024]"
 *   times  — array of per-round elapsed seconds, length rounds
 *   rounds — outer iteration count (ITERATIONS)
 *   iters  — units of work per round (BENCH_N samples for a steps())
 *   unit   — what one of those is: JM_BENCH_SAMPLE, JM_BENCH_CALL,
 *            JM_BENCH_FRAME, or a word of your own ("bin", "bit")
 */
void jm_bench_add_unit(jm_bench_t *b, const char *name,
                       const double *times, int rounds, int iters,
                       const char *unit);

/* Compute stats, write bench_<component>_core.json, then free the
 * rows (the bench is empty afterwards). JSON schema matches
 * pytest-benchmark output (machine_info, benchmarks[],
 * stats{min,max,mean,...,ops, *_per_unit}, extra_info{unit,rate_unit}).
 */
void jm_bench_write_json(jm_bench_t *b, const char *component);
```

`ops = iters / mean` is units per second, in the unit the row names:
for a scalar `step()` bench with `BENCH_N = 65536` and `JM_BENCH_SAMPLE`,
samples per second. For a block bench parameterised by block size, set
`iters = TOTAL_PER_ROUND` input samples so the rate stays per sample. The
five-argument `jm_bench_add()` still compiles, but records every row as a
*call*; doppler's bench-timer gate refuses it, so a row always says what
it counted (#2314). `dp_bench_record()` (`native/benchmarks/dp_bench.h`)
takes the unit too and forwards it.

### Parametrised block-size / rate sweeps

For algorithms where block size or rate affects throughput (resampler,
decimator), the convention is to call `jm_bench_add_unit` once per
configuration with a bracketed name:

<!-- docs-snippet: skip=illustrative excerpt (bench/times/rate/block undeclared here), not standalone -->

```c
/* "execute[rate=1.0001,block=1024]", "execute[rate=0.5000,block=65536]", … */
char name[64];
snprintf(name, sizeof(name), "execute[rate=%.4f,block=%zu]", rate, block);
jm_bench_add_unit(&bench, name, times, ITERATIONS, TOTAL_PER_ROUND,
                  JM_BENCH_SAMPLE);
```

The combined JSON then has one entry per (rate, block) pair, all
namespaced under the component.

**Interleave the configurations. Do not measure them one after the other.**
The obvious loop — for each config, warm up, then take `ITERATIONS` timings —
charges the whole clock ramp to whichever config runs first, and a per-config
warm-up does not fix it: the *first* config is warming the machine up, and
0.25 s of it was not enough on at least one dev box. Measured on
`bench_viterbi_core.c`, which compares two traceback depths over identical
trellis work: back to back, the same binary reported depth=35 at 229 ns/bit
on a cold run and 162 ns/bit on the next two, turning a real 1.42x cost for
the longer traceback into 1.03x, and once into **0.99x** — a 95-step
traceback reading as cheaper than a 34-step one, which is not a thing that
can happen.

Settle once before any config is timed, then alternate:

<!-- docs-snippet: skip=illustrative excerpt (v/dec/cap/run undeclared here), not standalone -->

```c
/* One settle for the process, not one per configuration. */
uint64_t w0 = jm_bench_now_ns ();
do { run (0); }
while (jm_bench_elapsed_sec (w0, jm_bench_now_ns ()) < WARMUP_S);

/* Rounds on the OUTSIDE, configurations on the inside. */
for (int r = 0; r < ITERATIONS; r++)
  for (int d = 0; d < NCONFIG; d++)
    {
      uint64_t t0 = jm_bench_now_ns ();
      run (d);
      t[d][r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
    }
```

Each config still keeps its own **min** over rounds. The aim is the one
`make bench-interleaved` has across worktrees, at the scale of one process:
two numbers compared with each other are taken close together, so machine
drift falls on both. The order is not balanced for a row measured once:
`bench-interleaved`'s order alternates by pass: odd passes run portable then native and even passes native then portable, so a row measured only in pass 1 is always sampled portable first (see
[release step 2b](../release.md#2b-refresh-the-benchmarks-page)).

It matters most for a benchmark whose output is a *ratio*. An absolute figure
that comes out 40% slow is visibly a slow machine; a ratio that comes out
below 1.0 looks like a finding.

**Only `bench_viterbi_core.c` does this today.** 38 of the 40 multi-config
benchmarks still time their configurations one after another with no settle
at all — [#896](https://github.com/doppler-dsp/doppler/issues/896) has the
counts and argues the loop belongs in `jm_bench.h` rather than in 38 hand
edits. Comparison between snapshots (one release's published set against
the next, and `bench-save` / `bench-compare` for the Python
microbenchmarks) is largely unaffected, since a consistent first-config penalty cancels
between snapshots; what it corrupts is the comparison between rows inside
one snapshot.

### Auto-generated bench files

`just-makeit upgrade` (schema 3→4) regenerates `bench_<component>_core.c`
for every component in `just-makeit.toml`. The generated file already
includes `jm_bench.h`, times `step()` and `steps()` if the component has
them, and adds a timing block for every method that is not
`variable_output` and not flagged `--no-bench`.

Methods marked `variable_output = true` (those that return a
dynamically-sized array) are excluded because the bench harness cannot
determine the output buffer size at generation time. Add timing for
these by hand if you need them.

Components with no `init_params` in the TOML (e.g. `fir`,
`HalfbandDecimator`, whose `_create()` takes filter tap arrays) emit a
`/* TODO: _create(...) */` placeholder rather than an invalid zero-arg
call. Fill this in by hand using real filter coefficients before running
those benches.

### A benchmark that writes a file

Writing a file costs about three times as much on a disk filesystem as in
memory, so a row that writes one is measured on both, and its name says
which: `[medium=memory]` or `[medium=disk]`.

One place chooses the two folders, for C and Python alike:
`scripts/bench_media.py`. A benchmark never picks its own:
`make lint-fixed-tmp-paths` refuses `tmp_path`, `tempfile`, `tmpfile()` and the
like in the benchmark sources.

|                          | memory                     | disk                                         |
| ------------------------ | -------------------------- | -------------------------------------------- |
| folder                   | `/dev/shm`                 | `/var/tmp`                                   |
| another one              | `DOPPLER_BENCH_MEMORY_DIR` | `DOPPLER_BENCH_DISK_DIR`                     |
| filesystem it must be on | tmpfs, ramfs               | btrfs, ext2 to ext4, f2fs, overlay, xfs, zfs |

- **In Python**, take the `media_dir` fixture (the root `conftest.py`) in
    place of `tmp_path`. It runs the benchmark once per medium and puts the
    medium in the row's name.
- **In C**, include `../bench_media.h` and ask `bench_media_path()` for a
    scratch file on each of `bench_media[]`. `make bench` passes the folders
    in; a binary started by hand has none and leaves the rows out.
- **A row that only reads a file** keeps one row and takes its file from disk
    (`disk_dir`, or `"disk"` in C). Its bytes come from the system's cache on
    either medium. Give it two rows only if a measurement shows they differ.

**A row is never recorded under a label nobody checked.** The script asks the
kernel what filesystem each folder is on, and that it has 1 GB free. If a
folder is refused, its rows are left out and the reason is printed; the
group's row count then fails the run. `make bench-interleaved` asks first,
before it builds. A run that times nothing (`make test-python`) uses pytest's
own folder. Only Linux can answer the question, so other systems leave the
rows out of a timed run.

**On disk means a disk filesystem, through the system's cache.** Nothing
calls `fsync`. In the bench image the folder is on the container's own layer
(`overlay`), whose files are on the host's disk. That is assumed and not
checked: a container cannot see what its own layer is stored on. The image's `/dev/shm` is
64 MB by default, too small for the event log, so `CI_BENCH_EXTRA` makes it
2 GB, and so does the CI job that runs the C benchmarks.

**Releases before
[#4129](https://github.com/doppler-dsp/doppler/issues/4129) have one row for
both.** v0.89.0 and earlier ran on the host, whose `/tmp` is in memory. From
v0.90.0 on they ran in the bench image, whose `/tmp` is on disk. No published
set records the filesystem, so the split in `benchmarks/renames.toml` rests on
a check: the portable build, on both media, in the image. In microseconds, the
median for Python and the fastest for C, as the page takes them:

| row                    | memory |   disk | v0.89.0 | v0.90.0 |
| ---------------------- | -----: | -----: | ------: | ------: |
| Python write, 64k cf32 |    128 |    382 |     125 |     368 |
| Python write, 64k ci16 |    339 |    489 |     338 |     484 |
| C event log, `bare`    |  3,965 |  5,362 |   3,804 |   5,761 |
| C event log, `fields`  |  9,351 | 10,838 |   9,363 |  11,152 |

The medium gives the whole step at v0.90.0 for the Python writes. For the event
log it gives 1,397 of 1,957 µs on `bare` and 1,487 of 1,789 µs on `fields`;
the rest is not explained. In a one-pass release run on a second machine the
same two rows were 1,709 and 1,968 µs apart, so the disk's share differs from
one machine to the next. Any run with both rows repeats the check.

`wfm_reader::blue seek (strided)` is the one read with two rows: in the image
it took 335 µs from memory and 425 µs from disk. It does not differ on the
host, and the cause is not known.

### Entry naming

`just-makeit bench` prefixes every C benchmark name with its component:

```
acc_f32::step
acc_f32::steps
acc_f32::madd
acc_cf64::step
HalfbandDecimator::execute[block=1024]
Resampler::execute[rate=1.0001,block=1024]
```

This prevents collisions when multiple components export methods with
the same name (`step`, `get`, `dump`, etc.).

**A row that runs more than one thread says so in its params**, as
`threads=<N|all>`, and no other way: `push[air,K=9,D=150,threads=4]`,
`delay_doppler_256x4096[threads=all]`, a pytest id of `threads=all`. A row
that names none runs one. `make bench-ab PARALLEL=1` pins each pass to one
CPU, where a threaded row times contention rather than the change, and it
finds such a row by this spelling alone (#3671).
`make lint` (`lint-bench-threads`) refuses a benchmark source that starts a
thread, or passes a thread count other than the literal 1, and records no
row spelled `threads=`. It reads per file and sees only counts written in
the source. So two cases are the author's to spell (#3672): a second
threaded row in a file that already declares one, and a row threaded by its
constructor's default (the continuous search, and the receiver that embeds
it, ask for every online core unless `set_threads` says otherwise).

**A renamed row keeps its history through `benchmarks/renames.toml`.** An
entry maps an old family to a new one (`"c:acq" = "c:correlator"`) or one
old row to its new name
(`"c:correlator::op5M_U50k_t8_nc254" = "c:correlator::op5M_U50k_nc254[threads=8]"`).
The benchmarks page, the label gate and `make bench-ab` all read a row
through it, so a label moves to the new ID with the rename. The dated
records under `benchmarks/levels/raw/` and `benchmarks/published/` keep the
name each was measured under; read an old name there through the table.

An old name that covered two measurements is split by release: a list of
parts, each with a `to` and the releases it covers (`from`, `until`, both
inclusive). Exactly one part must cover each release that published the row.
A split joins published histories only. `make bench-ab` leaves the old
commit's row under its old name, so it reads `MISSING` against a commit with
the new names: nothing says which part an old commit measured on your machine.

### The benchmarks page reads every row through a label

[The benchmarks page](../../benchmarks.md) shows each published row with a
plain name, its unit and a one-sentence definition from
`benchmarks/labels.toml`, keyed by the row's ID: `c:<component>::<row>`
for a C row, `py:<module>::<test>` for a Python one. The label also says
how the row reads: `samples = N` (the input samples one recorded unit
consumes, so the row reads in samples per second), `domain`/`count` for
input that is not samples (an RS codeword read as 2,040 coded bits), or
`domain = "call"` for setup and read-outs, read as time per call. A Python
row's own rate key names its unit where it records one: `MSa_s`,
`Mbit_s`, `Mchip_s`, `Msym_s`, `Mevent_s`, `Mframe_s`, `Mrecord_s`.

**The count is checked only against a unit the page knows.** For a
sample, bin or pair the gate refuses a `samples` that contradicts the
unit (a bin is 1, a pair 2). A unit word the page has no table entry for
(`blk`, `byte`) is read through the label alone, so its count is the
author's to get right: a bench recording per `blk` of 1,024 samples needs
`samples = 1024`, and `samples = 1` would print 1/1,024 of the true rate
with nothing to refuse it. For a unit many benches will share, add it to
`UNIT_SAMPLES` or `UNIT_DOMAIN` in `scripts/bench_report.py` instead, and
the count is checked.

**Label a new row in the PR that adds it.** `make lint`
(`bench-coverage-check`) refuses a published row with neither a label nor
a line in `benchmarks/.labels-exempt`, and that list only shrinks, so a
row a release publishes for the first time cannot be exempted then. A
label for a row no release has published yet is held as pending -- the
gate checks it was added after the newest release was measured -- and
the release that first measures the row makes it live.

**CI checks a PR's own rows.** `make bench-labels-pr-check` (#2390) reads
the rows the PR's CI run measured, untimed: every C row `bench-run-check`
runs, with its recorded unit, and every Python row
`make test-python BENCH_ROWS=1` runs. It refuses a row with neither a
label nor an exempt line, a C row whose unit contradicts its label, and a
unit word the page cannot read. Run it locally after those two:

<!-- docs-snippet: no-exec=runs every C benchmark and the Python suite -->

```sh
make bench-run-check
make test-python BENCH_ROWS=1
make bench-labels-pr-check
```

Three cases still surface only at the next release's `make bench-docs`
([#3039](https://github.com/doppler-dsp/doppler/issues/3039)):

- a Python row's unit, which an untimed run never records;
- a row no PR leg measures (native-only or broker-gated);
- a pending label with a mistyped ID.

______________________________________________________________________

## Saving history — when and how

Benchmark history exists to catch performance regressions across
releases. That only works if every snapshot is measured the same way, so
the policy is deliberately strict about *which* snapshots are kept.

**The committed history is the published per-release sets.** Each release
is measured by hand, on the same representative hardware, and committed
under `benchmarks/published/v<ver>/` — `portable.json` / `portable-c.json`
(the wheel's build) and `native.json` / `native-c.json`
(`-DDOPPLER_NATIVE=ON`). The [Benchmarks](../../benchmarks.md) page is
rendered from them. Shared CI runners are not hardware-representative, so
no workflow measures or commits benchmarks; the procedure is
[release step 2b](../release.md#2b-refresh-the-benchmarks-page).

**`make bench-interleaved VERSION=X.Y.Z`** produces a set. It checks out
the current commit into two worktrees, builds one portable and one native,
and runs every unit of its group (the whole suite when no `GROUP=` is named)
on both builds in pass 1, then re-runs only what moved: a unit re-runs in a
later pass, for a build, when one of its rows is more than 5% slower **or**
more than 5% faster than its previous published number, or has none. "5%
faster" means below `previous × 0.95`, and "5% slower" means above
`previous × 1.05`: the 5% is always of the previous number, and a row exactly
at either bound does not re-run. A row with no previous number re-runs in
every pass up to the cap. So does a row more than 5% faster than its previous
number: the kept value is the fastest launch, so once it is below
`previous × 0.95` it only falls, and it never re-enters the band. A row can
therefore re-run in every pass with no slow launch at all. The line "no row
moved past 5%; stopping" fires only when no row lacks a previous number, none
is more than 5% slower, and none is more than 5% faster. At most K passes run (default 3). Each row keeps the minimum of
the passes that measured it. A row measured in every pass has up to K
samples; a row re-run in only some passes, or measured once, has fewer, so
its minimum rests on fewer samples than a fully measured row's. What it
compares is the two builds of one commit, not two commits.

**No workflow times a PR.** A shared runner's timings reverse sign between
runs ([#543](https://github.com/doppler-dsp/doppler/issues/543)), so a gate
built on them could not be trusted in either direction. A performance PR is
judged by hand on a bench box, with
[`make bench-ab`](#comparing-two-commits-make-bench-ab): two commits,
alternated, a verdict per row. `make bench-save` and `make bench-compare`
remain for a quick two-point look at the Python microbenchmarks; they take
the two snapshots minutes apart, so they settle nothing a PR is held to.

**Local runs are throwaway.** Run `just-makeit bench` locally to
spot-check a change before you push, but **do not commit the result**.
Developer machines differ in CPU, turbo behaviour, and background load,
so a local snapshot is not comparable to the published sets and would only
pollute the history. Local snapshots are written into
`benchmarks/history/` and are git-ignored — only `.gitkeep` is tracked
on `main`. Delete them freely.

**Tagging.** Locally the default tag is a UTC timestamp; pass `--tag` only
when you want a labelled local comparison between two of your own runs.

In short: never commit a `benchmarks/history/` snapshot; the only committed
numbers are a release's set under `benchmarks/published/`.

### A release set, end to end

A published number can be compared with the last release's only when the
same things produced both. Each of them has one mechanism that holds it,
and a run that breaks one is refused, not published:

| what has to hold     | what holds it                                                                                                                                                                                                | described in                                                                                                                    |
| -------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------- |
| the commit           | every box measures one commit `origin/main` already has, and the run prints which; at lint `make bench-commits-check` refuses a published set that names any other, and the assembler refuses a mixed commit | [release step 2b](../release.md#2b-refresh-the-benchmarks-page)                                                                 |
| the toolchain        | the bench image, pinned by digest in `.github/ci-images.env`: `make bench-ready` pulls it and `make ci-bench-interleaved` measures inside it                                                                 | [`bench-ready`](#setting-up-a-box-make-bench-ready), [the bench image](#measuring-in-the-bench-image-make-ci-bench-interleaved) |
| uv                   | the pin in `pyproject.toml`: the image run installs it in the container on every run, and on a host it is installed alone into `BENCH_UV_BIN`, where a guarded target refuses when it is not there           | [`bench-ready`](#setting-up-a-box-make-bench-ready)                                                                             |
| the interpreter      | `[bench] python` in `benchmarks/machines.toml`, exact to the patch, and one per set                                                                                                                          | [several boxes](#a-release-measured-on-several-boxes)                                                                           |
| the machine's state  | governor and platform profile `performance` and a 1-minute load under 1.0, checked at launch (`machine_not_ready`)                                                                                           | [release step 2b](../release.md#2b-refresh-the-benchmarks-page)                                                                 |
| the cores            | the measurement is pinned to the CPU's fastest core class, and the set records the pinned CPUs                                                                                                               | [release step 2b](../release.md#2b-refresh-the-benchmarks-page)                                                                 |
| the build difference | the portable and native builds of one commit alternate, a row that moved past 5% is measured again, and each row keeps its minimum                                                                           | [Saving history](#saving-history-when-and-how)                                                                                  |
| which box owns a row | `benchmarks/groups.toml`: one group per box, and each row owned by one group                                                                                                                                 | [Running a group](#running-a-group-or-one-row), [several boxes](#a-release-measured-on-several-boxes)                           |
| what leaves a box    | a fragment: the group's rows and its meta, with no hostname at any depth                                                                                                                                     | [several boxes](#a-release-measured-on-several-boxes)                                                                           |
| the box's noise      | an A/A run, `make bench-ab` with one commit on both sides, gives the floor a difference has to clear                                                                                                         | [`bench-ab`](#comparing-two-commits-make-bench-ab)                                                                              |

The whole path of a release set, from the commit to the tag. Each box
measures its own group at the same time as the others; everything after the
fragments happens in one clone:

```mermaid
flowchart TD
    C["one commit on origin/main"]
    R["once per box: make bench-ready<br/>uv at the pin, bench image pulled by digest"]

    subgraph boxes ["on each box, in parallel, one group per box"]
        direction TB
        P["make ci-bench-preflight<br/>clears the last release's outputs"]
        D["git checkout --detach origin/main"]
        M["make ci-bench-interleaved VERSION=X.Y.Z GROUP=group<br/>in the bench image: builds portable + native,<br/>alternates them, re-runs rows that moved past 5%<br/>(up to K passes), keeps each row's minimum"]
        F["fragment: build-ci/bench-runs/vX.Y.Z/group/<br/>exit code: build-ci/bench-runs/X.Y.Z.rc"]
        P --> D --> M --> F
    end

    subgraph one ["in one clone, at the same commit"]
        direction TB
        K["copy every box's fragment into<br/>build/bench-runs/vX.Y.Z/"]
        A["make bench-assemble VERSION=X.Y.Z<br/>refuses a mixed commit, a missing group,<br/>a row its group does not own"]
        S["benchmarks/published/vX.Y.Z/"]
        L["make bench-labels-fix"]
        G["make bench-docs<br/>renders docs/benchmarks.md"]
        K --> A --> S --> L --> G
    end

    PR["commit on bench/vX.Y.Z:<br/>the published set + docs/benchmarks.md"]
    REL["make release-pr VERSION=X.Y.Z RELEASE_BASE=bench/vX.Y.Z<br/>refuses while perf-relevant code moved<br/>and the set is missing; opens the one pull request"]
    TAG["release PR merged, then<br/>make ship VERSION=X.Y.Z"]

    C -- "the commit every box measures" --> boxes
    R -. "setup, not a gate on the image run" .-> boxes
    F --> K
    G --> PR --> REL --> TAG
```

The same order as commands, with each box measuring its own group:

```text
once per box      make bench-ready
on each box       make ci-bench-preflight
                  git checkout --detach origin/main
                  make ci-bench-interleaved VERSION=<ver> GROUP=<group>
in one clone      copy each box's build-ci/bench-runs/v<ver>/<group>/
                    into build/bench-runs/v<ver>/
                  make bench-assemble VERSION=<ver>
                  make bench-labels-fix
                  make bench-docs
                  commit benchmarks/, docs/benchmarks.md and example-projects/
```

A run in the image writes under `build-ci/`, and the assembling clone reads
`build/bench-runs/`: the copy is between those two, and the assembling clone
holds no older fragment for the version before it.

One box can measure the whole set instead: the same targets with no
`GROUP=`, and no assembly. A set is measured one way throughout, because a
number measured in the image is comparable only with numbers measured in
the same image digest. A published set whose `doppler_meta` names no group
was measured on one box, and its `compiler` key says with which toolchain.

A pull request's question, whether one commit is slower than another, is a
different run with its own target,
[`make bench-ab`](#comparing-two-commits-make-bench-ab), and it publishes
nothing.

What no mechanism holds yet is listed where it would belong: under
[`bench-ready`](#setting-up-a-box-make-bench-ready) for a box's setup, and
in #3679 for the meta keys a fragment records and the assembler does not
compare.

### Where the time in a pass went

`make bench-interleaved` and `make bench-ab` write a timing record as they
run, under `build/bench-runs/`, beside a release run's log and exit code:
`v<ver>-timing.json` for a release run and `ab-<A>-<B>-timing.json` for an
A/B. It is rewritten after every pass, so a run that stops still leaves the
passes it finished. The record names the commit (or the two), the pinned
cpus and, for a release run, each build's wall time (`build_s`). Each pass
has one entry in `passes`, with its number, its build or side, and:

| key            | what it holds                            |
| -------------- | ---------------------------------------- |
| `wall_s`       | the whole `make bench` pass              |
| `jm_build_s`   | jm's own build step inside the pass      |
| `c_phase_s`    | first C binary to first Python file      |
| `py_phase_s`   | first Python file to the end of the pass |
| `c_binaries_s` | seconds per C bench binary               |
| `py_files_s`   | seconds per Python bench file            |

A release run's record (`make bench-interleaved`) also has top-level keys for
the run as a whole. `units` is on each pass entry: `null` for pass 1 (every unit of the group), and the list of
units the pass re-ran otherwise. `build_s` is first written after the first
build's pass 1, so a run that dies before then leaves no record. A
`v<ver>-timing.json` from an earlier run under the same VERSION stays in place
until a run writes over it. `run_wall_s` and `candidates` are written only by
the final write, after the last pass and every check that follows it, so a run
refused after its last pass by the missing-C-benchmark check keeps the record
as its last pass wrote it, without either key:

| key          | what it holds                                                                                                                                                                                    |
| ------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `run_wall_s` | the wall time of the pass loop, from after both builds to the end of the last pass; the builds are not in it                                                                                     |
| `candidates` | per build, the rows still more than 5% slower than their previous number after the last pass, each with its unit and the machine that measured the previous number (written after the last pass) |
| `build_s`    | per build, the time its worktree took to build                                                                                                                                                   |

`bench-ab` writes its own record, which has neither `units` nor `run_wall_s`
nor `candidates`.

jm prints a line as each step starts and no durations, so a step is timed
from its own line to the next step's line (`phase_times` in
`scripts/bench_interleaved.py`). Two bounds follow from that. The last C
binary's time includes jm listing the Python bench files, and the last
Python file's includes jm writing its snapshots.

The record is what `make bench-groups RECORD=<that file>` balances the
groups from. It is a build output: nothing commits it.

### Setting up a box: `make bench-ready`

`make bench-ready` sets up a box's host, then checks that the setup holds. It
installs uv at the pin into `BENCH_UV_BIN`, a directory of its own
(default `$XDG_STATE_HOME/doppler-bench/uv-bin`, or
`~/.local/state/doppler-bench/uv-bin` when `XDG_STATE_HOME` is unset) that
holds only the pinned uv and uvx, and it pulls the 26.10 bench image by digest under a deadline. It
prints one line per check, `ok` or `REFUSED` with what was found and what was
wanted, and exits nonzero on any refusal; `make` reports that as status 2. The
check is `bench_report.py --bench-ready`.

Two things are prerequisites, because the target cannot install them itself:
docker, with its daemon running, and network access to `ghcr.io` and
`astral.sh`. A box missing either is refused with a line that names it.

The bench targets run with `BENCH_UV_BIN` first on PATH, so every recipe's
bare `uv`, every nested make, every `uv run` and every child process resolves
the pin that `bench-ready` proved. The directory holds nothing else, so no
other tool (a pip-user `cmake`, a `ninja` from `~/.local/bin`) is shadowed.
`UV_PIN_BIN`, the directory `install-deps` uses, is a different directory, and
the export no longer puts it ahead of the system's: `~/.local/bin` stays
wherever the caller's PATH put it, so a `cmake` there is no longer shadowing
`/usr/bin/cmake` for a bench run.

Which targets are guarded. These refuse when no pin is at `BENCH_UV_BIN`,
and the refusal names `make bench-ready`:

- `bench-interleaved`, the target that produces a record. Its refusal is
    written where the run's exit code and log go: the same `.rc` and log a
    refused run already leaves, so a watcher waiting for the `.rc` sees it.
- `bench-preflight`, `bench-ab`, `bench-publish` and `bench-env`, which
    refuse before their own recipe. For `bench-ab` the interpreter check of
    its prerequisite runs first; it measures nothing.

These are not guarded, on purpose:

- `bench`, the development run. Its numbers are not a record, and `bench-rx`
    reuses it, so a laptop can run it without the image. It still gets the
    export, so when a pin is present its uv is the one that runs.
- `bench-levels`, `bench-python`, `bench-pool`, `bench-save` and
    `bench-compare` measure, but they produce development numbers, not published
    rows.
- `bench-coverage-check` and `bench-assemble` run uv in CI, which has no pin,
    so they keep the PATH uv.

What `bench-ready` does not cover:

- `make bench-ab` on a development box needs `bench-ready` first, which needs
    docker and the image pull.
- A bare `make ci-run TARGET=bench-* BENCH_UV_BIN=<dir>` runs the pin guard
    against `<dir>`, and passes no platform profile. A measurement goes
    through `make ci-bench-interleaved` or `make ci-bench-preflight`.
- The parse-time `$(shell uv ...)` calls near the top of the Makefile run the
    caller's PATH uv, not the bench uv.
- The host-state refusals (governor, platform profile, load, a pending reboot),
    the fingerprint and an A/A run before a recorded run are #3709. The
    bench-interleaved prerequisite is also #3709: a box that never ran
    `bench-ready` is refused by the guard, but nothing runs it for you.

Use `bench-ready` on a box before its first benchmark run.

### Measuring in the bench image: `make ci-bench-interleaved`

`make ci-bench-interleaved VERSION=X.Y.Z [K=3] [GROUP=<group>]` and
`make ci-bench-preflight` run the bench as the host targets do, inside the
bench image: `ubuntu:26.10` with GCC 16, the image `make bench-ready` pulls and
proves. The image is named once, as `CI_BENCH_IMAGE`, and both targets use it.

`scripts/ci_bench_run.py` runs on the host around the container, in this
order. It removes the previous `.rc`. It fetches `origin`, because the
container has no git credentials. It runs `make ci-run`. It writes the exit
code to `build-ci/bench-runs/<VERSION>.rc` last. A failure before the container
starts (the fetch, the image pull, the bootstrap) leaves a nonzero code there,
so a watcher never reads an earlier run's `0`. Two writers share that file.
The host removes it first, and writes the run's code last, over whatever the
inner run wrote there. The inner recipe writes the same path with the same
meaning, so the host's write is the one that stands.

The container's build directory is `build-ci`, so a container run writes under
`build-ci/bench-runs/`, not `build/bench-runs/`:

- the log is `build-ci/bench-runs/<VERSION>.log`;
- each group's fragment is `build-ci/bench-runs/v<VERSION>/<GROUP>/`.

Each worktree builds and measures in its own `<worktree>/build`, which is the
directory `just-makeit bench` measures. The pyext build, the measurement and
the compiler the run records all name that directory. The run's log has a line
per worktree giving the `DOPPLER_NATIVE` value its CMake cache was configured
with, so the portable and native builds can be told apart from the log.

To assemble, run `make bench-assemble VERSION=X.Y.Z BUILD_DIR=build-ci` on the
box that ran the groups. That reads `build-ci/bench-runs` only. A plain
`make bench-assemble` reads `build/bench-runs`, where an earlier host run's
fragment for the same version may sit, and would publish that one. To assemble
in another clone, copy the group directories into its `build/bench-runs/` after
checking that it holds no older fragment for the same version.

The image run's venv is `/tmp/doppler-bench-venv` inside the container, set by
`UV_PROJECT_ENVIRONMENT` in the wrapper's `CI_BENCH_EXTRA`. It does not outlive
the container, and nothing in the bind mount links out to its interpreter, so
the host never sees a dangling venv from a bench run. The checkout's own
`.venv` is not read or written by a bench run. Each run builds its venv from
uv's cache in `build-ci` (a sync, with no package download) and downloads its
Python once, because uv's Python install is kept in the container's `/tmp`
(#3589). A preflight and an interleaved run each build their own venv.

Releases are measured in this image because it fixes the compiler and the
libraries. It does not fix the kernel, which is the machine's: that can differ
between two releases, and rows that use files depend on it most. A function
that spends its time in the system's math library (`libm`) moves with the
system instead, under one doppler binary. Its label says `libm = true`, and
the benchmarks page lists those rows. To see a function's share, run
`perf record` on a program that calls only it, then `perf report --sort dso`,
and set the field at about half or more.

The host-side gates apply inside the container: the governor, the load and the
platform profile. The host passes its profile as `BENCH_PLATFORM_PROFILE`, or
`absent` when it has no profile file, and an empty value refuses. A build whose
compile database records no compiler refuses the run before anything is
measured.

### A release measured on several boxes

A release set can be measured by one box per group and assembled. Each
box's result is a **fragment**: the same four files a single-box run
publishes (`portable.json`, `portable-c.json`, `native.json`,
`native-c.json`), holding only the rows its group owns, under
`build/bench-runs/v<ver>/<group>/`. Each file's `doppler_meta` carries four
keys beside the usual ones: `group`, `machine` (the group's label),
`commit` and `toolchain`. Fragments are not committed. The published set is
the record.

**Getting the fragments to the assembling clone.** Fragments are not
committed, so each box's `build/bench-runs/v<ver>/<group>/` is copied into one
clone's `build/bench-runs/v<ver>/`, one directory per group, before the
assembling command runs there. That copy is the only route, and it takes the
group's `raw/` with it, because raw sits under the group. The assembler reads
only each group's four fragment files and refuses a missing group, a doubled
group or a mixed commit, and names it.

```text
make bench-assemble VERSION=<ver>
```

`scripts/bench_assemble.py` concatenates the fragments' `benchmarks` arrays
into `benchmarks/published/v<ver>/` and merges their meta. It converts no
value. The set it writes is stamped method 2, and its `doppler_meta.groups`
names each group's machine label, commit and toolchain.

It writes nothing, exits 2 and names each problem when the fragments could
not be one release:

| refusal                              | what it means                                                                     |
| ------------------------------------ | --------------------------------------------------------------------------------- |
| not a fragment                       | a file is missing or not JSON, or its meta lacks one of the four keys             |
| a fragment disagrees with itself     | its four files differ on group, machine, commit or toolchain                      |
| mixed commit                         | two fragments measured different commits                                          |
| missing group                        | a group `groups.toml` lists has no fragment                                       |
| doubled group                        | two fragments claim one group                                                     |
| unknown group                        | a fragment claims a group `groups.toml` does not list                             |
| toolchain difference                 | a toolchain key differs between groups and is not declared                        |
| toolchain has no python              | a fragment names no interpreter; every fragment must name one                     |
| no fragments dir                     | `build/bench-runs/v<ver>/` does not exist: no group has written a fragment        |
| no machine_info                      | a group's `portable.json` carries no `machine_info`                               |
| value outside the declared list      | a measured value is not in its key's `values`, and the groups disagree on the key |
| declaration with no values or reason | a `[toolchain.<key>]` table lacks `values`, or lacks a `reason`                   |
| python differs                       | two groups measured on different interpreters: `python` is never declared         |
| foreign row                          | a fragment holds a row its group does not own                                     |
| hostname                             | a fragment document has a hostname key, or a value holding this box's name        |
| already published                    | `benchmarks/published/v<ver>/` holds a set: a release is never rewritten          |

A row's owner is decided by `bench_select.owns`, the predicate a `GROUP=`
run selects with, and a row is read under its current name through
`benchmarks/renames.toml`. So a fragment and its group cannot disagree
about a row, and a renamed row stays with the group that holds its new
name.

**A toolchain difference between boxes is declared, with a reason.** The
declaration is a table in the hand-owned `benchmarks/machines.toml`, one
per toolchain key that may differ, listing the values it may take:

```toml
[toolchain.compiler]
values = ["cc (GCC) 16.2.1 20261122", "cc (GCC) 16.2.1 20261201"]
reason = "a compiler point release; one commit measured equal on both"
```

`python` is the exception: it is one per set, so no declaration can allow a
difference. The toolchain keys the assembler checks are `compiler` and
`python`. Keys a fragment records but does not check are listed in #3679.

A table with no `values` or no `reason` is refused. A measured value is
checked against its key's `values` only when that key differs between groups:
with the key equal on every box, the value is not compared with the list, so
three boxes all on one unlisted compiler pass. A key that differs and is not
declared is refused, and with no file every difference is refused.

`make lint` holds a published method-2 set to its own record
(`bench_assemble.py --check-published`, inside `bench-coverage-check`):
every row is owned by one group in `doppler_meta.groups`, each group's row
count equals `rows` in the `groups.toml` of the commit the set measured,
and no document has a hostname key at any depth. A set stamped before
method 2 is not checked.

Each box writes its fragment with the same target, naming its group:

```text
make bench-interleaved VERSION=<ver> GROUP=<group>
```

It measures only the group's rows, alternating the portable and native
builds as a release run does, and writes the four files above. The
fragment's machine label is the group name: a box measures one group.
A fragment never carries the box's hostname: `publishable` strips
`machine_info.node` before the file is written. Pass 1's inner `make bench`
runs with `GROUP=` set, so its rows are the group's; a re-run pass names its
units instead, with no `GROUP=` (a group run of a subset fails its row count).
`ROW=` is cleared in both.

**The measurement clone.** A box with no GitHub key measures from a git
bundle, and the bundle has to carry two refs: `HEAD`, the commit being
measured, and `refs/remotes/origin/main`, the base the check holds it to.
Without the second ref `make bench-commits-check` reports "not checkable"
instead of a verdict. With it, the verdict is decisive in the clone:

```text
git bundle create <file>.bundle HEAD refs/remotes/origin/main
git clone <file>.bundle work && cd work
git checkout --detach <commit>
git update-ref refs/remotes/origin/main <main's sha from the bundle>
```

A published set is measured on a commit `origin/main` already has. A commit
that is not on main (or on no remote branch) is refused by the check, so a
release run comes after its PR lands, on the commit main holds. A run on an
unlanded commit is a measurement, and its refusal stands as a refusal.

**What a run's time is made of.** `wall_s` in `benchmarks/groups.toml` is
one full pass of the group on one build. A release run is one full pass per
build, plus the re-runs of the units that moved, so its wall time is not a
multiple of `wall_s`. The run has two parts: the two worktree builds, each
timed in `build_s`, and the pass loop, timed in `run_wall_s`. The summary's
*run wall* is `run_wall_s`, so it does not include the builds. Each pass's jm
build step is inside that pass, and its time is in `jm_build_s` in the table
above. The run's timing record, and the units each pass ran, are in
`build/bench-runs/v<ver>-timing.json` (see the table above). The summary at
the end of the log prints the units each pass re-ran as a count, the run's
wall time, and the regression candidates, each with the machine that measured
its previous number.

**A failed re-run pass stops the run.** Nothing is published: pass 1's
finished measurement is discarded with the rest, because a set is written only
when every pass it needs has finished. The timing record still lists the
passes that finished, so a reader can see how far the run got. Measure again.

**Fragments name their re-runs.** Each file's `doppler_meta.rerun` holds the
rule it was measured under (`cap`, `threshold`, `one_sided`, `reference`, the
version of the previous number; `one_sided` is `false`, the trigger is
two-sided) and `passes`: the number of passes each row that was
re-run got. A row measured in one pass only is not listed. In a grouped set,
each group's record sits at `doppler_meta.groups.<g>.rerun`, and each file
carries only its own record there, not the other three files'.

**The previous number** is a row's value in the last published set, whoever
measured it. A grouped set names the machine of each group in its meta; a
single-box set names none, and the summary says so with its version, so a
difference between machines reads as one rather than as a regression.

**The bench interpreter is declared.** `benchmarks/machines.toml` holds
`[bench] python`. The gated bench targets read it: the goals named in
`BENCH_GOALS` in the Makefile (`make bench`, `bench-interleaved`, `bench-ab`,
`bench-levels`, `bench-preflight`, `bench-publish`). `bench-rx` delegates to
`bench` (`$(MAKE) -s bench BENCH_ARGS=...`), so it is gated with it. `python3 scripts/python_versions.py --bench` reads it and asks the `.venv`'s own
interpreter for its exact `3.N.M`. A venv on another patch refuses the run,
naming both, and is not kept. A venv whose interpreter is missing (its link no
longer resolves, as a venv left by an earlier container does) is rebuilt by the
Makefile's probe on the newest patch of its minor version, and then the gate
refuses it, naming the venv that was rebuilt. To clear the refusal, remove
`.venv`: the next gated run creates it on the declared interpreter, because a
gated goal takes `[bench] python` before the `--dev` probe runs. Setting
`UV_PYTHON=<declared>` by hand does the same, and the refusal names it.

A fresh clone's `make bench-ready` (the page's first step), `make bench-env`
and `make bench-pin-check` create no `.venv`: none of them reads the
interpreter, so they skip the probe that would otherwise create one. The skip
is pinned by `test_a_goal_that_reads_no_interpreter_makes_no_venv` in
`src/doppler/tests/test_bench_ci_run.py`. Any other make run on a clone with `uv` on `PATH` still creates a `.venv` on
the dev default before its recipe runs (#3305), and a gated goal then refuses
it, so remove it as above. `bench-python`, `bench-stream` and `bench-run-check`
do not check the interpreter, and no other target delegates to a gated target.
The check is exact to the patch, not the minor.

**The launch state is recorded.** Each `make bench-interleaved` log opens
with the 1-minute load and the top processes by CPU at launch. The gate
refuses a launch at a 1-minute load of 1.0 or more; a run that starts close
to it records how close.

**Recorded but not checked across groups.** The assembler compares
`compiler`, `python` and the commit across groups, and no other key that
`collect_meta` writes. Issue #3679 lists every other key with whether it is
recorded and what checking it would need.

______________________________________________________________________

## Comparing snapshots

```sh
# Compare two Python snapshots with pytest-benchmark's built-in tool
uv run pytest-benchmark compare \
    benchmarks/history/20260501T000000Z.json \
    benchmarks/history/20260519T120000Z.json

# Quick diff — ops (samples/sec) for every entry shared by two snapshots
python3 - \
    benchmarks/history/20260501T000000Z-c.json \
    benchmarks/history/20260519T120000Z-c.json <<'EOF'
import json, sys

def load(path):
    with open(path) as f:
        d = json.load(f)
    return {b["name"]: b["stats"]["ops"] for b in d["benchmarks"]}

a = load(sys.argv[1])
b = load(sys.argv[2])
for name in sorted(a.keys() & b.keys()):
    pct = (b[name] - a[name]) / a[name] * 100
    print(f"  {name:<52s}  {pct:+.1f}%")
EOF
```

The `-c.json` files share the same top-level schema as the Python files
(`machine_info`, `commit_info`, `benchmarks`, `datetime`) so the same
tooling works on both.

### Comparing two commits: `make bench-ab`

A performance PR has to show that B is at least as fast as A on every row
it touches. `make bench-compare` cannot settle that (the two snapshots were
taken minutes apart, and the drift lands on one side), and
`make bench-interleaved` measures portable against native builds of ONE
commit. `make bench-ab` is the A/B:

<!-- docs-snippet: no-exec=builds two worktrees and runs the suite K times on a bench box -->

```sh
make bench-ab A=origin/main B=HEAD K=5 BENCH_ARGS="--c-only async_dsss_pool"
```

It builds A and B at the same flags (`BUILD=portable`, the default, or
`native`) in two throwaway worktrees, and alternates them K times (A then B
on even passes, B then A on odd), pinned to the fastest core class. Per row
it reports each side's min of the K best rounds, their ratio B / A, the
ratio of the two medians, the spread of the passes ((max − min) / min, the
wider side's), and the tolerance the verdict used:

| verdict   | when                                                              | fails the run |
| --------- | ----------------------------------------------------------------- | ------------- |
| TIE       | the two mins differ by no more than the tolerance                 | no            |
| FASTER    | B's min is below A's by more than that, and its median by over 1% | no            |
| SLOWER    | B's min is above A's by more than that, and its median by over 1% | **yes**       |
| UNSETTLED | the mins and the medians disagree (below)                         | no            |
| MISSING   | A measured the row and B did not                                  | **yes**       |
| NEW       | only B measured it                                                | no            |

**The tolerance** is the larger of the two bands, and never less than 1% of
A's min. Each part is set by a measurement:

- **The band is the gap between the two best passes, not the full max −
    min.** One slow pass widened a max − min band enough to hide a 50%
    regression as a TIE (#2771). At K = 2 the two best passes ARE the max
    and the min, so `bench-ab` refuses a K under 3.
- **The 1% floor is twice the bias two checkouts of ONE commit show.** A
    null run, the same commit as A and B on the bench box at K = 5, read every
    B pass of two rows above A's best, 0.36% and 0.54% apart. That is a steady
    effect of the checkout, which no band over passes can see. A real
    slowdown under 1% therefore reads as a TIE.

**The medians have to agree with the mins.** Where the mins moved and the
medians did not, or where the mins tie and B's median is over 5% slower, the
row is UNSETTLED: it does not fail, and both numbers are in the table. A min follows one unusually
quick pass, and the band sees it only when the second-best is far from it. A
search push on every thread read 9.7 and 8.6% slower in two runs that way,
where its median was 0.5 and 5.1% faster
([#4158](https://github.com/doppler-dsp/doppler/issues/4158)). The rule was
chosen on runs of one commit against itself, where every SLOWER is false,
with one side scaled for a slowdown that is there:

| B is called slower, K = 5   | same code | 3% slower | 5% slower |
| --------------------------- | --------: | --------: | --------: |
| **x86-64, one run**         |           |           |           |
| the mins alone              |      1.7% |     95.8% |     97.5% |
| **the mins and medians**    |  **0.9%** | **94.5%** | **97.0%** |
| the medians alone           |      4.7% |     97.5% |     98.9% |
| a rank test and the medians |      0.8% |     89.3% |     92.7% |
| **x86-64, in both runs**    |           |           |           |
| the mins alone              |      0.2% |     93.3% |     96.0% |
| **the mins and medians**    |  **0.1%** | **91.3%** | **95.1%** |
| the medians alone           |      1.3% |     95.8% |     98.1% |
| a rank test and the medians |      0.0% |     82.2% |     87.2% |
| **ARM64, one run**          |           |           |           |
| the mins alone              |     10.1% |     73.4% |     84.4% |
| **the mins and medians**    |  **6.9%** | **69.7%** | **82.9%** |
| the medians alone           |     21.1% |     87.0% |     93.9% |
| a rank test and the medians |      3.2% |     59.0% |     75.1% |

`make bench-ab-replay RUNS="aa1.json aa2.json"` prints these from the `JSON=`
files of such runs. The x86-64 ones are two whole-suite runs of 86c221368, 884
rows each. The ARM64 ones are three narrower runs of 265aba231 and fe0beb5a6,
173 rows in all, on a machine whose passes spread far more: there one run
settles little. Each row is read both ways round. The rank test is one-sided
Mann-Whitney at 5%; with five passes a side it has little to rank.

**What it misses.** On the x86-64 runs 46 readings of 3,536 with a true 3%
slowdown read SLOWER by the mins alone and do not now, and 20 with 5%. In
most of them A's own passes were spread over more than 5%. A slowdown that one
pass escapes ties the mins, whatever its size, and reads UNSETTLED past 5% by
the median; under that it is a TIE. The 5% is the parallel mode's floor for a
median. On identical code that adds 4 to 7 rows of 884 a run; at 1% it would
add 25 to 42, too many to read.

`JSON=out.json` keeps the table for a PR body. It writes nothing under
`benchmarks/published/`, and nothing in CI runs it.

**A SLOWER row needs a second run to confirm it.** A performance PR is
judged by a `bench-ab` run of its main base (A) against its head (B), kept
with `JSON=first.json`. A clean run ends there. The band and the 1% floor
hold each row's chance of a false verdict to about 1%, but over some 880
rows that still flags rows on identical code: before the medians counted,
an A/A run of one commit on a pinned box read 11 SLOWER and 16 FASTER
(#2984). So when a row reads
SLOWER, rerun the pair against the first run's JSON, narrowed to the
flagged components if you like (`BENCH_ARGS="--c-only <component>"`,
minutes instead of hours):

```text
make bench-ab A=origin/main B=HEAD CONFIRM=first.json
```

| a row SLOWER in one run, in the other | verdict                                      | then                                   |
| ------------------------------------- | -------------------------------------------- | -------------------------------------- |
| SLOWER too                            | SLOWER                                       | a regression: find it before merging   |
| TIE, FASTER or UNSETTLED              | the rerun's; UNCONFIRMED if that read SLOWER | passes; quote both runs in the PR body |
| not measured in the rerun             | UNCHECKED                                    | fails: absent is not a pass            |

The confirm run is refused when its first run compared other commits or
used another `BUILD`. A row SLOWER in the rerun that the first run did not
measure has nothing to confirm it and fails. A confirm run's own JSON can serve as the next
`CONFIRM=`; a row it marked UNCONFIRMED or UNCHECKED still counts as
flagged there.

A pair against an older base, such as the start of a multi-PR step, shows
the step's total effect. That is a characterization for the changelog, and
it gates nothing.

**An FFT row can move with the plan's heap position alone.** At the
complex-float lengths pffft does not take, the transform runs through
buffers the plan allocates, and the same code runs faster or slower
depending on where they land. Over 22 such lengths, the slowest of 8 heap
positions was on average 10 to 12% slower than the fastest in a native
x86-64 build (more at some lengths), about 2% in a portable one, and under
1% on aarch64
([the table](https://github.com/doppler-dsp/doppler/issues/3780#issuecomment-7937069591)).
So compare these rows with `make bench-ab` at its default
`BUILD=portable`, not from one timing of a native build. Under
`BUILD=native`, a difference of that size at one length is not by itself
evidence that the code got slower or faster.

#### `PARALLEL=1`: A and B at the same instant

The sequential run alternates A and B, so each side is measured minutes
apart from the other. A relative time (B / A) is only as good as the two
sides' shared conditions, so `PARALLEL=1` runs them at the same time:

```text
make bench-ab A=origin/main B=HEAD K=5 PARALLEL=1
```

- **Pairs within one core class.** The machine's core classes are read from
    cpufreq (`bench_report.cpu_classes`). Within each class the physical cores
    are taken two at a time, one logical CPU each, and the sibling of each core
    is left idle. A pair never straddles two classes: a Zen 5 core against a
    Zen 5c one is a gap no swap cancels. A pass runs A on one core of its pair
    and B on the other, and the orientation alternates by wave and pair, so
    the low CPU of a class (which takes the interrupts) is not always A's.

- **Two builds, one per commit.** Each checkout is built once, unpinned,
    before the first timed pass. Every pass runs in its side's tree under its
    own snapshot tag (`jm bench --tag`), and its snapshot is found by that
    name, never by mtime.

- **The proof of one build.** The run records every file under each built
    tree (size and mtime) after the up-front build, and again after the last
    pass. Snapshots and Python caches are excluded, since a pass writes them.
    A build output that moved, appeared or vanished refuses the run and names
    the file. The proof is this mode's: a sequential run takes none.
    **The depend-scan exception.** Each pass runs `cmake --build` (jm bench
    does this on every call, and jm has no run-only option), and CMake
    rewrites its dependency-scan state, `compiler_depend.make` and
    `compiler_depend.internal` under each `CMakeFiles/<target>.dir`, even when
    it compiles nothing. Those two names are counted apart as "depend-scan
    file(s) rewritten" and do not refuse. Every object, library and
    executable stays under the strict rule. On a K = 5 null at 10478e7a6
    the scan files were 2380 of 20437 tracked files, and every file that
    moved.
    A refused run still writes its JSON with `"refused": true`, the moved
    files, and every pass it measured, and renders no verdict table.

- **The paired verdict.** Each pass gives one B / A ratio per row. The
    row's value is the median of its K ratios, its band the spread of them with
    the lowest and highest dropped, and its verdict is SLOWER or FASTER when
    the median is further from 1 than the larger of the band and `PAIRED_FLOOR`.
    K is at least 4, so there is always an outlier pass to drop; at K = 3 one
    outlier would be the band, and `[1.5, 1.5, 3.0]` would read as a TIE.
    Each core class's own median is printed beside it, so a change that helps
    one core type and hurts the other is visible. A row paired in fewer than K
    passes is a named problem that fails the run, after the table (whose `n`
    column shows the short row) and the JSON are written.

- **Why a median of paired ratios, not a min.** The sequential verdict takes
    each side's fastest pass, so one fast pass on one side sets the row. The
    confirm of `c:wfm_writer::raw ci16 (quantise)` shows it: A's five passes
    were 395.079, 317.993, 421.360, 395.259 and 395.128 us, and A's min of
    317.993 us, one pass, read against B's min of 400.187 us as SLOWER at
    1.258. The rerun's A min was 395.559 us and B's 395.127 us, a TIE at 0.999.
    A paired ratio is taken within one pass, so a fast pass on one side is
    one ratio among K and the median does not move with it.

- **What the mode is for, and what it is not.** The parallel mode is a
    read of about 20 minutes whose floor is a hard 5% (`PAIRED_FLOOR`): no
    smaller shift is reported, however tight a row's band. It is
    not a replacement for the sequential gate on a performance PR, which
    resolves about 1%. The two nulls (A = B on identical code) side by side:

    | Null (identical code), K = 5             | Rows       | SLOWER | FASTER | Floor |
    | ---------------------------------------- | ---------- | ------ | ------ | ----- |
    | Sequential, 11 and 16 of about 884       | about 884  | 11     | 16     | 1%    |
    | Parallel `ab-par-null3`, A = B 1872ca682 | 949 paired | 4      | 0      | 0.05  |
    | Parallel `ab-par-null4`, A = B b25a51ed9 | 954 paired | 5      | 6      | 0.05  |
    | Parallel `ab-par-null5`, A = B 1872ca682 | 949 paired | 2      | 3      | 0.05  |

    The parallel counts are each run's single-CPU paired rows; its 29
    threaded rows are excluded (below).

- **The floor is policy.** `PAIRED_FLOOR` is 0.05: the smallest shift
    parallel mode reports, by the rule that a bench shift under 5% is recorded,
    not chased, unless a bug is suspected (#3104). A smaller shift needs the
    sequential mode, whose floor is 1%. The floor is not fitted to a null; the
    three parallel nulls above characterize it. At 0.05 they flag 4, 11 and 5
    rows, on 20 different rows, and no row is flagged in two runs. One run's
    flag is therefore noise until a `CONFIRM=` rerun flags it again, and that
    rerun, not the floor, is what keeps single-run noise from failing a
    comparison. The per-row lists are
    [on #3638](https://github.com/doppler-dsp/doppler/pull/3638#issuecomment-7581140419),
    and the counts above are
    [their recount](https://github.com/doppler-dsp/doppler/pull/3638#issuecomment-7584437162)
    with every row read under its current name.

- **Multi-threaded rows are not paired.** A row whose name declares
    `threads=<N|all>` with any count but 1 (`all` and `0` are every online
    core) is timed on one CPU here, so it measures contention. The count is
    read from the row's name with the regex `make lint`
    (`lint-bench-threads`) holds declarations to (#3671); the snapshot
    keeps no other record of it. The gate reads per file, so a second
    threaded row in a file that already declares one is not caught
    (#3672). Such a row is listed as `UNPAIRED-THREADS`, and it is
    excluded from the verdict and from the run's failures, unless every
    row judged is threaded or ran on one side only: then nothing was
    paired, the run prints how many rows are threaded and how many ran on
    one side only, and exits 1. Each null holds 29: the async DSSS pool's 18
    (`threads=4` 14, `threads=10` 2, `threads=16` 2), correlator's 8, the
    ring buffer's producer row, the receiver's search and the Python
    delay-Doppler map. `threads=1` stays paired.

- **What K buys.** K is the number of ratios each row gets. With P pairs
    the passes run in waves of P, and `pair_schedule` swaps every pair's sides
    from one wave to the next, so a pair's core bias falls on A and B in
    turn (K at most P is one wave, which never swaps). The median and the
    band are taken over those K ratios, the band after dropping one at
    each end; the 5% floor does not depend on K, it is policy.

- **Shared L3 within a pair.** Two pairs can share a cache complex, so one
    pair's load reaches another's. This is symmetric within a pair. It is not
    measured apart: the parallel nulls include it in what they flag.

- **A benchmark that writes a fixed path outside its tree.** Concurrent
    passes share the filesystem, so a benchmark that writes a fixed name
    under `/tmp` collides with its own copies (#3640).
    `make lint-fixed-tmp-paths` refuses such a literal in the tree, and
    `PARALLEL=1` runs the same check on each side's commit before
    building, so an older A that predates the gate is refused with the file
    named. Shapes the scan does not see are #3675.

- **A failed pass stops its wave.** The first failed pass kills the other
    passes of its wave by pid (each runs in its own session, so its whole
    `make` tree goes), and the run exits naming the failed pass, its side
    and CPU. No JSON is written: a run with a missing pass is not a result.
    Ctrl-C, SIGTERM and SIGHUP do the same to every build and pass still
    running (each leads its own session, which never receives them), remove
    every worktree made so far, and exit 128 plus the signal's number. A
    worktree the removal could not take is named, not reported removed. A
    second signal does not cut that cleanup short (the removal runs outside
    the terminal's process group too), and a signal ignored when the run
    started stays ignored, so `nohup make bench-ab PARALLEL=1 &` outlives
    its SSH session as a sequential run does. `Ctrl-\` (SIGQUIT) is not held:
    it ends bench-ab at once and may leave its builds and passes running in
    their own sessions (each writes to a pipe bench-ab no longer reads, so
    it may die at its next write), and its worktrees in place. `PARALLEL=1` refuses, by name and before any build,
    on a platform without `os.killpg`, sessions or `sched_setaffinity`. `git worktree list`
    names the worktrees (`doppler-bench-ab-<side>-…`), and
    `ls -l /proc/*/cwd 2>/dev/null | grep doppler-bench-ab-` the processes
    still running in them.

- **A container cannot run it.** A machine or container without cpufreq has
    no core classes to pair within, and `PARALLEL=1` refuses with that as the
    reason. Use the sequential mode there.

A confirm run (`CONFIRM=`) must use its first run's mode: a parallel verdict
is a median of paired ratios and a sequential one is a min over passes, so
the two are refused against each other.

## Levels: the rows that answer at two floors

Some rows read a different floor per process: one start's minimum lands at
one level and a fresh start at another. The levels table lists them. It is
`benchmarks/levels/raw/<variant>.json`, one committed file per build variant
(`portable` or `native`), and `benchmarks/levels.toml`, generated from those
files. Each raw file holds every start's minimum for every row, in full, plus
its meta: the commit measured, the variant, the CPU model, the pinned cpus,
the starts, the command and the date. A hostname is never recorded.

Measure a variant on the box that will hold the record. A full run replaces
the variant's raw file and regenerates the table; commit both.

```text
make bench-levels VARIANT=portable
make bench-levels VARIANT=native
```

A narrowed run (`COMPONENTS=`) or one that dropped starts is partial. It is
written under `build/bench-runs/`, and the committed record and the table are
left alone.

To regenerate the table from the committed raw files, without measuring:

```text
make bench-levels-table
```

`make lint` runs the gate: it fails unless `levels.toml` is the byte-for-byte
regeneration of the raw files, and unless each raw file names its commit. An
edited value, a file for the wrong variant or a missing commit is refused.

______________________________________________________________________

## See also

- [Adding a Module](adding-a-module.md) — full workflow for new components
- [jm_bench.h source](https://github.com/doppler-dsp/doppler/blob/main/native/benchmarks/jm_bench.h) — header-only implementation
- [just-makeit docs](https://just-buildit.github.io/just-makeit/) — scaffold, upgrade, and bench commands
