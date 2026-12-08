# The genie and the demodulator at sps 4, 20 s trials, 4/6/8/10 dB (plan)

Status: rev 1, cleared by the lead (12-08) for #3585 and #3586 part 2. The
run has two arms on one harness source: the 415.1 receiver at sps 8 (ARM A,
built at H, the main head that carries the genie and the timing meter) and
at sps 4 (ARM B, built at the flip). Trials are 20 s, by owner decision for
THIS run only; every other trial stays at 5 s. Harness:
`payload_ber_trial.c`, summary: `lock_trials/summarize_payload_ber.py`,
launcher: `lock_trials/run_payload_ber_shard.sh`.

**Everything the trial scores is `PLAN_dttl_ber_5s.md`'s**, unchanged: the
415.1-B-1 period from `dp_ccsds_415_period()` (its opening), the channel draw (§1),
common random numbers across Es/N0 (§2), the scored set and the acceptance's
five zeros (§3), the mapping (§4), the per-frame record (§5), polarity (§6)
and the summary (§7). T0 stays 1.333 s and is not re-derived here: #3591
owns it. This plan adds only what the two arms compare.

## 1. What moves between the arms

One value: the demodulator's samples a symbol in the 415 config,
`dp_ccsds_415_rx()`'s `.sps`, 8 in ARM A and 4 in ARM B. With it the
demodulator's m_out moves from 8 to 4 (`mpsk_rx_derive_m_out(4, 0)` = 4),
so the timing loop's plan is (sps 8, m 8) in ARM A and (sps 4, m 4) in
ARM B. The trial has no sps argument: the arm is the build.

Nothing else moves. The air, the noise and the channel draw are the seed's,
and the genie despreads the air with the truth's chips and carrier, so it
does not see the receiver.

## 2. The checks, in order

1. **Check 1, before anything else.** ARM A at seed 980000, at 4, 6, 8 and
    10 dB, on one box. Its receiver columns, the per-trial CSV's first 17
    and the verdict's five, must be byte-identical to eba4d0ee9's
    (`data/dttl20s/payload_ber_eba4d0ee9.csv`). That proves the genie and
    the meter left the receiver and the air alone. A mismatch stops
    everything and goes to the lead.
1. **One seed on both boxes.** Seed 980000's record byte-identical on
    swiftgo and cachyos, per arm, before the shards pool (as on eba4d0ee9).
1. **Check 2, after both arms.** ARM B's `genie_bits` and `genie_errors`
    byte-identical to ARM A's at every (seed, Es/N0): they count every
    complete frame from T0, a set the receiver does not choose, and the
    genie does not see the demodulator. `genie_delivered_errors` follows
    the receiver's delivered frames and is not checked.
1. **ARM A against eba4d0ee9, all 400.** The same 22 columns
    byte-identical over every row, not only seed 980000.

## 3. What the run reports, per Es/N0, sps 4 with sps 8 beside it

- The acceptance table and its verdict (`PLAN_dttl_ber_5s.md` §3, §7).
- Sync p50 / p95 / max and the trials synced after T0, at both sps. No new
    T0.
- The receiver's loss against the genie in dB, with its paired interval.
- The genie's own loss against theory: the channel's calibration, the same
    in both arms by check 2.
- The timing table: sd within trials and the bias range, against the
    predicted rms sqrt(2 bn F) at each arm's plan (bn 0.005;
    `ratesync_pulse_model`'s DTTL rows at (8, 8) and (4, 4)).
- `gap_drift` rms / max and the slips.

**Done** when the acceptance's zeros hold at sps 4: never synced 0, no
output after sync 0, never declared 0, inverted after the declaration 0,
lost after sync 0. Any figure worse at sps 4 than at sps 8 is reported with
both values in the pull request.

Out of scope: #3598's findings (the DTTL's rail selection and the slope the
loop divides by). Neither arm changes them.

## 4. Size and boxes

Each arm: seeds 980000-980099, each at 4, 6, 8 and 10 dB, 400 trials of
20 s; 800 in all. Seeds 980000-980049 on swiftgo-ai9465 and 980050-980099
on cachyos-x8664-ai465, both GCC 16.2.1, each box running nothing else.
Before launch, one trial is timed and the wall time for both arms is sent
to the lead; the run launches only with cachyos handed over and check 1
passing.

## 5. Launch and record

Each box runs `SECS=20 run_payload_ber_shard.sh OUTDIR FIRST LAST` over its
seed range, with LT_HOST, LT_HARNESS_SHA and LT_BUILD_SHA set and no
TRIAL_ARGS; each shard writes its MANIFEST. ARM A builds at H, ARM B at the
flip commit; the harness source is the same in both.

The committed record, under `lock_trials/data/dttl20s/`: one per-trial CSV
an arm (`summarize_payload_ber.py --per-trial FILE`), the four MANIFESTs,
both commands and the summary tables, as two new README sections, "The run
on H (sps 8, genie)" and "The run on the flip (sps 4)". The eba4d0ee9 and
e7400a980 sections stay as they are. The per-period records stay on the
boxes.
