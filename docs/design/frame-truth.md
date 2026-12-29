---
description: "Comparing received frames with what was sent: how a frame is told apart from its neighbors, what is counted, and what cannot be told"
---

# Frames against the truth

> [!NOTE]
> **Not built yet.** The owner agreed to it on 2026-12-29.
> [#4214](https://github.com/doppler-dsp/doppler/issues/4214) has the state
> of the work.

On a live signal, `fer()` and `ber()` of [the frame reader](async-receiver-frame.md#reading-frames-from-the-stream) need to know nothing of what was sent, and see only the frames that were found. On a test bench the data is known. Then the true rates can be had, with the frames that were never found in them.

## Using it

**The test signal is a PN sequence**, as test equipment sends it. Its length is all there is to say:

```text
reader.set_truth_pn(9)
reader.push(bits)                # as always
reader.true_ber()                # wrong data bits, bad frames included
reader.true_fer()                # frames lost, missed ones included
```

**The data is your own.** Give each frame's data in the order sent, before its bits are pushed:

```text
for d in data:
    reader.add_truth(d)
    reader.push(channel(frame.bits(d)))
```

It is one or the other: the second is refused, with a reason. Both rates come with their interval, as `fer()` does. Only the data field is compared, after decoding.

- `compared()` has a row for each sent frame that the last push decided: `sent` (its number), `at`, `outcome`, `wrong_bits` and `data_bits`.
- `truth_counts()` has the number of frames for each outcome, and what could not be told.

| outcome  | the frame                               | in `true_ber()` | in `true_fer()` |
| -------- | --------------------------------------- | --------------- | --------------- |
| `good`   | passed its check, and its data is right | yes             | as received     |
| `bad`    | was there, and failed                   | yes             | as lost         |
| `wrong`  | passed its check, and its data is wrong | yes             | as lost         |
| `missed` | was sent, and no start was found there  | no              | as lost         |

## Which sent frame is it?

A comparison is only worth something when it is with the right frame. A search for the shift that fits best always finds one, so there is none here. A frame is **placed** by one of two rules, and otherwise not at all.

**1. By its data.** It agrees with a sent frame so well that random data would do so once in a million, counted over all the places it is compared with. The more candidates, the fewer errors are allowed (`dp_syncword_max_errors()`, with the million times the candidates).

**2. By its distance** from the last placed frame, when that is exactly the length of what was sent between them. This places frames too short for the first rule, and data that repeats.

Both move forward only. A bad frame is placed as a good one is. Its length field may be damaged, so its data is read at the length that was sent.

A frame is *missed* only once a later one is placed. Until then it is `waiting`, so when a signal goes away for good, `true_fer()` covers the time up to then.

### With a list

The candidates are the frames given and not decided yet. The rule holds up for bad frames too: 64 octets may have 186 wrong bits of 512 against 1,000 candidates.

When every frame has the same data, none can be told by it. The first is taken for the first one waiting, and the rest go by distance. After a break in the stream the distance is gone as well, so frames stay unplaced from there on. Give each frame its own data.

### With a PN sequence

**The data tells everything but the length.** `length` data bits in a row without an error give the state of the register, and with it all bits before and after. Four hypotheses are tried: the library's polynomial in both forms `PN` has, `"galois"` and `"fibonacci"`, and each with its bits inverted. A sequence can start in any state, so the candidates are 4 x 2^length, and rule 1 sets the limit for that many.

So no good frame is needed first, and none of the sequence's state is asked for:

| sequence | data needed, no errors | 17 octets: errors allowed | not placed at 4 dB | at 1 bit in 10 wrong |
| -------- | ---------------------- | ------------------------- | ------------------ | -------------------- |
| PN9      | 31 bits, 4 octets      | 32 of 136                 | 3e-15              | 6e-4                 |
| PN11     | 33 bits, 5 octets      | 31                        | 2e-11              | 1.1 %                |
| PN15     | 37 bits, 5 octets      | 29                        | 1.3e-7             | 13 %                 |
| PN23     | 45 bits, 6 octets      | 25                        | 0.1 %              | 63 %                 |

The last two columns are upper bounds, worked out for errors that are independent. With 64 octets PN9, PN11 and PN15 are placed all but 4 times in 10,000 at 1 bit in 10 wrong. Once one frame is placed the next has few candidates, so it needs far less.

- **`"fibonacci"` is what test equipment sends** (ITU-T O.150); `"galois"` is the same polynomial read the other way. Which one it was is told after the first placed frame. Another polynomial is given as `poly`.
- **No seed.** It would only choose the state to start in, and that is found from the data.
- **Running on, or afresh in each frame.** Both are candidates for the frame after a placed one, and the data decides.
- **Frames with less data** than the table's are joined with the ones right behind them, until there is enough. That works when the sequence runs on. If it starts afresh in each frame, short frames all have the same few bits, which could be many sequences: they stay unplaced.
- **A wrong length or polynomial** places nothing. It never shows as an error rate near one half.

**Frames missed in between.** A list knows how many there were. A sequence knows only how far it has gone, and that only up to its period, so the number has to come from the distance:

- All frames of one length, that of the last one placed: the distance is a whole number of them, and the sequence has gone just as far. That many were missed.
- One frame missing, or with a damaged length: the distance gives its length, and the sequence agrees.
- Otherwise the number cannot be told: several frames of different lengths, or a break in the stream. `gaps` in `truth_counts()` counts these, and `true_fer()` leaves them out.

## What is said about its limits

- **`unplaced`** counts frames that passed their check and fit nothing that was sent. If it is not 0, the rates do not cover all frames. Bad frames that fit nothing are not counted there, since noise makes them as well. If their place was a sent frame's, it shows as missed.
- **`gaps`** counts the places where the number of missed frames could not be told.
- **`missed`** needs a start. A frame whose start had too many errors counts as missed, though its bits did come, so `true_ber()` covers the frames that were found.

## What it is built of

- **A part of its own**, `frame_truth`, that holds what was sent, places frames and counts. It knows nothing of markers or codes. The reader tells it of each start, asks it which length to decode at, and hands it the data. The receiver and the pool can use it as it is.
- `dp_pn` makes the sequence, `dp_syncword_max_errors()` the limits, `dp_ber_confidence()` the intervals. `BerMeter` does not fit: it scores one unbroken record of symbols at one shift.
- **The reader keeps two longest frames** while there is truth, since a bad frame's length may only be known when the next one is placed.
- **The saved state does not hold it.** Truth is test equipment and a list can be large. A restored reader starts comparing afresh when it is given truth.
- **Without truth** it costs one test of a pointer a frame.

## How it is shown to work

| claim                                      | check                                                                                                                             |
| ------------------------------------------ | --------------------------------------------------------------------------------------------------------------------------------- |
| No frame is ever compared with a wrong one | frames dropped, repeated, cut, swapped and replaced by random data: the test knows each one's place, and one wrong place fails it |
| The true rates are the true ones           | known errors put in: the counts are equal to them; and 4 to 10 dB against theory                                                  |
| Noise adds nothing                         | random bits, list and sequence: nothing placed                                                                                    |
| The table of sequences                     | PN9, 11, 15 and 23, both forms, both signs, at 4 dB and at 1 bit in 10 wrong: the share placed, against the table                 |
| Coming in late                             | a start anywhere in the sequence, and after a long loss                                                                           |
| Missed frames                              | one length, changing lengths, breaks: missed or `gaps`, as said above                                                             |
| `ber()` and `true_ber()` agree             | the same stream, 4 to 8 dB                                                                                                        |
| It costs nothing unused                    | the reader's benchmark, against the one before                                                                                    |
