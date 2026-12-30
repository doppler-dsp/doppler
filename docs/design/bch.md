---
description: "BCH coding as a description: one polynomial, a single error corrected or only detected, as a stage of a frame, and what the tail sequence does not promise"
---

# BCH

A block code that corrects one bit error in a codeword, or only detects
errors. It is described by its generator polynomial, as
[Reed-Solomon](reed-solomon.md) is by its five numbers and
[the convolutional code](viterbi.md) by its polynomials.

**Who calls it:** anyone with a code of this kind, from Python or C, one
codeword at a time and with hard decisions. The default is the code of the
CCSDS uplink, [231.0-B-4](https://ccsds.org/Pubs/231x0b4e1.pdf); a bare section
number on this page is one of its sections.

## 1. The description

| field    |                                                       | 231.0-B-4 |
| -------- | ----------------------------------------------------- | --------- |
| `n`      | bits in a codeword                                    | 63        |
| `poly`   | generator `g(x)`, bit `i` for `x^i`, top bit included | `0xC5`    |
| `invert` | mask of parity bits sent inverted, bit `i` for `x^i`  | `0x7F`    |
| `filler` | zeros sent after the parity, not part of the code     | 1         |

The number of parity bits is the degree of `g(x)`, and `k = n - degree`.
`x^7 + x^6 + x^2 + 1` is `0xC5`, so the standard's code is (63,56) in 64 sent
bits. `invert` is a field for the reason it is one in `dp_conv_code_t`: a
decoder that leaves it out agrees with its own encoder and with no one else.

**What is refused:** a polynomial without its `x^0` term, or a code where two
single errors, or a single error and none, leave the same remainder. That is
`n` larger than the order of `x` modulo `g(x)`: for the default polynomial
that is 63, so `n = 64` is refused. A smaller `n` is a shortened code and works
as it is. An `invert` wider than the parity is refused too, so another code
needs all four numbers.

**Limit:** one error corrected. The family has codes that correct two or more.
They need a locator search as Reed-Solomon has: this description with more
roots. No caller has asked for one.

## 2. Encode and decode

Bits are unpacked, one in each byte, first sent first.

- **Encode:** 56 bits in, 64 out. The data bits go out as they came, then the
    remainder of `data(x) * x^7` by `g(x)`, inverted by the mask, then the
    filler.
- **Syndrome:** the same division over the received codeword, with the mask
    taken off. Zero is what "is a codeword" means.
- **Decode:** in place. The error's position is found by stepping `x^p` modulo
    `g(x)` until it equals the syndrome, so there is no table to fill or keep.
    It returns 0 for a codeword, 1 for one corrected
    bit, -1 for a refusal with the bits left as they were, and -2 for a wrong
    length, like `ReedSolomon`. The filler is not looked at (3.5).

`correct` is on by default. With it off, any syndrome but zero is refused.

```text
code = Bch()                       # 231.0-B-4's (63,56), corrects one error
word = code.encode(bits)           # 56 bits in, 64 out
code.decode(word)                  # 0, 1 or -1; corrected in place
Bch(correct=False)                 # detects only
Hamming(parity=4)                  # Hamming (15,11)
Bch(n=15, poly=0x35, invert=0, filler=0)   # another code: (15,10)
```

**A Hamming code is this code with a primitive generator**, so `Hamming` is a
second constructor over the same state, not a second codec. It takes the number
of parity bits, 3 to 31, and reads the generator from the table the PN
generators use (`dp_pn_mls_poly()`), adding the `x^0` term that table leaves
out. `n` shortens it. At the full length every syndrome is that of a single
error, so while correcting nothing is refused and two errors always end in a
wrong codeword. The factor `x + 1` is what the 231.0 code has over it: section
3\.

There is no running state, so nothing to save and restore, and no telemetry.

## 3. What the 231.0 code can and cannot do

All of this is worked out over every pattern, and the C test holds each row.

| received                           | correcting (default)                  | detecting only |
| ---------------------------------- | ------------------------------------- | -------------- |
| one error, 63 patterns             | all corrected: 63 different syndromes | all refused    |
| two errors, 1,953 patterns         | all refused                           | all refused    |
| three errors, 39,711 patterns      | 39,060 corrected wrongly, 651 refused | all refused    |
| 63 random bits                     | half are taken                        | 1 in 128       |
| a codeword with every bit inverted | refused                               | refused        |

`g(x) = (x + 1)(x^6 + x + 1)`. The factor `x + 1` keeps odd and even numbers
of errors apart, which is why no double error looks like a single one. There
are 64 odd syndromes and 63 single errors. The one left over is `0x43`: three
errors away from a codeword, so a word that has it is refused in both modes.
The uplink's tail sequence is one (section 4).

**What a message gains:** for 99 % good, on ideal BPSK with hard decisions. The
levels are Es/N0 of a sent symbol. The net gain is for each information bit,
with the energy of the extra bits taken off.

| octets | correcting | no code  | gain a sent symbol | extra bits cost | net gain |
| ------ | ---------- | -------- | ------------------ | --------------- | -------- |
| 8      | 6.35 dB    | 8.12 dB  | 1.8 dB             | 3.0 dB          | -1.2 dB  |
| 64     | 7.05 dB    | 9.27 dB  | 2.2 dB             | 1.0 dB          | +1.3 dB  |
| 1,024  | 8.01 dB    | 10.45 dB | 2.4 dB             | 0.6 dB          | +1.8 dB  |

Eight octets fill two codewords, 128 sent bits for 64, so they lose. Detecting
only makes no more messages come through. A wrong correction is for the
message's own CRC to catch.

## 4. The tail sequence

`C5C5 C5C5 C5C5 C579` has the syndrome `0x43`: three errors away from a
codeword, and never one. Received as sent it is refused in both modes. With
bit errors on it:

| errors in the tail | correcting                        | detecting only |
| ------------------ | --------------------------------- | -------------- |
| none or one        | refused                           | refused        |
| **two**            | **always taken** (1,953 of 1,953) | refused        |
| three              | 651 of 39,711 taken               | the same       |

So while correcting, the tail is missed in 14 % of frames at 4 dB, 0.5 % at
6.3 dB and 0.007 % at 8.0 dB. **A receiver ends a frame by its length; the
tail confirms it.**
[Frames](frames.md#coded-frames) has how the receiver uses the code.

## 5. In a frame

One transmission is a [frame description](frames.md#the-model),
built the way that page builds the CADU. `dp_ccsds_tc_frame_describe()` writes
it and `dp_ccsds_tc_frame_ops()` hands out the kernels.

```text
fields:  [ start | frame | fecf | fill | check | tail ]

stages:  CRC-16       covers { frame, fecf }
         randomizer   covers { frame, fecf }
         BCH          covers { frame, fecf, fill, check }
```

- **The start sequence and the tail are in no cover** (5.2). They are what a
    receiver looks for.
- **BCH is an ordinary stage that works in place**, `DP_WFM_STAGE_BCH`, like
    the Reed-Solomon one: `check` is the field it derives, 8 bits for every 56
    before it. It refuses a span that is not whole codewords. It has this one
    code and does not interleave, so it refuses a `depth` and a `unit_bits`
    too: a stage that names no code means this one.
- **Sending:** the information arrives together, at the head of the span. The
    stage moves it into codewords of 64 bits, last one first, so no bit is
    written over before it has moved. The frame's header is in the first
    codeword, as it is.
- **Receiving:** each codeword is decoded, and the frame and the fill are put
    back where the description has them. It reports the codewords, how many are
    good, how many had a bit corrected, and how many are good before the first
    bad one (`leading`). A bad codeword does not stop the others, so a receiver
    can read the header out of the first one alone.
- **The fill is a plain field** of 0, 1, 0, 1... (3.4). The stage does not know
    where it starts.
- **`depth` says which randomizer**: 1 and 2 are the downlink's, 3 is this
    one. Any other value is refused.
- **One transfer frame a transmission.** The standard allows several in one
    (5.2.1); a receiver here reads the first.
- **Correct or only detect** is an argument of `dp_ccsds_tc_frame_ops()`: it is
    the receiver's choice, and nothing in the frame says it. `FrameDesc`
    corrects.
- **One table serves both links.** It holds the downlink's kernels too, so
    `FrameDesc`, `FrameReader`, `Synth` and `wfmgen` take a frame of either.

A receiver that reads codewords as they arrive calls `dp_bch_decode()` on each
64 bits instead.

## 6. The parts

| thing                                                        | where                                  |
| ------------------------------------------------------------ | -------------------------------------- |
| description, encode, syndrome, decode                        | `bch`, a part of its own               |
| one code with its mode, and the length checks                | `bch_codec`, over it                   |
| the Python class                                             | `doppler.coding.Bch`, over `bch_codec` |
| `dp_CCSDS_TC_BCH`, the start and tail sequences, the stages  | `ccsds_tc/ccsds_tc.h`                  |
| the randomizer, `h(x) = x^8 + x^6 + x^4 + x^3 + x^2 + x + 1` | `dp_CCSDS_TC_RAND`, there              |

In C the parts are `dp_bch_code_t`, `dp_bch_t`, `dp_bch_init()`,
`dp_bch_encode()`, `dp_bch_syndrome()` and `dp_bch_decode()`, allocation-free
like `dp_rs_t`. The split is that of `rs` and `rs_codec`.

The randomizer needs no code: `dp_ccsds_tm_randomise_with()` takes any
generator as a table, here taps `0xFA`, seed `0xFF`, 8 stages. The library's
`PN(poly=0x2f, seed=255, length=8, lfsr="fibonacci")` makes the same sequence,
and the test holds the table against it and against the 40 bits the standard
prints (6.2). It goes on the transfer frame before coding and comes off after
(6.3).

## 7. How it is shown to work

| claim                                | what it is held against, and what turns it red                                                                                                                           |
| ------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| It is the standard's code            | a codeword worked by hand from figure 3-2; a wrong `poly` or `invert` turns it red                                                                                       |
| Sections 3 and 4                     | every pattern of one, two and three errors, on a random codeword                                                                                                         |
| The randomizer is the standard's     | the printed 40 bits, and `PN` over all 255                                                                                                                               |
| The stages make the standard's frame | a transmission of 1, 10, 12 and 1,022 octets put together by hand from the parts, bit for bit, and back with an error in every codeword                                  |
| Codewords are lost as worked out     | the rate through noise, 4 to 8 dB, against `(1-p)^63 + 63 p (1-p)^62`                                                                                                    |
| Another code works                   | a (15,10) code, and a shortened one, over every single error                                                                                                             |
| `Hamming` is a Hamming code          | for 3 to 31 parity bits: the generator written out, the order of `x` modulo it, `Bch` with the same numbers, and every single error (above 11 bits, on a shortened code) |
| A code that cannot work is refused   | `n = 64` with the default polynomial, where positions 0 and 63 share a syndrome                                                                                          |
| Speed                                | `bench_bch_codec_core` and its Python twin: the report has a codeword's time beside the 64 symbols it lasts                                                              |

The report is `src/doppler/coding/tests/validation/bch_codec/results.md`.

## 8. What is not here

- Soft decisions, which the standard permits and does not ask for (3.5).
