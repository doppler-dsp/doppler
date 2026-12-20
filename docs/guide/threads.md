---
description: "Run one computation on several threads: from how much work it pays, a thread a lane or a split inside one object, the C pool and parallel-for, gating a dispatch, and testing the result"
---

# Threads — splitting work that has to keep up

Several threads help when the work has independent pieces and each piece is
long enough to be worth handing out. This page says how long that is,
measured, and which of doppler's ways to fan out fits which program. Who may
call one object from which thread is a different question, with its own page:
[Threading](../design/threading.md).

## The rule

**A thread a lane, each with its own objects made with `nthreads=1`. The
split inside an object is for the caller with one lane.**

A lane is a stream of work that does not wait for the others: a receiver
channel, a beam, a block of frames. If a program has as many lanes as cores,
it is already busy, and splitting inside each lane only adds hand-offs. A
program with a single lane has cores standing idle, and `nthreads` is how one
call reaches them.

Never both at once: `N` lanes that each split `N` ways ask for `N * N`
threads.

## How much work is enough

Handing work to another thread costs a wake, and that cost does not depend on
how much work is handed over. So there is a smallest **share** (the work one
thread gets) below which the serial loop is faster. **A thread count you pass
to an object is a switch, not a hint:** `FFT` and `FFT2D` split every batch of
8 or more sequences when `nthreads` is above 1, however small, so the choice
is yours and these are the numbers to make it with. The tables give that
share in microseconds: the smallest at which the fan-out was at least 1.2
times faster than one thread, with no larger share losing to it. A range is
the spread over repeated passes, each with new threads. Take the upper end.

### A pool: `dp_pool_run`

The helpers are made once and sleep between runs.

<!-- threads:pool:start -->

| machine                    | threads | back to back | after 1 ms idle | after 10 ms idle |
| -------------------------- | ------- | ------------ | --------------- | ---------------- |
| x86, Linux                 | 2       | 4            | 30 to 400       | 12 to 410        |
| x86, Linux                 | 4       | 0.99 to 2    | 2 to 3          | 6 to 30          |
| x86, Linux                 | 8       | 0.99 to 3    | 3               | 2.4 to 9.9       |
| x86, Linux                 | 10      | 3            | 3               | 3 to 3.9         |
| x86, Linux                 | 20      | 3            | 3               | 3 to 9.8         |
| x86, WSL2                  | 2       | 39           | 200 to 310      | 370 to 400       |
| x86, WSL2                  | 4       | 19 to 20     | 100 to 120      | 110 to 120       |
| x86, WSL2                  | 8       | 9.4 to 11    | 100             | 39 to 92         |
| x86, WSL2                  | 16      | 9.4 to 10    | 28 to 40        | 40 to 100        |
| four-core ARM board, Linux | 2       | 30           | 40              | 200 to 400       |
| four-core ARM board, Linux | 4       | 6.1          | 6.1             | 99 to 200        |
| four-core ARM board, Linux | 8       | 10           | 10              | 38 to 40         |

<!-- threads:pool:end -->

### Threads for one call: `dp_parallel_for`

The helpers are created and joined inside the call, every time.

<!-- threads:parallel-for:start -->

| machine                    | threads | back to back | after 1 ms idle | after 10 ms idle |
| -------------------------- | ------- | ------------ | --------------- | ---------------- |
| x86, Linux                 | 2       | 40           | 120             | 120 to 560       |
| x86, Linux                 | 4       | 20           | 20 to 30        | 60 to 100        |
| x86, Linux                 | 8       | 12           | 30              | 30 to 120        |
| x86, Linux                 | 10      | 12           | 30              | 30 to 41         |
| x86, Linux                 | 20      | 30           | 30              | 30 to 40         |
| x86, WSL2                  | 2       | 39 to 98     | 400 to 410      | 550 to 1,200     |
| x86, WSL2                  | 4       | 38 to 40     | 120             | 190 to 200       |
| x86, WSL2                  | 8       | 29           | 100             | 300 to 310       |
| x86, WSL2                  | 16      | 29 to 30     | 32 to 100       | 280 to 290       |
| four-core ARM board, Linux | 2       | 100          | 400             | 400              |
| four-core ARM board, Linux | 4       | 60           | 60              | 200              |
| four-core ARM board, Linux | 8       | 100          | 110 to 120      | 300              |

