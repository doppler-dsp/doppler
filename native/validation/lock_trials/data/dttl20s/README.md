# Payload BER, 20 s

Two 400-trial runs of #3584's payload-BER trial: seeds 980000-980049 on
swiftgo-ai9465 and 980050-980099 on cachyos-x8664-ai465, GCC 16.2.1, every
seed at 4, 6, 8 and 10 dB, one undisturbed arm. Both ran the receiver at
sps 8, the 415.1-B-1 point's before #3585.

## The run on eba4d0ee9 (2026-12-07)

**The acceptance record. It passes at every Es/N0.** This is the rerun
after f805f51f8. Scoring opens at the later of T0 and each trial's own
sync (owner decision, 12-07; the plan's §3 says why). It loses 4 frames
at 4 dB under T0 alone and none elsewhere. All four start before their
trial's own sync, so none is lost after sync: 980010, 980032, 980043 and
980070, each one's first scored frame. Never synced, no output after
sync, never declared and inverted after the declaration are 0 at every
Es/N0. T0 = 1.333 s does not bound sync on the 415.1 period: 8 of 100
trials sync after it at 4 dB (#3591).

### Command

The same as the run below, at eba4d0ee9. Both tables are printed by the
summarizer at 17cb53f07, the commit that adds the verdict: from the
per-frame records by the first command, and the second table from this
directory's CSV by `--judge`.
Its MANIFESTs are `MANIFEST-eba4d0ee9-*`. Seed 980000 at 10 dB reads
`c01581b19629d357` on both boxes. The per-trial CSV was rewritten from the
same per-frame records to add the verdict's columns (`t0_s`,
`lost_before_sync`, `no_output`, `no_output_after_sync`, `has_lag`); its
first 17 columns are unchanged. Its sha256 is
`883d330c6f0efb49f0bfdc47377361fbe512ead5c0f1d065eeb9077513f393f8`. The
second command prints the acceptance table below from the CSV alone.

```text
summarize_payload_ber.py --per-trial payload_ber_eba4d0ee9.csv OUT_swiftgo OUT_cachyos
summarize_payload_ber.py --judge payload_ber_eba4d0ee9.csv
```

### Summary

| Es/N0 dB | trials | frames | delivered | ber_deliv [CI]                | start =0 obs/exp | start \<=2 obs/exp | bits    | errors | BER [95% CI]                  | theory   | ber_delivered | no_out | never | slipped | gap_drift rms / max | inv after decl | undeclared | pre-decl deliv/sent | t_decl max s | loss dB [CI]      | acq [CI]                     | first_N [CI]                  | rest [CI]                     | pre-T0 err/bits | t_sync median s |
| -------- | ------ | ------ | --------- | ----------------------------- | ---------------- | ------------------ | ------- | ------ | ----------------------------- | -------- | ------------- | ------ | ----- | ------- | ------------------- | -------------- | ---------- | ------------------- | ------------ | ----------------- | ---------------------------- | ----------------------------- | ----------------------------- | --------------- | --------------- |
| 4        | 100    | 1116   | 1112      | 0.021 [0.0209, 0.0211]        | 801/794.7        | 1106/1111.3        | 4554232 | 100049 | 0.022 [0.021, 0.0233]         | 0.0125   | 0.0217        | 0      | 0     | 0       | 0.0864 / 0.313      | 0              | 0          | 0/4                 | 4.452        | 0.93 [0.85, 1.03] | 0.037 [0.0339, 0.0408]       | 0.0226 [0.0194, 0.0265]       | 0.022 [0.021, 0.0233]         | 10850/449215    | 0.591           |
| 6        | 100    | 1116   | 1116      | 0.00513 [0.00506, 0.00519]    | 1040/1028.1      | 1116/1115.9        | 4554232 | 23360  | 0.00513 [0.00506, 0.00519]    | 0.00239  | 0.00513       | 0      | 0     | 0       | 0.0745 / 0.279      | 0              | 0          | 0/0                 | 2.967        | 0.82 [0.81, 0.84] | 0.00927 [0.00876, 0.00978]   | 0.00491 [0.00443, 0.0054]     | 0.00513 [0.00507, 0.0052]     | 3395/510371     | 0.384           |
| 8        | 100    | 1116   | 1116      | 0.00064 [0.000617, 0.000663]  | 1106/1104.7      | 1116/1116.0        | 4554232 | 2914   | 0.00064 [0.000616, 0.000663]  | 0.000191 | 0.00064       | 0      | 0     | 0       | 0.0637 / 0.224      | 0              | 0          | 0/0                 | 2.967        | 0.85 [0.82, 0.88] | 0.00138 [0.00117, 0.0016]    | 0.000607 [0.000436, 0.000791] | 0.00064 [0.000616, 0.000664]  | 853/532749      | 0.336           |
| 10       | 100    | 1116   | 1116      | 2.96e-05 [2.53e-05, 3.41e-05] | 1116/1115.5      | 1116/1116.0        | 4554232 | 135    | 2.96e-05 [2.52e-05, 3.42e-05] | 3.87e-06 | 2.96e-05      | 0      | 0     | 0       | 0.0551 / 0.204      | 0              | 0          | 0/0                 | 2.967        | 0.94 [0.85, 1.01] | 5.6e-05 [2.11e-05, 9.66e-05] | 6.07e-05 [1.49e-05, 0.000123] | 2.92e-05 [2.49e-05, 3.37e-05] | 375/534635      | 0.331           |

| Es/N0 dB | lost | lost before sync | seeds                          | lost after sync | t_sync p50 / p95 / max s | synced after T0 | declared after T0 | no output after sync | never synced | verdict |
| -------- | ---- | ---------------- | ------------------------------ | --------------- | ------------------------ | --------------- | ----------------- | -------------------- | ------------ | ------- |
| 4        | 4    | 4                | 980010, 980032, 980043, 980070 | 0               | 0.591 / 1.460 / 2.075    | 8               | 59                | 0                    | 0            | PASS    |
| 6        | 0    | 0                | -                              | 0               | 0.384 / 0.670 / 0.935    | 0               | 42                | 0                    | 0            | PASS    |
| 8        | 0    | 0                | -                              | 0               | 0.336 / 0.397 / 0.432    | 0               | 40                | 0                    | 0            | PASS    |
| 10       | 0    | 0                | -                              | 0               | 0.331 / 0.388 / 0.404    | 0               | 40                | 0                    | 0            | PASS    |

```text
verdict: PASS
```

## The run on e7400a980 (2026-12-07)

**Not the acceptance record.** This is the first 400-trial run at #3584's
e7400a980, kept as measured. It found two defects, and it fails the merge
condition (lost frames 0) at every Es/N0:

- **Class A, a harness defect, fixed in f805f51f8.** Seven trials lost every
    scored frame at about 50 % errors: 980021 at 6, 8 and 10 dB; 980074 at 8
    and 10 dB; 980071 at 6 dB; 980070 and 980083 at 4 dB. Each starts inverted
    and declares upright 0.36 to 0.49 of the way into the first second after
    lock, the window the lock-time lag is searched over. One signed sum
    cancelled at the true lag. Rerun with the fix, all seven deliver every
    frame (`payload_ber_polarity_window` pins it). 980070 at 4 dB's one
    `no_output` frame was the same wrong lag.
- **Class B, the receiver on the real frame.** At 4 dB, 8 of 100 trials
    sync after T0 = 1.333 s (p95 1.460 s, max 2.075 s). On the gap-only frame
    of the 12-06 runs, the same seeds gave 0 of 100 (p95 0.584 s). Four of
    them lose their first scored frame, which starts before sync: 980010,
    980032, 980043 and 980070. The same sync times come from a build before
    #3582, so this predates the train (#3591). Those four do not fail the
    acceptance, which opens scoring at the later of T0 and the trial's
    sync; the 94 frames lost after sync do.

### Command

On each box, at e7400a980, with `LT_HOST`, `LT_HARNESS_SHA` and
`LT_BUILD_SHA` set to the box and the commit:

```text
SECS=20 native/validation/lock_trials/run_payload_ber_shard.sh OUT 980000 980049   # swiftgo-ai9465
SECS=20 native/validation/lock_trials/run_payload_ber_shard.sh OUT 980050 980099   # cachyos-x8664-ai465
summarize_payload_ber.py --per-trial payload_ber_e7400a980.csv OUT_swiftgo OUT_cachyos
```

Its MANIFESTs are `MANIFEST-e7400a980-*`. Seed 980000's record is
byte-identical on both boxes at 4, 6, 8 and 10 dB. Its per-trial CSV was
rewritten with the verdict's columns like the run above; sha256
`dfe77e0e687a2435b0ada1bf30aa53a143e1b50096a042698d9ed25a32b7f416`.
`summarize_payload_ber.py --judge payload_ber_e7400a980.csv`, at
17cb53f07, prints the second table below; the first is from that run's
own summary.

### Summary

| Es/N0 dB | trials | frames | delivered | ber_deliv [CI]                | start =0 obs/exp | start \<=2 obs/exp | bits    | errors | BER [95% CI]              | theory   | ber_delivered | no_out | never | slipped | gap_drift rms / max | inv after decl | undeclared | pre-decl deliv/sent | t_decl max s | loss dB [CI]      | acq [CI]                  | first_N [CI]              | rest [CI]                 | pre-T0 err/bits | t_sync median s |
| -------- | ------ | ------ | --------- | ----------------------------- | ---------------- | ------------------ | ------- | ------ | ------------------------- | -------- | ------------- | ------ | ----- | ------- | ------------------- | -------------- | ---------- | ------------------- | ------------ | ----------------- | ------------------------- | ------------------------- | ------------------------- | --------------- | --------------- |
| 4        | 100    | 1115   | 1086      | 0.021 [0.0208, 0.0211]        | 781/775.6        | 1080/1084.4        | 4554232 | 143605 | 0.0315 [0.0211, 0.0467]   | 0.0125   | 0.0305        | 1      | 0     | 0       | 0.0864 / 0.313      | 0              | 0          | 0/5                 | 4.452        | 1.63 [0.86, 2.52] | 0.0483 [0.0348, 0.0675]   | 0.033 [0.0203, 0.0514]    | 0.0315 [0.0212, 0.0467]   | 11326/444988    | 0.591           |
| 6        | 100    | 1116   | 1092      | 0.00514 [0.00507, 0.0052]     | 1017/1005.8      | 1092/1091.9        | 4554232 | 68528  | 0.015 [0.00511, 0.0301]   | 0.00239  | 0.0145        | 0      | 0     | 0       | 0.0745 / 0.279      | 0              | 0          | 0/0                 | 2.967        | 2.29 [0.82, 3.53] | 0.0201 [0.00902, 0.037]   | 0.0154 [0.00469, 0.0321]  | 0.015 [0.00511, 0.03]     | 12716/516160    | 0.384           |
| 8        | 100    | 1116   | 1094      | 0.000642 [0.000619, 0.000665] | 1084/1082.9      | 1094/1094.0        | 4554232 | 48950  | 0.0107 [0.000632, 0.0261] | 0.000191 | 0.0101        | 0      | 0     | 0       | 0.0637 / 0.224      | 0              | 0          | 0/1                 | 2.967        | 3.78 [0.84, 5.24] | 0.0118 [0.00124, 0.0285]  | 0.0111 [0.000523, 0.0272] | 0.0107 [0.000632, 0.026]  | 6718/531126     | 0.336           |
| 10       | 100    | 1116   | 1094      | 3.02e-05 [2.59e-05, 3.47e-05] | 1094/1093.5      | 1094/1094.0        | 4554232 | 46219  | 0.0101 [2.83e-05, 0.0255] | 3.87e-06 | 0.00946       | 0      | 0     | 0       | 0.0551 / 0.204      | 0              | 0          | 0/1                 | 2.967        | 5.70 [0.91, 7.20] | 0.0106 [4.12e-05, 0.0274] | 0.0105 [3.08e-05, 0.027]  | 0.0101 [2.79e-05, 0.0254] | 6251/533012     | 0.331           |

| Es/N0 dB | lost | lost before sync | seeds                  | lost after sync | t_sync p50 / p95 / max s | synced after T0 | declared after T0 | no output after sync | never synced | verdict                  |
| -------- | ---- | ---------------- | ---------------------- | --------------- | ------------------------ | --------------- | ----------------- | -------------------- | ------------ | ------------------------ |
| 4        | 29   | 3                | 980010, 980032, 980043 | 26              | 0.591 / 1.460 / 2.075    | 8               | 59                | 0                    | 0            | FAIL: lost after sync 26 |
| 6        | 24   | 0                | -                      | 24              | 0.384 / 0.670 / 0.935    | 0               | 42                | 0                    | 0            | FAIL: lost after sync 24 |
| 8        | 22   | 0                | -                      | 22              | 0.336 / 0.397 / 0.432    | 0               | 40                | 0                    | 0            | FAIL: lost after sync 22 |
| 10       | 22   | 0                | -                      | 22              | 0.331 / 0.388 / 0.404    | 0               | 40                | 0                    | 0            | FAIL: lost after sync 22 |

```text
FAIL 4 dB: lost after sync 26
FAIL 6 dB: lost after sync 24
FAIL 8 dB: lost after sync 22
FAIL 10 dB: lost after sync 22
verdict: FAIL
```
