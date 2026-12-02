# `ratesync_locktime`: RateSync's lock time under a clock-rate offset

A characterization, run deliberately. It states a distribution, not a limit:
no CI check, no budget row and no header claim exist until a limit is picked
from its numbers. Everything below was written before any run.

## Definitions

| term           | meaning                                                                                                                                       |
| -------------- | --------------------------------------------------------------------------------------------------------------------------------------------- |
| setting        | the MVP: rectangle, 8 samples a symbol, `m` 8, `bn` 0.005; the RRC at sps 4, `m` 2, noiseless, df 0 only                                      |
| `df`           | the clock-rate offset, cycles a symbol: 0, ±0.1, ±0.25, ±0.5 times `bn` (±2500 ppm at the last)                                               |
| start offset   | uniform over one symbol on a 64-point grid of 1/64 symbol (4 points of 1/4 for the RRC), -0.5 included                                        |
| record         | 12/`bn` = 2400 outputs from the first one, counted from the first input sample (acquisition rows include it)                                  |
| smoothed error | the mean of the timing error less the steady state over a CENTERED window of 1/`bn` = 200 outputs                                             |
| steady state   | the noiseless locked mean of the detector and pulse, measured once on its own seeds                                                           |
| band `b`       | per setting: `max(` the largest smoothed peak of 200,000 locked df-0 records (S1), `0.001)` symbol                                            |
| band check     | 50,000 fresh records (S2) on the draws' start grid, df and acquisition drawn like a draw's, hold `b` with at most one exit (95% bound 9.5e-5) |
| last exit      | the last scored output whose smoothed error is outside ±`b`; the settle symbol is that + 1                                                    |
| censored       | settle later than 10/`bn` = 2000: above every lock time asked for, kept in the denominator                                                    |

Scored outputs run from 0.5/`bn` to 11.5/`bn`: the first and last half
window have no centered value.

## Seeds

A draw (row `r`, number `k`) has data seed `2,000,000,000 + 3 (r 10,000 + k)`,
noise seed one more and offset seed two more. The steady state, S1 and S2
have their own disjoint ranges (`characterize.py`'s `SEED_BASES`, held equal
to the C program's by `test_ratesync_locktime_twin.py`). None is in
1730600001 to 1730600400. The RRC's data is one 15-bit sequence, so its
draws overlap and are not independent; its rows are 1,000 draws and say so.

## Not covered

RRC rows with a rate offset (the stimulus has no clock input), the RRC at
4 dB (the harness does not state its Es), symbols that do not change, and a
limit. The derivative detector does not pull in at ±2500 ppm; its pair check
holds at ±1250 only.

## Re-registration (plan v3.3)

The first counted run (folder `b95d9ce7103e-1`, commit `b95d9ce71`) stopped
at S2: the noiseless band of 5 rms failed for rect-deriv-clean (2 exits in
50,000), so noiseless derivative records wander more than 5 rms predicts.
That folder stays as it is. One rule now holds for all six settings: `b` is
`max(S1 maximum, 0.001)`, and the S2 records are fresh (seed base 7e9), on
the draws' start grid, with df and acquisition drawn like a draw's. S1 and
the steady state are the first run's, copied and proved by sha256 and a
byte-for-byte re-run of 400 records per setting. S1's records start at the
eye, already locked (no start grid, df 0); both stages discard the first
12/`bn` = 2,400 symbols, which is later than the 10/`bn` line past which a
draw is censored. If a setting fails S2 again its row says so, with the
Clopper-Pearson upper bound as its false-late rate, and its survival is read
only down to ten times that bound.
