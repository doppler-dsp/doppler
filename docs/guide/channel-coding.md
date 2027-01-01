---
description: "Encode and decode with the general channel codes: a soft-decision Viterbi over your own convolutional code, Reed-Solomon by its five numbers, a BCH code that corrects one bit, and when interleaving buys anything."
---

# Channel Coding

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/guide/channel-coding/">Read it on the documentation site</a>.
</p>

[`doppler.coding`][doppler.coding] is the general channel codes — the code families
a standard configures, rather than any standard's picks. `ConvEncoder` and
`Viterbi` are the two directions of a rate-1/n convolutional code, and both
take the generator polynomials, so a caller names their own code rather than
choosing from a menu. The CODE itself — the generator polynomials, the encoder
and the trellis arithmetic — lives in the C `conv` component; this is the
DECODER built over one, so a caller names the polynomials and gets a decoder
for them rather than picking from a fixed menu.

**Soft in, hard out.** `decode` takes log-likelihood ratios, one per channel
symbol, and returns information bits. Hard-decision decoding throws away most
of the coding gain the code exists to provide — roughly 2 dB of it — which is
why the input is LLRs and not sliced bits. The convention is the library's:
**positive means symbol 0**, which is what
[`doppler.mpsk.mpsk_soft_demap`][doppler.mpsk.mpsk_soft_demap] produces, so the two compose
without a sign fix in between.

Only the SIGN carries the decision and only the RATIO of magnitudes carries
the confidence, so an unscaled LLR stream decodes identically to a calibrated
one — a caller with no `N0` estimate loses nothing.

Two numbers size the decoder, and both are the caller's:

- **`k`**, the constraint length — the trellis has `2**(k-1)` states, so cost
    doubles with every step of `k`. CCSDS 131.0-B-3 section 3 uses `k = 7`.
- **`depth`**, the traceback depth in bits — how far back a survivor must
    agree before a decision is emitted. `5 * (k - 1)` is the usual rule of
    thumb; the first `depth - 1` bits of a stream are still owed when a block
    returns, which is why `len(decode(x))` is shorter than the symbol count
    divided by the rate.

State carries across calls, so a long capture can be fed in blocks and the
result is bit-identical to one call — and the decoder serializes, so a chain
that checkpoints can checkpoint through it (see
[State Serialization](../design/state-serialization.md)).

Source:
[`native/src/viterbi/viterbi_core.c`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/native/src/viterbi/viterbi_core.c)

The design, including how the butterfly and the survivor ring are laid out,
is [The Viterbi Decoder](../design/viterbi.md); the end-to-end coded link is
the [CCSDS Link gallery page](../gallery/ccsds-link.md).

Both directions, on a code the caller chose:

```pycon
>>> import numpy as np
>>> from doppler.coding import ConvEncoder, Viterbi
>>> # The CCSDS inner code: G1 = 171, G2 = 133 octal, k = 7.
>>> rng = np.random.default_rng(0)
>>> bits = rng.integers(0, 2, 512).astype(np.uint8)
>>> sym = ConvEncoder([0o171, 0o133], k=7).encode(bits)
>>> sym.size  # rate 1/2: two symbols per information bit, no fill
1024
>>> # Positive LLR means symbol 0 -- the convention mpsk_soft_demap produces.
>>> llr = np.where(sym, -4.0, 4.0).astype(np.float32)
>>> out = Viterbi([0o171, 0o133], k=7, depth=35).decode(llr)
>>> out.size  # 1024 symbols at rate 1/2, less the traceback still owed
478
>>> bool(np.array_equal(out, bits[: out.size]))
True

```

## `ReedSolomon` — both directions of a block code

A Reed-Solomon code over `GF(2**J)` is five numbers: a symbol width, a field
polynomial, a parity count, a first root and a root stride. `ReedSolomon`
takes all five, so a caller names their own code — and both directions read
the same description, which is what stops an encoder and a decoder disagreeing
about what the code is.

```pycon
>>> import numpy as np
>>> from doppler.coding import ReedSolomon
>>> rs = ReedSolomon(nroots=32)          # RS(255,223) over the usual GF(256)
>>> rs.n, rs.k, rs.e
(255, 223, 16)
>>> word = rs.encode(np.arange(rs.k, dtype=np.uint8))
>>> word.size, rs.codeword_ok(word)
(255, 1)
>>> word[3] ^= 0xFF                       # a symbol, however many bits moved
>>> rs.decode(word)                       # corrected IN PLACE
1

```

`decode` corrects the array you hand it. That is the C contract reaching
Python rather than a convenience: a decode that quietly worked on a copy
would return the right count and leave your data wrong, so the binding
demands a writable, C-contiguous `uint8` array instead of accepting anything
convertible.

