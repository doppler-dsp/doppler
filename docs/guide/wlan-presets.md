---
description: "The eight 802.11 presets and every knob beside them, each with a plot of what it changes"
---

# 802.11 presets, knob by knob

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/guide/wlan-presets/">Read it on the documentation site</a>.
</p>

A preset is one number: `--wlan N`, the 20 MHz data rate in Mb/s. It picks the
constellation and the code rate, and **everything else has a default**.

> [!NOTE]
> **Does the first command ask for `--data`?**
>
> If `wfmgen --type ofdm --wlan 54 -o ppdu.cf32` fails with
> `give --data FIELD or --data-from-file PATH`, your doppler is older than
> this page, and some of its commands and code won't run. To use them all,
> build `main` from source. Follow
> [Build from Source](../install/source.md), but leave `--branch` and the
> version out of its `git clone` command, because they select a release.
>
> In that older version, `--wlan N` doesn't supply the data, `--mac`
> defaults to `none`, and Python's `Wlan(mbps=N)` doesn't exist. Giving the
> settings yourself works in both:
>
> ```sh
> wfmgen --type ofdm --fs 20e6 --wlan 54 --mac fcs \
>        --data pn:768:15 --data-len 768 -o explicit.cf32
> ```

This renders one PPDU (a frame) in the 802.11a/g format:

```sh
wfmgen --type ofdm --wlan 54 -o ppdu.cf32
```

**The plots show what each knob does, not that the signal meets IEEE
802.11.** See [what has been checked](wlan.md).

This guide turns one knob at a time and shows what changes. In Python, most
options are keywords with the same name, so `--scrambler-init` is
`scrambler_init`. These are different:

- `--off` is `off_samples`.
- `data`, `mac_header` and `fill` take arrays of bits, not text.
- `--data-from-file` has no keyword. Read the file and pass its bits as
    `data`.

