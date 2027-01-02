---
description: "Programs that stop on Ctrl+C and lose nothing: receive, send, request, record, follow a file, run receivers. What doppler guarantees, and what to know"
---

# Stopping a Run

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/guide/interrupt/">Read it on the documentation site</a>.
</p>

One Ctrl+C ends a doppler program, whatever it is waiting for. Its files are
whole, and its receivers know that it has ended, if the program has the form
below.

- **In Python, Ctrl+C needs nothing from you.** It raises `KeyboardInterrupt` as
    always, also in a call that waits. Use `with` for everything that has to be
    closed. Close inside the `with` or the `except`, and one press is enough.
- **To end without a traceback**, put `try:` and `except KeyboardInterrupt: pass`
    around the whole `with`, not inside it. It changes only what is printed: the
    press ends the call, and the `with` closes the stream, either way.
- **In C, call `dp_interrupt_on_signal (SIGINT)` once, at the start.** From then
    on a call that waits returns `DP_ERR_INTERRUPTED`, and a loop that waits for
    nothing asks `dp_interrupted ()`. Then clean up as at any other end.

## The patterns

Each is a whole program. Those with a stream need a NATS server on this machine
([run one](../install/broker.md)), and in C they link
[`doppler::stream`](../install/c.md#cmake-find_package) too.

### Receive

It ends in two ways: with its sender, or with Ctrl+C.

=== "Python"

    <!-- docs-snippet: skip=runs until Ctrl+C; test_stop_patterns.py starts it and presses once -->

    ```python
    --8<-- "src/doppler/examples/stop/receive.py"
    ```

=== "C"

    <!-- docs-snippet: no-run=runs until Ctrl+C; test_stop_patterns.py starts it and presses once -->

    ```c
    --8<-- "native/examples/stop/receive.c"
    ```

### Send

Nothing tells the receivers that a sender has ended unless the program does:
others may still be sending on the same subject. So it sends the end, after Ctrl+C
as well. Closing then waits until the server has everything.

=== "Python"

    <!-- docs-snippet: skip=runs until Ctrl+C; test_stop_patterns.py starts it and presses once -->

    ```python
    --8<-- "src/doppler/examples/stop/send.py"
    ```

=== "C"

    <!-- docs-snippet: no-run=runs until Ctrl+C; test_stop_patterns.py starts it and presses once -->

    ```c
    --8<-- "native/examples/stop/send.c"
    ```

After a stop, all of the ending together has one second. So one press is enough,
also when the server has stopped reading. A tunnel such as `ssh -L` needs
[one call more](streaming.md#what-close-waits-for).

### Request and reply

Start either side first: a question waits for its replier. After two seconds
without an answer the program asks again, because a replier that took the question
and then died never answers it.

=== "Python"

    <!-- docs-snippet: skip=runs until Ctrl+C; test_stop_patterns.py starts it and presses once -->

    ```python
    --8<-- "src/doppler/examples/stop/request.py"
    ```

=== "C"

    <!-- docs-snippet: no-run=runs until Ctrl+C; test_stop_patterns.py starts it and presses once -->

    ```c
    --8<-- "native/examples/stop/request.c"
    ```

The other side waits for the next question, for as long as it takes:

=== "Python"

    <!-- docs-snippet: skip=runs until Ctrl+C; test_stop_patterns.py starts it and presses once -->

    ```python
    --8<-- "src/doppler/examples/stop/reply.py"
    ```

=== "C"

    <!-- docs-snippet: no-run=runs until Ctrl+C; test_stop_patterns.py starts it and presses once -->

    ```c
    --8<-- "native/examples/stop/reply.c"
    ```

### Record to a file

`with` completes the header at every end, and so does `dp_wfm_writer_close ()`. On
a full disk `write` raises `OSError`; in C, compare what it returns: it is less.

=== "Python"

    <!-- docs-snippet: skip=runs until Ctrl+C; test_stop_patterns.py starts it and presses once -->

    ```python
    --8<-- "src/doppler/examples/stop/record.py"
    ```

=== "C"

    <!-- docs-snippet: no-run=runs until Ctrl+C; test_stop_patterns.py starts it and presses once -->

    ```c
    --8<-- "native/examples/stop/record.c"
    ```

### Follow a file that is growing

It reads what has arrived and waits for more. When the recorder above closes its
file, the loop ends by itself.

=== "Python"

    <!-- docs-snippet: skip=runs until Ctrl+C; test_stop_patterns.py starts it and presses once -->

    ```python
    --8<-- "src/doppler/examples/stop/follow.py"
    ```

=== "C"

    <!-- docs-snippet: no-run=runs until Ctrl+C; test_stop_patterns.py starts it and presses once -->

    ```c
    --8<-- "native/examples/stop/follow.c"
    ```

**Only a BLUE file says that it has ended.** With a raw or CSV file, or when the
recorder was killed, the loop waits on. Set `follow_timeout_ms` if a pause should
end it. A SigMF recording can't be opened before its recorder has closed it.

### Run receivers

A call that computes finishes its block. Then the program stops, so give it
blocks as short as you want to wait.

=== "Python"

    <!-- docs-snippet: skip=runs until Ctrl+C; test_stop_patterns.py starts it and presses once -->

    ```python
    --8<-- "src/doppler/examples/stop/receivers.py"
    ```

=== "C"

    <!-- docs-snippet: no-run=runs until Ctrl+C; test_stop_patterns.py starts it and presses once -->

    ```c
    --8<-- "native/examples/stop/receivers.c"
    ```

### Stop from code, or on another signal

[`Interrupt`][doppler.interrupt.Interrupt] stops a run from another thread, a
timer or a button. It is also the way to let `SIGTERM` stop a Python program, which
a plain `kill <pid>` and a container send:

```python
import signal
import threading

from doppler.interrupt import Interrupt
from doppler.wfm import SampleClock

clock = SampleClock(1e6)
with Interrupt([signal.SIGTERM]) as stop:
    threading.Timer(0.2, stop.interrupt).start()  # or a button
    while not stop.interrupted():
        clock.pace(10_000)
Interrupt([]).resume()  # the flag stays set until you clear it
```

In C it is `dp_interrupt_on_signal (SIGTERM)` and, from any thread,
`dp_interrupt ()`. A C program that wants to end at once on a second signal asks
`dp_interrupt_signals ()` how often one has come.

### Stop a sender and its receivers in one program

The order matters, because the flag is the same for all of them:

1. **stop sending** when the flag is set;
1. **clear the flag**, or no receiver in this program can hear the ending (a
    program that only sends leaves it alone);
1. **send the end**, then **drain**;
1. **close** the receivers' sockets. That ends one that has no ending to hear.

Once the flag is cleared, the ending waits as at any other time: a second stop ends
a `send_eos()` that can't get out, and the drain ends at its limit.

Whole programs:
[`stream_clean_stop_demo.py`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/examples/stream_clean_stop_demo.py),
[`stream_clean_stop_demo.c`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/native/examples/stream_clean_stop_demo.c).
In C, a thread whose socket another thread may destroy needs a
[`dp_ctx_retain()`](../c-api/group__utils.md) before it starts.

## What you can rely on

- **One press ends any call that waits, in about a second**: a receive, a send to
    a server that has stopped reading, a ring's `wait()`, a read from a file or a
    pipe, a paced loop.
- **A file written in a `with` is whole**, and its header says how many samples
    are in it.
- **The end of a stream arrives**: no last frame is missing when it was ended as
    above.
- **`Interrupt` leaves nothing behind but the flag**: at the end of its block your
    program's own signal handlers are back.

## What to know

- **Start the receiver first.** One that starts after the sender has ended gets
    no frame and no ending, and waits. Give `recv()` a limit if that can happen. A
    work queue (PUSH/PULL) keeps both for one that comes late.
- **On a slow link, where you catch Ctrl+C decides what happens to the frames
    still under way.** Caught around the `with`, or not at all, the program ends
    within about a second; what hasn't arrived by then is lost, with a warning.
    Caught inside the `with`, or before a later `close()`, the close waits until
    everything has arrived, and a second press ends that
    ([what it waits for](streaming.md#what-close-waits-for)).
- **The flag stays set after the block**, so that code after it can see that the
    run was stopped. `Interrupt([]).resume()` clears it, and so does the next
    `Interrupt` that is given a signal.
- **One handler.** Don't install one of your own for a signal that doppler
    handles: `Interrupt([...])` and `dp_interrupt_on_signal ()` are the way.
- **A receiver outlives a restart of the server, and a fast sender doesn't.** The
    receiver waits and goes on. A sender keeps 8 MiB for the server, which at
    30 MB/s is a third of a second, and then fails. Start it again. To notice a
    lost server in a receiver, give `recv()` a limit.
- **`kill -9` can't be caught.** A file is then left without its end, and its
    receivers hear nothing. A terminal that was showing a screen stays as it is
    until you type `reset`.
- **Windows gives 5 s** when the console window is closed, and then ends the
    process, finished or not. That counts as `SIGTERM`. Ctrl+C and Ctrl+Break have
    no such limit.

Some things end by themselves, and Ctrl+C doesn't cut them short:

- **Closing a socket** takes up to a second when the server has stopped reading.
    That second is what delivers the last frames.
- **A telemetry `Capture`** writes its records before the call returns, because
    its file promises to have no hole.
- **A pipe whose reader is only slow** gets half a second to take the samples under
    way. What it hasn't taken by then is lost.
- **`wfmgen` into a program that neither reads nor ends** goes on waiting in two
    cases. On Linux, when it runs as another user than the owner of the pipe, as
    under `sudo -u`. On macOS, when the press comes in the instant before the
    write: press again.

## See also

- **A work queue** (PUSH/PULL) gives the ending to one worker, not to all:
    [`work_queue_shutdown_demo.py`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/examples/work_queue_shutdown_demo.py).
- **A running `wfmgen`** stops on Ctrl+C and drains by itself:
    [`graceful_shutdown_demo.py`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/examples/graceful_shutdown_demo.py).
- **Closing one socket** from another thread:
    [Closing a socket from another thread](streaming.md#closing-a-socket-from-another-thread).
- [Ending a wait](../design/io-termination.md): why it works this way.