> [!WARNING]
> **A refusal is safe. A miscorrection is not.**
>
> `decode` returns `-1` when the word is too far from every codeword to
> name one — the receiver *knows*. Beyond `E` errors it can instead land
> inside a **different** codeword's sphere, return a positive count, and
> pass `codeword_ok`: silently wrong. That is a property of any
> bounded-distance code, not of this implementation, and the chance of it
> is about `sum(C(n, i)(q-1)**i for i <= E) / q**(n-k)` — **2e-05** for
> RS(255,239) and **0.36** for RS(15,11). Parity is what buys the silence;
> frame-level accounting is what catches the rest. Measured in
> [the gallery](../gallery/coding.md).
>
> `-2` is a different fact entirely: the word was not `n` symbols long,
> which is your bug rather than the channel's.

### Matching the algebra is not matching the wire

The five numbers are the **code**. A standard adds conventions that are not
properties of it, and CCSDS adds two — symbols travel in the **dual
(Berlekamp) basis** (131.0-B 4.3.9) and codewords are **interleaved** (4.4.1).
Construct `ReedSolomon` with CCSDS's five numbers and the arithmetic is right
while the wire format is not:

```pycon
>>> ccsds = ReedSolomon(nroots=32, field_poly=0x87, first_root=112,
...                     root_stride=11)          # 131.0-B 4.3
>>> g = np.empty(ccsds.nroots + 1, np.uint8)
>>> ccsds.generator(g)                           # Annex G prints all 33
33
>>> int(g[0]), int(g[-1])
(1, 1)
>>> textbook = np.empty(33, np.uint8)
>>> _ = ReedSolomon(nroots=32).generator(textbook)
>>> bool((g != textbook).any())                  # a different code entirely
True

```

`generator()` takes the buffer rather than handing you one, because its length
is a property of the code and not of the call — a self-sizing method would
carry a `count` parameter that could only mislead. It is there because
standards publish those coefficients: it is how you check that you read the
five numbers correctly, against the document rather than against this
implementation. Two of the five are **validated at
construction** for the same reason — a non-primitive `field_poly` and a
`root_stride` sharing a factor with `n` both produce arithmetic that encodes
and decodes against itself perfectly, so a round trip can never catch either.

