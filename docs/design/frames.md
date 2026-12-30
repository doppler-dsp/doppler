---
description: "Frames in doppler, on one page: which call does what, the model of fields and stages, sending, finding, checking and counting, and what is refused and why"
---

# Frames

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/design/frames/">Read it on the documentation site</a>.
</p>

One description says what a frame looks like. The transmitter sends from it,
the receiver reads by it, and neither holds a second copy of a length or a
position. A standard's frame is such a description, not code of its own.

Everything below is one object, its C form in `wfm/wfm_frame.h`:
[`FrameDesc`][doppler.wfm.FrameDesc]. For a first frame read back, start with
[Reading Frames](../guide/reading-frames.md).

## What do you want to do?

| to                                                          | Python                                     | C                                                                        |
| ----------------------------------------------------------- | ------------------------------------------ | ------------------------------------------------------------------------ |
| describe a frame of your own                                | `FrameDesc()`, then `add_field()` ...      | `dp_frame_create_desc()`, `dp_frame_add_field()` ...                     |
| take the CCSDS 415 frame ready-made                         | `Ccsds415Frame(octets)`                    | `dp_frame_create_ccsds415()`, `dp_ccsds_415_frame_desc()`                |
| write bits as text                                          | `field_bits("0x1ACFFC1D")`                 | `dp_wfm_field_parse()`, `dp_wfm_field_bits()`                            |
| get a frame's bits                                          | `frame.bits()`, `Ccsds415Frame.bits(data)` | `dp_frame_bits()`, `dp_frame_bits_data()`                                |
| send it as a signal                                         | `Synth(frame=, data=)`, `Segment(...)`     | `frame` and `data` of a `dp_wfm_source_t`                                |
| turn symbols into bits                                      | `mpsk_demap(symbols, m=2)`                 | `dp_mpsk_demap()`                                                        |
| find frames in a stream of bits                             | `FrameReader(frame).push(bits)`            | `dp_frame_reader_push()`                                                 |
| get frames from a continuous signal                         | `rx.frames()`, `rx.frame_data(i)`          | `dp_async_dsss_receiver_frames()`, `dp_async_dsss_receiver_frame_data()` |
| the same for several signals at once                        | `pool.frames(k)`, `pool.frame_data(k, i)`  | `dp_async_dsss_pool_frames()`, `dp_async_dsss_pool_frame_data()`         |
| the recording is over                                       | `rx.end()`, then `rx.frames()` once more   | `dp_async_dsss_receiver_end()`, `dp_async_dsss_pool_end()`               |
| get frames from bursts                                      | `DsssBurstReceiver.push(x)`, `.events()`   | `dp_dsss_burst_receiver_push()`, `dp_dsss_burst_receiver_events()`       |
| read one field                                              | `frame.read_field(bits, "scid")`           | `dp_wfm_frame_desc_field()`                                              |
| check one frame                                             | `frame.check(bits)`                        | `dp_wfm_frame_check()`, `dp_frame_check()`                               |
| repair one frame                                            | `frame.deframe(bits)`                      | `dp_frame_deframe()`                                                     |
| know how many are lost                                      | `rx.fer()`, `reader.fer()`                 | `dp_async_dsss_receiver_fer()`, `dp_frame_reader_fer()`                  |
| count frames you found yourself                             | `FrameMeter().add(found, passed)`          | `dp_frame_meter_add()`                                                   |
| count [bit errors](../guide/error-rates.md) on a test bench | `BerMeter(2).measure(symbols)`             | `dp_ber_meter_measure()`                                                 |

All of it in one run. Four CCSDS 415 frames are sent and received:

```python
import numpy as np

from doppler.ber import FrameMeter
from doppler.ccsds import ccsds415_chip_rate
from doppler.dsss import Ccsds415Pool, Ccsds415Receiver
from doppler.mpsk import mpsk_demap
from doppler.wfm import (
    PN,
    Ccsds415Frame,
    FrameReader,
    Gold,
    Synth,
    field_bits,
)

octets = 32  # of data in each frame
n_frames = 4
rs = 3000.0  # symbols a second
sps = 2  # samples a chip
fc = 2.2e9  # the carrier, Hz

frame = Ccsds415Frame(octets)
data_bits = frame.field_bits(frame.field_index("data"))
data = PN(length=9).generate(n_frames * data_bits)
code = Gold().generate(1023)  # one period
fs = sps * ccsds415_chip_rate(fc)

# Send
source = Synth(
    type="dsss",
    fs=fs,
    sps=sps,
    symbol_rate=rs,
    data_code=code,
    frame=frame,
    data=data,
)
signal = source.steps(int(n_frames * frame.nbits / rs * fs))

# Get frames from the receiver. The first ones pass while it finds the signal.
rx = Ccsds415Receiver(code, sample_rate=fs)
symbols = rx.steps(signal)
got = [rx.frame_data(i) for i in range(len(rx.frames()))]
one = rx.frame_bits(0)
assert frame.read_field(one, "scid") == 42
assert frame.check(one).passed

# The recording is over: the last frame comes out
rx.end()
got += [rx.frame_data(i) for i in range(len(rx.frames()))]
got = np.concatenate(got)
assert np.array_equal(got, data[-got.size :])
assert rx.good_frames >= 2 and rx.fer().errors == 0

# The pool gives the same, the receiver's number first
pool = Ccsds415Pool(code, n_receivers=1, sample_rate=fs)
pool.push(signal)
pool.end()
assert np.array_equal(pool.frame_data(0, 0), data[-data_bits:])

# Find frames in the bits alone
reader = FrameReader(frame)
reader.push(mpsk_demap(symbols, m=2))
assert reader.good_frames == rx.good_frames - 1  # the last came with end()
assert reader.fer().errors == 0

# Frames you found and checked yourself
count = FrameMeter()
count.add(1, frame.check(one).passed)
assert count.fer().symbols == 1
```

**Bit errors are a matter for the test bench**, where you know what was sent, so
the frame reader and the receivers give frame errors and no bit error rate. Count
the data symbols only: the gap a 415 frame opens with reads close to theory and
hides what the data lost.

## The model

A frame is two lists:

- **fields**, in the order they are sent;
- **stages**, in the order they are applied, each saying which fields it
    covers.

They are two lists because order and reach are two questions. In a CCSDS
telemetry frame the marker is outside the Reed-Solomon code and the randomizer,
and inside the convolutional code. A chain of transforms over "the frame so
far" gets one of the three wrong, and that frame still encodes, still decodes
against itself, and syncs to nothing.

```mermaid
block-beta
  columns 12
  ASM["marker<br/>0 – 32"]
  PAY["payload<br/>32 – 8952"]:8
  PAR["parity<br/>8952 – 10232"]:3
  space
  RS["Reed-Solomon 255,223, depth 5: makes the parity"]:11
  space
  RND["randomizer: no change of length"]:11
  CONV["convolutional K=7, rate 1/2: 20,464 channel symbols"]:12
```

### Fields

| a field's bits        | Python                  | when                                               |
| --------------------- | ----------------------- | -------------------------------------------------- |
| given                 | `add_field(name, bits)` | a marker, a header                                 |
| the data              | `add_data(name, n)`     | `n` bits a frame, from the data source             |
| made by a stage       | `add_derived(name, n)`  | a CRC, a code's parity                             |
| a count of other bits | `set_count(name, ...)`  | a length in the header, filled in ahead of any CRC |

A given field is an array in Python and C, or generated: a PN, a Gold code or an
alternating run. **Objects take bits, one per element.** Text goes through
`field_bits()`, packed octets through `np.unpackbits()`, so a value never
means two things.

Two marks help the receiver and change nothing that is sent:

- **`set_marker(name)`** names the field a frame is found by. Without it that is
    the last given field ahead of what the stages cover. With no stage, or one
    that starts behind a header, only you can say.
- **`set_fixed(name)`** says a field has these bits in every frame. A start with
    others there is no frame.

### Bits as text

The command line, a scene and `field_bits()` read one form, with one parser:

```text
field  := seq [ "*" REPS ]
seq    := bits | hex | pn | gold | dotted | data
bits   := [01]+
hex    := "0x" [0-9A-Fa-f]+                        4 bits a digit, MSB first
pn     := "pn:" LEN ":" REG [":" SEED [":" POLY]] [":" LFSR]
gold   := "gold:" LEN ":" REG ":" TA ":" SA ":" TB ":" SB
dotted := "dotted:" LEN                            1010...
data   := "data:" LEN                              only as a frame's field
LFSR   := "galois" | "fibonacci"                   galois if left out
```

