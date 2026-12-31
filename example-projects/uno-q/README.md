# uno-q — an RTL-SDR receive front end on a small ARM board

<!-- --8<-- [start:body] -->

The first stages of a receiver fed by an RTL-SDR, as a downstream project:

```text
cu8 bytes ─→ U8ToF32 ─→ DDC (mix by −offset, decimate by rate) ─→ PSD
```

It was written for, and measured on, an **Arduino UNO Q** (Qualcomm QRB2210,
four Cortex-A53-class cores, Debian 13), but nothing in it is board-specific.
It builds and runs anywhere doppler does, which is how CI checks it. Copy the
directory as the starting point for an SDR front end.

## Three modes

| command                                                 | input                                   | what it does                                                                                                                                                                                                  |
| ------------------------------------------------------- | --------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `uno_q_shared [flags]`                                  | none                                    | **Self-test.** Synthesises one second of what an RTL-SDR would send (a tone at `--offset` in noise, through a model of its 8-bit ADC), runs the chain and checks the result. Any failed check exits non-zero. |
| `uno_q_shared [flags] -` or `uno_q_shared [flags] FILE` | `cu8` on stdin, or a capture file       | **Live.** Reports throughput, CPU load, the strongest peaks and the level in the channel. Nothing is checked, because live RF is not known in advance.                                                        |
| `uno_q_shared [flags] --nats URL`                       | `ci8` frames from `uno_q_pub` over NATS | **NATS.** Counts lost and repeated frames from the wire header, then runs the same chain. Built when the doppler install has its stream component.                                                            |

| flag          | default   | meaning                                                                            |
| ------------- | --------- | ---------------------------------------------------------------------------------- |
| `--fs HZ`     | `2.4e6`   | input sample rate                                                                  |
| `--offset HZ` | `250e3`   | where the wanted channel sits relative to the tuned centre; the DDC mixes it to DC |
| `--rate R`    | `0.125`   | DDC output/input rate                                                              |
| `--n N`       | `1024`    | PSD frame length                                                                   |
| `--seconds S` | until EOF | live only: stop after `S` seconds of input                                         |
| `--nats URL`  | none      | NATS mode: receive from this endpoint                                              |
| `--pattern P` | `sub`     | NATS: `sub` (core pub/sub) or `pull` (JetStream work queue)                        |
| `--check`     | off       | NATS: apply the self-test's checks to what arrived                                 |

## Build and run

```sh
make build              # configure and compile
make run                # build, then self-test in both link modes
make clean
```

`PREFIX=<dir>` points at a doppler install (a `make package-c` tree or a
release tarball); `CPU_FLAGS=<flags>` adds compiler flags for this program.

## What the self-test checks

Every number is measured on the machine that runs it. Throughput is printed
and never asserted, because it is a property of the machine.

1. **The `cu8` bias is present before the DDC.** An RTL-SDR's zero sits at
    code 127.5, and `U8ToF32`'s fast `shift` mode centres on 128, so the
    converted stream reads 0.5/128 low. The self-test measures it:
    −0.003824 (I) and −0.003913 (Q), against −0.003906 predicted.
1. **The tone is mixed to DC**, within one bin.
1. **The in-channel SNR matches its prediction**, within 1 dB. The prediction
    is computed from the scene and the chain's own parameters: 48.33 dB
    predicted, 48.48 dB measured.
1. **The DDC filters the bias out.** Mixing moves the bias to `−offset`,
    outside the channel. Its image reads −62.1 dB against −62.0 dB of noise
    around it; unfiltered, it would read −45.2 dB.

Each check has been shown to fail when the thing it guards is broken:

| deliberate defect                           | caught by |
| ------------------------------------------- | --------- |
| mixing in the wrong direction               | 2 and 3   |
| the `midpoint` converter, which has no bias | 1         |
| noise 1.5× what the prediction assumes      | 3         |
| an ADC model centred on 128                 | 1         |
| `--rate 1`, so no decimation filter         | 4         |

Two lessons are built into how it measures:

