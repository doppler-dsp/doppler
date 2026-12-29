# burst-pipeline — a burst waveform end to end

<!-- --8<-- [start:body] -->

Describe a frame, generate the train, sweep it, write a BLUE file, read it
back. Copy this directory as the starting point for a downstream that
generates realistic burst traffic and then does something with it.

Every number it prints is measured on the machine that runs it, with units.
Every claim it makes is checked, and a failed check exits non-zero — an
example that validates nothing still exits 0, so this one does not rely on
you reading the output.

## What it demonstrates

1. **A frame the caller builds.** A `dp_wfm_frame_desc_t` assembled from
    `dp_wfm_frame_add_field` / `add_derived` / `add_stage` — fields in wire order,
    a CRC-16 stage covering a span it names — attached to a source. No
    `wfmgen` flag spells this layout.

1. **`repeats` is not shorthand for listing segments.** Sixty bursts listed as
    sixty segments carry **identical** noise: a listed segment restarts the
    source from its declared seed. One segment with `repeats = 60` fixes the
    signal and draws fresh AWGN per instance. Both are checked, in both
    directions, because the difference is invisible in a plot and fatal to a
    Monte-Carlo run.

1. **Where the declared SNR actually shows up.** SNR is a property of a
    *source*, and the floor it implies runs through the whole segment — the
    gap is the channel, not digital silence. Measured with the library's own
    estimators: ≈11.5 dB data-aided and ≈11.6 dB blind, against 12 dB
    declared.

1. **What a `Plan` does and does not cache.** It caches the clean signal and
    redraws the noise every point, so the saving is the signal's share of the
    work — modest for a low-duty burst train, larger as the on-time fraction
    or the per-sample signal cost grows. Both timings are printed and
    **neither is asserted**: a ratio is a property of the machine. What is
    asserted is that a cached render is byte-identical to composing the scene.
    That check is not decoration: a cache that is fast because it quietly
    renders less is not something a stopwatch can catch.

1. **BLUE round-trips.** cf32 out and back is byte-exact, both halves timed
    with the consumer's own work inside the read loop.

1. **And then it receives.** The consumer does not know where the bursts are:
    it demaps the whole record, gaps included, and pushes the bits into a
    **frame reader** built from the description the transmitter used. The
    reader takes the marker from it, finds each frame in either polarity and
    checks its CRC. It needs no payload truth, so the result is a frame error
    rate a receiver could compute on a capture it did not generate.

## Build and run

You need doppler installed somewhere CMake can find it:

```sh
cmake --install /path/to/doppler/build --prefix ~/.local
make PREFIX=~/.local run
```

Drop `PREFIX=` for a system install. `make help` lists the knobs; `make clean`
removes `build/`. `make run` builds and runs **both** link modes — the static
one is where a missing transitive dependency shows up.

## Which call to reach for

Use the library's measurement rather than writing your own — one fewer local
convention to drift from the one doppler ships.

| you want                                 | call                                                  |
| ---------------------------------------- | ----------------------------------------------------- |
| SNR of a burst, knowing what was sent    | `dp_snr_data_aided_db`                                |
| SNR of a burst, knowing nothing about it | `dp_snr_m2m4_db`                                      |
| to tell a silent gap from a noisy one    | `dp_snr_m2m4_db` — NaN on a block with zero power     |
| the frames in a bit stream, checked      | `dp_frame_reader_push`, then `dp_frame_reader_frames` |
| a frame's data                           | `dp_frame_reader_frame_data`                          |
| the frame error rate, with its interval  | `dp_frame_reader_fer`                                 |

### Name the marker when two fields could be it

A receiver looks for the last field of known bits ahead of what the CRC
covers. Here that would be the 16-bit header, so the description says which
field it is: `dp_wfm_frame_set_marker (&d, "sync")`. The longer marker is the
safer one: the reader takes a marker in either polarity, so noise matches all
63 bits once in 2⁶² bits, and all 16 once in 32,768.

### The reader works in bits, so give it bits

It says which **bit** a frame starts on and whether it came in complemented. It
cannot resolve timing finer than a symbol and is not meant to — recovering a
fractional-sample offset is a timing loop's job (`symsync`, `ratesync`).

That boundary is why this example runs at **one sample per symbol**. The frame,
the search and the CRC are all questions about symbols; oversampling would add
a pulse shape to match and a sample phase to recover, neither of which changes
any answer here.

## Two things that will bite you

Both are comments in `main.c` too, because they cost a build rather than a
read:

- **A downstream that does its own maths links `-lm` itself.** This program
    calls `log10()` and `fabs()`; without `m` on the link line the static target
    fails at link time. doppler's own libm use comes with the imported target —
    yours does not.
- **`dp_wfm_writer_destroy` *is* `dp_wfm_writer_close`.** The header says C callers
    may use either name. Calling both, as a create/destroy pair invites, closes
    the `FILE` twice and segfaults inside `ferror()`. Call one, and check its
    status.

<!-- --8<-- [end:body] -->
