# ccsds-415 — the 415.1-B-1 receiver from C++, against the RPM

<!-- --8<-- [start:body] -->

The async DSSS receiver at the CCSDS 415.1-B-1 specification point, driven
from a C++17 program that links doppler statically from the installed
`-devel` RPM. It streams the point's scene through the receiver one chunk at
a time, times every chunk, captures every telemetry probe the receiver has to
a file, and checks itself. `plot.py` draws the capture and does nothing else.

It runs at both ends of the point's band, 2.2 and 2.8 GHz, and prints one
table with a column for each.

## Build and run it

On Fedora or EL8 (AlmaLinux, Rocky), x86_64 or aarch64, from any folder:

<!-- doc-version:start -->

<!-- docs-snippet: no-exec=downloads the release and installs packages; make rpm-walk runs these lines in clean Fedora and EL8 containers -->

```sh
curl -fsSL https://github.com/doppler-dsp/doppler/archive/refs/tags/v0.95.0.tar.gz \
  | tar -xz --strip-components=3 doppler-0.95.0/example-projects/rpm-consumer/ccsds-415
cd ccsds-415
./install-deps.sh
make run
make plot
```

<!-- doc-version:end -->

The first command gets the project from the latest release, and this page
describes the development branch. The folder you downloaded has its own
`README.md`, which describes the version you have: if a command here is
missing there, follow that one.

`./install-deps.sh` installs doppler's RPMs, `libdoppler-dsp` and
`libdoppler-dsp-devel`, from its GitHub release; gcc-c++, cmake and make; and
for the plots Python 3.9 or newer, with numpy and matplotlib in `.venv/` in
this folder. `--help` lists its options; with make there, `make install-deps`
runs it too.

On a clone of the repository, the project may need something newer than the
released RPM: `make run` then stops at a compile error that names something
doppler's headers do not have. If so, run `make package-linux` at the clone's
root (it needs Docker), and here
`./install-deps.sh --rpms ../../../dist/linux-packages`.

The RPM is the install, so CMake finds it with no path. Any other doppler
install works too: `make PREFIX=<prefix> run` for a `cmake --install` tree
or an extracted release tarball. CI builds it both ways: against the RPM on
Fedora and EL8 (`make package-linux-smoke`), and against a scratch install
on Ubuntu (`make rpm-consumer-check`).

`make plot` draws what `make run` captured, with no doppler wheel:

<!-- docs-snippet: no-exec=needs the captures make run writes -->

```sh
make plot                    # shows a figure per carrier
make plot PLOT_ARGS=--save   # writes build/out/<capture>.png instead
```

`make help` lists the knobs. The program's own options go through `ARGS`,
for example `make run ARGS='--carrier hi --esn0 6'`, or the point's Es/N0
4 dB over 20 s, `make run ARGS='--carrier lo --esn0 4 --seconds 20'`;
`--help` lists them. `--verbose` adds every other figure to the table: the
error rate's interval, the most the check allows and the loss that is, the
time allowed for lock, the slips, the processing time of the slowest chunk.
The build is quiet unless it fails: `make build`, or `V=1` with any target,
shows it. `--errors` prints where the bit errors fall in the scored stream:
the lag and the phase it is compared at, the first and last error, the
longest run, and a count for each tenth of it. `--drop-symbol N` and
`--repeat-symbol N` force a whole-symbol slip at the receiver's Nth symbol,
to see what the frames do across one.

## What it runs

The point's scene, built from installed objects. Its rates and limits are
the ones `doppler/ccsds/ccsds_415.h` holds; the code's parameters are
415.0-G-1's, named where `run.cpp` passes them (the C face has no names for
them yet, #3348):

- one composed scene (`dp_wfm_compose_*`, what `wfmgen` runs) at two samples
    a chip: the signal, clean, and the noise as a source of its own;
- the signal: a 1,023-chip Gold code spreading the point's stimulus at 3,000
    symbols a second, with a Doppler ramping at R_env, 11 Hz/s, through zero
    at mid-run. The stimulus is the
    design page's §1.4 period, repeated: a 275-symbol gap of the code
    alone, the 128-bit acquisition sequence, the EB90 start sequence and
    one CCSDS TC transfer frame (232.0-B-4) of 1 to 1,017 data octets,
    the length drawn per frame. The library describes and assembles each
    period (`dp_ccsds_415_frame_desc()`, `dp_wfm_frame_assemble_data()`);
    this program draws the lengths (`dp_random_ints()`) and fills the data
    from doppler's PN15;
