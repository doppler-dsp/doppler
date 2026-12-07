# Payload BER, 20 s, the run on e7400a980 (2026-12-07)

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
    #3582, so this predates the train. How a frame before sync is scored is
    the owner's call.

## Command

On each box, at e7400a980, with `LT_HOST`, `LT_HARNESS_SHA` and
`LT_BUILD_SHA` set to the box and the commit:

```text
SECS=20 native/validation/lock_trials/run_payload_ber_shard.sh OUT 980000 980049   # swiftgo-ai9465
SECS=20 native/validation/lock_trials/run_payload_ber_shard.sh OUT 980050 980099   # cachyos-x8664-ai465
summarize_payload_ber.py --per-trial payload_ber_e7400a980.csv OUT_swiftgo OUT_cachyos
```

The two MANIFESTs are beside this page. Seed 980000's record is
byte-identical on both boxes at 4, 6, 8 and 10 dB.

## Summary

| Es/N0 dB | trials | frames | delivered | ber_deliv [CI]                | start =0 obs/exp | start \<=2 obs/exp | bits    | errors | BER [95% CI]              | theory   | ber_delivered | no_out | never | slipped | gap_drift rms / max | inv after decl | undeclared | pre-decl deliv/sent | t_decl max s | loss dB [CI]      | acq [CI]                  | first_N [CI]              | rest [CI]                 | pre-T0 err/bits | t_sync median s |
| -------- | ------ | ------ | --------- | ----------------------------- | ---------------- | ------------------ | ------- | ------ | ------------------------- | -------- | ------------- | ------ | ----- | ------- | ------------------- | -------------- | ---------- | ------------------- | ------------ | ----------------- | ------------------------- | ------------------------- | ------------------------- | --------------- | --------------- |
| 4        | 100    | 1115   | 1086      | 0.021 [0.0208, 0.0211]        | 781/775.6        | 1080/1084.4        | 4554232 | 143605 | 0.0315 [0.0211, 0.0467]   | 0.0125   | 0.0305        | 1      | 0     | 0       | 0.0864 / 0.313      | 0              | 0          | 0/5                 | 4.452        | 1.63 [0.86, 2.52] | 0.0483 [0.0348, 0.0675]   | 0.033 [0.0203, 0.0514]    | 0.0315 [0.0212, 0.0467]   | 11326/444988    | 0.591           |
| 6        | 100    | 1116   | 1092      | 0.00514 [0.00507, 0.0052]     | 1017/1005.8      | 1092/1091.9        | 4554232 | 68528  | 0.015 [0.00511, 0.0301]   | 0.00239  | 0.0145        | 0      | 0     | 0       | 0.0745 / 0.279      | 0              | 0          | 0/0                 | 2.967        | 2.29 [0.82, 3.53] | 0.0201 [0.00902, 0.037]   | 0.0154 [0.00469, 0.0321]  | 0.015 [0.00511, 0.03]     | 12716/516160    | 0.384           |
| 8        | 100    | 1116   | 1094      | 0.000642 [0.000619, 0.000665] | 1084/1082.9      | 1094/1094.0        | 4554232 | 48950  | 0.0107 [0.000632, 0.0261] | 0.000191 | 0.0101        | 0      | 0     | 0       | 0.0637 / 0.224      | 0              | 0          | 0/1                 | 2.967        | 3.78 [0.84, 5.24] | 0.0118 [0.00124, 0.0285]  | 0.0111 [0.000523, 0.0272] | 0.0107 [0.000632, 0.026]  | 6718/531126     | 0.336           |
| 10       | 100    | 1116   | 1094      | 3.02e-05 [2.59e-05, 3.47e-05] | 1094/1093.5      | 1094/1094.0        | 4554232 | 46219  | 0.0101 [2.83e-05, 0.0255] | 3.87e-06 | 0.00946       | 0      | 0     | 0       | 0.0551 / 0.204      | 0              | 0          | 0/1                 | 2.967        | 5.70 [0.91, 7.20] | 0.0106 [4.12e-05, 0.0274] | 0.0105 [3.08e-05, 0.027]  | 0.0101 [2.79e-05, 0.0254] | 6251/533012     | 0.331           |