The code blocks run in order and come from the example
`wlan_presets_demo.py`, which also checks the results and draws every figure
([run it yourself](#reproduce-the-figures)). Start here:

```python
--8<-- "src/doppler/examples/wlan_presets_demo.py:render"
```

## Find your knob

| You want to change                  | Knob                                                | Default                                |
| ----------------------------------- | --------------------------------------------------- | -------------------------------------- |
| [the data rate](#rate)              | `--wlan N`, or `--constellation` with `--code-rate` | 36 Mb/s                                |
| [what the frame carries](#payload)  | `--data` or `--data-from-file`, with `--data-len`   | 96 octets of PN15                      |
| [the MAC header and FCS](#mac)      | `--mac`, `--mac-header`                             | `fcs`                                  |
| [the scrambler's start](#scrambler) | `--scrambler-init`                                  | `0`: drawn for each PPDU from `--seed` |
| [the spectrum's skirts](#window)    | `--window`                                          | 100 ns                                 |
| [the sample rate](#fs)              | `--fs`                                              | the bandwidth                          |
| [the channel width](#bandwidth)     | `--bandwidth`                                       | 20 MHz                                 |
| [the spacing of PPDUs](#gap)        | `--gap`                                             | 0: back to back                        |
| [noise](#snr)                       | `--snr`, `--snr-mode fs`, `--seed`                  | 100 dB: none                           |
| [where and how strong](#scene)      | `--freq`, `--level`                                 | 0 Hz, 0 dBFS                           |

Anything you leave out keeps its default. A combination that can't work is
[refused, with the reason](#refused). An `--fs` of exactly `1` or `1e6` counts
as left out, so it becomes the bandwidth.

## What a preset renders

![One 36 Mb/s PPDU in time, with its four fields marked](../assets/wlan_presets_frame.png)

The L-STF and L-LTF are training fields, the same in every PPDU. SIGNAL gives
the rate and the PSDU's length. Data carries the PSDU (the frame's octets) in
4 µs OFDM symbols. The preamble and SIGNAL always take 20 µs at 20 MHz. At a
20 MHz sample rate, that is 400 samples, then 80 for each Data symbol, then a
2-sample tail from the default window.

## Rate: `--wlan N` { #rate }

Use one of 6, 9, 12, 18, 24, 36, 48 or 54. `Wlan(mbps=N)` gives each one's
numbers:

```pycon
>>> for mbps in RATES:
...     w = Wlan(mbps=mbps)
...     print(f"{mbps:2d} Mb/s: {w.n_bpsc} bits a subcarrier, "
...           f"{w.n_dbps:3d} data bits a symbol")
 6 Mb/s: 1 bits a subcarrier,  24 data bits a symbol
 9 Mb/s: 1 bits a subcarrier,  36 data bits a symbol
12 Mb/s: 2 bits a subcarrier,  48 data bits a symbol
18 Mb/s: 2 bits a subcarrier,  72 data bits a symbol
24 Mb/s: 4 bits a subcarrier,  96 data bits a symbol
36 Mb/s: 4 bits a subcarrier, 144 data bits a symbol
48 Mb/s: 6 bits a subcarrier, 192 data bits a symbol
54 Mb/s: 6 bits a subcarrier, 216 data bits a symbol
```

```python
--8<-- "src/doppler/examples/wlan_presets_demo.py:rate"
```

![The BPSK, QPSK, 16-QAM and 64-QAM points the presets use](../assets/wlan_presets_constellations.png)

Two presets share each constellation. The faster of the two sends fewer
coding bits, so it has less protection against errors. A denser constellation
also needs a better SNR.

A faster preset takes less time, but the 20 µs preamble and SIGNAL never get
shorter. For a 100-octet PSDU at 54 Mb/s, they take longer than its 16 µs of
Data. At 1000 octets, Data takes most of the time at every rate:

```python
--8<-- "src/doppler/examples/wlan_presets_demo.py:airtime"
```

![Airtime of a 1000-octet PSDU for each preset](../assets/wlan_presets_airtime.png)

**The same rate, spelled out.** `--wlan 36` means
`--constellation qam16 --code-rate 3/4`. Give one form or the other, never
both, and always give the pair together. Both give the same samples:

```sh
wfmgen --type ofdm --wlan 36 -o preset.cf32
wfmgen --type ofdm --constellation qam16 --code-rate 3/4 -o pair.cf32
cmp preset.cf32 pair.cf32
```

## Payload: `--data` and `--data-len` { #payload }

`--data-len` is each frame's payload **in bits** (a whole number of octets).
The source is cut into frames of that length, and each becomes one PPDU.
If the data doesn't fill the last frame, it is refused unless you give
`--fill` to pad it. With
`--mac none`, the payload is the PSDU. Otherwise, the
[MAC option](#mac) adds to it. Either way, the PSDU is 1 to 4095 octets.

```sh
# a generated payload: 100 octets of PN15
wfmgen --type ofdm --wlan 54 --data pn:800:15 --data-len 800 -o pn.cf32
# your own octets, 4 a frame: one PPDU
printf 'abcd' > body.bin
wfmgen --type ofdm --wlan 54 --data-from-file body.bin --data-len 32 \
       -o file.cf32
```

In Python, `data` is an array of bits, with each octet's most significant bit
first. `octets()` above makes one. A longer PSDU doesn't make a smooth
difference to the airtime, because the Data field is padded to a whole number
of symbols:

![Airtime against PSDU length for three presets, rising in 4 µs steps](../assets/wlan_presets_payload.png)

The steps are wider at faster presets, because each symbol holds more bits.

## MAC header and FCS: `--mac` { #mac }

| `--mac`         | What you give                | What the PSDU holds                 |
| --------------- | ---------------------------- | ----------------------------------- |
| `none`          | the whole PSDU               | your octets                         |
| `fcs` (default) | everything before the FCS    | your octets and a 4-octet FCS       |
| `data`          | the body, and `--mac-header` | the header, your octets and the FCS |

```python
--8<-- "src/doppler/examples/wlan_presets_demo.py:mac"
```

![The PSDU's octets for each MAC option](../assets/wlan_presets_mac.png)

**If your octets already end with an FCS, use `--mac none`,** or a second one
is added. `--mac-header` takes 24 or 30 octets. The library sends them as
given and doesn't check the header's fields:

```sh
wfmgen --type ofdm --wlan 36 --mac data \
       --mac-header 0x08020000ffffffffffff0200000000010200000000020000 \
       --data pn:768:15 --data-len 768 -o header.cf32
```

## Scrambler: `--scrambler-init` { #scrambler }

The scrambler mixes the Data bits before they are coded. Its starting state
is 1 to 127. Changing the state changes the Data symbols, and so the
waveform's peaks, even when the payload stays the same:

```python
--8<-- "src/doppler/examples/wlan_presets_demo.py:scrambler"
```

![Peak over mean power for each of the 127 scrambler states](../assets/wlan_presets_scrambler.png)

This is one all-zero, 100-octet payload at 36 Mb/s, at 4 times the 20 MHz
rate. The peak is 7.2 to 10.5 dB above the mean, so **one frame doesn't tell
you how much headroom to leave**.

- **`0` (the default)** draws a new state for each PPDU from `--seed`. The
    same seed gives the same samples, and each PPDU gets its own draw.
- **1 to 127** uses that state for every PPDU. Use it to compare two signals
    bit for bit, or to reproduce a known frame.

The number is the register's contents, not the first seven bits it sends. If
a document gives those first seven bits, convert them:
[the design page](../design/wlan.md#9-standard-fixed-numbers-and-which-are-checked-against-the-text)
shows why 54 in one form is 93 in the other.

## Window: `--window` { #window }

Each OFDM symbol is cut off sharply at its ends, which spreads power outside
the channel. `--window` cross-fades neighboring symbols instead. It is
counted **in output samples**. Here, `M` is `fs / bandwidth`:

```python
--8<-- "src/doppler/examples/wlan_presets_demo.py:window"
```

The next helper reads the Data symbols and measures the spectrum. The
Blackman-Harris window in `spectrum()` is only for the *measurement*.
`--window` is part of the *signal*:

```python
--8<-- "src/doppler/examples/wlan_presets_demo.py:read"
```

![Left: the spectrum for three window lengths. Right: how much each window changes the symbol body](../assets/wlan_presets_window.png)

- **Left out:** 100 ns, or `2 M` samples. It stays 100 ns when you change
    `--fs`. Off 20 MHz, it is still `2 M` samples, so it is 200 ns at 10 MHz
    and 400 ns at 5 MHz.
- **`0`:** no cross-fade. The skirts are highest, but it is useful for
    comparing samples exactly.
- **Up to `16 M`:** lower skirts, and no change to the 64 `M` samples a
    receiver uses, *if* it takes the last 64 `M` of each symbol, as here. It
    does use up some of the guard interval, which is there to absorb echoes
    and timing error.
- **Above `16 M`:** the cross-fade reaches the data itself. The right-hand
    plot shows how fast the error grows. The limit is `80 M`, one whole
    symbol.

The spectrum uses 78.1 kHz bins, with a noise bandwidth of about 157 kHz. It
**isn't a transmit mask test**, which needs each mask's own limits and
measurement settings.

## Sample rate: `--fs` { #fs }

`--fs` is a whole multiple `M` of the bandwidth, from 1 to 128. Left out, it
is the bandwidth itself. The signal is made with a larger transform, not a
resampler. Without a window, every `M`-th sample is the original one, to
float rounding:

```python
--8<-- "src/doppler/examples/wlan_presets_demo.py:fs"
```

![The 160 MHz samples pass through the 20 MHz samples](../assets/wlan_presets_fs.png)

A higher `fs` shows peaks that fall between the 20 MHz samples, and leaves
room to see the skirts or to [add another channel](#scene). It doesn't change
the bit rate or the airtime. **Give `--gap` and `--window` in output samples**,
so multiply any count you set by `M` to keep the same time.

## Bandwidth: `--bandwidth` { #bandwidth }

`20e6`, `10e6` or `5e6`. The samples of each PPDU stay the same at the same
`M`, but they are played more slowly. Each step down halves the width and the
rate, and doubles the airtime:

```python
--8<-- "src/doppler/examples/wlan_presets_demo.py:bandwidth"
```

![Spectra of the same frame at 20, 10 and 5 MHz](../assets/wlan_presets_bandwidth.png)

All three use the same 156 kHz bins, with a noise bandwidth of about 313 kHz.
That blurs the edges of the 5 MHz signal most, relative to its width.

`--wlan` names a **20 MHz** rate, so it is refused at 10 and 5 MHz. Use the
pair instead. `qam16` and `3/4` carry 36, 18 or 9 Mb/s:

```sh
wfmgen --type ofdm --bandwidth 10e6 --constellation qam16 --code-rate 3/4 \
       -o ten.cf32
```

## Gaps and bursts: `--gap` { #gap }

`--gap N` adds `N` output samples after **each PPDU**. A source with three
frames gives three PPDUs and three gaps:

```python
--8<-- "src/doppler/examples/wlan_presets_demo.py:gap"
```

![Three PPDUs with noise in the gaps between them](../assets/wlan_presets_gap.png)

If the source has noise, the noise runs through the gaps, as it would in a
real channel. Without noise, the gaps are exactly zero. `--off` is different:
it adds its gap after the **whole segment**, each time the segment plays. It
also follows `--gap-noise`, and `--gap-noise off` makes it zero. The gaps from
`--gap` keep the source's noise.
[`--repeats`](wfmgen/scenes.md#burst-trains-repeats) sets how many times
the segment plays.

## Noise: `--snr` { #snr }

Left at 100 or more, there is no noise. Below that, it is the signal power
over the noise power **across the whole sampled band**. `--snr-mode auto` and
`fs` mean the same here. `--seed` picks the noise, so the same seed gives the
same samples:

```python
--8<-- "src/doppler/examples/wlan_presets_demo.py:snr"
```

![16-QAM points at 10, 20 and 30 dB SNR](../assets/wlan_presets_snr.png)

`data_points()` has no channel to correct here. A real receiver also has to
find the timing, the frequency and the channel, and it will do worse than
this.

**The SNR on each subcarrier is higher than `--snr`.** All of the signal is
on 52 of the 64 `M` subcarriers, but the noise is spread across all of them:

```text
SNR on a subcarrier = snr + 10 log10(64 M / 52)
```

That adds 0.9 dB at `M` = 1 and 6.9 dB at `M` = 4. The example checks both, at
all three SNRs, by comparing each noisy point with the same point without
noise. So **the same `--snr` is
an easier signal at a higher `fs`**. To keep the same noise on each
subcarrier, lower `--snr` by `10 log10(M)` dB.

`ebno` and `esno` are refused, because a PPDU has no single symbol rate for
them to use.

## Place it in a scene: `--freq` and `--level` { #scene }

`--freq` moves the carrier, and `--level` sets its power (0 dBFS is unit
power). In Python, add up several sources with `Segment.sum`. Choose an `fs`
wide enough for all of them:

```python
--8<-- "src/doppler/examples/wlan_presets_demo.py:channels"
```

![Two channels 30 MHz apart, the second 20 dB lower](../assets/wlan_presets_channels.png)

The spectrum uses 78.1 kHz bins. **Leave room for the skirts as well as the
channels.** At `fs = 80e6`, the first channel's skirt wraps around, making a
bump near +40 MHz. At 160 MHz there is no visible bump there. The skirt still
wraps, but only faintly, near the edges of the plot at about -88 dB.

Sources keep their own rates, payloads and windows. A segment has one `fs`,
which must be a whole multiple of every OFDM source's bandwidth. It also has
one noise floor. [Scenes](wfmgen/scenes.md) explains how the sources set it,
and how to play segments in order.

## What is refused { #refused }

A combination that can't work raises `ValueError` in Python. On the command
line it is an error, with a non-zero exit. The message says why:

```python
--8<-- "src/doppler/examples/wlan_presets_demo.py:refused"
```

| This is refused                                  | Use instead                                 |
| ------------------------------------------------ | ------------------------------------------- |
| `--wlan 7`                                       | one of the eight rates                      |
| `--wlan` with `--constellation` or `--code-rate` | one form or the other                       |
| `--constellation` or `--code-rate` alone         | both of them                                |
| `--wlan` at 10 or 5 MHz                          | the pair                                    |
| `--fs 30e6` at 20 MHz                            | a whole multiple, such as `40e6`            |
| `--window` above `80 M`                          | a shorter window                            |
| `--mac data` without `--mac-header`              | a 24- or 30-octet header                    |
| `--scrambler-init` above 127                     | 1 to 127, or 0                              |
| `--snr-mode esno` or `ebno`                      | `fs` or `auto`                              |
| data that doesn't fill its last frame            | `--fill`, or a `--data-len` that divides it |

## One PPDU without a scene: `Wlan`

To turn a PSDU into samples without a scene, call
[`Wlan`][doppler.wlan.Wlan] directly. It has fewer knobs and adds nothing to
your PSDU:

```python
psdu = np.arange(100, dtype=np.uint8)
one = Wlan(mbps=36, oversample=2).ppdu(psdu, 93)  # 93: the scrambler state
same = render(
    wlan=36, fs=40e6, mac="none", scrambler_init=93,
    data=octets(100), data_len=800,
)
assert np.allclose(one, same, atol=1e-5)
```

| Scene knob                    | `Wlan`                                                           |
| ----------------------------- | ---------------------------------------------------------------- |
| `wlan`, or the pair           | `mbps`, or `constellation` and `code_rate` (`"r34"` for 3/4)     |
| `fs / bandwidth`              | `oversample`                                                     |
| `window`                      | `window`                                                         |
| `data`, `mac`                 | the PSDU you pass to `ppdu()`; `mpdu()` adds a header and an FCS |
| `scrambler_init`              | the state you pass to `ppdu()`, 1 to 127 (there is no 0)         |
| gaps, noise, frequency, level | none: use a scene                                                |

## Keep or repeat a run

Write the scene with `--record`, then play it back with `--from-file`. The
record saves the rate, payload, MAC option, window, `fs`, SNR and seed. **An
option it doesn't list uses the default of the version playing it back.**
Here that includes `bandwidth`, `gap`, `level` and `scrambler_init`. The
record also saves `snr_mode` as `auto`, so that version decides what `auto`
means:

```sh
wfmgen --type ofdm --wlan 54 --seed 7 --record scene.json -o a.cf32
wfmgen --from-file scene.json -o b.cf32
cmp a.cf32 b.cf32
```

## What this guide doesn't show

The figures show what each knob does. They don't show that a signal meets
IEEE 802.11. The [802.11 guide](wlan.md) and the
[design page](../design/wlan.md) say what has been checked, and what hasn't.

## Reproduce the figures

**Your doppler must include `wlan_presets_demo`.** If the note at the top
applies to you, installing the current release won't add it. Build `main` as
that note says, including the `make pyext` step. Then, from the checkout's
root, use the checkout's own Python:

```sh
.venv/bin/python -m doppler.examples.wlan_presets_demo
```

If you installed a release that includes it, use:

```sh
pip install "doppler-dsp[examples]"   # matplotlib, once
python -m doppler.examples.wlan_presets_demo
```

Both check the results, then write all twelve figures to the current
directory. To update the copies on this page, run
`make gallery GALLERY_SCRIPTS=src/doppler/examples/wlan_presets_demo.py` from
a checkout.

## See also

- [802.11 non-HT OFDM](wlan.md): the stages, from the MAC to the samples
- [wfmgen's OFDM type](wfmgen/waveforms.md): the option reference
- [OFDM](ofdm.md): build your own layout
- [Power spectra](spectral-psd.md): the `PSD` used here
