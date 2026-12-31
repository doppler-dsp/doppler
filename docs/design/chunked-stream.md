---
description: "why Reader and Composer hand a long signal out in chunks of 65,536 samples, what a stream() loop promises, how it stops, and what it does with a file still being written or in real time"
---

# `stream()`: a signal in chunks

## What it is for

A signal can be longer than memory. `stream()` hands it out in chunks:

<!-- docs-snippet: skip=the shape of the loop; docs/guide/chunking.md runs it -->

```python
with Reader("recording.blue") as reader:
    for x in reader.stream():
        y = ddc.execute(x)
```

A file that is still being written works the same way, and the loop goes on for as
long as the writer does:

<!-- docs-snippet: skip=needs a writer; test_stream_chunks.py runs it -->

```python
for x in reader.stream(follow=True):
    y = ddc.execute(x)
```

The user names no size. A large chunk is the default, because every call has a
fixed cost, and a large chunk spreads it over more samples.

## What it stands on

- `Reader.read(n)` reads a finished file and `Reader.read_follow(n)` one that is
    still growing ([its design](end-of-capture.md)). `Composer.execute(n)` makes the
    next `n` samples. `stream()` is the loop over them, written once.
- `Synth`, `AWGN`, `PN` and the like give the next `n` samples on each call.
    They never end.

## What it promises

1. **Every sample once, in order.** The chunks joined together are, bit for bit,
    what one call would give.
1. **Every chunk has `block` samples, except the last,** which holds what is left.
    There is never an empty chunk. A signal without samples gives no chunks. A
    file that is followed is different: see below.
1. **It goes on where the last read stopped.** `stream()`, `read()` and
    `execute()` share one position. A second `stream()` after the end gives
    nothing; `Reader.reset()` goes back to the start, and a Composer is made anew.
1. **A chunk is yours.** Its memory is not used again.
1. **A `block` below 1 is refused:** "block must be > 0". It must never look like
    an empty file.
