---
description: "the two ways doppler runs one computation on several threads: what each promises, every cost it charges and what measures it, and why the pool wakes only the helpers a run can use and never spins"
---

# Worker threads — the parallel-for and the pool

Some kernels are many independent pieces: the sources of a scene, the rows
of a correlation map, the receivers of a pool. This page is about running
the pieces of **one** call on several threads. Separate callers on separate
threads is a different subject, and [Threading](threading.md) owns it.

The contract lives in `native/inc/doppler/dp_parallel.h`, over the platform
primitives in `native/inc/doppler/dp_thread.h`: POSIX threads on Linux and
macOS, and the Win32 equivalents on Windows. The contract is the same on all
three, and CI builds and runs its tests on Windows too. This page explains
the reasoning they assume.

## Who calls it

| caller                      | the pieces                          | how often it fans              |
| --------------------------- | ----------------------------------- | ------------------------------ |
| the waveform planner        | sources, instances, blocks of a sum | a few times per plan or render |
| `Corr2D` and `DelayDoppler` | chunks of rows, then of columns     | on every execute               |
| the correlator's search     | Doppler rolls, or finer tasks       | on every epoch or block        |
| `AsyncDsssPool`             | receivers                           | on every push                  |

The last column decides between the two primitives. Every caller also has to
answer the same two questions: is this work worth handing out, and to how
many?

## Two primitives, one contract

`dp_parallel_for()` creates its helper threads, runs, and joins them, all
within the call. It leaves nothing behind, and it pays for a thread creation
per helper every time. It suits a fan-out that happens rarely.

`dp_pool_run()` runs on a `dp_pool_t` whose helpers were created once and
are parked on a condition variable between runs. It pays for a wake instead
of a creation, and the pool holds its threads while it is idle. It suits a
fan-out that repeats.

One primitive would serve one of the two badly. Hiding a pool behind
`dp_parallel_for()` would also need an owner, a lifetime and a lock for it,
all global to the process.

Both promise the same thing:

- **Every index once.** `body(i, ctx)` is called for each `i` in `[0, n)`,
    each by exactly one thread, in no promised order.
- **Nothing runs after the return.** The call comes back when all `n` have
    finished.
- **The same bytes as the serial loop**, provided `body` writes only to
    outputs that belong to its own `i`, and reads only what no other index
    writes. The primitive schedules; it never combines. A caller that sums
    across indices does so afterward, in index order.
- **The range always completes.** The caller is itself a worker, so a
    helper that cannot be created makes a run slower, never shorter.

The work runs on the calling thread alone when `n` is 1, when one worker is
asked for, when the pool is `NULL` or has no helpers, and when no helper
could be created. A component can therefore hold an optional pool and call
`dp_pool_run()` without a branch.

A pool is **not reentrant**: one run at a time, from one thread.

## What it costs

With `T` workers (the caller included), `n` items and `W` of work in each,
the ideal time is `n * W / min(n, T)`. Everything above that is cost.

| term                     | who pays, and when                                       | what measures it                                                    |
| ------------------------ | -------------------------------------------------------- | ------------------------------------------------------------------- |
| create and join          | `dp_parallel_for()`, per helper, on every call           | a call with no work, per helper                                     |
| create and destroy       | the pool's owner, per helper, once                       | each of the two calls, per helper                                   |
| dispatch                 | the caller of `dp_pool_run()`, on every run              | a run with no work, back to back and after an idle gap              |
| wake latency             | each helper, before its first item                       | the caller's stamp to each helper's first item, by order of arrival |
| a wasted wake            | a helper, after a run it was too late for                | processor time against wall time                                    |
| waiting for the last one | the caller, when shares or cores are uneven              | wall time against the ideal, beside each helper's first-item time   |
| memory                   | the pool's owner, per parked helper, for the pool's life | resident memory before and after                                    |

