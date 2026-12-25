---
description: "LTE and NR downlink carriers as layouts over the general OFDM modulator: the one object that builds them, the 3GPP sequences it uses, wfmgen's lte and nr presets, and each standard-fixed number with the clause it was read from"
---

# Cellular downlink: LTE and NR carriers as layouts

*A caller of [OFDM: a general modulator](ofdm.md), which owns the layout,
its struct and its proofs. The other caller is [wlan](wlan.md); this page
follows its shape and says where it differs.*

!!! note "Status"

    Built: the `cellular` module (`Downlink`, `Gold3gpp`) and wfmgen's
    `lte` and `nr` sources. Section 11 lists what is not, each with its
    issue. The request and the worked example behind it are
    [#3590](https://github.com/doppler-dsp/doppler/issues/3590).

An LTE or NR downlink carrier is an OFDM signal whose layout a 3GPP clause
fixes: which subcarriers are occupied, which resource elements carry
reference and synchronization signals, and how long each cyclic prefix is.
`Ofdm` renders such a layout with no change. This page is the object that
builds the layout from a standard's numbers, and the wfmgen presets that
reach it.

## Vocabulary

[ofdm](ofdm.md) defines subcarrier, class, run, fixed entry and layout. The
3GPP terms are used as the standards use them:

- **resource block**, RB: 12 consecutive subcarriers. `n_rb` is the count a
    carrier occupies, N_RB^DL in TS 36.211.
- **resource element**, RE: one subcarrier in one OFDM symbol.
- **radio frame**: 10 ms, ten subframes of 1 ms. At 15 kHz a subframe is 14
    OFDM symbols (normal cyclic prefix), so a radio frame is 140.
- **cell id**: N_ID^cell, which selects the reference signal's sequence and
    its frequency shift, and the synchronization signal's root.
- **stand-in**: a channel this object does not model, carried as QPSK
    on the resource elements the standard gives it, so the grid is as loaded
    as a real carrier's.

## 1. Who calls it

| caller                                            | calls                                                | wants                                                                                  |
| ------------------------------------------------- | ---------------------------------------------------- | -------------------------------------------------------------------------------------- |
| a test or a scene that needs an LTE or NR carrier | `wfmgen --type ofdm --standard lte --bandwidth 10e6` | a loaded carrier at a known level, for a receiver, a spectrum, a coexistence study     |
| the same, aggregated                              | several sources with `freq`, summed                  | carriers on one capture; on one 15 kHz raster when their spacing must hold (section 6) |
| Python                                            | `doppler.cellular.Downlink(standard="nr", n_rb=106)` | a radio frame's samples, or its constellation points in layout order                   |
| C                                                 | `dp_cellular_create`, `dp_cellular_frame`            | the same with no Python in the process                                                 |

## 2. Design goals

1. **The modulator is unchanged.** The object builds a layout onto an
    `Ofdm`, as `dp_wlan_layout` does; nothing standard-shaped enters
    `ofdm_core`.
1. **The standard's numbers are tables and arguments.** Positions, roots,
    prefix lengths and RB counts come from section 8's rows, each with its
    clause. LTE and NR are two values of one argument, not two objects.
    Where the standards differ in shape rather than in number, the
    difference is code, one function per standard, and section 3 lists
    each one.
1. **The least input works.** `standard="lte"` alone renders a 20 MHz
    carrier at 30.72 MHz. Every knob in section 5 stays, behind that.
1. **What is not modeled is said, and still occupies its resource
    elements** (a stand-in), so the load and the spectrum are a real
    carrier's.

## 3. The layers

```text
PRESETS    wfmgen ofdm source, standard = lte | nr
             └── bandwidth -> n_rb (section 8 tables), fs -> n_fft
OBJECT     cellular: Downlink(standard, n_rb, cell_id, ...)
             ├── layout onto an Ofdm   (classes, fixed entries, runs)
             └── bits -> points        (38.211 5.1's mapper, in layout order)
SEQUENCES  zadoff_chu (wfm)            LTE PSS
           Gold3gpp (a view of Gold)   c(n): LTE CRS, NR DM-RS
           PN                          NR PSS m-sequence
PRIMITIVE  ofdm
```

**`Downlink` is stateless**, as `Wlan` is: a pure function of its
configuration and the bits. It takes one line in
`scripts/.serializable-stateless`. The renderer that plays it continuously
does hold state (section 6).

**Why one object and not `Lte` and `Nr`.** Both standards build the same
thing, a layout of one class and 140 runs onto an `Ofdm`, from the same
arguments. A composite earns its place by owning a coding chain, and
`Downlink` codes nothing. What differs
between the standards divides into numbers, which are table rows, and
shapes, which are code:

| difference                         | LTE                                                   | NR                                                     | kind                            |
| ---------------------------------- | ----------------------------------------------------- | ------------------------------------------------------ | ------------------------------- |
| RB range, bandwidth to `n_rb`      | 6..110, 36.101                                        | 20..270, 38.101-1; its 15 at 3 MHz refused (section 5) | table row                       |
| cell id range                      | 0..503                                                | 0..1007                                                | table row                       |
| control symbols, default and range | 2; 1..3, 2..4 at `n_rb` ≤ 10 (36.211 Table 6.7-1)     | 1; 1..3 (38.211 7.3.2.2)                               | table row                       |
| DC subcarrier                      | not occupied                                          | occupied                                               | table row, a flag               |
| prefix schedule at 15 kHz          | 160 on symbols 0 and 7 of a subframe, 144 elsewhere   | the same                                               | one schedule serves both        |
| reference signal                   | CRS: 2 symbols a slot, `k = 6m + shift`, its `c_init` | DM-RS: 1 symbol a slot, `k = 4n + 2k'`, its `c_init`   | code: a placement function each |
| primary sync                       | Zadoff-Chu, two segments around DC                    | m-sequence of 127                                      | code: a generator each          |
| sync placement                     | PSS alone, subframes 0 and 5                          | an SS/PBCH block, 4 symbols by 240                     | code: a placement function each |

Slots are 7 symbols in LTE and 14 in NR at 15 kHz. The layout counts
symbols in the radio frame (0..139), so the slot length enters only the
two reference-signal functions, as their `l` and `n_s`.

## 4. The layout

One class, `n_fft` = `fs / 15 kHz`, `n_phase` = 140 (a radio frame), and 140
runs of one OFDM symbol each, so every symbol has its own prefix. The scale
is `1 / sqrt(occupied subcarriers)`: unit power over the occupied band.

|                               | LTE (TS 36.211)                                                                                                                                             | NR (TS 38.211)                                                                                                                                                                                                           |
| ----------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| occupied subcarriers          | `12 n_rb` around DC, **DC not occupied** (6.12)                                                                                                             | `12 n_rb`, **DC occupied** (5.3.1)                                                                                                                                                                                       |
| cyclic prefix, `n_fft` = 2048 | 160 on symbol 0 of each slot, 144 on 1..6 (Table 6.12-1)                                                                                                    | 160 on symbols 0 and 7 of a subframe, 144 elsewhere (5.3.1)                                                                                                                                                              |
| reference signal              | CRS port 0: `k = 6m + (v + v_shift) mod 6`, symbols 0 and 4 of each slot, v = 0 / 3, v_shift = cell id mod 6; value `r(m')`, `m' = m + 110 - n_rb` (6.10.1) | DM-RS type 1, one port, CDM group 0: `k = 4n + 2k'`, symbol `l0 = 2` of each slot and no other (mapping type A, `dmrs-TypeA-Position = pos2`, `dmrs-AdditionalPosition = pos0`; 7.4.1.1.2); value `r(2n + k')` (7.4.1.1) |
| its sequence                  | `c(n)` with `c_init = 2^10 (7(n_s + 1) + l + 1)(2 N_ID + 1) + 2 N_ID + 1`                                                                                   | `c(n)` with `c_init = (2^17 (14 n_s + l + 1)(2 N_ID + 1) + 2 N_ID) mod 2^31`                                                                                                                                             |
| primary sync                  | Zadoff-Chu length 63 less index 31, root 25 / 29 / 34 for cell id mod 3; symbol 6 of subframes 0 and 5; 5 zero REs each side (6.11.1)                       | m-sequence of 127, shift `43 (cell id mod 3)`; symbol 0 of the SS/PBCH block, subcarriers 56..182 of its 240 (7.4.2.2, Table 7.4.3.1-1)                                                                                  |
| SS/PBCH block                 | none                                                                                                                                                        | one per radio frame, at symbol 2 of slot 0 (Case A's first candidate, 38.213 4.1), centered; how many and how often is a choice (below)                                                                                  |
| stand-ins                     | control region (`control_symbols`, default 2, symbols 0.. of each subframe), SSS, PBCH (subframe 0, slot 1, symbols 0..3, 72 subcarriers)                   | CORESET (`control_symbols`, default 1), SSS, PBCH, with the block's zero REs                                                                                                                                             |
| everything else               | PDSCH: payload at `constellation`                                                                                                                           | PDSCH: payload at `constellation`, including DM-RS symbols' odd subcarriers                                                                                                                                              |

Later entries take precedence: a pilot overwrites a stand-in, the sync block
overwrites both. **Payload consumption order is the modulator's:** symbol by
symbol, ascending subcarrier, fixed entries skipped. Stand-in REs take
payload bits too, two a resource element, so there is one data path and a
receiver that knows the layout can recover every bit.

**Deviations from the standards, declared.** NR DM-RS is indexed from the
carrier's lowest subcarrier, not from common resource block 0, and the SS
block is centered rather than placed by its subcarrier offset. NR uses
`N_ID = cell id` (no higher-layer scrambling id). LTE's PBCH and SSS and
NR's SSS and PBCH are stand-ins. Each is
[#3613](https://github.com/doppler-dsp/doppler/issues/3613).

**Choices the standard leaves to higher layers, declared.** NR sets these
by RRC parameters (TS 38.331), and this object fixes them:
`dmrs-TypeA-Position = pos2` and `dmrs-AdditionalPosition = pos0`, so one
DM-RS symbol a slot at `l0 = 2`; and one SS/PBCH block a radio frame, the
first Case A candidate, where `ssb-PositionsInBurst` and
`ssb-periodicityServingCell` choose how many candidates carry a block and
how often the burst repeats. Making any of them an argument is
[#3613](https://github.com/doppler-dsp/doppler/issues/3613).

**Sample rate.** `n_fft` must be a multiple of 128, so that 144 and 160
scale to whole samples (`144 n_fft / 2048 = 9 n_fft / 128`), and at least
the occupied count. The default is the smallest power of two that holds the
occupied subcarriers: 128 for 6 RB, 2048 (30.72 MHz) for 100 or 106 RB. At
75 RB that is 1024, not the 1536 a 23.04 MHz front end uses; 1536 is
accepted when given.

## 5. The object

Module `doppler.cellular`; its C header is the module's `cellular_core.h`.

```text
Downlink(standard="lte", n_rb=0, cell_id=0, constellation="qam64",
         n_fft=0, control_symbols=0, window=0)
```

| argument          | meaning                                   | refused                                                                                |
| ----------------- | ----------------------------------------- | -------------------------------------------------------------------------------------- |
| `standard`        | `lte` or `nr`                             | anything else                                                                          |
| `n_rb`            | 0 is the 20 MHz carrier (LTE 100, NR 106) | LTE outside 6..110 (36.211 6.2.1); NR outside 20..270: the SS/PBCH block is 20 RB      |
| `cell_id`         | N_ID^cell                                 | LTE above 503, NR above 1007                                                           |
| `constellation`   | `qpsk`, `qam16`, `qam64`, `qam256`        | others                                                                                 |
| `n_fft`           | 0 derives section 4's default             | not a multiple of 128, or short of the occupied span (LTE `12 n_rb + 2`, NR `12 n_rb`) |
| `control_symbols` | 0 is the standard's default (LTE 2, NR 1) | outside the row's range: LTE 1..3, or 2..4 at `n_rb` ≤ 10; NR 1..3                     |
| `window`          | samples, as `Ofdm`'s                      | above the shortest prefix                                                              |

| member                             | C                    | returns                                                                           |
| ---------------------------------- | -------------------- | --------------------------------------------------------------------------------- |
| `data_bits`                        | the state's field    | payload bits a radio frame takes                                                  |
| `frame_len`                        | the state's field    | samples in a radio frame, `fs * 10 ms`                                            |
| `fs`                               | the state's field    | `n_fft * 15 kHz`                                                                  |
| `n_points`                         | the state's field    | points a radio frame takes                                                        |
| `n_rb`, `n_fft`, `control_symbols` | the state's fields   | the arguments, their defaults resolved                                            |
| `points(bits)`                     | `dp_cellular_points` | the points `Ofdm` takes, in layout order: payload and stand-ins, no fixed entries |
| `frame(bits)`                      | `dp_cellular_frame`  | the radio frame's samples; the window's tail past the frame is dropped            |

The layout lives on the state's own `Ofdm`. No C function builds it onto a
caller's.

The payload's constellations come from 38.211 5.1's mapper, written in the
core, because `dp_qam_map`'s labels are not 3GPP's. The rows the C test pins
are worked by hand from 5.1's equations. Reading them against 36.211's
printed tables is [#3615](https://github.com/doppler-dsp/doppler/issues/3615).
Each stand-in (the control region, PBCH and SSS) takes 2 bits as QPSK, so it
carries payload at unit power. LTE reserves one subcarrier class as zeros:
every subcarrier with `i mod 3 = v_shift mod 3`, on each subframe's first
control symbol and on PBCH's symbols 0 and 1 of slot 1. That class is every
CRS position at `v = 0` and `v = 3`, so it holds ports 0 to 3's elements
(port 0's carry its pilot), as a one-port carrier with a four-port PBCH
would. NR reserves the 17 guard elements in the block's third
symbol.

**The 3GPP pseudo-random sequence** `c(n)` (36.211 7.2, 38.211 5.2.1,
printed identically) is a `Gold` of two length-31 registers with the first
1600 outputs discarded. It is a view, `Gold3gpp(c_init)`, whose constructor
`dp_cellular_gold_create` lives in this module's core (jm's `create_core`),
so `gold_core.h` names no standard. The view's seeds are the registers after
the 1600 steps, so `reset()` returns to `c(0)`. The QPSK reference sequence
`r(m)` over it is `dp_cellular_rs_sequence`, shared by CRS and DM-RS, and
C only. `Gold3gpp` lives in this module rather than `gold`'s because jm's
`create_core` names an object of the view's module that links the parent,
and `Downlink` is that object.

## 6. wfmgen's presets

The `ofdm` source has `standard` (`auto`, `lte`, `nr`; `auto` is 802.11),
`cell_id` and `control_symbols`, and `constellation` has `qam256`, after
`auto`. `auto` is 0, the first value of `standard`, so a C source that
skips the defaults is an 802.11 source. `bandwidth` selects `n_rb` from
section 8's tables (`dp_cellular_n_rb_for_bandwidth`), so the standard's
numbers arrive as a table: a bandwidth the table lacks is refused, and
NR's 3 MHz with it. `fs` gives `n_fft = fs / 15 kHz`, whole or refused;
unset, it is the default `n_fft` (`dp_cellular_n_fft_default`, which
`dp_cellular_create` calls) times 15 kHz. An unset `window` is none
(section 9), and an unset `control_symbols` is the standard's
(`dp_cellular_control_symbols_default`): a Synth reads, and a record
holds, the resolved values. The 802.11 letters other than a/g/p/j and a
layout of the caller's own are not values of `standard`; [#3175](https://github.com/doppler-dsp/doppler/issues/3175) tracks
them.

**A downlink is continuous**, where a PPDU is a burst. One frame of the
data source is one radio frame: `data_len` defaults to `data_bits`, and
another value is refused. With no data source the frame is the PN15
m-sequence, spelled as one period with that period as the fill, so a
record of the source stays inside a Field's bound at any carrier.

**The renderer stays pure; the synth owns the tail.** A window's tail
crosses into the next radio frame. The renderer writes the frame and its
tail
(`dp_cellular_frame_tail`), and the synth, told the tail's length by
`dp_wfm_synth_attach_frames_overlap`, adds it onto the next frame and carries
it in its own blob. So `dp_wfm_synth_frame_fn`'s contract is unchanged: a
pure function of configuration, bits and index, whose triplet carries
configuration only, compared byte for byte and never set. The renderer's
keys are the Downlink's resolved arguments, every one, since two cells
share a bit count and a frame length; the overlap is the synth's key.
`test_wfm_ofdm_bridge.c` pins the seam (the generator's samples are the
Downlink's frames summed at it, bit for bit), a resume just past and just
before a seam, and a blob from another cell refused.

Refused beside `lte` or `nr`: `wlan`, `code_rate`, `scrambler_init`, `mac`,
`mac_header`, `gap`, `bpsk`, and every field section 5 of [wlan](wlan.md)
refuses for `ofdm`; a `code_rate` or `mac` of 0 (a zeroed C source's 1/2
and none) reads as not given. Set on a live source, `standard` moving to
`lte` or `nr` returns `code_rate` to auto (`dp_wfm_source_set_standard`).
`cell_id` and `control_symbols` are refused on any other source. The
data's end, or a source or renderer detached at a frame boundary, drops
the spent frame's tail, which is never played.

**Aggregation** is `freq` per source and a sum with `fs` on it. Carriers
whose subcarriers must stay orthogonal sit on one 15 kHz raster: the
measured cost of half a subcarrier off it was -92 dB to -40 dB worst-user
EVM (#3590). Every lte and nr carrier is 15 kHz, so the raster is that
constant; a source that reads back its `subcarrier_spacing` is
[#3630](https://github.com/doppler-dsp/doppler/issues/3630). A single
carrier has no raster, so nothing refuses an offset.

## 7. How it is proven

C first, each pin with its control, before the Python face
([Object Validation](../dev/contributing/validation.md)). In
`test_cellular_core.c` unless named:

- `test_gold3gpp`: `Gold3gpp` equal to a reference of the recurrence bit
    for bit, at #3590's four `c_init`; control: the reference at Nc = 1599
    differs.
- `test_rs_sequence`: `r(m)` over `c(n)`.
- `test_mapper`: 38.211 5.1's rows, worked by hand from its equations.
- `test_counts`: fixed-entry and stand-in counts over a radio frame,
    derived from section 4's table, at LTE 6, 25 and 100 RB.
- `test_frame`: one cell a standard (LTE cell 7 at 6 RB, `v_shift` 1;
    NR cell 500 at 24 RB), each symbol transformed back at the prefix
    schedule's offsets. Every pilot, sync and payload element equals its
    clause's value or its point, the band edges and LTE's DC are empty and
    NR's DC carries payload; control: other bits move the payload and not
    the pilots.
- `test_frame_tail`: two frames back to back, the tail added at the seam,
    equal to one `Ofdm` over both; control: without the tail it misses.
- `test_the_bandwidth_tables`: every row of both bandwidth tables, and
    off-table bandwidths refused.
- `test_the_control_region_follows_table_6_7_1`: both sides of
    `n_rb` = 10.
- LTE PSS against 36.211's two-segment form: `test_wfm_core.c`.
- The wfmgen sources: `test_wfm_ofdm_bridge.c` and
    `test_ofdm_cellular.py` (section 6).

The characterization (spectrum, PAPR, EVM) is
[#3615](https://github.com/doppler-dsp/doppler/issues/3615).

## 8. Standard-fixed numbers, and where each was read

The editions are TS 36.211 V19.3.0, TS 36.101 V20.1.0, TS 38.211 V19.5.0,
TS 38.101-1 V20.1.0 and TS 38.213 Release 19. No test vector is used.
#3590's reporter read every row from the archive's Word files, the
equations from their rendered previews. **In `~/refs`** says what a local
check can confirm. The text extraction there carries prose and plain
tables, but not the embedded equations, and 38.213 is not there at all. A
row marked anything other than "text" rests on #3590's reading.
A pin in section 7 holds the code to this page's reading, not to the
printed standard; checking a reading against the printed standard is
[#3615](https://github.com/doppler-dsp/doppler/issues/3615).

| number                                                                                                      | clause                                             | in `~/refs`                                                          |
| ----------------------------------------------------------------------------------------------------------- | -------------------------------------------------- | -------------------------------------------------------------------- |
| `c(n)`: Nc = 1600, both recurrences, `x1` init, `c_init = sum x2(i) 2^i`                                    | 36.211 7.2; 38.211 5.2.1                           | Nc in 38.211's text; recurrences: equation; not in the text          |
| CRS `r(m)`, `c_init`, mapping, `v`, `v_shift`, `m'`                                                         | 36.211 6.10.1.1-2                                  | equation; not in the text                                            |
| N_RB^min,DL = 6, N_RB^max,DL = 110                                                                          | 36.211 6.2.1                                       | equation; not in the text                                            |
| LTE PSS roots 25/29/34, two segments, position, reserved REs                                                | 36.211 6.11.1                                      | roots: text (Table 6.11.1.1-1); the rest: equation; not in the text  |
| LTE PBCH position                                                                                           | 36.211 6.6.4                                       | equation; not in the text                                            |
| LTE DC not occupied                                                                                         | 36.211 6.12                                        | equation; not in the text                                            |
| N_ID^cell 0..503 (LTE), 0..1007 (NR)                                                                        | 36.211 6.11; 38.211 7.4.2.1                        | text                                                                 |
| LTE SSS: symbol 5 of slots 0 and 10, the central 62, 5 reserved a side                                      | 36.211 6.11.2.2                                    | the mapping: equation; not in the text                               |
| 15 kHz; 14 symbols a 1 ms subframe, 140 a radio frame                                                       | 36.211 Table 6.2.3-1; 38.211 Tables 4.2-1, 4.3.2-1 | table titles: text; cells: not checked                               |
| LTE CP 160/144 at 2048                                                                                      | 36.211 Table 6.12-1                                | table cells are embedded; not in the text                            |
| LTE N_RB 6/15/25/50/75/100 at 1.4/3/5/10/15/20 MHz                                                          | 36.101 Table 5.6-1                                 | text                                                                 |
| DM-RS `c_init`, type 1 mapping                                                                              | 38.211 7.4.1.1                                     | equation; not in the text                                            |
| NR PSS m-sequence and shift                                                                                 | 38.211 7.4.2.2.1                                   | equation; not in the text                                            |
| SS/PBCH block layout                                                                                        | 38.211 Table 7.4.3.1-1                             | 4 symbols: text; the table's cells: equation; not in the text        |
| SSB Case A first symbols 2, 8                                                                               | 38.213 4.1                                         | **not in `~/refs`**                                                  |
| NR DC occupied                                                                                              | 38.211 5.3.1                                       | equation; not in the text                                            |
| N_u = 2048 kappa 2^-mu; N_CP = 144 kappa 2^-mu + 16 kappa at l = 0 or 7 2^mu, else 144 kappa 2^-mu (normal) | 38.211 5.3.1                                       | equation; not in the text                                            |
| NR N_RB at 15 kHz: 15/25/35/52/79/106/133/160/188/216/242/270 at 3/5/7/10/15/20/25/30/35/40/45/50 MHz       | 38.101-1 Table 5.3.2-1                             | text                                                                 |
| LTE control region 1..3 above 10 RB, 2..4 at 10 or fewer                                                    | 36.211 Table 6.7-1                                 | values: text; the column conditions: equation, read from the `.docx` |
| NR CORESET 1..3 symbols                                                                                     | 38.211 7.3.2.2                                     | text                                                                 |
| Control region defaults (LTE 2, NR 1)                                                                       | a choice, not the standard's                       | n/a                                                                  |

## 9. Unknowns

1. **The EVM floor of a frequency-shifted carrier** depends on the shift,
    -76 dB to -105 dB in #3590's probe:
    [#3616](https://github.com/doppler-dsp/doppler/issues/3616).
1. **A default window.** No 3GPP clause sets one; the default is none until
    the characterization shows what a window buys.
1. **PAPR per constellation** after the window, and the headroom a scene
    needs.
1. **NR `n_rb` past 20..270.** 38.211 4.4.2 defers the carrier's size to
    `carrierBandwidth` (TS 38.331), which has not been read. Until it is,
    the top is the 15 kHz row of 38.101-1 Table 5.3.2-1, and the bottom is
    the 20 RB the SS/PBCH block occupies (the RF table's 15 RB at 3 MHz
    cannot hold one at 15 kHz).

## 10. Decisions

### Decided

1. **One module, `cellular`, one object, `Downlink`**, with the standard an
    argument (owner, #3590).
1. **One constellation loads every RB** (owner, #3590);
    per-user allocation is [#3612](https://github.com/doppler-dsp/doppler/issues/3612).
1. **The presets build onto `Ofdm` directly**, as `--wlan N` does; the
    `LayoutDesc` face stays #3175's.
1. **15 kHz, normal prefix, downlink, no coding.** NR at 30 and 60 kHz is
    [#3614](https://github.com/doppler-dsp/doppler/issues/3614).

### Open

None beyond section 9's unknowns.

## 11. What is not built

- An example rebuilt from #3590's reproducer, and the gallery decision:
    [#3590](https://github.com/doppler-dsp/doppler/issues/3590)'s
    remaining row.
- Explore and Certify for `Downlink`: the layouts' spectrum, PAPR and EVM
    characterization, and certification against the printed tables and
    conformance tools, are
    [#3615](https://github.com/doppler-dsp/doppler/issues/3615)
    (`scripts/.spine-gaps`).
- `Gold3gpp` certified against a published vector (it is pinned against
    a reference of the same reading), and `zadoff_chu`'s explore, certify
    and benches: [#3635](https://github.com/doppler-dsp/doppler/issues/3635).
    `make spine-check` builds no card for either, so neither is a
    `scripts/.spine-gaps` line; each commit that leaves one out says so.
- No example runs wfmgen's `lte` or `nr` source; that is #3590's
    remaining row, above.
- One home for each constant and default, and the module's surface
    tidied: [#3636](https://github.com/doppler-dsp/doppler/issues/3636).

## Related

- [ofdm](ofdm.md): the modulator, the layout and its proofs
- [wlan](wlan.md): the other caller, and wfmgen's `ofdm` type
- [State Serialization](state-serialization.md): the renderer's blob