`LEN` is the bits that come out, `REG` the register's width. A repetition sends
the same bits again and never draws new ones: `data:LEN*3` sends each payload
three times. Examples are in [Fields](../guide/wfmgen/fields.md).

### Stages

| stage              | does                                    | length               | undone by the receiver      |
| ------------------ | --------------------------------------- | -------------------- | --------------------------- |
| `STAGE_CRC16`      | CRC-16-CCITT                            | + 16 bits            | yes: one check              |
| `STAGE_RS`         | Reed-Solomon, `depth` codewords         | + parity             | yes: a check a codeword     |
| `STAGE_BCH`        | BCH (63,56) codewords of 64 bits        | + 8 bits a codeword  | yes: a check a codeword     |
| `STAGE_RANDOMISE`  | XOR with a sequence, `depth` says which | none                 | yes, but checks nothing     |
| `STAGE_INTERLEAVE` | a block interleaver                     | none                 | yes, but checks nothing     |
| `STAGE_CONV`       | a convolutional code                    | a new, longer stream | no: a `Viterbi` comes first |

`add_stage_over(kind, first, last)` names the fields a stage covers, the one it
makes included.

**The kernels of a standard stay with the standard.** The CRC and the
interleaver are built in. The others come in a table from the component that
owns them (`dp_ccsds_tm_frame_ops()`, `dp_ccsds_tc_frame_ops()`), so
`wfm_frame` knows nothing of CCSDS. `make ccsds-isolation-check` holds that.