- the noise: Es/N0 10 dB, 6 dB above the point's Es/N0 4 dB, from 50 ms
    before the signal arrives;
- one `RateConverter` to the 11 MSa/s capture, at the ratio
    `dp_ccsds_415_scene()` computes. The noise fills the scene's band, two
    chip rates, and not the whole capture: the receiver works on ratios, so
    only the input's total power is lower for it.

`make check` measures the scene's Es/N0 after the converter, at both carriers.

The receiver is the one the library builds at the point,
`dp_async_dsss_receiver_create_ccsds415()` (Python: `Ccsds415Receiver`),
designed for Es/N0 4 dB, so it is built once for its weakest signal.

The frames are read back from the receiver's decided symbols with no
truth, as a ground station would read them:

- a period is found by its 128-bit acquisition sequence and start
    sequence, one 144-bit marker, in either polarity (`dp_syncword_find()`),
    at the most errors whose false-frame probability over the bits
    searched is 1e-6 (`dp_syncword_max_errors_for()`);
- the header's fields are read back by name through the same description
    (`dp_wfm_frame_desc_field()`): the length, the SCID, the VCID and the
    frame sequence number;
- the CRC is checked (`dp_wfm_frame_desc_crc_ok()`), and every frame found
    counts, whatever it says;
- after a frame whose CRC holds, the next marker is one period on, and is
    tracked there, within 4 symbols; after one whose CRC fails, whose
    length field may itself be wrong, the search resumes;
- a frame found 1 to 4 symbols from where the last one ended is a slip:
    the stream gained or lost whole symbols between them, and the reader
    counts it and says where. (A length field with its lowest bit wrong
    moves the next frame by 8, so that is not counted.)

A whole-symbol slip in the receiver would show here as one failed CRC,
then frames read shifted by the slip, which the reader and the report
count. None is expected: the slips this example once showed are fixed
(#3349).

## What it checks

`make run` exits non-zero, with a sentence on stderr for each check that
failed, unless, at each carrier:

1. the lock is sustained within the point's lock allocation, 20 s from
    arrival (`DP_CCSDS_415_LOCK_S`);
1. the polarity is declared: the receiver finds a code-only window after
    lock (§4.13 of the design page), and the declaration lies in a
    code-only gap of the stimulus, not in a frame. Until then the polarity
    is unknown, so the scored stream and the frame verdicts open at the
    declaration, never before it;
1. the BER over the locked stream, scored against the stimulus that was
    sent (`dp_ber_meter_measure()`, which aligns on a stretch of data after
    the declaration and scores from its end), is not shown to be worse
    than the BPSK bound at the Es/N0 run less 1.13 dB: it fails when the
    meter's exact 99% interval (`dp_ber_confidence()`) lies wholly above
    `dp_ber_theory_ber()` there. 1.13 dB is the worst settled loss the
    receiver's certification record measured at this point (2.8 GHz, Es/N0
    4 dB; §2.6 of
    `src/doppler/dsss/tests/validation/async_dsss_receiver/results.md`),
    and the allowed loss itself is the owner's to set (#3157). The record
    covers unslipped bursts at Es/N0 4 to 7 dB, so above 7 dB, the default
    10 dB included, the figure is carried beyond what it measured. With
    `--verbose` a run prints the loss its own rate implies
    (`dp_ber_esn0_db_for_ser()`);
1. no call filled its output capacity, so no symbol was dropped;
1. the capture is complete (`dp_tlm_capture_close()` returns `DP_OK`);
1. every probe the receiver registers emitted at least once;
1. at Es/N0 10 dB and up, every frame sent whole inside the locked stream
    was read. Below that a good receiver misses a start sequence now and
    then, so the count is printed and not checked;
1. each frame's CRC verdict is the one the truth gives: pass when the
    transfer frame, which is what the CRC covers, was received as sent,
    fail when not. Each frame is the period nearest
    where the meter's alignment puts it, within 4 symbols, so frames read
    across a slip are judged where they are, and `--verbose` says how many
    were shifted and by how much. A frame read where none was sent is
    wrong whatever its CRC says.

The locked stream opens where all five lock flags of
`dp_async_dsss_receiver_status()` are sustained: symbol, code, carrier,
demodulator carrier and sync, each read as up only while the receiver is
tracking. `dp_ber_lock_all()` takes the latest of their sustained symbols,
each sustained by `dp_ber_lock_symbol()`'s rule. That is the window the
receiver's certification record scores in (the design page's §4.12, "The
error-rate window"), through the same primitive. Since #3350 the symbol and
code flags are gated on tracking too, as the record reads them, so a run
from before it may open its window earlier than one after.

