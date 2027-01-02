---
description: "Which objects are certified, their limit and finding counts, and a link straight to each object's evidence"
---

# Validation log

Which objects are certified, and what their certification currently says.

[Object Validation](validation.md) is the process page — the order of work,
the sabotage rule, the report's five sections, the two gates. This page is
its running record: one row per object that has been through it, with a link
straight to that object's evidence.

## How to read a row

Each row is derived from the object's own `results.md`, which is generated
from the C implementation through its own binding — nothing here is
transcribed by hand.

| column       | means                                                                            |
| ------------ | -------------------------------------------------------------------------------- |
| `limits`     | how many of the certified envelope's claims hold, out of the total               |
| `findings`   | every judgement the review phase recorded, of any verdict                        |
| `still open` | of those, the ones with verdict `GAP` or `CONFIRMED`, named so you can find them |

**A `findings` count is not a defect count**, and a high one is not a bad
sign — `BY DESIGN` and `FIXED` are the common verdicts, so an object that was
looked at hard has more of them.

**Nor does an open finding mean the object failed.** Every object in the
table below holds all of its limits *while* carrying open findings, and the
two say different things: a limit is a claim a caller may rely on, and a
failing one is a regression; an open finding is a gap in what has been
established, or a defect that is understood and documented but not yet
fixed. Certification means the envelope is measured and holds — not that
nothing is left to do. Only `limits` is bolded when it is short of its
total, because that is the cell that would mean something is broken.

## What the numbers are worth

The chain from code to table is gated at every link:

1. `make validate` regenerates each `results.md` by measuring the C;
1. `make validate-check` fails if a committed report is stale — so a report
    cannot drift from the code it describes;
1. this page's table is generated from those reports by
    `scripts/gen_validation_log.py`, and `make docs-drift-check` fails if it
    is stale — so the table cannot drift from the reports.

What that chain does **not** prove is that a limit is the right limit, or
that it would fail if the behaviour regressed. Only the sabotage step in
[Object Validation](validation.md) establishes that, and no amount of
regeneration substitutes for it — a report that regenerates faithfully from
a vacuous assertion is faithfully vacuous.