1. **One Ctrl-C ends the loop, at once and gracefully:** see
    [Stopping](#stopping).

## How large a chunk

**65,536 samples,** from one named constant, `DP_STREAM_BLOCK`, for both classes.

`make bench-chunk-size` times reading a file, down-converting it and writing the
result. On an x86 laptop:

| Chunk, samples | Speed, million samples a second | Memory, MiB |
| -------------: | ------------------------------: | ----------: |
|             64 |                              52 |   under 0.1 |
|          4,096 |                             140 |         0.1 |
|         16,384 |                             151 |         0.2 |
|     **65,536** |                         **158** |         2.1 |
|        262,144 |                             155 |          10 |
|     16,777,216 |                             121 |         449 |

Above 65,536 nothing is gained, and memory grows.

`make bench-chunk-size SOURCE=composer` times `Composer.stream()` alone, the loop
doing nothing with the chunks. On the same laptop, in million samples a second:

| Chunk, samples | QPSK without noise | QPSK at 10 dB |
| -------------: | -----------------: | ------------: |
|          1,024 |                600 |           187 |
|          4,096 |                694 |           195 |
|         16,384 |                720 |           198 |
|     **65,536** |            **707** |       **197** |
|        262,144 |                684 |           196 |

A small processor needs no other size. The same two commands on an ARM
Cortex-A53 at 2 GHz, with `SAMPLES=4194304`, in million samples a second:

| Chunk, samples | Read, tune, write | QPSK without noise | QPSK at 10 dB |
| -------------: | ----------------: | -----------------: | ------------: |
|          1,024 |              8.52 |              91.12 |         11.50 |
|          4,096 |              9.31 |             147.02 |         11.90 |
|         16,384 |              8.72 |             170.26 |         12.66 |
|     **65,536** |          **8.88** |         **162.38** |     **13.02** |
|        262,144 |              9.09 |             152.44 |         13.07 |
|      1,048,576 |              9.04 |             140.24 |         13.07 |

There 65,536 is at most 5 % slower than the best size of each column, and its
loop held 2.6 MiB; at 1,048,576 samples it held 42 MiB. It is the smallest size
within 5 % of the best in every table here.

## Cleaning up

**The object owns everything, the stream owns nothing.** `Reader` and `Composer` are
context managers, and leaving the `with` closes the file, also after an error or
Ctrl-C. So `stream()` needs no `with` and no `close()` of its own:

- **Leaving the loop early** (`break`, an exception) needs nothing. The object
    stays open, and the next `stream()` or `read()` goes on from there.
- **A stream used after its object was closed** raises an error. It must not look
    like the end of the signal.
- **A stream keeps its object alive,** so `for x in Reader(path).stream():` is safe
    too. The file closes when the loop's last reference goes.
- **The clock of a paced stream** belongs to the stream and goes with it.
- **`SampleClock`,** for pacing a loop by hand, becomes a context manager as well.

In C the caller destroys the reader, as today. In C++ `DP_OWN` does it.

## Stopping

**One press of Ctrl-C, in a plain script, with nothing set up for it.**
`KeyboardInterrupt` comes out of the loop within about 0.1 s, also while it waits
for a writer or for real time, and the `with` closes the files. Afterwards
`reader.ending` is `"interrupted"`.

**A stop from code** (`Interrupt.interrupt()`, also from another thread) raises
nothing: the loop ends by itself, and `reader.ending` is `"interrupted"` as well.

- While a call waits in C, it asks Python at every slice whether Ctrl-C was
    pressed.
- **Nothing is lost from a file.** A wait only begins once everything in it has
    been handed out, and what comes later is still in the file. The reader keeps its
    position. A Composer in real time has made its chunk before it waits, so a stop
    drops that one chunk.
- **The stop stays set** until `Interrupt.resume()`, as for every wait in doppler.
    A paced stream that starts before that ends at its first chunk.
- **There is no second step.** The reader does not wait for the writer's end mark
    after a stop. Whoever wants the writer's last samples
    goes on reading.

## A file that is still being written

`Reader.stream(follow=True)` is the loop over `read_follow()`, and changes nothing
about how that works:

- **A chunk is what has arrived, at most `block` samples.** It is never held back
    to be filled, so a slow writer gives small chunks at once, and a reader that has
    fallen behind catches up in large ones. The default needs no exception here.
- **It waits as long as it takes** when nothing new is there.
    `follow_timeout_ms` limits that wait, as today.
- **It ends** by itself when the writer closes a BLUE file, when that limit runs
    out, or on a stop from code. Ctrl-C ends it with `KeyboardInterrupt`. After all
    four `reader.ending` says why. Raw, CSV and SigMF files carry no end mark, so
    there the writer cannot end it.
- **Half a sample is never read,** so the loop cannot lose its place.

`follow` is off by default: a loop over a finished recording has to end.

## In real time

`Composer.stream(realtime=fs)` hands a chunk out once its time has passed, so a
large chunk means a long wait: at 48,000 samples a second, 65,536 take 1.4 s.

So when `realtime` is set and `block` is not, the chunk is **0.1 s of signal, at
most 65,536 samples**:

| Rate, samples a second |  Chunk | A chunk every |
| ---------------------: | -----: | ------------: |
|                 48,000 |  4,800 |         0.1 s |
|              1,000,000 | 65,536 |         66 ms |
|             10,000,000 | 65,536 |        6.6 ms |

0.1 s is a choice of the owner's, `DP_STREAM_LATENCY_S`: short enough to feel immediate. A given
`block` always wins.

`realtime` is samples a second, not a speed-up. With no `block` given, a rate below
10 warns: one sample would take longer than 0.1 s, so `realtime=1.0` was most
likely meant as a factor.

## Who gets it

- **`Composer` and `Reader`,** with the same `block` and the same default. Both know
    whether their signal ends: a scene or a recording does, a Composer made with
    `continuous=True` and a file that is followed go on until the user stops.
- **Not the endless sources** (`Synth`, `AWGN`, `PN`). A loop over them needs a
    number of samples or it never ends, and `steps(n)` already says that in one
    call.
- **No `realtime` for `Reader` yet.** Playing a recording at its own rate would be
    useful, but nobody has asked for it. A followed file is paced by its writer.
- **Nothing else.** just-makeit can also generate `count` (stop after so many
    chunks) and `on_block` (call this after each chunk). `Reader` does not show
    them: `itertools.islice` and the loop's own body do the same, and `Composer` has
    neither.
- **C has no `stream()`.** The loop over `dp_wfm_reader_read()` is the same thing
    there, with the same constant for its buffer.

## What just-makeit does

- the default block of a composer's `stream()` from the manifest;
- a C constant's name as the default, for composers and objects, and a refusal
    for anything that is neither a number nor a constant;
- the check of `block` for objects, as composers have it;
- the default for real time: a duration beside the block;
- a way to leave `count` and `on_block` out;
- a `stream()` that reads through a second method when a flag is set, here
    `read_follow()`.

## How we know it works

One test for both classes: chunks joined against one call, for a block of 1, a
prime, the default and more than the whole signal; a signal of 0 samples, of
exactly one block and of one more; a second `stream()`; `stream()` after a
partial read; `block=0` and `-1`; Ctrl-C while waiting in real time; `break` and go
on; close in the middle, then ask for the next chunk; no file left open after any
of these.

For `follow=True`, a writer in another process: pieces smaller and larger than a
chunk, a pause, half a sample at the end of a write; every sample once, and
`ending` right for each of the three ways to end.