**The idle gap matters.** Helpers that are still awake from the last run
hide most of the dispatch cost, and it returns once they park
([#2696](https://github.com/doppler-dsp/doppler/issues/2696)). A benchmark
that fans back to back therefore flatters a caller that fans once per frame,
and every figure has to say which of the two it is.

**Processor time is a cost of its own.** A run can be faster on the wall
while using more of the machine, so both are reported.

**The number that decides is the break-even work per share**: the smallest
time of work per worker at which the fan-out beats the serial loop by 1.2
times, and above which it never loses. The margin is there because a gain
inside the run-to-run spread is not a gain: a split taken at exact
break-even would lose about as often as it won. It is a time, not an item
count, so on a given machine one measurement serves every caller. Each
caller converts it to its own units of work.

## The decisions

**A run wakes only the helpers it can use.** The caller takes one of the `n`
items, so at most `min(n - 1, helpers)` others can help. Waking every helper
makes a run's cost grow with the size of the pool instead of the size of the
work ([#2696](https://github.com/doppler-dsp/doppler/issues/2696)).

**A slot is a count, not a thread.** A run offers that many slots, and any
helper may take any of them, or more than one. Assigning a slot to a named
helper would make the run wait for that thread to be scheduled while another,
already awake, stood idle. Between runs the slots taken equal the slots
offered, so the count alone keeps a late helper out of a run that has ended.

**The caller does not wait for a helper that never started.** Once the
caller finds no items left, it withdraws the slots nobody has taken and
waits only for helpers that are inside the run. The cost is moved rather
than removed: the late helper still wakes, finds nothing offered, and parks
again, on its own thread and after the call has returned.

**Nothing spins.** Helpers and caller sleep on condition variables. Neither
busy-waits, and neither spins briefly before parking. Spinning would buy a
faster start with a whole core, taken from whatever else the machine is
running, and a library cannot know that the core is free. Work too small to
pay for a wake stays on the caller instead.

**Every dispatch site gates on its work, with one named constant.** Below
the constant the site runs serially. Above it, the site asks for no more
workers than the work can keep busy. The gate belongs to the site because
only the site knows what an item costs: the primitive sees a function
pointer and a count. `PLAN_RENDER_PARALLEL_MIN` in
`native/src/wfm/wfm_plan.c` is the pattern.

**One rule resolves a thread count.** Zero or less asks for every processor
the process may use, the result is capped at the most workers that could be
handed work, and it is never below one.

**Fan-outs do not nest.** A body must not start a run on the pool it is
running on: that breaks the one-run-at-a-time rule. A separate pool inside
each body is legal, and asks for up to `T * T` workers on `T` cores. Fan out
at the outermost level that has enough independent work, and give everything
inside it one thread.

**One state per worker.** Two threads never share an object that keeps
scratch. The contract passes `body` an index and no worker number, so a
caller splits its work into at most `T` chunks and gives each chunk its own
state, or has a chunk claim a free one. Either way the result cannot depend
on which thread ran what.

## What is still slow

`DelayDoppler` does not yet gate its dispatches, so a short frame is slower
on a pool than on one thread: its runs hold less work than a wake costs
([#3770](https://github.com/doppler-dsp/doppler/issues/3770)). That is the
missing gate above, not a property of the pool.

A processor quota, unlike an affinity mask, is not read when counting
processors, so "every core" can ask for more than a container may use
([#2687](https://github.com/doppler-dsp/doppler/issues/2687)).

## The unknowns

Nothing on this page assumes a value for these, and they may differ by
machine:

- the break-even work per share, for each primitive, worker count and idle
    gap;
- how wake latency grows with a helper's order of arrival;
- how much of the cost under WSL2 belongs to the virtual machine, which only
    a native Linux run beside it can separate;
- what a Python thread pool over calls that release the GIL costs for the
    same work.

## What holds the contract

`native/tests/test_dp_parallel.c` tests the contract, and runs under the
thread sanitizer in `make test-tsan`.
`native/tests/test_dp_parallel_faults.c` holds what an ordinary run cannot
show, by counting and refusing the thread calls: how many helpers are
created, joined and signaled, that a refused one loses no work, and that a
run returns when no helper starts.
`native/tests/test_dp_cpu_count.c` tests the processor count, and
`native/tests/test_dp_thread_sleep.c` the sleep.