- **Measure noise where the signal is.** `dp_psd_noise_floor()` is a median over
    the whole output band. The plain DDC uses an uncompensated CIC (see
    `ddc_core.h`), so the band isn't flat: −0.2 dB within ±0.1 of the output
    rate, −3.5 dB at ±0.25 and −12 dB near the edge. Against the band-wide
    median, the SNR read 3.6 dB too high.
- **Keep wideband channels in the flat part.** For the same reason, choose
    `--rate` so the channel fits within about ±0.1 of the output rate. For
    broadcast FM (±75 kHz) that's `--rate 0.25` (600 kSa/s), not `0.125`.

## On an Arduino UNO Q

The board runs Debian 13 on four Cortex-A53-class
cores (`/proc/cpuinfo` part `0x801`); GCC 14.2 and CMake 3.31 from Debian.

**Connecting to the board.**

The board has one USB-C port, and it can only report itself as a power sink.
So the port is either a **device link to a PC** (power, `adb`, and a
tunnel for samples) or a **host port on a power-delivery hub** (the dongle
plugs into the hub). Pick one; the build steps are the same.

```mermaid
flowchart LR
    subgraph A["A: PC is the USB host (measured)"]
        direction LR
        pcA["PC<br/>rtl_tcp :1234 or NATS :4222"] -- "USB" --> hubA["powered hub"]
        hubA -- USB --> dA["RTL-SDR"]
        hubA -- "USB-C<br/>adb shell, adb reverse" --> bdA["UNO Q<br/>uno_q_shared"]
        pcA -. "SSH over Wi-Fi" .-> bdA
    end
    subgraph B["B: board is the USB host (measured)"]
        direction LR
        hubB["PD pass-through hub<br/>(+ power supply)"] -- "USB-C" --> bdB["UNO Q<br/>rtl_sdr | uno_q_shared"]
        dB["RTL-SDR"] -- USB --> hubB
        pcB["PC"] -. "SSH over Wi-Fi" .-> bdB
    end
```

**A. PC as the host.** The PC's USB port goes to a powered hub; the dongle
and the board's USB-C port go to two of the hub's other ports (a direct PC
port for either works too). The PC sees both, and the dongle stays on the
PC:

```sh
lsusb | grep -E 'RTL2838|UNO Q'     # the dongle and the board
adb devices                         # the board is listed as `device`
adb shell                           # a shell on the board
```

