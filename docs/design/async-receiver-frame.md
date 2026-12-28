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

| the receiver needs                                | today                                                                              | with the description                                                             |
| ------------------------------------------------- | ---------------------------------------------------------------------------------- | -------------------------------------------------------------------------------- |
| the code-only window, for the search and the sign | `code_only_s` and `configure_reference(window_len)`, two numbers that can disagree | the leading field of zeros (`gap`) over the symbol rate                          |
| the marker to look for                            | nothing                                                                            | the fields right after the gap that no stage covers: `acq` and `start`, 144 bits |
| the frame's length                                | nothing                                                                            | its length field (below)                                                         |
| the coding                                        | nothing                                                                            | its BCH stage and its randomizer                                                 |
| the verdict                                       | nothing                                                                            | its CRC stage, after decoding                                                    |

`code_only_s` and `window_len` leave the public constructor. The raw configure calls stay for experts. The gap has three readers today: the search, the sign and the timing loop's settling. All three take it from here. A gap too short to settle the sign leaves that part off, and the marker settles it.

## A length that is in the frame

A 415 frame says its own length in its header, and a description today has one fixed length. **A field gets a new property: it counts other fields.** It says which, in what unit (8 bits for 415) and with what offset (minus one for 415). It is not a stage: a stage's result has to stand last in what it covers, and this field stands in the middle.

- **Sending:** the field is filled first, since the CRC covers it. Today each caller writes those bits by hand.
- **Receiving:** it is read first of all, since everything after depends on it.
- A description without one has a fixed length, as today.
- One description still makes frames of one length. A stream with a new length each time comes from the 415 period function, as in the certification.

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

- **The length needs nothing special.** The header is inside the first codeword, and the code sends its data bits as they are. The receiver decodes 64 symbols and reads it.
- **It decodes as symbols arrive**, one codeword every 64 symbols. There is no slow call at the end of a frame, and no soft values to keep: the decoder takes hard decisions (3.5).
- **The length ends the frame; the tail only confirms it.** With exactly two bit errors in it, a decoder that corrects takes the tail for a good codeword every time: 14 % of frames at 4 dB, 0.5 % at 6.3 dB.
- **A codeword that fails ends the frame.** The receiver goes back to looking for the marker, as the standard's own state diagram does (5.3).

**What the library is missing:**

1. **The BCH code**: encode, detect up to three errors, or correct one and detect two. A part of its own, in C and Python, like `Viterbi` and the Reed-Solomon code.
1. **The randomizer as a stage** (6.2). Its sequence is not one of the two that the telemetry side has, but the shipped `PN` generator makes it: polynomial 0x2f, eight bits, Fibonacci, all ones.
1. **A BCH stage in the frame description that covers part of a frame.** Today a stage that makes more bits than it takes has to cover the whole frame, and here the start sequence is not coded. It comes last in the description: a stage declared after one of this kind is refused.
1. **The tail sequence**, a plain field after the codewords.

With no coding stage in the description, frames are read as they are sent today.

## Reading frames from the stream

One new part, used by the receiver, the pool and anyone with a stream of symbols. It is made of what exists:

1. **Look for the marker** in either polarity: `dp_syncword_find_span()`, with the error tolerance from `dp_syncword_max_errors_for()`, sized once for a fixed stretch. Sized for whatever is waiting, the frames found would depend on the chunk size.
1. **Read the length**, decode each codeword as it comes in, and check the CRC on the last one.
1. **CRC good:** the next marker is due one frame later. Look there, and a few symbols to each side, since a loop can slip.
1. **Marker not there:** count a missed frame, go back to 1.
1. **CRC bad:** the length may be wrong too. Go back to 1, one symbol past the last marker.

**The sign comes from the marker**, and the frame is read before the receiver's own sign correction. That correction can turn over in the middle of a frame: 126 equal data symbols look like a gap to it.

**`f.at` is the input sample** where the frame starts, in whole samples, like the telemetry. The receiver knows only the code period unless it records each symbol's sample, so the cost is measured first.

**In the pool** each receiver has a row for its frames, as it has for its symbols. A receiver is called 16 times in one step of the pool, so frames kept for one call only would be lost.

`FrameMeter` keeps the counts. The part comes out of the C++ example project, which has 298 lines for it today.

## What does not change

- The symbols: same values, same time, not gated on anything.
- `locked`: the five flags. A frame with a good CRC is not a sixth.
- Letting go and searching again. When the receiver lets go, the frame under way is dropped and counted as missed. A frame with a fade in it fails its CRC, which is the right answer.
- `frame=None`: a signal with no frame. No window is assumed, and there are no frames.

## Cost

- **Memory:** the longest frame is 1,024 octets. With the marker and one codeword that is under 9 kB for each receiver at one byte a bit, and it is part of the saved state. A state saved with another description is refused.
- **Time:** the marker search runs only until the first frame is found, and then on a few symbols a frame. To be measured with the pool's two-moment benchmark ([#4192](https://github.com/doppler-dsp/doppler/issues/4192)); the limit is no row slower by more than 3 %.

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
| No frame out of noise                      | noise only: no frame with a good CRC, and the marker's false alarms at the rate its tolerance was sized for                       |
| Frames are lost only to bit errors         | frame error rate, short and long frames, 4 to 8 dB, 2.2 and 2.8 GHz, against the one the measured bit error rate gives            |
| BCH and the randomizer are the standard's  | the sequence's first 40 bits, from the standard; every single error corrected and every double error detected, over all positions |
| Coded frames are lost as the code predicts | frame error rate against the one worked out from the measured bit error rate                                                      |
| Every length works                         | 1 to 1,017 octets, a new length for each frame                                                                                    |
| The sign holds                             | a frame with a long run of equal bits, in both polarities, comes out right                                                        |
| Any chunking gives the same frames         | the chunk test the receiver has, frames included                                                                                  |
| Save and restore in the middle of a frame  | the frame still comes out                                                                                                         |
| The pool gives each satellite's own frames | the Starlink scene, each satellite with its own identifier in the header                                                          |

## Decided by the owner, 2026-12-28

1. **BCH corrects one error a codeword** unless told to only detect. The frame's own CRC catches most wrong corrections.
1. **The general receiver assumes the 415 frame**, like its other defaults. A signal with data all the time is still found: 119 of 120 at 4 to 7 dB, about 0.1 s later at 4 dB. It gives no frames, and `frame=None` says so.
1. **The frame comes in the same release as the new defaults** ([#4191](https://github.com/doppler-dsp/doppler/issues/4191)) and the readable settings ([#4194](https://github.com/doppler-dsp/doppler/issues/4194)), so that the constructor changes once. BCH is a stage in the description, so it changes no constructor.

## The order of the work

One signal and one receiver first, the pool after.

1. **The description:** a field that counts others, the marker's rule, and what a receiver may be given.
1. **The frame reader**, a part of its own, with its tests on plain symbols: no receiver in them.
1. **The receiver** takes the frame, together with the new defaults and the readable settings.
1. **The pool:** a row of frames for each receiver.
1. **BCH**, beside the others: the code, the randomizer, the stage over part of a frame.
1. **The C++ example project** drops its own frame reader.
