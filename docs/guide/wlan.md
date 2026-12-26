---
description: "IEEE 802.11 non-HT OFDM builders: a rate, the minimal MAC with its FCS, and the PPDU's coding chain, for the layouts the OFDM modulator takes"
---

# 802.11 non-HT OFDM (`wlan`)

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/guide/wlan/">Read it on the documentation site</a>.
</p>

[`doppler.wlan`][doppler.wlan] is the 802.11 half of OFDM. The
[modulator](../design/ofdm.md) turns constellation points and a layout into
samples and names no standard; `wlan` turns an 802.11 rate and a PSDU into the
layout and the points it takes. It is a table of PPDU formats and a builder
from a format and a frame body, so the rules about what goes in each field are
written once, and a caller builds a frame without knowing them. For the
802.11 presets from wfmgen, start with the [preset guide](wlan-presets.md).

**What is held, and what is not.** Every number the design page
([`docs/design/wlan.md`](../design/wlan.md)) marks checked against the text of
IEEE Std 802.11-2024 is a constant in `wlan` or a literal in
`dp_wlan_tables_standard()`. The unit test holds the RATE bits, both training
sequences, the constellation encodings and the 2/3 and 3/4 puncture masks
against their printed form. The second interleaver permutation is held by its
worked 16-QAM example and by a re-derivation of Eq. (17-16) and (17-17) for
every index of all four pairs, which is the printed equation implemented a
second time, not a printed table. The 127 pilot signs are held against the
ones ETSI TS 101 475 V1.3.1, 5.6, prints; that the SIGNAL field takes the
first is not checked. All eight rates are compared with a chain written in
the test: every Data bit, at five lengths, and with no window, every point,
each SIGNAL and Data symbol's 64 M useful samples, and two 64 M blocks of each
training field, at M = 1 (at the least and the most padding and at 1 and 4095
octets, among others) and at M = 2 (100 octets). At those lengths and M, each
prefix and the L-STF's ten periods are held against the PPDU's own samples.
The ten periods are our own rule. None of
the documents it uses is IEEE's, and some only repeat IEEE's values, so it
supports the rules and doesn't show that the library meets IEEE 802.11. The
5/6 code rate is Clause 19's and is not checked. A release has a downstream
record, whose results and limits are in
[section 7 of the design page](../design/wlan.md#7-how-a-preset-is-proven). It
doesn't cover this commit, so matching IEEE 802.11 isn't certified here. An
earlier result, v0.84.0's, is Annex I.1's worked example at 36 Mb/s, run
downstream ([#3148](https://github.com/doppler-dsp/doppler/issues/3148)). This
tree holds none of Annex I's tables, so the example is not a test here.

## A rate

A non-HT rate is a constellation and a BCC code rate, the two columns of the
rate table that do not change with the channel clocking. `Wlan` holds one and
says what follows from it:

```python
--8<-- "src/doppler/examples/wlan_rates_demo.py:rates"
```

`rate_mbps` is the data rate at 20 MHz as Table 17-6 prints it (6, 9, 12,
18, 24, 36, 48 or 54; 0 for the eight pairs the table does not list), and
`n_dbps / 4` says the same. `Wlan(mbps=N)` names a rate by that number
instead, and `Wlan()` is 36 Mb/s, 16-QAM at 3/4, Annex I's rate. A pair is
given whole or not at all: `Wlan(constellation="qam16")` alone is refused.
The object holds no clocking, so `mbps` is the 20 MHz rate; the same PPDU
played at 10 or 5 MHz carries half or a quarter of it. In C, `dp_wlan_mbps()` and `dp_wlan_rate_from_mbps()` read the
table both ways. `n_bpsc` is bits per subcarrier, `n_cbps` the coded bits and `n_dbps` the data
bits in one OFDM symbol, and `n_sym(psdu_len)` the symbols a PSDU of that many
octets fills: its bits, with the 16-bit SERVICE field and six tail bits, padded
to a whole number of symbols. The airtime at 20 MHz is a 20 us preamble and
SIGNAL field and 4 us a symbol; the 10 and 5 MHz clockings double and
quadruple every duration and change nothing else.

## The minimal MAC

The generator wraps the caller's octets as one MPDU and does nothing more:
the whole PSDU as given, an MPDU with its FCS appended, or a header and a
body with their FCS. The header is the caller's raw octets. The FCS is
CRC-32 over every octet before it, appended least significant octet first, so
the CRC over a whole frame is one constant. The C example shows it:

```c
--8<-- "native/examples/wlan_mac_demo.c"
```

## The stages from Python

`Wlan` reaches each stage of the chain, so a frame can be built and inspected
a stage at a time. Every method is the C function of the same name over the
object's rate and the standard tables.

```python
import numpy as np
from doppler.wlan import Wlan

w = Wlan(constellation="qam16", code_rate="r34")        # 36 Mb/s
header = np.arange(24, dtype=np.uint8)                  # the caller's header
body = np.arange(10, dtype=np.uint8)
psdu = w.mpdu(body, header)                             # + the 4-octet FCS
assert psdu.shape == (38,)

sig = w.signal_bits(len(psdu))                          # 24 bits
data = w.data_bits(psdu, 93)                            # n_sym * n_dbps bits
points = w.points(psdu, 93)                             # 48 + 48 * n_sym
assert sig.shape == (24,)
assert data.shape == (w.n_sym(len(psdu)) * w.n_dbps,)
assert points.shape == (w.points_max_out(len(psdu)),)

x = w.ppdu(psdu, 93)                                    # the samples
assert x.shape == (w.ppdu_max_out(len(psdu)),)
```

A refusal is a `ValueError` that says why: a scrambler state outside 1 to 127,
a PSDU outside 1 to 4095 octets, or a rate Table 17-6 has no row for.

## The PPDU

A whole frame, from a PSDU to samples, is one call, `dp_wlan_ppdu()`. The
steps, in order, with the example that runs all of them:

1. **Wrap the body** as a PSDU (`dp_wlan_mpdu()`, above), or bring one.
1. **Choose the rate** (`dp_wlan_rate_t`: bits per subcarrier and a code
    rate) and ask `dp_wlan_rate_n_sym()` how many Data OFDM symbols the PSDU
    fills.
1. **Size the buffer.** `dp_wlan_ppdu_len(n_sym, window, oversample)` is the whole PPDU in
    samples, `oversample * (160 + 160 + 80 + 80 * n_sym)` plus the window's tail; the caller
    allocates it, and a buffer one sample short is a refusal, not a
    truncation.
1. **Render.** `dp_wlan_ppdu(tables, &rate, psdu, len, state, window, oversample, out, cap)` runs the SERVICE, tail and pad assembly, the scrambler (`state` is
    its register, 1 to 127), the punctured BCC, the interleaver, the mapper,
    the pilots and the OFDM modulator, and writes the L-STF, the L-LTF, the
    SIGNAL field and the Data field. It returns the samples written, or `0`,
    changing nothing, if any stage refuses.
1. **Check it.** The example tests the length, that the L-STF repeats every
    16 samples, that the L-LTF's two long symbols are alike, and the power of
    each field: exactly one for the two training fields (the library's scale
    is 1/sqrt 52, one unit over the 52 occupied subcarriers) and, for
    each SIGNAL or Data symbol, the energy of its own grid over 52, which
    Parseval ties to the points it was built from. A Data symbol's power is
    not one: a 16-QAM symbol's 48 points have a mean power of one only on
    average over the constellation, and the cyclic prefix repeats only the
    body's last 16 samples. The Data symbols are compared with the library's
    own points, so that check holds the renderer to the mapper and nothing
    more. The unit test holds the mapper to the encodings that TS 101 475
    V1.3.1, 5.5, prints, and the samples to points made without it, at all
    eight rates; the
    training fields' exact one holds the library to its own scale, unit mean
    power over the 52 occupied subcarriers. That is the library's convention,
    not the standard's: Annex I's printed time-domain samples are the same math
    with the transform's own 1/64, so they equal the library's times
    sqrt(52)/64. The unit tests hold that factor, not a printed value: a table
    whose three scales are 1/64 renders the Annex's scaling. The chain was also
    compared downstream, outside this repository, against the Annex I.1
    worked example with that factor applied, time-domain stage included
    (recorded on #3148); no test in this tree runs it.

```c
--8<-- "native/examples/wlan_ppdu_demo.c"
```

**Oversampling.** `oversample` is `M`, the output rate over the 20 MHz clock,
1 to 128: the PPDU is rendered by a transform `M` times longer, the same 52
subcarriers with the rest of the grid zero, not resampled. `M = 1` is the PPDU
above, bit for bit, and the signal at `M` is the same waveform sampled `M`
times as finely (`x_M[M n] = x_1[n]` for the same scale, held to a tolerance
in the unit test). `window` counts samples at the output rate, so the
100 ns default (T_TR checked) is `2 * M`, which is what a caller who gives no
window gets (`window = 0` is no window); it may be at most `80 * M` (an OFDM
symbol, the modulator's limit), and above the `16 * M` guard interval the
cross-fade reaches into the symbol body. Outside the 52 subcarriers the
spectrum is only the symbol boundaries' skirts, which a longer window lowers.

In Python the same PPDU is one call on `Wlan`, which holds the rate, the
window and the oversampling as configuration and takes the PSDU and the
scrambler's initial state:

```python
import numpy as np
from doppler.wlan import Wlan

w = Wlan(constellation="qam16", code_rate="r34")  # 36 Mb/s at 20 MHz
x = w.ppdu(np.arange(100, dtype=np.uint8), 93)
# no window given: the 100 ns default, 2 samples at 20 MHz
assert w.window == 2
assert x.shape == (160 + 160 + 80 + 80 * w.n_sym(100) + w.window,)
w2 = Wlan(constellation="qam16", code_rate="r34", oversample=2)
x2 = w2.ppdu(np.arange(100, dtype=np.uint8), 93)
assert w2.window == 4  # still 100 ns, at twice the rate
assert x2.shape == (2 * (x.shape[0] - w.window) + w2.window,)  # twice as fine
```

A PSDU outside 1 to 4095 octets, a scrambler state outside 1 to 127, or an
`out=` buffer that is too short raises `ValueError` saying which.

The stages are public if a caller wants one of them: `dp_wlan_points()` is the
constellation points of a PPDU in layout order (the SIGNAL field's 48, then
the Data field's), and `dp_wlan_layout()` builds the matching OFDM layout in a
modulator, which is what the wfmgen `ofdm` waveform type uses. All of them
take the tables the standard supplies, `dp_wlan_tables_standard()`.

**What it costs.** A 1000-octet PSDU at the largest rate pair, 64-QAM rate
3/4 (54 Mb/s, 38 Data symbols), is timed stage by stage in
`native/benchmarks/wlan/` (the values are taken at each release's benchmark
set): the interleaver, the mapper, the points, the layout and the whole PPDU.