`adb reverse` carries samples to the board over the same cable (see
[Dongle on a PC](#live-input-from-an-rtl-sdr) and
[Over NATS](#over-nats-every-frame-accounted-for)), so the board needs no
network for the stream. If it is on Wi-Fi, `ssh arduino@<board-address>`
gives the same shell. Under `adb shell`, set `TMPDIR=/tmp` (see Board
notes).

**B. Board as the host.** The single USB-C port must carry power in and USB
data out at once, so this needs a USB-C hub or dock with **power-delivery
pass-through**: the hub takes the supply on its PD input, powers the board
over the same cable, and exposes its downstream ports to the board as host.
A plain bus-powered hub can't do this, and neither can an unpowered
adapter.

Arduino sells one for the board (not tested here), the
[USB-C Hub (8-in-1)](https://thepihut.com/products/arduino-usb-c-hub-8-in-1)
(65 W power passthrough, a USB-C data port, USB-A 2.0 and 3.0 ports, 4K30
HDMI, 100 Mbps Ethernet, SD and TF readers). It needs external power on its
PD port. The dongle goes in a USB-A port (2.4 MSa/s is about 4.8 MB/s, well
inside even USB 2.0), and the Ethernet port gives the board a wired address
for SSH if Wi-Fi is a problem.

Nothing arrives over the cable to the PC, so the shell comes over the
network. Join the board to Wi-Fi once, then:

```sh
ssh arduino@<board-address>         # a fixed address avoids DHCP surprises
```

Measured with the board booted with a PD pass-through hub already attached.
That hub is not Arduino's: it reports two Genesys Logic hub chips
(05e3:0610 and 05e3:0626) and a Gigabit Ethernet adapter (ASIX AX88179). The
board enumerated all of them and the dongle. `lsusb` on the board
lists the dongle when it works; if it doesn't, the board did not take the
host role.

The dongle needs the RTL-SDR tools and permission to open it:

```sh
sudo apt install rtl-sdr
sudo usermod -aG plugdev arduino    # then log in again; the udev rule grants plugdev
rtl_test -t                         # finds the R820T tuner
```

Without the group, `rtl_test` fails with `usb_open error -3` ("Please fix
the device permissions"). `rtl_test -t` ends with "No E4000 tuner found" on
an R820T dongle; that is the expected result. `arduino` is the board's
default user; the address is whatever your router or `nmcli` shows. If Wi-Fi
connects but gets no IPv4 address, see Board notes.

Either way, finish with the toolchain and build below, run on the board.

**Toolchain.** The board ships without one:

```sh
sudo apt install build-essential cmake ninja-build
```

**Install doppler** from a clone of this repository, then build this project
against it:

<!-- docs-snippet: cwd=. -->

```sh
make package-c PREFIX=$HOME/.local                 # from doppler's root
make -C example-projects/uno-q PREFIX=$HOME/.local run
```

**Tuning.** `-march=native` does nothing on this board: GCC does not know the
core and resolves it to plain `armv8-a+crc+crypto` with no tuning. A
`-mcpu=cortex-a53` build is no longer worth the trouble: on average doppler's
benchmarks run about as fast without it. If your own code gains from it,
build doppler the same way, from its root:

<!-- docs-snippet: cwd=. -->

```sh
make package-c PREFIX=$HOME/.local CMAKE_ARGS=-DCMAKE_C_FLAGS=-mcpu=cortex-a53
```

**Throughput of this chain**, measured on 2026-09-26 with the self-test on
one core: 20.0 MSa/s, 8.3× real time at 2.4 MSa/s (portable build). The
desktop x86-64 machine used for comparison ran it at 275 MSa/s.

**What doppler does on this board.** Every rate is in millions of samples a
second, on one core unless the row names threads. An RTL-SDR sends 2.4. Rates
count the samples that go in; `LO` alone, which has no input, counts those
that come out. The numbers are the library's own benchmarks; the desktop is
an AMD Ryzen AI 9 465. Every row measured on the board is in
`boards/cortex-a53` of
[doppler's benchmarks](https://github.com/doppler-dsp/doppler/tree/v0.95.0/benchmarks).

<!-- board-table:start -->

Measured on the board on 2026-12-31:

| MSa/s                                   | UNO Q, v0.96.0 | desktop, v0.96.0 |
| --------------------------------------- | -------------: | ---------------: |
| **Converters**                          |                |                  |
| `U8ToF32`, `shift`                      |          1,248 |           13,979 |
| `I16ToF32`                              |            986 |           18,311 |
| **Oscillator and mixer**                |                |                  |
| `LO`                                    |           73.8 |            2,570 |
| `LO`, mixing a block down               |            172 |            2,907 |
| **FIR filter**                          |                |                  |
| 15 real taps                            |           42.7 |              740 |
| 15 complex taps                         |           28.5 |              355 |
| 63 real taps                            |           12.8 |              199 |
| 63 complex taps                         |            8.4 |             90.4 |
| 255 real taps                           |            3.5 |             50.9 |
| 255 complex taps                        |            2.2 |             22.7 |
| **Rate change, `RateConverter`**        |                |                  |
| to 1/2                                  |           26.9 |              415 |
| to 1/4                                  |           18.2 |              276 |
| to 1/8                                  |           78.7 |              766 |
| to 1/8, `compensate=True`               |           70.3 |              718 |
| to 1/10                                 |           63.6 |              639 |
| to 1/10, `compensate=True`              |           58.4 |              605 |
| to 1/3                                  |           50.2 |              582 |
| to 2x                                   |            8.3 |             80.7 |
| **`FFT`**                               |                |                  |
| 256 points                              |           67.6 |              972 |
| 1,024 points                            |           61.1 |              859 |
| 4,096 points                            |           44.2 |              737 |
| 16,384 points                           |           29.3 |              653 |
| 65,536 points                           |            7.4 |              565 |
| **`FFT2D`**                             |                |                  |
| 64 x 64                                 |           30.6 |              510 |
| 64 x 128                                |           29.2 |              491 |
| 256 x 256                               |           16.5 |              441 |
| 512 x 512                               |           12.7 |              260 |
| **4,096 columns of a 256 x 4,096 grid** |                |                  |
| a loop, one column a call               |            4.9 |             36.8 |
| one batched call                        |           27.0 |              706 |
| one batched call, 2 threads             |           51.3 |            1,134 |
| one batched call, 4 threads             |           95.0 |            2,401 |
| **4 new rows a call, 64 x 64**          |                |                  |
| the 4 rows alone                        |           71.3 |            1,103 |
| the 4 rows, then all columns            |            3.2 |             54.1 |
| the whole grid again                    |            2.0 |             31.9 |
| **4 new rows a call, 64 x 128**         |                |                  |
| the 4 rows alone                        |           66.5 |            1,052 |
| the 4 rows, then all columns            |            3.2 |             53.9 |
| the whole grid again                    |            1.9 |             30.8 |

<!-- board-table:end -->

**`compensate=True`** adds a short filter, for less droop towards the band edge
([guide: CIC droop compensation](https://doppler-dsp.github.io/doppler/guide/resampling/#cic-droop-compensation)).

**Many columns, one call.** Transforming the columns of a grid one at a time
is slow, because each column's samples lie far apart in memory. One call for
all of them is 5 times faster here and over 15 on the desktop:
`execute_many_cf32(x, axis=0)` in Python, `dp_fft_execute_many_cf32()` in C
([guide: Many transforms along one axis](https://doppler-dsp.github.io/doppler/guide/fft/#many-transforms-along-one-axis)).

**A grid that gains a few rows at a time.** Keep the rows already
transformed, transform the new ones and redo the columns: 1.6 times faster
than the whole grid again. These rows count the new samples only
([guide: A window that slides a row at a time](https://doppler-dsp.github.io/doppler/guide/fft/#a-window-that-slides-a-row-at-a-time)).

**On your own board**, from doppler's root: `make bench-board VERSION=X.Y.Z`
measures all of this in about 10 minutes, plus the build. `make bench` in
this folder times the 2-D correlation detector and its parts through the
installed library.

**Board notes:**

- The CPU governor defaults to `schedutil`. For repeatable timing, run
    `echo performance | sudo tee /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor`;
    it resets on reboot.
- If Wi-Fi connects but gets no IPv4 address, check the NetworkManager log for
    `acd conflict`. That means the router offered an address another device
    already holds. Reserve an address for the board on the router, or give it
    a fixed one with `nmcli`.
- Under `adb shell`, `TMPDIR` is `/data/local/tmp`, which doesn't exist on
    Debian. Set `TMPDIR=/tmp`, or use SSH.

## Over NATS: every frame accounted for

`librtlsdr` and `rtl_tcp` never report lost samples. doppler's own wire
header numbers every frame, so over NATS a missing frame is a gap in the
sequence and a redelivered one is a repeat, and the receiver counts both
exactly. The end-of-stream frame takes the next number, so loss at the tail
is counted too.

`uno_q_pub` puts the dongle on the wire. The wire has no unsigned-8
format, so it sends each code as `x - 128` (`ci8`). The receiver decodes
that with `I8ToF32`, which is bit-identical to `U8ToF32("shift")` on the
original bytes.

The first line below starts a NATS broker; if you have none, the docs say [how
to get one](https://doppler-dsp.github.io/doppler/install/broker/).

```sh
nats-server -js                                                  # a broker
rtl_sdr -f 100e6 -s 2.4e6 - | build/uno_q_pub --nats nats://127.0.0.1:4222/rtl --fs 2.4e6 --fc 100e6
build/uno_q_shared --nats nats://127.0.0.1:4222/rtl --offset -100e3 --rate 0.25 --seconds 10
```

Two patterns, with the same code on both ends:

| pattern                 | flags                     | delivery                                           | what a failure looks like                                                                                                                                      |
| ----------------------- | ------------------------- | -------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **pub/sub** (default)   | `--pattern pub` / `sub`   | at-most-once, freshest data                        | a lost frame is a **gap** in the count                                                                                                                         |
| **JetStream push/pull** | `--pattern push` / `pull` | at-least-once, the broker keeps frames until acked | nothing lost across a consumer stall or broker restart; a frame the broker refused is counted by the **publisher**; a redelivery is dropped as a **duplicate** |

**Measured** (x86 PC, local broker):

- **A 1.5 s broker restart mid-stream:** pub/sub delivered 367 of 367 frames,
    because the publisher's reconnect buffer held the frames and the
    subscriber resubscribed. Push/pull delivered 367 of 367 after riding out
    one receive error, because the durable consumer resumed.
- **A 400 MB burst into a subscriber stalled for 5 s:** 6104 of 6104 frames on
    both patterns. doppler's subscriber queues without limit, so pub/sub
    loss comes from a lost connection or a link slower than the stream, not
    from a slow reader.
- **On the UNO Q**, with the dongle on the PC and the broker reached through
    `adb reverse tcp:4222 tcp:4222`: 733 frames of live FM, 0 lost, 0
    repeated. That's 10.01 s of input in 9.99 s at 46% of one core,
    against 32% for the same chain on a raw pipe; the difference is the
    NATS client and per-frame handling.

`make nats-check` runs both patterns end to end against a broker
(`NATS_URL`, default `nats://127.0.0.1:4222`). Each run is held to the
self-test's checks.

**The source rate needs a long window.** The receiver estimates it from the
headers' capture times. `rtl_sdr` hands over a USB transfer (four frames) at
a time, so the frames of one transfer carry nearly the same timestamp. Over
2 s the estimate read +1.4%; over 10 s it read −60 ppm.

### Watching it live

doppler's spectrum analyzer subscribes to the same stream:

```sh
doppler-specan --source socket --address nats://127.0.0.1:4222/rtl --web
```

It needs the `specan` and `specan-web` extras. The display centres on the
frequency the stream's header reports, unless you give `--center`.

## Live input from an RTL-SDR

Measured with a Nooelec NESDR SMArt v5 (R820T tuner). On any Linux host with
the dongle, first stop the kernel's DVB-T driver from claiming it: install
`rtl-sdr` (which usually ships a blacklist), or blacklist `dvb_usb_rtl28xxu`
yourself and unload it. `rtl_test -t` then finds the tuner.

**Dongle on the board.** The UNO Q has one USB-C port, and it can only report
itself as a power sink. To use the dongle directly, the board must be the USB
host of a power-delivery pass-through hub (see
[Connecting to the board](#on-an-arduino-uno-q), setup B), with the dongle on
the hub and SSH over Wi-Fi for control. Then:

```sh
rtl_sdr -f 100e6 -s 2.4e6 - | build/uno_q_shared --offset -100e3 --rate 0.25 --seconds 10 -
```

Measured this way through a power-delivery hub: 24,000,000 samples, which is
10.00 s of input at 2.400 MSa/s, at 49.5% of one core (the receiver's own
CPU time, with `schedutil`). `rtl_sdr` then prints "Short write, samples
lost, exiting!": that is it noticing the receiver closed the pipe at
`--seconds`, not a loss.

**Dongle on a PC, stream to the board** (how this was measured). This works
when the board is a USB device of the PC, directly or through a hub. The PC
serves the dongle with `rtl_tcp`, and `adb reverse` carries the stream over
the same USB cable:

```sh
rtl_tcp -a 127.0.0.1 -f 100e6 -s 2.4e6        # on the PC
adb reverse tcp:1234 tcp:1234                 # on the PC
nc 127.0.0.1 1234 | tail -c +13 | build/uno_q_shared --offset -100e3 --rate 0.25 --seconds 5 -   # on the board
```

`tail -c +13` drops `rtl_tcp`'s 12-byte header. The link delivered
2.38 MSa/s to the board. With the dongle tuned to 100.0 MHz, a station at
99.9 MHz (`--offset -100e3`) was brought to DC at 32% of one core. The
dongle's own DC spike moved to +100 kHz, out of the channel, which is the
point of offset tuning.

**Two `rtl_tcp` quirks.** It prints "Signal caught, exiting!" each time a
client disconnects, yet keeps serving. And it sends the 12-byte header before
the samples, which `tail -c +13` removes.

<!-- --8<-- [end:body] -->