<!-- threads:parallel-for:end -->

### A Python `ThreadPoolExecutor`

The same question for Python threads over calls that release the GIL, as
doppler's do. One item runs on the calling thread.

<!-- threads:executor:start -->

| machine                    | threads | back to back | after 1 ms idle |
| -------------------------- | ------- | ------------ | --------------- |
| x86, Linux                 | 2       | 100          | 1,000           |
| x86, Linux                 | 4       | 10           | 30              |
| x86, Linux                 | 8       | 10           | 30              |
| x86, Linux                 | 20      | 30           | 30              |
| x86, WSL2                  | 2       | 100          | 300             |
| x86, WSL2                  | 4       | 100          | 300             |
| x86, WSL2                  | 8       | 100          | 30              |
| x86, WSL2                  | 16      | 100          | 100             |
| four-core ARM board, Linux | 2       | 1,000        | 1,000           |
| four-core ARM board, Linux | 4       | 300          | 300             |

<!-- threads:executor:end -->

How to read them:

- **The idle gap counts.** A helper that has just finished is still awake, and
    one that has slept since the last frame has to be woken. A program that
    runs once a frame should read the columns on the right. A benchmark that
    calls in a tight loop measures the left one.
- **After an idle gap, expect a range.** Waking several sleeping helpers took
    up to five times longer in one run than in the next, on one machine and one
    build. That is why these tables give ranges, and why the
    [benchmarks](../benchmarks.md) have no row for many items after a gap.
- **The machine counts more.** Use the row nearest yours to decide whether to
    try, and time your own work to decide where to set the gate.

Making the threads has its own price, per helper, in microseconds:

<!-- threads:lifecycle:start -->

| machine                    | threads | make a pool | destroy it | `dp_parallel_for`, every call |
| -------------------------- | ------- | ----------- | ---------- | ----------------------------- |
| x86, Linux                 | 2       | 9           | 8.3        | 20                            |
| x86, Linux                 | 4       | 8.6         | 2.3        | 13                            |
| x86, Linux                 | 8       | 8.2         | 3.6        | 11                            |
| x86, Linux                 | 10      | 9.2         | 3.7        | 11                            |
| x86, Linux                 | 20      | 9.3         | 4.7        | 12                            |
| x86, WSL2                  | 2       | 55          | 200        | 250                           |
| x86, WSL2                  | 4       | 41          | 75         | 74                            |
| x86, WSL2                  | 8       | 24          | 55         | 48                            |
| x86, WSL2                  | 16      | 10          | 15         | 21                            |
| four-core ARM board, Linux | 2       | 39          | 90         | 160                           |
| four-core ARM board, Linux | 4       | 29          | 42         | 72                            |
| four-core ARM board, Linux | 8       | 48          | 44         | 85                            |

<!-- threads:lifecycle:end -->

## Which way to fan out

| you have                                  | use                                                     |
| ----------------------------------------- | ------------------------------------------------------- |
| several independent lanes, Python         | a Python thread a lane, objects made with `nthreads=1`  |
| several independent lanes, C              | a pool with one item a lane                             |
| one lane of large batches                 | `nthreads` on the object that does the batch            |
| many receivers on one input stream        | [`AsyncDsssPool`](dsss-receivers.md) and its `nthreads` |
| a fan-out that happens once, or rarely, C | `dp_parallel_for`                                       |
| a fan-out on every frame or block, C      | `dp_pool_run`                                           |
| shares shorter than the tables above      | one thread                                              |

## Two worked examples

### Lanes of small 2-D transforms