## Chunks

A call to `dp_async_dsss_receiver_steps()` writes its symbols into a buffer
the caller sizes. This program sizes it with
`dp_async_dsss_receiver_steps_max_out (rx, chunk)`: the most one call of
`chunk` samples can deliver. Sized to that, no call holds symbols back for
the next one or refuses its input (doppler#2469), so any chunk works, and
the run checks that every call took its chunk.

That count is bounded by the chain's structure, never by the timing loop.
The demodulator emits at most one symbol per input; its inputs are a
fixed-rate converter's outputs from the code loop's partial correlations; a
call runs at most `x_len + H` samples (its own, plus the carried code period
or a hand-over's history), and the code loop emits at most its own bound of
partials for them. At the point, with the receiver's own configuration:

| carrier | bound at 1 | bound at 4,096 | bound at 65,536 |
| ------- | ---------- | -------------- | --------------- |
| 2.2 GHz | 49         | 72             | 339             |
| 2.8 GHz | 40         | 58             | 328             |

Read from `Ccsds415Receiver(code, carrier_freq_hz=fc).steps_max_out(n)`
(measured 2026-11-28). The bound is a worst case by the demodulator's one
symbol per input: a tracking call of 4,096 samples makes a few symbols.

## What it measures

Each chunk's processing time per sample goes into the capture as the probe
`app.proc_ns`, beside the receiver's own. The table's speed is the sample
period, 90.9 ns at 11 MSa/s, over the run's processing time per sample. The
slowest chunk, under `--verbose`, is one that searches or hands over.

An example, not a claim: on 2026-12-29, on an Intel Core Ultra 5 325 (one
thread, a Release build), it printed

```text
CCSDS 415 receiver · 3,000 symbols/s · Es/N0 10 dB · 10 s

                          2.2 GHz         2.8 GHz
  Locked after             0.55 s          0.58 s
  Frames read              5 of 5          5 of 5
    passed CRC                  5               5
    failed CRC                  0               0
  Bit errors          0 in 27,871     0 in 27,823
  Speed            39 × real time  37 × real time

  ✓ all checks passed
  Captures in build/out · make plot draws them
```

## The capture

One file per carrier, `ccsds415-<carrier>.tlm`, written by doppler's
lossless capture (`doppler/dp_tlm_capture/dp_tlm_capture_core.h`), with a
`-meta` JSON sidecar. The records are 16 bytes each. The sidecar carries
their layout (`dtype`), the probe table and the sample clock, so `plot.py`
reads the format from the file rather than restating it.

## The TUI

`ccsds415-tui` is a second front end over the same run (`run.cpp`), not a
second receiver: the scene, the receiver, the capture and the checks are
the batch binary's. It draws, five times a second:

```text
 CCSDS 415 receiver                                 2.8 GHz · 3,000 symbols/s
╭─Signal──────────────────────────────╮╭─Symbols─────────────────────────────╮
│ Locked                        ● yes ││       ⢄    ⠠     ⠈         ⠂⢀    ⡀  │
│ C/N0                     44.9 dB-Hz ││ ⠠   ⠁⠁⢀⡐⣂⡁   ⡀   ⠈       ⢀⢴⠐⢀⠈   ⢀  │
│ Es/N0                       10.2 dB ││  ⢀ ⡠ ⠦⣓⠵⣵⡲⠂⡐⢄    ⠈  ⠈  ⢌⢠⢗⡣⠼⣴⡝⡄⣀⣀   │
│ Doppler                   +165.5 Hz ││⠄ ⠄ ⠄⢼⣥⣨⡽⣮⣟⠊⠌⢀⠄ ⠄ ⠌ ⠄ ⠄⠁⠔⢊⢮⣧⣯⢷⣖⢇⢄⡀⠄ ⠄│
│                                     ││  ⠈  ⠈⢈⢯⣾⠮⡉⡷⠂⠂⠆⢀  ⠈    ⠄⠑⠸⠿⢸⡻⠩⣄⠉⢠⠣   │
│ Speed              38.4 × real time ││     ⠨⠨⡁⡉⠈⠊⠂      ⠈    ⢀⠰⢀⡓⠚⢫⠏⡙⠆     │
│ Time per sample      2.4 of 90.9 ns ││    ⡀    ⠔ ⠡      ⠈       ⠁⡁ ⢀ ⠈     │
╰─────────────────────────────────────╯╰─────────────────────────────────────╯
╭─Frames─────────────────────────────────────────────────────────────────────╮
│ Frames                           19    Last frame               863 octets │
│   passed CRC                     18    Spacecraft / channel         42 / 1 │
│   failed CRC                      1    Polarity                     normal │
│ Missed                            0    Symbol slips                      0 │
╰────────────────────────────────────────────────────────────────────────────╯
 ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━  30.0 / 30.0 s   done, q quit
```

- **Signal**: whether all five lock flags are up; the C/N0, from the
    receiver's `rx.cn0` probe, averaged over 0.2 s for the
    screen (the capture keeps every reading), and the Es/N0 at the symbol rate from it; the
    Doppler the receiver tracks; and the speed over the run so far;
- **Symbols**: the last 400 the receiver returned, I across and Q up, on one
    scale for the whole run. It is set from the amplitude of the first 400
    symbols after the lock and the Es/N0 asked for, so that both clouds show
    out to three standard deviations of the noise; a symbol beyond the panel
    is left out. Until then, 0.13 s after the lock, only the axes show;
- **Frames**: those found in the decided symbols, with no truth, with
    their CRC verdicts, the start sequences missed, and the last frame's
    header read back.

A value the receiver does not have yet, such as the C/N0 while it searches,
is drawn as "–". In a terminal narrower than 78 columns the panels are
stacked. The receiver's other readings are in the capture, and `make plot`
draws the main ones. Three figures are in neither: the time the display
itself takes, a frame's sequence number, and the place of a slip, which
`ccsds415 --verbose` prints for the first one.

It runs on one thread. The timed span is the receiver call alone; the
drawing and the pacing fall outside it. By default each chunk is held to
real time, so its 30 s scene takes 30 s and lock can be watched happening,
then the Doppler ramping through zero; `--unpaced` runs it as fast as it
goes. Paced, the speed reads lower than unpaced: the receiver starts each
chunk with a cache the sleep has let go cold.

When every scene has ended, the last screen stays up, its last line reading
"done", until `q`.

`q`, Ctrl-C or closing the window quits early, through the same teardown:
the display closes, then the capture. Stopping is the user's choice, not the
receiver's failure, so a stopped run answers only what a partial run can: the
capture is complete and holds every record emitted so far, and no call filled
its capacity. It exits 0 when those hold, and says when it stopped and which
full-scene checks (the lock time, if not yet reached; the bit errors; the
frames) it did not make. `--snapshot` and `ccsds415` keep the full checks.

<!-- docs-snippet: no-exec=needs the RPM and FTXUI; package-linux-smoke runs the TUI's snapshot on Fedora -->

```sh
./install-deps.sh --tui   # ftxui-devel; on EL8 from EPEL
make tui
```

It is built against FTXUI 5 or later and written to what 5.0.0 through
7.0.3 share. `--snapshot` needs no terminal: it runs the scene unpaced and
prints the progress line half-way and the last frame as text. CI runs it on
Fedora, with FTXUI 7, and each release's check on EL8 too, with FTXUI 5
(`tests/install/tui-terminal-check.sh`). Every panel row has to carry a value
of its kind, on lines of one width, and the progress line to keep its places.
In a terminal, the cursor has to be hidden while the display is up, and back
after `q`, Ctrl-C, SIGHUP, SIGQUIT, an error and the scene's end. Closing the
terminal has to end the program.

Where no package provides FTXUI (Ubuntu), fetch a pinned, hashed
release: `make tui CMAKE_ARGS=-DCCSDS415_FETCH_FTXUI=ON`. That path builds
on Ubuntu with FTXUI 7.0.3 and 5.0.0, but no CI job runs it; neither does
one run EL8 with EPEL's FTXUI.

## Compilers

The example is C++17 over doppler's C headers, and passes doppler's
complex samples as C99 `float _Complex`, which GCC and Clang accept in C++
as an extension and MSVC does not. So it builds with:

- **GCC**: 8.5 (EL8, the RPM's toolchain), 13.3 (Ubuntu) and Fedora's,
    each in CI;
- **Clang**: 21.1.8, by hand, not in CI (#3347);
- **clang-cl**: on Windows, in CI, as
    [the Windows project](https://doppler-dsp.github.io/doppler/example-projects/windows-consumer/ccsds-415/);
- **not MSVC**'s own `cl.exe`.

<!-- --8<-- [end:body] -->