For a whole CCSDS CADU — the dual basis, the interleaver and the coverage
table — describe one with
[`FrameDesc`](wfmgen/python.md#framedesc-the-same-frame-deferred) instead,
and [`FrameReader`](reading-frames.md#coded-frames) reads it back.

## `Bch` — one bit error, or only the news of it

A short BCH code that corrects one wrong bit in a codeword. Other BCH codes
correct two or more, and this is not a decoder for those. With no arguments it
is the uplink's code from
[CCSDS 231.0-B-4](https://ccsds.org/Pubs/231x0b4e1.pdf): 56 bits in, 64 sent.

```pycon
>>> import numpy as np
>>> from doppler.coding import Bch
>>> code = Bch()
>>> code.n, code.k, code.length           # 63 bits of code, and one 0 after
(63, 56, 64)
>>> sent = code.encode(np.ones(code.k, np.uint8))
>>> word = sent.copy()
>>> word[7] ^= 1
>>> code.decode(word), bool((word == sent).all())   # corrected IN PLACE
(1, True)

```

`decode` gives 0 for a codeword, 1 for one it corrected, -1 for one it
refuses, and -2 when the array is not `length` bits long. The information is
the first `k` bits.

**Correct, or only detect?** Correct, unless a wrong message is much worse than
a lost one. `Bch(correct=False)` refuses every word that is not a codeword, and
makes no more messages come through.

**What correcting gains:** at 1,024 octets, 99 % of messages are good at
8.01 dB, against 10.45 dB with no code (Es/N0 of a sent symbol, BPSK, hard
decisions). The extra bits cost 0.6 dB of those 2.4, so each information bit
needs 1.8 dB less. A short message can lose: 8 octets fill two codewords, 128
sent bits for 64, and need 1.2 dB more for each information bit than without
the code.

> [!WARNING]
> **Check a CRC over the message as well.** Two errors are always refused, but
> three or more can look like one, and then `decode` returns 1 with a wrong
> codeword. Of the 39,711 ways to have three errors, 39,060 do.

A whole uplink transmission is a
[frame description](wfmgen/python.md#framedesc-the-same-frame-deferred): the
start sequence, the frame with its CRC, the fill, the code's bits and the tail,
and three stages that each say what they cover. `STAGE_BCH` runs the uplink's
(63,56) code. For another one, code the bits with `Bch` or `Hamming` first.

```python
--8<-- "src/doppler/examples/ccsds_uplink_demo.py:describe"
```

`d.bits(1)` is what is sent, and the same description reads it back. With one
bit wrong in every codeword:

<!-- docs-snippet: skip=an excerpt whose names live in the example, which make test-examples-python runs -->

```python
--8<-- "src/doppler/examples/ccsds_uplink_demo.py:receive"
```

**End a frame by its length, not by the tail sequence.** The tail that follows
the codewords is no codeword as sent. With exactly two bit errors on it, a
correcting decoder takes it for one every time.

**Another code** takes all four numbers, because they describe one code
together. This one has 10 bits in 15, and like the default it corrects one
error and refuses two:

```pycon
>>> other = Bch(n=15, poly=0x35, invert=0, filler=0)    # (x + 1)(x**4 + x + 1)
>>> other.k
10
>>> Bch(n=64)                             # two errors would look the same
Traceback (most recent call last):
    ...
ValueError: Bch: not a usable code — poly needs its x**0 term, n must be more than the degree of poly and at most the order of x modulo poly, and invert must fit in the parity bits. The defaults describe one code together: for another one give n, poly, invert and filler

```

In C the same object is [`dp_bch_codec_create()`](../c-api/bch__codec__core_8h.md)
and its `encode` and `decode`. [`dp_ccsds_tc_frame_describe()`](../c-api/ccsds__tc_8h.md)
writes the uplink's description and `dp_ccsds_tc_frame_ops()` has its kernels. What the code does with one, two and three
errors, and why it is built this way, is on
[its design page](../design/bch.md).

## `Hamming` — `Bch` from its number of parity bits

A Hamming code corrects one wrong bit with the fewest parity bits there can be.
Name how many: 3 make the (7,4) code, 4 the (15,11), up to 31.

```pycon
>>> from doppler.coding import Hamming
>>> code = Hamming()
>>> code.n, code.k
(7, 4)
>>> word = code.encode(np.array([1, 0, 1, 1], np.uint8))
>>> word[2] ^= 1
>>> code.decode(word), word[: code.k].tolist()
(1, [1, 0, 1, 1])
>>> Hamming(parity=5, n=21).k             # shortened: 21 bits of up to 31
16

```

The information comes first, then the parity. Everything else is `Bch`'s.

> [!WARNING]
> **Two errors come out as a wrong codeword**, and `decode` returns 1 as if it
> had corrected one. `Hamming(correct=False)` refuses both one and two errors.
> The default `Bch()` corrects one and still refuses two.

## `Interleaver` — spreading a burst across codewords

A block interleaver writes its input by rows into a `rows` × `cols` matrix and
reads it back by columns. That is the whole transform: no redundancy, no
detection, and the same number of bits out as in.

What it buys is that a **burst** of errors arrives at the decoder spread out.
Write one codeword per row and reading by columns transmits one symbol from
each codeword in turn, so a burst of up to `rows` consecutive symbols costs
each codeword at most one. An outer code correcting `t` symbols per codeword
then survives a burst of `t * rows`.

Two things are worth knowing before reaching for it.

**Interleaving a single codeword buys nothing.** Reed-Solomon corrects any `E`
symbol errors wherever they fall, so permuting them inside one codeword changes
nothing a decoder can see. The gain exists only when there are codewords to
spread a burst *across* — which is also why `ReedSolomon`'s own interleaving
depth already has this property for the codewords it covers. `Interleaver` is
the general form: it works over whatever span you give it, including many
codeblocks and codes with no interleaving of their own.

**Match `unit_bits` to the code's symbol.** An RS code over GF(256) is
protected by permuting *octets* (`unit_bits=8`). Bit-interleaving it spreads a
burst inside symbols that are already wrong, and the difference shows up
exactly at the bound — measured in `validate_interleave_burst_gain`, where at
the `E * rows` limit octet units correct every frame and bit units lose four in
five.

There is no `interleave_soft`, because a transmitter has bits, not LLRs.
`deinterleave_soft` exists because a receiver has both: an outer decoder wants
[`DsssBurstReceiver.llrs`][doppler.dsss.DsssBurstReceiver] de-interleaved *before* it runs, and
slicing to hard decisions first throws away the confidence the soft output
carries.

### `Deinterleaver` — the same object, under the name the receive side looks for

Identical construction, and `interleave` deliberately absent. It exists because
the two ends of a link are written by different people: someone working the
receive side reaches for a `Deinterleaver`, and a class findable only under the
transmit name is a class they do not find.

It is a **view** over the same core rather than a second object, and that is the
important part. `rows`, `cols` and `unit_bits` are exactly what the two ends
must agree on, and a mismatch is not an error — it is a receiver de-interleaving
into a different permutation and handing the decoder plausible garbage. One core
means one definition of the geometry to get right.
