---
description: "who may call an object from which thread: kernels that release the GIL, the one-instance-per-thread contract that follows from it, why a teardown waits for a running call, and the refusal that is still to come"
---

# Threading — one instance per thread

This page is about separate callers on separate threads. Splitting the
work of one call across threads is [Worker threads](dp-parallel.md).

## What is released

A method whose manifest declares `nogil = true` drops the GIL for its C
kernel, so independent objects on separate Python threads run at the same
time. `FFT`, `FFT2D` and `RateConverter` do so on every execute
([#3746](https://github.com/doppler-dsp/doppler/issues/3746)), as the
search's `push` already did ([acq-surface](acq-surface.md)). A Python thread
pool over separate instances then scales with cores instead of queueing on
one interpreter lock, which is what [burst-bank](burst-bank.md) builds on.

## The contract: one instance per thread

A kernel owns scratch on its instance: an FFT plan's promote and gather
buffers, a converter's ping-pong blocks. Two calls on ONE instance at once
write the same scratch, so the contract is **one instance per thread**. It
is stated on each object's create function, and from there in the Python
stubs.

While the GIL was held, a shared instance was serialized by accident. That
accident is what releasing the GIL removes: sharing one instance between
threads is a data race, not a slow path. This is a behavior change, and
the changelog says so.

The contract is the right one, not a limitation to work around. A lock per
instance would serialize exactly the callers that share, which one
instance each already avoids, and it would put a lock on every call that
does not share. An object a thread does not own is an object it should not
be calling.

## Teardown waits for a running call

`destroy()` and `__exit__` may be called from another thread while a
released kernel runs. jm's binding counts the calls in flight and the
teardown clears the handle and then waits for that count to reach zero
before it frees anything (just-makeit gh-2272). A call that converts its
arguments can run Python code, and so a teardown, before it starts its
kernel; the binding checks the handle again after the conversion, and
reads anything it will need after the kernel (a plan length for an error
message) while the GIL is still held.

## How it is proven

- **The GIL is released**: an ordering test, not a timing ratio. With the
    switch interval raised so that a holder of the GIL is never preempted, a
    worker starts a long call and the main thread wakes in the middle of it
    only if the call released the GIL
    (`src/doppler/tests/test_gil_release.py`). Removing `nogil` from one method
    turns exactly that method's cases red.
- **Separate instances give serial results**: N instances on 4 threads must
    produce the bytes one thread produces (`native/tests/dp_thread_test.h`,
    used by the FFT, FFT2D and RateConverter C tests). Shared static scratch
    in a kernel turns its test red.
- **A teardown waits, and a destroyed handle is refused**, never read
    through (the same Python file).

## Still to come: refusing a shared call

Nothing today stops a caller sharing an instance. just-makeit
[#3073](https://github.com/just-buildit/just-makeit/issues/3073) adds an
object-level `exclusive = true`, under which a second concurrent call
raises `RuntimeError` naming the object instead of racing. When the pin
reaches it, the three objects above set it, the hand-written integer
executes gain the same busy check before they release the GIL, and doppler
adds a shared-instance test of its own.
