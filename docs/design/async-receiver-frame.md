---
description: "The async receiver built from a frame description: the frame it reads, BCH coding, and what each part owes"
---

# The async receiver, built from a frame description

> [!NOTE]
> **The description, the frame reader, the BCH coding, the receiver and the pool are built, and the 415 frame is the default.** The owner agreed to it on 2026-12-28.
> [#4214](https://github.com/doppler-dsp/doppler/issues/4214) has the state
> of the work.

**The design behind it:** [A Frame as a Description](frame-description.md) owns the model: fields in the order they are sent, and stages that each say what they cover. This page adds only what the async receiver does with it.

- [A Receiver Built from a Frame Description](rx-frame-description.md): the burst receivers, which take a description already.
- [The async DSSS receiver](async-dsss-receiver.md): the receiver itself, and the 415 frame, field by field, in its section 1.4.
- [CCSDS 231.0-B-4](https://ccsds.org/Pubs/231x0b4e1.pdf): the start sequence, the BCH code, the randomizer and the tail. A bare section number on this page is one of its sections.

## The change

The receiver takes the frame description the transmitter was given. It then gives frames as well as symbols.

```text
rx = Ccsds415Receiver(code)              # the 415 frame is its default
symbols = rx.steps(x)                    # as today
for i, f in enumerate(rx.frames()):      # the good ones that ended in this call
    use(rx.frame_data(i), f["at"])       # the payload, decoded
rx.fer()                                 # the frame error rate, with its interval
```

`frames()` is a structured array with one row a frame, as `DsssBurstReceiver.events()` is: a row in a loop, or a whole column such as `frames["symbols"]`. A row has `at` and `inverted`, and what `check()` reports: `passed`, `checked`, `units`, `ok`, `corrected` and `symbols`. The bits come from two calls that take the row's number: `frame_data(i)` for the payload and `frame_bits(i)` for the whole decoded frame. They stay valid until the next `steps()`, or the next `push()` of the reader alone.

The pool gives the same for each receiver, whose number comes first: `pool.frames(i)` and `pool.frame_data(i, k)`.

## What comes from the description

| the receiver needs                                | today                                                                              | with the description                                                                                                                                                                               |
| ------------------------------------------------- | ---------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| the code-only window, for the search and the sign | `code_only_s` and `configure_reference(window_len)`, two numbers that can disagree | the leading field of zeros (`gap`) over the symbol rate                                                                                                                                            |
| the marker to look for                            | nothing                                                                            | the start sequence, 16 bits. The description names the field when no stage tells it: without a stage, the header's fixed bits look like a marker too. The alternating run before it does not count |
| the frame's length                                | nothing                                                                            | its length field (below)                                                                                                                                                                           |
| the coding                                        | nothing                                                                            | its BCH stage and its randomizer                                                                                                                                                                   |
| the verdict                                       | nothing                                                                            | its CRC stage, after decoding                                                                                                                                                                      |

`code_only_s` and `window_len` leave the public constructor. The raw configure calls stay for experts. The gap has three readers today: the search, the sign and the timing loop's settling. All three take it from here. A gap too short to settle the sign leaves that part off, and the start sequence settles it.

## The description is the model's, not this page's

The receiver adds one thing to [the model](frame-description.md), **a field that counts other fields**, and that page says how.

A 415 frame says its own length in its header, in octets minus one, and its description fills it in (`set_count`), so no caller writes those bits by hand.

- **Sending:** the field is filled first, since the CRC covers it. A length that does not fit the field is refused.
- **Receiving:** it is read first of all, since everything after depends on it. A length that no frame can have makes the start a false one.
- A description without one has a fixed length, as today.

Two calls on the description are for the receiver, and change nothing that is sent:

- `desc.set_marker("start")` names the field to look for, where no stage tells it.
- `desc.set_fixed("version")` marks a field with the same bits in every frame: a start with other bits there is no frame. The 415 description marks its version and its spare bits itself.

One description makes frames of one length. A stream with a new length each time comes from the 415 period function, as in the certification.

## Coding covers the transfer frame

The coding is BCH, from [CCSDS 231.0-B-4](https://ccsds.org/Pubs/231x0b4e1.pdf) (the owner, 2026-12-28). One transmission is:

| part                                                      | bits                                                         | coded                                                    | section    |
| --------------------------------------------------------- | ------------------------------------------------------------ | -------------------------------------------------------- | ---------- |
| acquisition sequence                                      | 128                                                          | no                                                       | 7.2.2      |
| start sequence, EB90                                      | 16                                                           | no                                                       | 5.2.2.2    |
| codewords: the transfer frame, header included, then fill | 64 each: 56 of the frame, 7 of parity (sent inverted), one 0 | **BCH (63,56)**                                          | 3.2 to 3.4 |
| tail sequence                                             | 64                                                           | no: refused by the decoder, unless it has two bit errors | 5.2.4.1    |

The randomizer is applied to the frame before the coding, and taken off after decoding (6.3.1, 6.3.3). It is required with BCH unless the system is shown to work without it (6.1).

**As a description**, in the shape of the model's own coded example, [the CCSDS telemetry frame](frame-description.md#2-one-ccsds-cadu), with its Reed-Solomon code, randomizer and convolutional code:

```text
fields:  [ gap | acq | start | header ... data | fecf derived_by=crc16
           | fill | parity derived_by=bch | tail ]
stages:  [ crc16             cover={header ... fecf}
           randomise(231.0)  cover={header ... fecf}
           bch(63,56)        cover={header ... parity} ]
```

The start sequence is outside every cover, as the telemetry frame's marker is outside its outer code and its randomizer. The kernels come the same way too: a table from the component that owns the standard, beside `dp_ccsds_tm_frame_ops()`, and a function that writes the description.

**A convolutional code is the other case.** In the telemetry frame it covers the marker as well, so it has to be undone before a frame can be found. This receiver refuses such a description, as [the burst receivers do](rx-frame-description.md#34-what-is-refused). The symbols are there for the caller's `Viterbi`, and the frame reader, a part of its own, takes the bits that come out of it.

**What this means for the receiver:**

- **The length comes early.** The header is inside the first codeword. The receiver waits for the symbols of the shortest legal frame, two codewords for 415, undoes the code and the randomizer over them, and reads the length if the first codeword is good. No frame is shorter, so nothing is held up.
- **Decoding is small work.** The longest frame is 147 codewords, decoded when its last symbol is in, and there are no soft values to keep: the decoder takes hard decisions (3.5).
- **The length ends the frame; the tail only confirms it.** With two bit errors in its first 63 bits, a decoder that corrects takes the tail for a good codeword every time: 14 % of frames at 4 dB, 0.5 % at 6.3 dB.
- **A codeword that fails ends that frame**, as in the standard's own state diagram (5.3).

**What the library has:** the code, the randomizer's table (6.2) and BCH as an in-place stage, like the Reed-Solomon code ([BCH](bch.md#5-in-a-frame)). `FrameReader` reads such a frame when its length is fixed.

**What it is missing:** **Lengths that follow the frame's.** The fill and the parity grow with the data, and today both are fixed numbers in a description. So a field may say "as many bits as bring these to a multiple of 56", and a derived one "8 bits for every 56 that its stage reads". Then one new length sets the whole layout, and the reader knows nothing of BCH.

With no coding stage in the description, frames are read as they are sent today.

## Reading frames from the stream

One new part, `FrameReader`, used by the receiver, the pool and anyone with a stream of symbols. It keeps the last symbols received, as many as the longest frame needs.

1. **Look for the start sequence at every symbol**, in either polarity, with at most one bit wrong, and none when BCH only detects. That is the standard's own rule (5.3, table 8-2).
1. **Read the length** as soon as the symbols of the shortest legal frame are in.
1. **When the last symbol is in, decode and check.** The frame is good: give it out.
1. **Never stop looking.** Every start found is followed on its own, so a wrong length holds nothing up: a good frame comes out with its last symbol, whatever began before it. A start inside a good frame that was given out is dropped.

**Place and sign come from the start sequence alone.** The alternating run before it cannot give them: the standard lets it have any length and begin with a one or a zero (7.2.2), and shifted by one symbol it is its own inverse. Tried with the shipped `SyncFinder`: run and start sequence together, 144 bits, were found 8 to 129 symbols early and inverted for a run that begins with a zero or is 256 long. The start sequence alone, at 4 dB, after runs of 64 to 256: 98.3 % right, 1.7 % missed, none wrong, of 20,000.

**So frames may follow each other** with an idle run, or nothing, between them and no gap, which is how the standard has newer missions send (7.1.3, 7.5). The gap is for the search, not for the frames.

**The frame is read before the receiver's own sign correction.** That one can turn over in the middle of a frame: 126 equal data symbols look like a gap to it.

**An earlier start always wins.** Data can hold a whole frame, one that is relayed or recorded. The inner one ends first and is given out first, and the outer one is given out when it ends. Nothing is held back and nothing is taken back, so a caller checks the spacecraft identifier before acting on a frame.

**Another marker** gets, with `max_errors` left at -1, the fewest errors at which it is missed no more often than this one with its one error, with 1 bit in 10 wrong: 2 for `FAF320`, 3 for `1ACFFC1D`, 6 for 64 bits (`dp_syncword_marker_errors()`). A longer marker needs no more to be found as surely, and what is left of its length keeps noise from starting frames: 32 bits start once in 390,000 random bits, 64 once in 1e11. The rate of 1 in 10 is worse than any uncoded link a marker is looked for on. The number moves with it, to 2, 2 and 3 at 1 in 80 and 2, 3 and 5 at 1 in 20, and a worse channel never asks for fewer, so the choice leans to finding the marker. The number is never more than the most that starts no more often in random data than this marker, once in 1,928 symbols, and that its own shifts allow (`dp_syncword_stream_errors()`): 3, 5 and 17 for those three, none for a marker of 12 bits. Its own shifts are the places where a search overlaps the marker early or late. Averaged over them, with random bits around the marker, it may start no more often than random data does. So an alternating run or a run of ones is refused, whatever its length, and `EB90` sent twice gets less than other markers of 32 bits. One of 11 bits or fewer is refused as well, unless the caller sets the tolerance. `reader.max_errors` shows the number used.

**What is counted:**

- Every frame given out that passed its check counts as good, and no other does. With a description that has no check, frames are given out, neither count moves, and `fer()` stays at 0 to 1.
- A frame whose check is bad counts only if its start lies in no good frame. Of two bad ones that overlap, the earlier counts. So a bad frame is counted only when nothing that could still turn out good covers its start: at most one longest frame later.
- A bad frame covers its stated length. One whose first codeword failed has none, and covers the shortest legal frame.
- A start with a length that no frame can have, or with a wrong fixed bit, is no frame and is not counted, wherever in the frame the bit is. The marker is not one of these, marked as fixed or not: its errors are `max_errors`. At 4 dB without coding that hides 4.9 % of the true frames, and about 8.4 % of the shortest, where an error in any of the three low length bits makes the length impossible.
- A frame whose start was missed is not seen either. The text for `fer()` says both.

A simpler rule, no second count inside a frame already counted, was refused: in a model it left out 5.8 % of the good 8-octet frames at 6 dB, because a true frame with a damaged length hides the ones behind it.

**So the meter reads low for short frames**, because a damaged length covers the frames behind it. Measured without coding, for frames one behind the other, the share of them lost against `fer()`: 0.562 against 0.320 for 8 octets at 4 dB, 0.144 against 0.107 at 6 dB, 0.710 against 0.699 for 64 octets at 6 dB, and the same for 1,024 (`native/validation/frame_reader_rates.c`, run in full). Of 5,468 frames of 8 octets lost at 4 dB, 181 had their start missed, 738 were refused for their length or a fixed bit, 2,542 lay in a frame already counted as bad, and 2,007 were counted. So for short frames on a weak signal `fer()` is a lower bound, and its interval covers chance alone. A bad frame could cover only the shortest legal frame instead. From a scratch run, that reads 0.514 for the 0.562, but 0.0373 for a true 0.0304 at 1,024 octets and 10 dB, since each false start in the data of a long bad frame can count again. That is no lower bound, so the rule is not used. In a model with BCH, the 900 symbols of noise before the receiver lets go (0.3 s at the test rate) add 0.19 bad frames each time, and a long frame that fails in its first codeword can count more than once. The tests take the true rate from the frames sent, never from the meter.

**A false good frame** is rare and not impossible. Without coding, random data looks like a start once in 1,928 symbols, and a 16-bit CRC lets one in 65,536 through: one false frame in about 126 million symbols of random data for each receiver, 12 hours at the test rate of 3,000 a second. So a frame is refused when a field marked as fixed is wrong, for 415 the version and the spare bits (16 times fewer), and when it starts inside a good frame already given out.

**Data may hold the start sequence as often as it likes.** All starts share the one store of symbols, and a start costs work only when its length is in and when its end is. No start is dropped for a limit on their number.

**A frame with no check** in its description is given out as not checked, never as good: `f["passed"]` and `f["units"]` are 0, as `check()` has it.

**`f["at"]` in the reader counts the bits pushed**, from creation or `reset()`, over `end()` and over a saved state. So for frames that follow each other, a row's `at` less the last one's `at` plus `n_bits` is 0, and a slip shows there.

**In the receiver, `f["at"]` is the input sample** of the start sequence's first symbol, in whole samples, like the telemetry. That difference is no count of slips there. The receiver knows where its newest symbol sits, and counts back from there to the marker at the symbol rate it was built for. So the place is as good as the timing loop is by the end of the frame, not at its start: within 38 samples of 3,667 a symbol once the loop has settled, and 412 in the first half second, while it still pulls in (`native/tests/async_dsss_receiver/test_adr_frames.c`).

**In the pool** each receiver has a row for its frames, as it has for its symbols. A receiver is called 16 times in one step of the pool, so the pool has it gather its frames until the next `push()`. When the pool takes a receiver back, the counts stay: they are the user's, and only `reset()` clears them. The pool's own search is a receiver that emits no symbols. It takes its depth from the frame's gap and reads no frames.

The counts are those of a `FrameMeter` inside: `good_frames` is its `crc_passed`, `bad_frames` its `errors`, and `fer()` its own. The C++ example project has 298 lines for all of this today.

## What does not change

- The symbols: same values, same time, not gated on anything.
- `locked`: the five flags. A frame with a good CRC is not a sixth.
- Letting go and searching again. A frame is given out with its last symbol, so nothing whole is lost when the receiver lets go. One that is under way then counts as bad.
- `end()`, for a recording that is over. The input can stop before a frame's last symbols are out: the receiver holds a frame back by 3.1 to 4.1 symbols, and the pool, which waits for 16 code periods, by up to 19.1 (12 signals of 8-octet frames at 14 dB). So `end()` feeds zeros until a symbol comes out whose centre lies past the input's end. The place of each symbol says when, not a count of zeros. A frame the input stops in is in no count, since nobody can say whether it would have been good: a recording nearly always stops inside a frame, and a perfect link must not read 1 in 11. It still covers what starts in it: a marker in its data is no bad frame (`test_end_covers_its_data()` in `test_frame_reader_core.c`). At a loss the frame under way was sent and did not arrive, so it counts as bad (`dp__frame_reader_lost()`, which only the receivers call). Then the receiver lets go. `check_end_anywhere()` in `test_adr_frames.c` stops the input at every symbol of a frame and at 20 behind it: the frame is in no count until its last symbol came, and good at each stop from there on.
- What a loss does to `fer()` is little more than that. Over 1,000 losses at a random moment, with frames that follow each other, 576 cut a frame and 569 of those counted as bad; the rest were cut in their last symbols. The 0.3 s of noise that follow gave 17 bad frames that nobody sent, one in about 60 losses (`validate_async_dsss_receiver_loss_frames`).
- `frame=None`: a signal with no frame. No window is assumed, and there are no frames. A value for `max_errors`, `target_errors` or `conf` is then refused, since it would do nothing.

## What the receiver refuses

- **A frame whose last stage is a convolutional code.** It covers the marker, so there is nothing to find among the symbols. The refusal names the way round: no frame, a `Viterbi`, and a `FrameReader`.
- **A saved state from a receiver with another frame**, or with none. The gap and the marker decide what the saved symbols mean.

## Cost

- **Memory:** the longest frame is 9,408 symbols with BCH, and the start sequence 16. That is under 10 kB for each receiver at one byte a symbol. The saved state is these symbols, how far they were read, and two places in the stream: the furthest end of a good frame whose start has left the store, and the same for a counted bad one. A stored start before that end lies inside such a frame. All else is found again from the symbols. A state saved with another description is refused.
- **Time:** one comparison of 16 bits a symbol, always, and one decoding for each start found. Random data looks like a start about once in 1,900 symbols. It is timed at 4 dB with long frames, where most fail, as well as on strong signals, with the pool's two-moment benchmark ([#4192](https://github.com/doppler-dsp/doppler/issues/4192)); the limit is no row slower by more than 3 %.

## What to expect at 4 dB

Frames that arrive good, worked out for ideal BPSK with hard decisions, at the Es/N0 of a sent symbol:

| frame        | 4 dB: no coding, BCH | 6 dB       | 8 dB        | for 99 %: no coding, BCH |
| ------------ | -------------------- | ---------- | ----------- | ------------------------ |
| 8 octets     | 45 %, 66 %           | 86 %, 98 % | 99 %, 100 % | 8.1 dB, 6.3 dB           |
| 64 octets    | 0 %, 13 %            | 29 %, 90 % | 91 %, 100 % | 9.3 dB, 7.0 dB           |
| 1,024 octets | 0 %, 0 %             | 0 %, 22 %  | 21 %, 99 %  | 10.5 dB, 8.0 dB          |

So the receiver works at 4 dB, and long frames do not get through there, with BCH or without. This is a property of the code, not of the receiver. The table leaves out the starts missed: 1.7 % at 4 dB, for every length.

## How it is shown to work

**The model has its evidence already:** [the frame's certified report](https://github.com/doppler-dsp/doppler/blob/v0.95.0/src/doppler/wfm/tests/validation/wfm_frame/results.md), made by a program and held by its limits. What this work adds to the model gets its limits there, not in a new report:

- the counting field, at every length a 415 frame can have;
- the fill and the parity that follow the length;
- the coded 415 frame as one more configuration, beside the telemetry frame.

That report also decides how BCH comes in. Python cannot supply a stage of its own ([#1125](https://github.com/doppler-dsp/doppler/issues/1125): kernels stay in C), so BCH has to be one of the stages that the library names.

The code, the frame reader and the receiver have their own reports. The table is theirs.

| claim                                                     | check                                                                                                                                                    |
| --------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------- |
| False good frames stay at the rate worked out             | noise and random data: false starts, and good checks, counted against their rates                                                                        |
| The meter agrees with the frames                          | its good count equals the frames given out, 4 to 10 dB, short and long frames, damaged lengths included                                                  |
| Many starts at once                                       | data that holds the start sequence every 16 symbols: every frame right, and the time measured                                                            |
| Place and sign are right                                  | runs of any length, from a one and from a zero, both polarities                                                                                          |
| Frames may follow each other                              | no gap, with 0, 8 and 64 idle symbols between them                                                                                                       |
| A wrong length holds nothing up                           | a good frame right after one with a wrong length comes out with its own last symbol                                                                      |
| Frames are lost only to bit errors                        | frame error rate, short and long frames, 4 to 8 dB, 2.2 and 2.8 GHz, against the one the measured bit error rate gives, with the starts missed added     |
| The symbol rate is a setting                              | the same at a second symbol rate ([#4220](https://github.com/doppler-dsp/doppler/issues/4220))                                                           |
| BCH and the randomizer are the standard's                 | the sequence's first 40 bits, from the standard; every single error corrected and every double error detected, over all positions                        |
| Coded frames are lost as the code predicts                | frame error rate against the one worked out from the measured bit error rate, with the starts missed added: 1.7 % at 4 dB, for every frame, coded or not |
| Every length works                                        | 1 to 1,017 octets, a new length for each frame                                                                                                           |
| The sign holds                                            | a frame with a long run of equal bits, in both polarities, comes out right                                                                               |
| Any chunking gives the same frames                        | the chunk test the receiver has, frames included                                                                                                         |
| Save and restore in the middle of a frame                 | the frame still comes out, and the outer one when the save was between the inner frame's end and its own                                                 |
| Save and restore after a frame's start has left the store | with a false start near its end still open: the same frames and the same two counts as a run without the break                                           |
| An earlier start wins                                     | a frame in another one's data: both come out, and the count is two                                                                                       |
| The pool gives each satellite's own frames                | the Starlink scene, each satellite with its own identifier in the header                                                                                 |

## Not here

- **Several transfer frames in one transmission unit**, which the standard allows (5.2.1). The first is read.

## Decided by the owner

All three on 2026-12-28.

1. **BCH corrects one error a codeword** unless told to only detect. The frame's own CRC catches most wrong corrections.
1. **The general receiver assumes the 415 frame**, like its other defaults. A signal with data all the time is still found: 119 of 120 at 4 to 7 dB, about 0.1 s later at 4 dB. It gives no frames, and `frame=None` says so.
1. **The frame comes in the same release as the new defaults** ([#4191](https://github.com/doppler-dsp/doppler/issues/4191)) and the readable settings ([#4194](https://github.com/doppler-dsp/doppler/issues/4194)), so that the constructor changes once. BCH is a stage in the description, so it changes no constructor.

## The order of the work

One signal and one receiver first, the pool after.

1. **BCH in `doppler.coding`**, a code beside `Viterbi` and `ReedSolomon`, with nothing of a frame in it. It waits for none of the rest.
1. **The description:** a field that counts others, the rule for the start sequence, and what a receiver may be given.
1. **The frame reader**, a part of its own, with its tests on plain symbols: no receiver in them.
1. **The receiver** takes the frame, together with the new defaults and the readable settings.
1. **The pool:** a row of frames for each receiver.
1. **The coded 415 frame:** the randomizer's sequence, and that code as a stage of the description.
1. **The C++ example project** drops its own frame reader.