**A stage of your own**, `STAGE_USER` or above, has its kernel in C, in a
`dp_wfm_frame_ops_t`. Kernels stay in C by decision
([#1125](https://github.com/doppler-dsp/doppler/issues/1125), 2026-08-31), so
Python can describe such a stage and not build it. The way round is to run the
transform yourself and give the result as a field:
[`frame_own_stage_demo.py`](../gallery/wfmgen-carried-frame.md).

### Limits

| limit                     | value   | why                                                                         |
| ------------------------- | ------- | --------------------------------------------------------------------------- |
| `DP_WFM_FRAME_MAX_FIELDS` | 16      | the 415 frame, the largest built here, has 13                               |
| `DP_WFM_FRAME_MAX_STAGES` | 8       | the largest built here has 3                                                |
| `DP_WFM_FRAME_NAME_MAX`   | 16      | bytes of a name, the closing zero included                                  |
| `DP_WFM_FIELD_MAX_BITS`   | 261,120 | 16 of the longest codeblock, 255 octets at depth 8; anything longer is data |

The longest codeblock is 16,320 bits. 16 of them is the smallest power of two that
still holds one period of the default randomizer, 131,071 bits.

A stage covers fields that lie together, and makes at most one.

## Sending

**A frame says how many data bits it carries, and a source supplies them.** Each
frame takes the next ones, so no two frames repeat a payload. There is no second
way to give a frame: a source has no sync word or CRC of its own.

| face         | the frame                                                                  | the data                                                           |
| ------------ | -------------------------------------------------------------------------- | ------------------------------------------------------------------ |
| Python       | `frame=`                                                                   | `data=`, `fill=`                                                   |
| command line | `--frame FILE`, or `--acq-code --sync --data-len --crc` for the common one | `--data FIELD` or `--data-from-file PATH`, `-` for stdin; `--fill` |
| a scene      | `"frame"`                                                                  | `"data"` or `"data_from_file"`, `"fill"`                           |
| C            | `frame`                                                                    | `data`, `data_from_file`, `fill`                                   |

A file and stdin hold packed octets, MSB first. A frame need not take a whole
number of them. Python has no `data_from_file`: a file is
`np.unpackbits()` of its bytes.

**How long a run is:**

| the data                              | the run                                                  |
| ------------------------------------- | -------------------------------------------------------- |
| bits, a generated field, a file       | as many frames as it fills, then it ends                 |
| stdin                                 | until the input ends; `--count` may end it earlier       |
| none, continuous DSSS without a frame | seeded random bits, as long as you ask; or `--code-only` |

- **The last frame is filled up** from `fill`, and the record says with how many
    bits. Without a `fill` the run is refused before the first sample, because a
    fill nobody chose is data nobody sent. Frames from stdin always need one.
- **A pause in the input** under `--realtime` sends idle frames, all `fill`, with
    the same marker, CRC and coding. So the timing never breaks and a receiver
    stays locked. What had arrived opens the next data frame.
- **Nothing in the frame says that it is idle or filled.** A receiver compares
    the data with the fill. If your link needs to say it, that is a field.
- **Each frame is coded on its own.** A convolutional code does not run on from
    one frame into the next.

**What `--record` keeps** is the source, and what it sent: frames, idle frames,
fill bits and a hash (FNV-1a, 64 bits). A replay refuses a file whose content
has changed, not one that has moved. Stdin replays when you give the same octets
as a file. [Waveforms](../guide/wfmgen/waveforms.md) has the commands.

**Fast enough:** a telemetry frame with all its codes is assembled in 20 to
25 µs, and a read costs about 1 µs
([measured](payload-data-source-measurements.md)).

## Receiving

**What a receiver takes from the description:**

| it needs                                    | it comes from                                       |
| ------------------------------------------- | --------------------------------------------------- |
| the marker                                  | the marker field; for bursts always the first field |
| the length                                  | the layout, or the frame's own length field         |
| the time without data, for search and sign  | the zeros a frame opens with, over the symbol rate  |
| what to undo, and whether the frame is good | the stages                                          |

**A frame is good when every check in it comes out good**, after a randomizer is
taken off and codewords are repaired. One verdict is used everywhere:
`check()`, the frame reader, the receivers' `frames()`, and `frame_valid` of a
burst (the owner, 2026-12-28,
[#4226](https://github.com/doppler-dsp/doppler/issues/4226)).

| in `check()` | means                                                                |
| ------------ | -------------------------------------------------------------------- |
| `passed`     | every check came out good, and there was one                         |
| `units`      | checks made: one a CRC, one a codeword                               |
| `checked`    | stages undone                                                        |
| `symbols`    | errors a code repaired. It rises long before the first frame is lost |

**A passed check is not a proof:** a CRC of 16 bits lets one damaged frame in
65,536 through. `set_fixed()` keeps many of those out.

### Bursts

`DsssBurstReceiver` and `BurstDemod` take the description in place of a sync word
and a length. `push()` gives the bits as received, `frame_syms` for each burst,
the marker first, and `events()` says which are good. `deframe()` repairs one.

- **The marker is the first field**, whatever its name, since CCSDS gives its
    fields none (the owner, 2026-09-30). One named `preamble` is refused: a
    preamble goes with the spreading code, not in the frame.
- **A frame that nothing checks is never valid**, so its burst does not claim its
    stretch of the signal (the owner, 2026-09-30).
- **All bursts have one length.** An open data field gives it without its bits.

The whole way, a message sent as bursts and read back
([the page](../gallery/data-source-link.md)):

```python
--8<-- "src/doppler/examples/data_source_link_demo.py:link"
```

```python
--8<-- "src/doppler/examples/data_source_link_demo.py:deframe"
```

### A continuous signal

`FrameReader` finds frames in a stream of bits. `AsyncDsssReceiver`,
`AsyncDsssPool` and their `Ccsds415` forms have one inside, with the 415 frame as
the default (the owner, 2026-12-28). `frame=None` means a signal without frames.
The symbols and `locked` are the same with a frame and without one.

How the reader works:

1. **It looks for the marker at every bit**, upright and complemented.
1. **It reads the length** once the shortest legal frame is in.
1. **It decodes and checks** with the frame's last bit, and gives a good one out
    at once.
1. **It follows every start on its own**, so a false one holds nothing up and data
    may contain the marker.

- **Frames may follow each other** with an idle run between them, or nothing.
- **Place and sign come from the marker alone.** The run ahead of it may have any
    length and start with a one or a zero.
- **A frame inside another one's data comes out too**, first, because it ends
    first. Look at its identifier before you act on it.
- **`at`** counts bits in the reader, so a slip shows as a gap between frames. In a
    receiver it is the input sample of the marker, as good as the timing loop is:
    within 38 samples of 3,667 a symbol once settled, 412 in the first half second.
- **When the signal goes away**, a frame cut short counts as bad. The noise before
    the receiver lets go adds a bad frame nobody sent once in about 60 losses.
- **When the recording is over**, `end()` gives out a frame whose last symbols are
    still inside: up to 4 symbols in the receiver, 19 in the pool. A frame the
    recording stops in is in no count: nobody can say whether it would have been
    good. The receiver then searches again.

### What is counted

`fer()` needs to know nothing of what was sent.

- **Good:** each frame given out whose check passed.
- **Bad:** a frame whose check failed, if it starts in no good frame and in no bad
    one counted already.
- **Not counted:** a missed marker, a length no frame has, a wrong fixed field, and
    any frame without a check. With no check at all `fer()` stays at 0 to 1.

**So it reads low for short frames on a weak signal**, because a damaged length
hides the frames behind it. Uncoded 415 frames, one behind the other, by the
octets of the transfer frame, 7 more than its data:

| frame octets | Es/N0 | frames lost | `fer()` |
| ------------ | ----- | ----------- | ------- |
| 8            | 4 dB  | 0.562       | 0.320   |
| 8            | 6 dB  | 0.144       | 0.107   |
| 64           | 6 dB  | 0.710       | 0.699   |

`native/validation/frame_reader_rates.c` prints them. Counting a bad frame only as
long as the shortest legal one reads closer there, and too high for long frames
on a strong signal, so it is no lower bound and is not used. Nor is a rule against
any second count inside a counted frame: a damaged length would then leave out the
good short frames behind it. Where you know how many were sent, that number less
`good_frames` is exact.

### Errors in the marker

Leave `max_errors` alone. It is then the fewest errors at which a marker is found
as surely as the 415 one with its one, even with 1 bit in 10 wrong:

| marker  | errors allowed | starts in random bits, one in |
| ------- | -------------- | ----------------------------- |
| 16 bits | 1              | 1,928                         |
| 24 bits | 2              | 28,000                        |
| 32 bits | 3              | 390,000                       |
| 64 bits | 6              | 110,000,000,000               |

At 4 dB that misses 1.7 % of the 415 markers (`frame_reader_rates.c`). In random
data a 415 receiver gives about one false good frame in 2,000 million symbols: a
start in 1,928, the fixed version and spare bits in 16, and the CRC in 65,536.

### Coded frames

- **A code over the data only** (Reed-Solomon, BCH, a randomizer) is undone by the
    reader and the receivers.
- **A convolutional code covers the marker**, so it comes off first. Take the
    symbols with `frame=None`, undo the code with a `Viterbi`, and push what comes
    out to a `FrameReader`.
- **BCH corrects one error a codeword** in the reader and the receivers. The
    frame's CRC catches most wrong repairs (the owner, 2026-12-28).
- **With BCH a frame has a fixed length.** Its fill and parity are numbers in the
    description and do not follow a length field.

### Reading a field

`read_field(bits, name)` gives a field of up to 64 bits as a number, the first bit
the highest; `read_field_bits()` gives the bits of any field. Both read what was
received and check nothing, because a header is worth reading in a frame that
failed. Give them a whole frame, after `deframe()` if you want it repaired.
`frame_bits(i)` of a reader or a receiver is repaired already.

**The description has to have the received frame's length** for a field behind the
data. The fields ahead of it are in the same place in every frame.

### What gets through

Good 415 frames at the Es/N0 of a sent symbol, worked out for ideal BPSK with hard
decisions, without the markers missed, by the octets of the transfer frame, 7
more than its data:

| frame octets | 4 dB: no code, BCH | 6 dB       | 8 dB        | for 99 %: no code, BCH |
| ------------ | ------------------ | ---------- | ----------- | ---------------------- |
| 8            | 45 %, 66 %         | 86 %, 98 % | 99 %, 100 % | 8.1 dB, 6.3 dB         |
| 64           | 0 %, 13 %          | 29 %, 90 % | 91 %, 100 % | 9.3 dB, 7.0 dB         |
| 1,024        | 0 %, 0 %           | 0 %, 22 %  | 21 %, 99 %  | 10.5 dB, 8.0 dB        |

A receiver that holds a signal at 4 dB still gets no long frames there. That is
the code's doing, not the receiver's.

## What is refused, and why

A wrong frame still assembles, still decodes against itself, and syncs to
nothing. So each of these stops with a reason instead.

**In a description**, when it is laid out or built:

| refused                                                             | because                                                             |
| ------------------------------------------------------------------- | ------------------------------------------------------------------- |
| a field made by a stage that is not the last one the stage covers   | the parity would lie in the middle of the data                      |
| a convolutional code that is not last, or does not cover the frame  | what follows would change coded bits                                |
| a stage without a kernel                                            | a stage left out in silence is the fault this design prevents       |
| a rate on a stage that works in place, or none on one that does not | part of the output would never be written                           |
| a count that is no whole number, or too large for its field         | every receiver would read another frame                             |
| a second data field, or a second count                              | nothing says which one a length belongs to                          |
| text with any wrong character, a length of 0, a register over 64    | a typo that shortens a marker is not seen again until nothing locks |

**In a source:** data that leaves a remainder without a `fill`; an empty file; both
`--data` and `--data-from-file`; `--frame` beside the flags of the common frame; a
`--count` on finite data; repeating stdin.

**In a receiver or a reader:**

| refused                                                   | because                                                   |
| --------------------------------------------------------- | --------------------------------------------------------- |
| a convolutional code, by the receivers                    | it hides the marker. The reader leaves the stage out      |
| a burst's marker that is empty, data, or under a stage    | the receiver would look for bits nobody sent              |
| several fields that could be the marker                   | name it with `set_marker()`                               |
| a marker of 11 bits or fewer, unless you set `max_errors` | noise would start frames all the time                     |
| a marker like itself a few bits on: `AAAA`, all ones      | it gives no place                                         |
| a saved state from another frame                          | the marker and the gap decide what the saved symbols mean |

## Examples

### The 415 frame

One period of a CCSDS 415.1-B-1 forward link, 13 fields and one stage:

```text
fields:  [ gap | acq | start | version bypass ctrl_cmd spare scid vcid length seq | data | fecf ]
stages:  [ CRC-16 over version .. fecf ]
```

The gap is 275 zeros, a time with the code alone, for the search. `length` counts
`version` to `fecf` in octets, less one; `version` and `spare` are fixed.

```python
uplink = Ccsds415Frame(17, scid=42)
sent = uplink.bits(field_bits("pn:136:9"))  # 17 octets of data
assert uplink.check(sent).passed
assert uplink.read_field(sent, "scid") == 42
assert uplink.read_field(sent, "length") == 23  # header 5, data 17, CRC 2, less 1
```

### The CCSDS telemetry frame

A marker, a transfer frame and its parity, and the three stages of the drawing
above. What the general assembler makes of it equals the CCSDS encoder's output
bit for bit.

```python
from doppler.ccsds import asm_bits
from doppler.coding import ReedSolomon
from doppler.wfm import (
    STAGE_CONV,
    STAGE_CRC16,
    STAGE_RANDOMISE,
    STAGE_RS,
    FrameDesc,
)

depth = 5  # codewords side by side
outer = ReedSolomon(nroots=32)  # its sizes: 223 symbols of data, 32 of parity
payload_bits = depth * outer.k * outer.symbol_bits
parity_bits = depth * outer.nroots * outer.symbol_bits
asm = asm_bits()  # 1ACFFC1D

tm = FrameDesc()
tm.add_field("asm", asm)
tm.add_field("payload", np.zeros(payload_bits, np.uint8))
tm.add_derived("parity", parity_bits)
tm.add_stage_over(STAGE_RS, "payload", "parity", depth=depth)
tm.add_stage_over(STAGE_RANDOMISE, "payload", "parity")
tm.add_stage_over(STAGE_CONV, "asm", "parity", emit_num=2, emit_den=1)
tm.build()
assert tm.nbits == 2 * (asm.size + payload_bits + parity_bits)  # rate 1/2
```

[A CCSDS link](../gallery/ccsds-link.md) sends and decodes it.
`ccsds_uplink_demo.py` does the same for the coded uplink frame, with BCH.

### One of your own

A length in the header, so one description reads frames of any length up to 255
octets:

```python
def describe(data=None):
    d = FrameDesc()
    d.add_field("sync", field_bits("0x1ACFFC1D"))
    d.add_field("version", field_bits("0x5"))
    d.add_derived("length", 8)
    if data is None:
        d.add_data("data", 8)  # the header says how many there are
    else:
        d.add_field("data", data)
    d.add_derived("crc", 16)
    d.set_count("length", "data", "data", unit_bits=8)
    d.add_stage_over(STAGE_CRC16, "version", "crc")
    d.set_fixed("version")
    return d


payload = field_bits("pn:200:9")  # 25 octets
mine = describe(payload)
mine.build()
reader = FrameReader(describe())
assert reader.push(mine.bits()) == 1
assert np.array_equal(reader.frame_data(0), payload)

hit = mine.bits()
hit[mine.field_off(mine.field_index("data"))] ^= 1  # one wrong bit
assert mine.check(hit).passed == 0
assert mine.deframe(mine.bits()).size == mine.nbits
```

The same in C:

```c
#include <doppler/doppler.h>
#include <string.h>

enum
{
  SYNC    = 32, /* bits */
  PAYLOAD = 16,
  CRC     = 16,
  WHOLE   = SYNC + PAYLOAD + CRC
};

int
main (void)
{
  /* [ sync | payload | crc ], the CRC over the payload */
  uint8_t sync[SYNC], payload[PAYLOAD] = { 1, 0, 1, 1 };
  uint8_t sent[WHOLE], whole[WHOLE], got[PAYLOAD];
  if (dp_wfm_field_bits ("0x1ACFFC1D", sync, SYNC, NULL) != SYNC)
    return 1;
  dp_frame_state_t *f = dp_frame_create_desc (NULL, 0, NULL, 0, NULL, 0, 0);
  dp_frame_add_field (f, "sync", sync, SYNC);
  dp_frame_add_field (f, "payload", payload, PAYLOAD);
  dp_frame_add_derived (f, "crc", CRC);
  dp_frame_add_stage_over (f, DP_WFM_STAGE_CRC16, "payload", "crc", 0, 0, 0,
                           0);
  if (dp_frame_build (f) != 0 || dp_frame_bits (f, 1, sent, WHOLE) != WHOLE)
    return 1;

  /* find it, and take its bits; read a field, and check it */
  const char              *why = NULL;
  dp_frame_reader_state_t *r
      = dp_frame_reader_create (&f->d, -1, 0, 0.0, &why);
  uint64_t value = 0;
  int      ok    = r && dp_frame_reader_push (r, sent, WHOLE) == 1
           && dp_frame_reader_frame_bits (r, 0, whole, WHOLE, &why)
                  == WHOLE
           && dp_wfm_frame_desc_field (&f->d, whole, WHOLE, "payload", &value,
                                       &why)
                  == 0
           && value == 0xB000 && dp_frame_check (f, whole, WHOLE).passed == 1
           && dp_frame_read_field_bits (f, whole, WHOLE, "payload", got,
                                        PAYLOAD, &why)
                  == PAYLOAD
           && memcmp (got, payload, PAYLOAD) == 0
           && dp_frame_reader_fer (r).errors == 0;

  dp_frame_reader_destroy (r);
  dp_frame_destroy (f);
  return ok ? 0 : 1;
}
```

`native/examples/data_source_link_demo.c` sends one over bursts and receives it.

## The evidence

| part                     | where                                                                                                                    |
| ------------------------ | ------------------------------------------------------------------------------------------------------------------------ |
| the description          | `src/doppler/wfm/tests/validation/wfm_frame/results.md`, [how the model was measured](frame-description-measurements.md) |
| the data source          | [its measurements](payload-data-source-measurements.md)                                                                  |
| the frame reader         | `src/doppler/wfm/tests/validation/frame_reader/results.md`                                                               |
| frames from the receiver | `src/doppler/dsss/tests/validation/async_dsss_receiver/results.md`, `native/tests/async_dsss_receiver/test_adr_frames.c` |
| the burst receivers      | `src/doppler/dsss/tests/validation/dsss_burst_receiver/results.md`                                                       |