Rows are sorted by module, then by object, so the table reads as a map of
the library rather than as a history — arrival order is what the git log
is for. Discovery is two globs:
`src/doppler/*/tests/validation/*/results.md` for an object certified beside
its module, and `src/doppler/tests/validation/*/results.md` for a component
with no Python face (see
[certifying a component with no binding](validation.md#certifying-a-component-with-no-binding)). Together they
cover the folders `make validate` finds, so a newly certified object is
listed the moment its folder exists. There is no list here to update.

## Certified objects

<!-- validation-log:start -->

**54 objects certified** — 38 of the 95 `objects/*.toml` jm fragments, plus 16 with no object manifest at all (`buffer`, `ccsds_tm`, `console`, `conv`, `detection`, `dp_live`, `dp_parallel`, `ema`, `framer`, `mpsk`, `resamp`, `rs`, `wfm_compose`, `wfm_frame`, `wfm_plan`, `wfmgen`): a function primitive, or a core declared another way. Not every fragment is a DSP object with an envelope worth certifying, so read the denominator as a ceiling rather than a target — and note the two counts are different populations, not a percentage.

| object                                                                                                                                                      | module        | limits | findings | still open                 |
| ----------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------- | ------ | -------- | -------------------------- |
| [BurstCapture](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/acquire/tests/validation/burst_capture/results.md)                              | `acquire`     | 27/27  | 7        | 1 — F6                     |
| [AGC](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/agc/tests/validation/agc/results.md)                                                     | `agc`         | 18/18  | 6        | 2 — F4, F6                 |
| [ber_meter](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/ber/tests/validation/ber_meter/results.md)                                         | `ber`         | 77/77  | 4        | none                       |
| [The ring buffer](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/buffer/tests/validation/buffer/results.md)                                   | `buffer`      | 34/34  | 8        | 1 — F8                     |
| [Bch](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/coding/tests/validation/bch_codec/results.md)                                            | `coding`      | 25/25  | 2        | none                       |
| [Interleaver](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/coding/tests/validation/interleaver/results.md)                                  | `coding`      | 20/20  | 8        | 2 — F7, F8                 |
| [The correlator](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/correlation/tests/validation/correlator/results.md)                           | `correlation` | 86/86  | 25       | 3 — F14, F15, F16          |
| [detection](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/detection/tests/validation/detection/results.md)                                   | `detection`   | 38/38  | 7        | 2 — F5, F7                 |
| [lock_combine](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/detection/tests/validation/lock_combine/results.md)                             | `detection`   | 23/23  | 3        | none                       |
| [LockDet](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/detection/tests/validation/lockdet/results.md)                                       | `detection`   | 24/24  | 6        | none                       |
| [syncword](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/detection/tests/validation/syncword/results.md)                                     | `detection`   | 28/28  | 3        | none                       |
| [dp_dft_matrix](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/dft/tests/validation/dft_matrix/results.md)                                    | `dft`         | 15/15  | 5        | none                       |
| [AsyncDsssPool](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/dsss/tests/validation/async_dsss_pool/results.md)                              | `dsss`        | 35/35  | 10       | 5 — F2, F4, F5, F6, F7     |
| [AsyncDsssReceiver](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/dsss/tests/validation/async_dsss_receiver/results.md)                      | `dsss`        | 76/76  | 6        | 2 — F2, F3                 |
| [BurstDemod](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/dsss/tests/validation/burst_demod/results.md)                                     | `dsss`        | 15/15  | 5        | none                       |
| [BurstDespreader](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/dsss/tests/validation/burst_despreader/results.md)                           | `dsss`        | 15/15  | 5        | none                       |
| [DsssBurstReceiver](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/dsss/tests/validation/dsss_burst_receiver/results.md)                      | `dsss`        | 31/31  | 10       | none                       |
| [PolynomialPhaseEstimator](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/estimation/tests/validation/ppe/results.md)                         | `estimation`  | 31/31  | 5        | none                       |
| [SymbolTimingEstimator](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/estimation/tests/validation/timing_est/results.md)                     | `estimation`  | 23/23  | 6        | 2 — F5, F6                 |
| [M-PSK constellation](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/mpsk/tests/validation/mpsk/results.md)                                   | `mpsk`        | 24/24  | 5        | 1 — F3                     |
| [Ofdm](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/ofdm/tests/validation/ofdm/results.md)                                                  | `ofdm`        | 3/3    | 4        | none                       |
| [resamp](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/resample/tests/validation/resamp/results.md)                                          | `resample`    | 28/28  | 9        | none                       |
| [LO](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/source/tests/validation/lo/results.md)                                                    | `source`      | 29/29  | 9        | none                       |
| [NCO](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/source/tests/validation/nco/results.md)                                                  | `source`      | 18/18  | 9        | none                       |
| [PSD](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/spectral/tests/validation/psd/results.md)                                                | `spectral`    | 30/30  | 16       | 3 — F11, F12, F14          |
| [The Spectrogram](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/spectral/tests/validation/spectrogram/results.md)                            | `spectral`    | 36/36  | 12       | none                       |
| [Telemetry](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/telemetry/tests/validation/dp_tlm/results.md)                                      | `telemetry`   | 89/89  | 3        | none                       |
| [Telemetry capture](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/telemetry/tests/validation/dp_tlm_capture/results.md)                      | `telemetry`   | 22/22  | 1        | none                       |
| [CarrierNda](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/track/tests/validation/carrier_nda/results.md)                                    | `track`       | 59/59  | 14       | 6 — F4, F5, F6, F7, F8, F9 |
| [Dll: its lock interval, its code wraps and its signal](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/track/tests/validation/dll/results.md) | `track`       | 8/8    | 2        | none                       |
| [LoopFilter](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/track/tests/validation/loop_filter/results.md)                                    | `track`       | 26/26  | 10       | 1 — F6                     |
| [MpskReceiver](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/track/tests/validation/mpsk_receiver/results.md)                                | `track`       | 80/80  | 8        | 2 — F5, F6                 |
| [RateSync](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/track/tests/validation/ratesync/results.md)                                         | `track`       | 42/42  | 19       | 2 — F7, F17                |
| [StateFilter](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/track/tests/validation/state_filter/results.md)                                  | `track`       | 32/32  | 8        | 1 — F7                     |
| [KalmanStateFilter](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/track/tests/validation/state_filter_kalman/results.md)                     | `track`       | 23/23  | 6        | 1 — F5                     |
| [EMA](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/util/tests/validation/ema/results.md)                                                    | `util`        | 15/15  | 6        | none                       |
| [frame_reader](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/wfm/tests/validation/frame_reader/results.md)                                   | `wfm`         | 44/44  | 1        | none                       |
| [Gold](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/wfm/tests/validation/gold/results.md)                                                   | `wfm`         | 17/17  | 4        | 1 — F4                     |
| [PN](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/wfm/tests/validation/pn/results.md)                                                       | `wfm`         | 16/16  | 4        | none                       |
| [Composer](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/wfm/tests/validation/wfm_compose/results.md)                                        | `wfm`         | 15/15  | 4        | none                       |
| [Frame](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/wfm/tests/validation/wfm_frame/results.md)                                             | `wfm`         | 33/33  | 4        | 1 — F2                     |
| [Plan](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/wfm/tests/validation/wfm_plan/results.md)                                               | `wfm`         | 18/18  | 4        | 2 — F1, F2                 |
| [Reader](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/wfm/tests/validation/wfm_reader/results.md)                                           | `wfm`         | 23/23  | 4        | 2 — F2, F3                 |
| [Synth](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/wfm/tests/validation/wfm_synth/results.md)                                             | `wfm`         | 22/22  | 10       | 2 — F5, F9                 |
| [Writer](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/wfm/tests/validation/wfm_writer/results.md)                                           | `wfm`         | 16/16  | 5        | none                       |
| [Wlan](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/wlan/tests/validation/wlan/results.md)                                                  | `wlan`        | 8/8    | 7        | 1 — F7                     |
| [ccsds_tm](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/tests/validation/ccsds_tm/results.md)                                               | `— (C only)`  | 12/12  | 5        | 1 — F2                     |
| [The console inside a program](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/tests/validation/console/results.md)                            | `— (C only)`  | 7/7    | 4        | none                       |
| [conv](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/tests/validation/conv/results.md)                                                       | `— (C only)`  | 10/10  | 3        | none                       |
| [The live values](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/tests/validation/dp_live/results.md)                                         | `— (C only)`  | 6/6    | 4        | none                       |
| [The worker-thread primitives](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/tests/validation/dp_parallel/results.md)                        | `— (C only)`  | 9/9    | 5        | none                       |
| [The ring's framer](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/tests/validation/framer/results.md)                                        | `— (C only)`  | 19/19  | 6        | none                       |
| [rs](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/tests/validation/rs/results.md)                                                           | `— (C only)`  | 11/11  | 4        | none                       |
| [wfmgen](https://github.com/doppler-dsp/doppler/blob/main/src/doppler/tests/validation/wfmgen/results.md)                                                   | `— (C only)`  | 18/18  | 9        | none                       |

<!-- validation-log:end -->

## Not yet certified

Everything else. The campaign works through objects deliberately rather than
in bulk, because the expensive part is not writing the report — it is
enumerating a header's prose claims and proving each new C test by sabotage.
An object's absence from the table above means no certification has been
attempted, **not** that it is known to be sound.
