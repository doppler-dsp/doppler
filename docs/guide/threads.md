---
description: "Run one computation on several threads: from how much work it pays, a thread a lane or a split inside one object, the C pool and parallel-for, gating a dispatch, and testing the result"
---

# Threads — splitting work that has to keep up

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/guide/threads/">Read it on the documentation site</a>.
</p>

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
| x86, Linux                 | 2       | 3.9 to 12    | 39 to 1,200     | 120 to 390       |
| x86, Linux                 | 4       | 2            | 10 to 40        | 58 to 130        |
| x86, Linux                 | 8       | 3            | 3.5 to 3.9      | 29               |
| x86, Linux                 | 10      | 3            | 3 to 4          | 12               |
| x86, Linux                 | 20      | 3            | 3 to 5.2        | 9.2 to 9.7       |
| x86, WSL2                  | 2       | 39           | 200 to 310      | 370 to 400       |
| x86, WSL2                  | 4       | 19 to 20     | 100 to 120      | 110 to 120       |
| x86, WSL2                  | 8       | 9.4 to 11    | 100             | 39 to 92         |
| x86, WSL2                  | 16      | 9.4 to 10    | 28 to 40        | 40 to 100        |
| four-core ARM board, Linux | 2       | 30           | 40              | 200 to 400       |
| four-core ARM board, Linux | 4       | 6.1          | 6.1             | 99 to 200        |
| four-core ARM board, Linux | 8       | 10           | 10              | 38 to 40         |
| 18-core ARM laptop, WSL2   | 2       | 200 to 400   | 370 to 590      | 370 to 590       |
| 18-core ARM laptop, WSL2   | 4       | 58 to 95     | 300 to 400      | 190 to 370       |
| 18-core ARM laptop, WSL2   | 8       | 37 to 38     | 110 to 300      | 120 to 1,000     |
| 18-core ARM laptop, WSL2   | 9       | 36 to 39     | 96 to 310       | 92 to 970        |
| 18-core ARM laptop, WSL2   | 18      | 28 to 29     | 96 to 99        | 290 to 310       |

<!-- threads:pool:end -->

### Threads for one call: `dp_parallel_for`

The helpers are created and joined inside the call, every time.

<!-- threads:parallel-for:start -->

| machine                    | threads | back to back | after 1 ms idle | after 10 ms idle |
| -------------------------- | ------- | ------------ | --------------- | ---------------- |
| x86, Linux                 | 2       | 40 to 400    | 39 to 400       | 91 to 180        |
| x86, Linux                 | 4       | 20           | 12 to 20        | 40 to 59         |
| x86, Linux                 | 8       | 12           | 30              | 29               |
| x86, Linux                 | 10      | 12           | 30              | 29 to 30         |
| x86, Linux                 | 20      | 30           | 30              | 30 to 31         |
| x86, WSL2                  | 2       | 39 to 98     | 400 to 410      | 550 to 1,200     |
| x86, WSL2                  | 4       | 38 to 40     | 120             | 190 to 200       |
| x86, WSL2                  | 8       | 29           | 100             | 300 to 310       |
| x86, WSL2                  | 16      | 29 to 30     | 32 to 100       | 280 to 290       |
| four-core ARM board, Linux | 2       | 100          | 400             | 400              |
| four-core ARM board, Linux | 4       | 60           | 60              | 200              |
| four-core ARM board, Linux | 8       | 100          | 110 to 120      | 300              |
| 18-core ARM laptop, WSL2   | 2       | 370 to 400   | 370 to 590      | 370 to 4,000     |
| 18-core ARM laptop, WSL2   | 4       | 60 to 99     | 110 to 390      | 190 to 370       |
| 18-core ARM laptop, WSL2   | 8       | 37 to 38     | 290 to 300      | 930 to 1,000     |
| 18-core ARM laptop, WSL2   | 9       | 36 to 39     | 96 to 310       | 410 to 970       |
| 18-core ARM laptop, WSL2   | 18      | 38 to 97     | 96 to 99        | 290 to 310       |

