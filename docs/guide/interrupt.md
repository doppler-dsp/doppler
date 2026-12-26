---
description: "Stop a blocking run with Ctrl+C: the process-wide interrupt flag, and the scoped Interrupt guard that arms it."
---

# Stopping a Run

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/guide/interrupt/">Read it on the documentation site</a>.
</p>

The one flag every blocking wait in doppler consults lives in
[`doppler.interrupt`][doppler.interrupt], with the scoped guard that arms
it.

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
        # Ctrl+C is what ends this loop in a real run. The request is made
        # in-process here because the guard CHAINS to the interpreter's own
        # SIGINT handler, so a genuine signal would raise KeyboardInterrupt
        # out of this page rather than let it finish.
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
    [`receiver.py`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/examples/receiver.py),
    [`receiver.c`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/native/examples/receiver.c).
- **A work queue** (PUSH/PULL) gives the ending to one worker, not to all:
    [`work_queue_shutdown_demo.py`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/examples/work_queue_shutdown_demo.py).
- **A running `wfmgen`** stops on Ctrl+C and drains by itself:
    [`graceful_shutdown_demo.py`](https://github.com/doppler-dsp/doppler/blob/v0.94.0/src/doppler/examples/graceful_shutdown_demo.py).
- **Closing one socket** from another thread, and nothing else:
    [Closing a socket from another thread](streaming.md#closing-a-socket-from-another-thread).
