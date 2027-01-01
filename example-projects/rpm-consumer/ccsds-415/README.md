# ccsds-415 — a CCSDS 415.1-B-1 receiver in C++

<!-- --8<-- [start:body] -->

A C++ program that receives a CCSDS 415.1-B-1 spread-spectrum signal with
doppler's receiver, reads its frames and checks their CRCs. It makes the
signal itself, noise and Doppler included, so it needs no radio and no
recording.

On Fedora or EL8 (AlmaLinux, Rocky), x86_64 or aarch64, from any folder:

<!-- doc-version:start -->

<!-- docs-snippet: no-exec=downloads the release and installs packages; make rpm-walk runs these lines in clean Fedora and EL8 containers -->

```sh
curl -fsSL https://github.com/doppler-dsp/doppler/archive/refs/tags/v0.96.0.tar.gz \
  | tar -xz --strip-components=3 doppler-0.96.0/example-projects/rpm-consumer/ccsds-415
cd ccsds-415
./install-deps.sh
make run
make plot
```

<!-- doc-version:end -->

This page describes the development branch. The folder you downloaded has
its own `README.md`: follow that one where the two differ.

`make run` receives 10 s of signal at each end of the 415 band:

```text
CCSDS 415 receiver · 3,000 symbols/s · Es/N0 10 dB · 10 s

                          2.2 GHz         2.8 GHz
  Locked after             0.48 s          0.54 s
  Frames read            10 of 10        10 of 10
    passed CRC                 10              10
    failed CRC                  0               0
  Speed            48 × real time  46 × real time

  ✓ all checks passed
  Captures in build/out · make plot draws them
```

It exits with an error, and says why, when the receiver does not lock, when
no frame passes its CRC, or when the capture lost a record.

Options go through `ARGS`: `make run ARGS='--carrier hi --seconds 20'`, and
`make run ARGS=--help` lists them. At `--esn0 4`, the weakest signal the
receiver is designed for, it locks, but frames of this length do not get
through without coding, and some frames are not counted at all, because the
start sequence or the header is damaged. For the error rate at each Es/N0 see
the receiver's
[certified report](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/dsss/tests/validation/async_dsss_receiver/results.md).

## Use the receiver in your program

Copy it from `run.cpp`:

- `Run::Run()` creates the receiver, attaches its telemetry and opens the
    capture;
- `Run::step()` hands it a chunk of samples, of any size, and takes the
    symbols;
- `Run::read_frames()` reads the frames that ended in that chunk.

`scene.cpp` makes the signal: leave it out when you have your own. Your
samples are complex floats at the rate the receiver was created with, here
11 MSa/s. `gold_code()` is the spreading code of a test mission: put in
your own.

This receiver is set up for the CCSDS 415 link. For another link, use the
general `async_dsss_receiver` (`AsyncDsssReceiver` in Python): the same
receiver with every setting open. [The guide on receivers](https://doppler-dsp.github.io/doppler/guide/dsss-receivers/)
covers both.

`CMakeLists.txt` finds doppler and links it. For an install that is not the
RPM, name its folder: `make PREFIX=<prefix> run`.

## The TUI

The same run, drawn as it goes, at real time:

<!-- docs-snippet: no-exec=needs the RPM and FTXUI; package-linux-smoke runs the TUI's snapshot on Fedora -->

```sh
./install-deps.sh --tui
make tui
```

`q` quits, and prints the table for what was received so far. Without a
package of FTXUI, 5 or newer, for your system, fetch it:
`make tui CMAKE_ARGS=-DCCSDS415_FETCH_FTXUI=ON`.

## The capture

Every reading of the receiver goes to `build/out/ccsds415-<carrier>.tlm`,
and its format to the `.tlm-meta` beside it. `make plot` shows a figure for
each carrier; `make plot PLOT_ARGS=--save` writes PNG files instead. Its four
panels: how the receiver locks, the Doppler it measures against the true one,
the symbols it recovers, and how strong the signal is.

## Compilers

GCC 8.5 or newer, or Clang. On Windows, clang-cl, as
[the Windows project](https://doppler-dsp.github.io/doppler/example-projects/windows-consumer/ccsds-415/)
does. Not MSVC's `cl.exe`, which has no C99 complex numbers.

## With a clone of the repository

The project there may need something newer than the released RPM, and then
does not compile. Run `make package-linux` at the clone's root (it needs
Docker), and here `./install-deps.sh --rpms ../../../dist/linux-packages`.

<!-- --8<-- [end:body] -->