Eight lanes, each transforming its own 64 x 128 frames. Each thread makes its
own `FFT2D`, with one worker:

```python
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from doppler.spectral import FFT2D

LANES, FRAMES, SHAPE = 8, 20, (64, 128)
rng = np.random.default_rng(1)
x = rng.standard_normal((LANES, FRAMES, *SHAPE)).astype(np.complex64)


def lane(frames):
    plan = FFT2D(*SHAPE, -1, 1)  # this thread's own, one worker
    return np.stack([plan.execute_cf32(f) for f in frames])


with ThreadPoolExecutor(LANES) as ex:
    threaded = np.stack(list(ex.map(lane, x)))

serial = np.stack([lane(frames) for frames in x])
print(np.array_equal(threaded, serial))
```

```text
True
```

Each item handed to the executor is a whole run of frames, not one frame. A
64 x 128 transform takes tens of microseconds, and the table above says what
that is worth to an executor.

The two ways were timed against each other for
[#3746](https://github.com/doppler-dsp/doppler/issues/3746), from C, on a
four-core ARM board, with 4 to 16 lanes and two passes of each:

| how the cores were used       | speedup over one thread                       |
| ----------------------------- | --------------------------------------------- |
| a thread a lane, `nthreads=1` | 3.0 to 3.5 times; 2.3 in one pass of one grid |
| one at a time, split inside   | 1.8 to 2.8 times at 256 x 512                 |
| both at once                  | 2.8 to 3.0 times at 256 x 512                 |

The split was not measured at 64 x 128. That run used C threads. Python
threads add the executor's cost, which is why the example hands each one many
frames.

### A pool of receivers on one stream

[`AsyncDsssPool`](dsss-receivers.md) is one lane: one input stream, many
receivers, and the pool splits them across `nthreads`. The question there is
how many samples to push at once, because a live stream has to finish each
push before the next one is due.

The pool works on a **group** of samples at a time, and most groups cost
about the same. The one that completes a search costs several times more,
since the search's last step runs on the calling thread alone
([#3795](https://github.com/doppler-dsp/doppler/issues/3795)). So:

**Push four groups at a time.** The expensive group then shares its deadline
with three ordinary ones. With nine users at 10 MSa/s, pushing single groups
of 5.09 ms, 7% to 9% of the pushes ran over their period on an ARM laptop and
4% on x86. Pushing four at a time, none did on x86, and 3% to 7% of the larger
pushes still did on the ARM laptop. The price is
latency: a result can arrive three groups later. A program that cannot pay it
needs a buffer ahead of the pool that can hold the late push.

## The C primitives

`doppler/dp_parallel.h` is a header with two functions and one contract. The
body is called once for each index, by whichever thread reaches it. The call
returns when every index is done. The calling thread works too, so a pool of 4
is the caller and three helpers.

The body may write only what belongs to its index. That gives one rule for an
object with scratch, such as an FFT plan: **one state per chunk**. Cut the
work into as many chunks as there are workers, and give each chunk its own:

<!-- docs-snippet: skip=an excerpt of native/examples/pool_demo.c, which CI builds and runs -->

```c
--8<-- "native/examples/pool_demo.c:body"
```

Once, on threads made for the call:

<!-- docs-snippet: skip=an excerpt of native/examples/pool_demo.c, which CI builds and runs -->

```c
--8<-- "native/examples/pool_demo.c:for"
```

Every block, on a pool:

<!-- docs-snippet: skip=an excerpt of native/examples/pool_demo.c, which CI builds and runs -->

```c
--8<-- "native/examples/pool_demo.c:pool"
```

A pool runs one thing at a time, started from one thread. A body must never
start a run on the pool it is running on.

### Helpers sleep, they do not spin

A helper with nothing to do sleeps at once, and so does a caller waiting for
its helpers. Keeping them awake in a loop was measured on the receiver pool
above, with single groups of 5.09 ms:

| helpers stay awake for | x86          | ARM laptop, pushes over their period |
| ---------------------- | ------------ | ------------------------------------ |
| 0 (what doppler does)  | the baseline | 7.6%                                 |
| 200 us                 | no change    | 6.6%                                 |
| 1 ms                   | no change    | 3.8%                                 |

The gain is an effect of that platform, not of the pool. The caller's own
single-threaded part sped up as well, from 0.73 ms to 0.41 ms in an ordinary
push, and one thread with no pool at all slows down there when frames arrive
with gaps. That fits a processor that slows when its cores go idle, though
its clock was not measured.

So the pool does not spin. It would hold a core busy for a millisecond after
every run, on every machine, to help one, and other lanes could not use that
core. On a machine like this one:

- Push four groups at a time: 4.6% of those pushes ran over, with no spin.
- Look at the platform's own power settings, such as its power plan or
    frequency governor. They decide what an idle core does. None was tried
    here.

### Gate the dispatch

Only the code that hands work out knows how long it takes, so it decides. One
named constant holds the least work worth a worker, and a block below it stays
on the calling thread:

<!-- docs-snippet: skip=an excerpt of native/examples/pool_demo.c, which CI builds and runs -->

```c
--8<-- "native/examples/pool_demo.c:gate"
```

<!-- docs-snippet: skip=an excerpt of native/examples/pool_demo.c, which CI builds and runs -->

```c
--8<-- "native/examples/pool_demo.c:gated"
```

This is for threads the code decides on by itself. Where your caller passes a
thread count, take it as given. `WFM_PLAN_BUILD_SPLIT_MIN_SAMPLES` in
`native/src/wfm/wfm_plan_private.h` is the library's own example: preparing a
waveform `Plan` takes no thread count, so the planner builds sources on several
threads only from that length up. `DelayDoppler` does not have one yet, so a
short frame is slower on its pool than on one thread
([#3770](https://github.com/doppler-dsp/doppler/issues/3770)).

## Testing code that uses threads

- **The same bytes at every thread count.** Run at 1, 2 and more threads and
    compare with `memcmp`, not a tolerance. If they differ, a body wrote
    outside its index or added up results in arrival order. Break it on
    purpose once (let two chunks share a plan) and see the test fail.
- **Both sides of the gate.** Test one block just under the constant and one
    just over, and check how many chunks each was cut into. Otherwise a gate
    that never opens passes every other test.
- **The thread sanitizer.** `make test-tsan` runs doppler's C tests under it.
    For your own program, build with `-fsanitize=thread`. Equal bytes do not
    prove there is no race, only that this run did not lose one.

## Where the numbers come from

<!-- threads:stamp:start -->

| machine                    | processor                                     | when                 | commit      | toolchain                                                             | cells left out |
| -------------------------- | --------------------------------------------- | -------------------- | ----------- | --------------------------------------------------------------------- | -------------- |
| x86, Linux                 | AMD Ryzen AI 9 465 w/ Radeon 880M, 20 threads | 2026-12-20 03:06 UTC | `b89731681` | GNU 16.2.1; glibc 2.44; build Release, flags -O3 -DNDEBUG, native OFF | 177 of 6,212   |
| x86, WSL2                  | Intel(R) Core(TM) Ultra X7 358H, 16 threads   | 2026-12-19 17:56 UTC | `b7f5d1f81` | GNU 15.2.0; glibc 2.43; build Release, flags -O3 -DNDEBUG, native OFF | 165 of 4,735   |
| four-core ARM board, Linux | Kryo-V2, 4 threads                            | 2026-12-19 17:07 UTC | `b7f5d1f81` | GNU 14.2.0; glibc 2.41; build Release, flags -O3 -DNDEBUG, native OFF | 0 of 3,272     |

<!-- threads:stamp:end -->

The first machine is measured again for every release. The cells left out are
those whose work did not hold still while it was timed. To measure your own
machine, build doppler and run
`build/native/validation/validate_dp_parallel_rod`; the design and the method
are on [Worker threads](../design/dp-parallel.md).