<!-- threads:parallel-for:end -->

### A Python `ThreadPoolExecutor`

The same question for Python threads over calls that release the GIL, as
doppler's do. One item runs on the calling thread. *Never* means that no
share tried, up to 4 milliseconds, was reliably worth it.

<!-- threads:executor:start -->

| machine                    | threads | back to back | after 1 ms idle |
| -------------------------- | ------- | ------------ | --------------- |
| x86, Linux                 | 2       | 300          | 1,000           |
| x86, Linux                 | 4       | 30           | 30              |
| x86, Linux                 | 8       | 30           | 30              |
| x86, Linux                 | 20      | 30           | 30              |
| x86, WSL2                  | 2       | 100          | 300             |
| x86, WSL2                  | 4       | 100          | 300             |
| x86, WSL2                  | 8       | 100          | 30              |
| x86, WSL2                  | 16      | 100          | 100             |
| four-core ARM board, Linux | 2       | 1,000        | 1,000           |
| four-core ARM board, Linux | 4       | 300          | 300             |
| 18-core ARM laptop, WSL2   | 2       | 1,000        | 100             |
| 18-core ARM laptop, WSL2   | 4       | 300          | 300             |
| 18-core ARM laptop, WSL2   | 8       | 100          | 300             |
| 18-core ARM laptop, WSL2   | 18      | 100          | 100             |

<!-- threads:executor:end -->

How to read them:

- **The idle gap counts.** A helper that has just finished is still awake, and
    one that has slept since the last frame has to be woken. A program that
    runs once a frame should read the columns on the right. A benchmark that
    calls in a tight loop measures the left one.
- **After an idle gap, expect a range.** The share that pays moved by up to
    about 30 times between passes, on one machine and one build. That is why
    these tables give ranges, and why the [benchmarks](../benchmarks.md) have
    no row for many items after a gap.
