---
description: "Ctrl+C ends a doppler call that waits. Interrupt is for a stop from code, from another thread, or on another signal."
---

# Stopping a Run

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/guide/interrupt/">Read it on the documentation site</a>.
</p>

**Ctrl+C works by itself.** One press ends any doppler call that waits: a
receive, a send to a server that has stopped reading, a ring's `wait()`, a
capture read, a `Writer` on a named pipe that nobody reads, a paced loop. The
call raises `KeyboardInterrupt` within a second. You need nothing from this page for that.

To see it, start the [demo](#try-it) on any of its nine jobs and press.

Use [`doppler.interrupt`][doppler.interrupt] to stop

- **from code**: another thread, a timer, a button;
- **on another signal**, such as the `SIGTERM` a container sends.

A program has **one** handler for its stop signals, doppler's, and
`Interrupt([...])` in Python or `dp_interrupt_on_signal()` in C and C++ is the
call that installs it: never install one of your own.

## Try it

Nine jobs, and none ends by itself: ten receivers, samples into a pipe, captures
to disk, a paced recording and its reader, and both halves of a send and of a
request. Press Ctrl+C whenever you like. The last four need a NATS server on this
machine ([run one](../install/broker.md)).

The C program links doppler's stream library: the line that builds it on Linux
and macOS is at its top, and on Windows it is `doppler::stream` in
[CMake](../install/c.md#cmake-find_package).

=== "Python"

    <!-- docs-snippet: skip=runs until Ctrl+C; src/doppler/interrupt/tests/test_ctrl_c.py starts each job and presses once -->

    ```python
    --8<-- "src/doppler/examples/ctrl_c_demo.py"
    ```

=== "C"

    <!-- docs-snippet: no-run=runs until Ctrl+C; src/doppler/interrupt/tests/test_ctrl_c.py starts each job and presses once -->

    ```c
    --8<-- "native/examples/ctrl_c_demo.c"
    ```

## What Ctrl+C does not cut short

**A pipe whose reader is only slow.** The reader has half a second to take
the samples under way. What it has not taken by then is lost, and so is
everything after it.

**`wfmgen` into a program that neither reads nor ends**, in two cases. Closing
that program ends `wfmgen` too.

- On Linux, `wfmgen` runs as another user than the one whose pipe it writes to,
    as under `sudo -u`: it goes on waiting.
- On macOS, a press in the instant before a write that then blocks is lost:
    press again.

**Closing a socket.** `close()` gives a server that has stopped reading one
second, then warns and returns. That second is what delivers the last frames. On
a slow link the press [leaves it a second as
well](streaming.md#what-close-waits-for).

**A telemetry capture's disk.** A `Capture` writes its records before the call
returns. A stop there would leave a hole in a file that promises to have none.

**A calculation.** A call that computes, on one thread or several, finishes its
block, and Python raises `KeyboardInterrupt` when it returns. Give it shorter
blocks if that takes too long.

## The interrupt flag

The flag is **process-wide**, so `Interrupt` is a handle to a facility
rather than an instance of one: two guards observe the same flag. What a
guard scopes is the *arming* — which signals it installed and the latency
it overrode — so both can be undone exactly, by the code that did them.

```python
import numpy as np
from doppler.interrupt import Interrupt

it = Interrupt(np.array([], dtype=np.int32))   # a handle, arms nothing
it.interrupt()
assert it.interrupted()
it.resume()
```

Construction is what arms, and it clears the flag as it does — a stale one
would refuse the first wait inside the very block that just armed:

```python
import signal

import numpy as np

from doppler.interrupt import Interrupt

with Interrupt(np.array([signal.SIGINT], dtype=np.int32)) as it:
    while not it.interrupted():
        ...  # a receive, a ring wait, a generate loop
        # Ctrl+C ends this loop in a real run. The guard also calls the
        # handler that was there before it, Python's own, so a real press
        # raises KeyboardInterrupt as well.
        it.interrupt()
    assert it.interrupted()

# The flag is process-wide and outlives the guard, so a page that sets it
# puts it back. Inside your own program that is exactly what you do NOT
# want -- see below.
Interrupt(np.array([], dtype=np.int32)).resume()
```

Leaving the block restores every handler the guard displaced. It does
**not** clear the flag: a caller that was interrupted still needs to see
that it was, after the block that noticed has exited.

`SIGTERM`, which a plain `kill <pid>` sends, asks the program to stop, as Ctrl+C
does, when it is one of the guarded signals. `SIGKILL` (`kill -9`) can't be
caught: the program ends at once, and a terminal that was showing a screen stays
as it is until you type `reset`.

A second signal does no more than the first. A C program that wants to end at
once on the second asks `dp_interrupt_signals ()` how often one has come.

On Windows, stop a run with Ctrl+C or Ctrl+Break. Closing the console window
asks it to stop too, when `SIGTERM` is one of the guarded signals, but Windows
then ends the process after about 5 s, finished or not.

See [Ending a wait](../design/io-termination.md) for the contract this
serves on all three transports, and why the primitive is an object rather
than the free functions it used to be.

## Stopping a sender and its receivers

A stream needs more than the flag: the receivers have to learn that it is
over, and the last frames have to arrive. The order is

1. **stop sending** when the flag is set;
1. **clear the flag** (`resume()`, `dp_resume()`). It belongs to the whole
    process, so while it is set no receive in it can hear the ending;
1. **send end-of-stream**, then **drain**. A receiver gets the ending after the
    last frame, as `EOFError` or `DP_ERR_EOF`;
1. **close** the receivers' sockets. That ends one that has no ending to hear.
    In C, a thread that uses a socket another thread may destroy needs a
    [`dp_ctx_retain()`](../c-api/group__utils.md) before it starts.

Both examples do this with one sender and two blocked receivers, on Ctrl+C or
by themselves, and fail if a frame is missing from the end. They need a NATS
broker on port 4222 ([run one](../install/broker.md)).

=== "Python"

    ```python
    --8<-- "src/doppler/examples/stream_clean_stop_demo.py"
    ```

=== "C"

    <!-- docs-snippet: broker=sends and receives over a live broker on :4222 -->

    ```c
    --8<-- "native/examples/stream_clean_stop_demo.c"
    ```

Other cases:

- **A program that only receives** quits when it is interrupted:
    [`receiver.py`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/examples/receiver.py),
    [`receiver.c`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/native/examples/receiver.c).
- **A work queue** (PUSH/PULL) gives the ending to one worker, not to all:
    [`work_queue_shutdown_demo.py`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/examples/work_queue_shutdown_demo.py).
- **A running `wfmgen`** stops on Ctrl+C and drains by itself:
    [`graceful_shutdown_demo.py`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/examples/graceful_shutdown_demo.py).
- **Closing one socket** from another thread, and nothing else:
    [Closing a socket from another thread](streaming.md#closing-a-socket-from-another-thread).
