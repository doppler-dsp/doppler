---
description: "The async receiver built from a frame description: the frame it reads, BCH coding, and what each part owes"
---

# The async receiver, built from a frame description

> [!NOTE]
> **Designed, not built yet.** The owner agreed to it on 2026-12-28.
> [#4214](https://github.com/doppler-dsp/doppler/issues/4214) has the state
> of the work.

## The change

The receiver takes the frame description the transmitter was given. It then gives frames as well as symbols.

```text
rx = Ccsds415Receiver(code)              # the 415 frame is its default
symbols = rx.steps(x)                    # as today
for f in rx.frames():                    # those that ended in this call
    if f.crc_ok:
        use(f.data, f.at)                # the payload, decoded
rx.frame_meter.fer()                     # counts, with their interval
```

The pool gives the same for each receiver: `pool.frames(i)`.

## What comes from the description

| the receiver needs                                | today                                                                              | with the description                                                                                                                            |
| ------------------------------------------------- | ---------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------- |
| the code-only window, for the search and the sign | `code_only_s` and `configure_reference(window_len)`, two numbers that can disagree | the leading field of zeros (`gap`) over the symbol rate                                                                                         |
| the marker to look for                            | nothing                                                                            | the start sequence: the last field of fixed bits ahead of the frame that no stage covers, 16 bits. The alternating run before it does not count |
| the frame's length                                | nothing                                                                            | its length field (below)                                                                                                                        |
| the coding                                        | nothing                                                                            | its BCH stage and its randomizer                                                                                                                |
| the verdict                                       | nothing                                                                            | its CRC stage, after decoding                                                                                                                   |

`code_only_s` and `window_len` leave the public constructor. The raw configure calls stay for experts. The gap has three readers today: the search, the sign and the timing loop's settling. All three take it from here. A gap too short to settle the sign leaves that part off, and the start sequence settles it.

## The description is the model's, not this page's

[A Frame as a Description](frame-description.md) owns the model: fields in the order they are sent, and stages that each say what they cover. The receiver adds one thing to it, **a field that counts other fields**, and that page says how.

A 415 frame says its own length in its header, in octets minus one, and today each caller writes those bits by hand.

- **Sending:** the field is filled first, since the CRC covers it. A length that does not fit the field is refused.
- **Receiving:** it is read first of all, since everything after depends on it. A length that no frame can have makes the start a false one.
- A description without one has a fixed length, as today.
- One description makes frames of one length. A stream with a new length each time comes from the 415 period function, as in the certification.

## Coding covers the transfer frame

The coding is BCH, from [CCSDS 231.0-B-4](https://ccsds.org/Pubs/231x0b4e1.pdf) (the owner, 2026-12-28). One transmission is:

| part                                                      | bits                                                         | coded                                                    | section    |
| --------------------------------------------------------- | ------------------------------------------------------------ | -------------------------------------------------------- | ---------- |
| acquisition sequence                                      | 128                                                          | no                                                       | 7.2.2      |
| start sequence, EB90                                      | 16                                                           | no                                                       | 5.2.2.2    |
| codewords: the transfer frame, header included, then fill | 64 each: 56 of the frame, 7 of parity (sent inverted), one 0 | **BCH (63,56)**                                          | 3.2 to 3.4 |
| tail sequence                                             | 64                                                           | no: refused by the decoder, unless it has two bit errors | 5.2.4.1    |

The randomizer is applied to the frame before the coding, and taken off after decoding (6.3.1, 6.3.3). It is required with BCH unless the system is shown to work without it (6.1).

**What this means for the receiver:**

- **The length comes early.** The header is inside the first codeword. The receiver decodes 64 symbols, takes the randomizer off them, and reads it, before the rest is there.
- **It decodes as symbols arrive**, one codeword every 64 symbols. There is no slow call at the end of a frame, and no soft values to keep: the decoder takes hard decisions (3.5).
- **The length ends the frame; the tail only confirms it.** With two bit errors in its first 63 bits, a decoder that corrects takes the tail for a good codeword every time: 14 % of frames at 4 dB, 0.5 % at 6.3 dB.
- **A codeword that fails ends that frame**, as in the standard's own state diagram (5.3).

**What the library is missing:**

1. **The BCH code**, a part of its own: [#4218](https://github.com/doppler-dsp/doppler/issues/4218).
1. **The randomizer's table** (6.2), for the shipped randomizer function.
1. **BCH as a stage.** It is an ordinary in-place stage, and the model needs no change for it: it covers the frame, the fill and a derived field for the parity, and lays them out as codewords within what it covers. The start sequence and the tail are fields that it does not cover. Tried on the shipped assembler with an 8-octet frame: the bits sent are the standard's, `dp_wfm_frame_check()` corrects one error in each codeword, and it refuses two.

With no coding stage in the description, frames are read as they are sent today.

## Reading frames from the stream

One new part, used by the receiver, the pool and anyone with a stream of symbols. It keeps the last symbols received, as many as the longest frame needs.

1. **Look for the start sequence at every symbol**, in either polarity, with at most one bit wrong. That is the standard's own rule for a decoder that corrects (5.3, table 8-2).
1. **Read the length** as soon as its bits are in.
1. **When the last symbol is in, decode and check.** The frame is good: give it out.
1. **Never stop looking.** Every start found is followed on its own, so a wrong length holds nothing up: a good frame comes out with its last symbol, whatever began before it. A start inside a good frame is dropped.

**Place and sign come from the start sequence alone.** The alternating run before it cannot give them: the standard lets it have any length and begin with a one or a zero (7.2.2), and shifted by one symbol it is its own inverse. Tried with the shipped `SyncFinder`: run and start sequence together, 144 bits, were found 8 to 129 symbols early and inverted for a run that begins with a zero or is 256 long. The start sequence alone, at 4 dB, after runs of 64 to 256: 98.3 % right, 1.7 % missed, none wrong, of 20,000.

**So frames may follow each other** with an idle run, or nothing, between them and no gap, which is how the standard has newer missions send (7.1.3, 7.5). The gap is for the search, not for the frames.

**The frame is read before the receiver's own sign correction.** That one can turn over in the middle of a frame: 126 equal data symbols look like a gap to it.

**What is counted:** frames whose start was found, good or not. A start inside a frame already counted is not counted again. A frame whose start was missed is not seen, and the page for `fer()` says so; the frame's own sequence number shows it.

**A frame with no check** in its description is given out as not checked, never as good.

**`f.at` is the input sample** where the frame starts, in whole samples, like the telemetry. The receiver knows only the code period unless it records each symbol's sample, so the cost is measured first.

**In the pool** each receiver has a row for its frames, as it has for its symbols. A receiver is called 16 times in one step of the pool, so frames kept for one call only would be lost.

`FrameMeter` keeps the counts. The C++ example project has 298 lines for all of this today.

## What does not change

- The symbols: same values, same time, not gated on anything.
- `locked`: the five flags. A frame with a good CRC is not a sixth.
- Letting go and searching again. A frame is given out with its last symbol, so nothing whole is lost when the receiver lets go. One that is under way then is counted as not good.
- `frame=None`: a signal with no frame. No window is assumed, and there are no frames.

## Cost

- **Memory:** the longest frame is 9,408 symbols with BCH, and the start sequence 16. That is under 10 kB for each receiver at one byte a symbol, and it is part of the saved state. A state saved with another description is refused.
- **Time:** one comparison of 16 bits a symbol, always, and one decoding for each start found. Random data looks like a start about once in 1,900 symbols. It is timed at 4 dB with long frames, where most fail, as well as on strong signals, with the pool's two-moment benchmark ([#4192](https://github.com/doppler-dsp/doppler/issues/4192)); the limit is no row slower by more than 3 %.

## What to expect at 4 dB

Frames that arrive good, worked out for ideal BPSK with hard decisions, at the Es/N0 of a sent symbol:

| frame        | 4 dB: no coding, BCH | 6 dB       | 8 dB        | for 99 %: no coding, BCH |
| ------------ | -------------------- | ---------- | ----------- | ------------------------ |
| 8 octets     | 45 %, 66 %           | 86 %, 98 % | 99 %, 100 % | 8.1 dB, 6.3 dB           |
| 64 octets    | 0 %, 13 %            | 29 %, 90 % | 91 %, 100 % | 9.3 dB, 7.0 dB           |
| 1,024 octets | 0 %, 0 %             | 0 %, 22 %  | 21 %, 99 %  | 10.5 dB, 8.0 dB          |

So the receiver works at 4 dB, and long frames do not get through there, with BCH or without. This is a property of the code, not of the receiver.

## How it is shown to work

| claim                                      | check                                                                                                                             |
| ------------------------------------------ | --------------------------------------------------------------------------------------------------------------------------------- |
| No frame out of noise                      | noise only: no good frame, and false starts at the rate worked out                                                                |
| Place and sign are right                   | runs of any length, from a one and from a zero, both polarities                                                                   |
| Frames may follow each other               | no gap, with 0, 8 and 64 idle symbols between them                                                                                |
| A wrong length holds nothing up            | a good frame right after one with a wrong length comes out with its own last symbol                                               |
| Frames are lost only to bit errors         | frame error rate, short and long frames, 4 to 8 dB, 2.2 and 2.8 GHz, against the one the measured bit error rate gives            |
| BCH and the randomizer are the standard's  | the sequence's first 40 bits, from the standard; every single error corrected and every double error detected, over all positions |
| Coded frames are lost as the code predicts | frame error rate against the one worked out from the measured bit error rate                                                      |
| Every length works                         | 1 to 1,017 octets, a new length for each frame                                                                                    |
| The sign holds                             | a frame with a long run of equal bits, in both polarities, comes out right                                                        |
| Any chunking gives the same frames         | the chunk test the receiver has, frames included                                                                                  |
| Save and restore in the middle of a frame  | the frame still comes out                                                                                                         |
| The pool gives each satellite's own frames | the Starlink scene, each satellite with its own identifier in the header                                                          |

## Not here

- **Several transfer frames in one transmission unit**, which the standard allows (5.2.1). The first is read.

## Decided by the owner, 2026-12-28

1. **BCH corrects one error a codeword** unless told to only detect. The frame's own CRC catches most wrong corrections.
1. **The general receiver assumes the 415 frame**, like its other defaults. A signal with data all the time is still found: 119 of 120 at 4 to 7 dB, about 0.1 s later at 4 dB. It gives no frames, and `frame=None` says so.
1. **The frame comes in the same release as the new defaults** ([#4191](https://github.com/doppler-dsp/doppler/issues/4191)) and the readable settings ([#4194](https://github.com/doppler-dsp/doppler/issues/4194)), so that the constructor changes once. BCH is a stage in the description, so it changes no constructor.

## The order of the work

One signal and one receiver first, the pool after.

1. **The description:** a field that counts others, the rule for the start sequence, and what a receiver may be given.
1. **The frame reader**, a part of its own, with its tests on plain symbols: no receiver in them.
1. **The receiver** takes the frame, together with the new defaults and the readable settings.
1. **The pool:** a row of frames for each receiver.
1. **BCH**, beside the others: the code, the randomizer's table, the stage.
1. **The C++ example project** drops its own frame reader.