- **With fast and slow cores, a few threads can lose to one.** After an idle
    gap, two threads were sometimes slower than one even at 300 microseconds
    a share. Where the threads land, and which core the one-thread time came
    from, is the likely reason
    ([#3964](https://github.com/doppler-dsp/doppler/issues/3964)), so time your
    own work on your own machine.
- **WSL2 rows describe WSL2.** Its processors are virtual, so a row says what
    a program running there gets, not what the chip can do. None of the
    library's own constants is set from one.
- **The machine counts more.** Use the row nearest yours to decide whether to
    try, and time your own work to decide where to set the gate.

Making the threads has its own price, per helper, in microseconds:

<!-- threads:lifecycle:start -->

| machine                    | threads | make a pool | destroy it | `dp_parallel_for`, every call |
| -------------------------- | ------- | ----------- | ---------- | ----------------------------- |
| x86, Linux                 | 2       | 6.8         | 5.7        | 22                            |
| x86, Linux                 | 4       | 6.5         | 2.3        | 9.2                           |
| x86, Linux                 | 8       | 8.6         | 4.6        | 10                            |
| x86, Linux                 | 10      | 9.4         | 5.1        | 14                            |
| x86, Linux                 | 20      | 8.7         | 5.6        | 11                            |
| x86, WSL2                  | 2       | 55          | 200        | 250                           |
| x86, WSL2                  | 4       | 41          | 75         | 74                            |
| x86, WSL2                  | 8       | 24          | 55         | 48                            |
| x86, WSL2                  | 16      | 10          | 15         | 21                            |
| four-core ARM board, Linux | 2       | 39          | 90         | 160                           |
| four-core ARM board, Linux | 4       | 29          | 42         | 72                            |
| four-core ARM board, Linux | 8       | 48          | 44         | 85                            |
| 18-core ARM laptop, WSL2   | 2       | 48          | 89         | 110                           |
| 18-core ARM laptop, WSL2   | 4       | 34          | 40         | 52                            |
| 18-core ARM laptop, WSL2   | 8       | 36          | 35         | 40                            |
| 18-core ARM laptop, WSL2   | 9       | 22          | 23         | 25                            |
| 18-core ARM laptop, WSL2   | 18      | 19          | 20         | 23                            |

<!-- threads:lifecycle:end -->

## Which way to fan out

| you have                                  | use                                                     |
| ----------------------------------------- | ------------------------------------------------------- |
| several independent lanes, Python         | a Python thread a lane, objects made with `nthreads=1`  |
| several independent lanes, C              | a pool with one item a lane                             |
| one lane of large batches                 | `nthreads` on the object that does the batch            |
| many receivers on one input stream        | [`AsyncDsssPool`](dsss-receivers.md) and its `nthreads` |
| one receiver on one input stream          | its default, up to four threads for the search          |
| a receiver on each of several threads     | `set_threads(1)` on each receiver                       |
| a fan-out that happens once, or rarely, C | `dp_parallel_for`                                       |
| a fan-out on every frame or block, C      | `dp_pool_run`                                           |
| shares shorter than the tables above      | one thread                                              |

## Four worked examples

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

### Two passes, one of them too small

`nthreads` belongs to the object, not to the program. A call made of two
passes has an object for each, so you can split the pass that is worth it and
make the other object with `nthreads=1`.

The example is a refinement step: 64 rows padded to 1024 bins, then 17
columns of the result padded to 128 bins. The rows are nearly all of the
work. The columns are so short that splitting them can only add wakes.

**From 4 threads up, keeping the small pass on one thread was never slower**
than splitting both, beyond the spread between runs, on any of the four
machines below. **Whether a split beats one thread at all depends on the
machine**, and on one of the four, at 2 threads, on the run as well. So
measure yours before you choose; the command is at the end of this section.

Each machine was measured in one session. The load is the one-minute average,
which still holds some of the build that ran just before:

<!-- threads:two-pass-machines:start -->

| machine | processor                                        | when                 | harness     | runs | load before, after |
| ------- | ------------------------------------------------ | -------------------- | ----------- | ---- | ------------------ |
| A       | Intel(R) Core(TM) Ultra X7 358H, 16 CPUs, WSL2   | 2026-12-22 15:25 UTC | `166ff21f8` | 6    | 0.46, 0.85         |
| B       | AMD Ryzen AI 7 445 w/ Radeon 840M, 12 CPUs, WSL2 | 2026-12-22 15:28 UTC | `166ff21f8` | 6    | 0.99, 1.43         |
| C       | implementer 0x51 part 0x002, 18 CPUs, WSL2       | 2026-12-22 15:25 UTC | `166ff21f8` | 6    | 1.62, 1.53         |
| D       | implementer 0x51 part 0x002, 18 CPUs, WSL2       | 2026-12-22 15:27 UTC | `166ff21f8` | 6    | 0.91, 1.07         |

<!-- threads:two-pass-machines:end -->

The whole call, back to back, in microseconds. A range is over the runs.
The times are medians, except in the last column, which is the fastest single
call. *Faster* and *slower* are against one thread, or against splitting both
where the column says so. Two ranges that overlap are *level*:

<!-- threads:two-pass:start -->

| machine | threads | both passes split  | rows only          | rows only against both | best call, both split |
| ------- | ------- | ------------------ | ------------------ | ---------------------- | --------------------- |
| A       | 1       | 166 to 178         |                    |                        | 161 to 175            |
| A       | 2       | 118 to 127, faster | 108 to 124, faster | level                  | 103 to 117            |
| A       | 4       | 104 to 140, faster | 85 to 109, faster  | level                  | 78 to 84              |
| A       | 8       | 92 to 110, faster  | 93 to 108, faster  | level                  | 57 to 62              |
| A       | 16      | 121 to 130, faster | 84 to 88, faster   | faster                 | 66 to 73              |
| B       | 1       | 199 to 215         |                    |                        | 193 to 199            |
| B       | 2       | 222 to 244, slower | 170 to 179, faster | faster                 | 155 to 171            |
| B       | 4       | 285 to 295, slower | 203 to 240, level  | faster                 | 192 to 252            |
| B       | 8       | 412 to 434, slower | 264 to 272, slower | faster                 | 210 to 249            |
| B       | 12      | 509 to 524, slower | 299 to 311, slower | faster                 | 218 to 320            |
| C       | 1       | 97 to 100          |                    |                        | 96                    |
| C       | 2       | 130 to 144, slower | 90 to 317, level   | level                  | 72 to 78              |
| C       | 4       | 242 to 248, slower | 160 to 170, slower | faster                 | 110 to 150            |
| C       | 8       | 259 to 264, slower | 155 to 159, slower | faster                 | 136 to 171            |
| C       | 18      | 310 to 328, slower | 168 to 176, slower | faster                 | 120 to 159            |
| D       | 1       | 96 to 97           |                    |                        | 96                    |
| D       | 2       | 105 to 107, slower | 90 to 104, level   | faster                 | 76 to 101             |
| D       | 4       | 192 to 242, slower | 111 to 153, slower | faster                 | 117 to 151            |
| D       | 8       | 233 to 269, slower | 141 to 148, slower | faster                 | 154 to 190            |
| D       | 18      | 310 to 334, slower | 176 to 182, slower | faster                 | 117 to 177            |

<!-- threads:two-pass:end -->

The same verdicts, counted over the four machines:

<!-- threads:two-pass-tally:start -->

| threads   | rows only, against | faster | level | slower |
| --------- | ------------------ | ------ | ----- | ------ |
| 2         | both passes split  | 2      | 2     | 0      |
| 2         | one thread         | 2      | 2     | 0      |
| 4 or more | both passes split  | 10     | 2     | 0      |
| 4 or more | one thread         | 3      | 1     | 8      |

<!-- threads:two-pass-tally:end -->

The fastest call can look like a gain where the typical call is a loss:
compare the last column with the medians for machine C.

Two things here are not explained, and nothing above rests on them. C and D
have the same processor, and they still differ:

- **At 2 threads with only the rows split, C has two modes.** One of its runs
    is as fast as D's, and faster than one thread. The others are far slower
    than one thread. What picks the mode is not established.

<!-- threads:two-pass-modes:start -->

| machine | one thread | rows only at 2, each run     |
| ------- | ---------- | ---------------------------- |
| A       | 166 to 178 | 108, 111, 111, 124, 121, 119 |
| B       | 199 to 215 | 170, 173, 172, 179, 171, 176 |
| C       | 97 to 100  | 205, 272, 215, 317, 245, 90  |
| D       | 96 to 97   | 104, 90, 91, 91, 91, 92      |

<!-- threads:two-pass-modes:end -->

- **On C, a helper's first run after a wake takes about twice as long** as the
    same work straight afterwards, in every run. On D it does not. The table
    is a quarter of the rows done twice by the same thread inside one
    `dp_pool_run`, median in microseconds.

<!-- threads:two-pass-wake:start -->

| machine | helper, first | helper, second | caller, first | caller, second |
| ------- | ------------- | -------------- | ------------- | -------------- |
| A       | 45 to 46      | 44 to 45       | 44 to 45      | 43 to 44       |
| B       | 66 to 72      | 64 to 70       | 54 to 60      | 53 to 58       |
| C       | 54 to 55      | 26             | 25 to 26      | 25             |
| D       | 26            | 25             | 24 to 26      | 24 to 25       |

<!-- threads:two-pass-wake:end -->

To measure your own machine, build the program from the source. If the last
command finds no such target, that release is older than the program: check out
`main` instead.

<!-- doc-version:start -->

<!-- docs-snippet: no-exec=clones the repository -->

```sh
git clone --branch v0.96.0 https://github.com/doppler-dsp/doppler && cd doppler
```

<!-- doc-version:end -->

```sh
make build BUILD_TARGET=validate_threads_two_pass
build/native/validation/validate_threads_two_pass
```

### One receiver's search

A searching [`AsyncDsssReceiver`](dsss-receivers.md) does most of its work in
the push that ends a dwell, and that is what its threads shorten. It asks for up
to four. `make bench-rx-threads` in a source checkout prints the evidence for
that default on your own machine, in under two minutes: the slowest pushes, and
the whole search with its CPU time, at 1, 2, 4 and every core.
`THREADS="1 2 3"` picks other counts and `ROUNDS=10` measures for longer.

Each count is fed twice: back to back, and at the pace of a live stream. Read
the paced table for a live receiver, and run the command more than once: paced
times move a lot. This is the slowest push of 4,096 samples that ends a dwell,
at the 2.8 GHz end of the CCSDS 415.1-B-1 band, as the median of eight runs with
the least and the most:

| threads     | back to back, ms | paced, ms        |
| ----------- | ---------------- | ---------------- |
| 1           | 1.8 (1.7 to 1.8) | 5.4 (2.1 to 5.5) |
| 2           | 1.2 (1.2 to 1.7) | 3.6 (1.6 to 4.1) |
| 4 (default) | 1.0 (0.8 to 1.2) | 2.8 (1.0 to 2.9) |
| 8 (all)     | 0.9 (0.7 to 1.0) | 2.0 (0.8 to 2.1) |

The CPU time that 360 ms of search took, in the same runs:

| threads     | back to back, ms | paced, ms       |
| ----------- | ---------------- | --------------- |
| 1           | 37 (36 to 38)    | 123 (75 to 124) |
| 2           | 39 (38 to 42)    | 141 (78 to 151) |
| 4 (default) | 42 (40 to 44)    | 154 (82 to 159) |
| 8 (all)     | 48 (47 to 52)    | 167 (71 to 170) |

All eight are from one laptop, an Intel Core Ultra 5 325 with 8 cores, on
2026-12-24. In every run the slowest push was shorter on four threads than on one
or two, back to back and paced. Paced times depend on what else the processor is
doing: the second run, with the least of every paced count in the first table,
overlapped other work on the laptop. In a run on one thread, most of it paced,
the clock of the busiest core read about 1.5 GHz at the median, against 4.3 GHz
near its top.

A push of 4,096 samples lasts 0.37 ms at 11 MSa/s, so every count here needs a
buffer ahead of the receiver.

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
threads only from that length up. `Correlator` takes one, so it has no gate,
and a short frame can be slower on threads than on one: see
[When threads pay](delay-doppler.md#when-threads-pay).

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
| x86, Linux                 | AMD Ryzen AI 9 465 w/ Radeon 880M, 20 threads | 2026-12-31 11:55 UTC | `80c2e8f5c` | GNU 16.2.1; glibc 2.44; build Release, flags -O3 -DNDEBUG, native OFF | 72 of 6,291    |
| x86, WSL2                  | Intel(R) Core(TM) Ultra X7 358H, 16 threads   | 2026-12-19 17:56 UTC | `b7f5d1f81` | GNU 15.2.0; glibc 2.43; build Release, flags -O3 -DNDEBUG, native OFF | 165 of 4,735   |
| four-core ARM board, Linux | Kryo-V2, 4 threads                            | 2026-12-19 17:07 UTC | `b7f5d1f81` | GNU 14.2.0; glibc 2.41; build Release, flags -O3 -DNDEBUG, native OFF | 0 of 3,272     |
| 18-core ARM laptop, WSL2   | implementer 0x51 part 0x002, 18 threads       | 2026-12-22 14:54 UTC | `f5974e62c` | GNU 15.2.0; glibc 2.43; build Release, flags -O3 -DNDEBUG, native OFF | 1749 of 6,668  |

<!-- threads:stamp:end -->

The first machine is measured again for a release whenever the worker pool, or
anything else this measurement is built from, changed. The cells left out are
those whose work did not hold still while it was timed. To measure your own
machine, build doppler and run
`build/native/validation/validate_dp_parallel_rod`; the design and the method
are on [Worker threads](../design/dp-parallel.md).
