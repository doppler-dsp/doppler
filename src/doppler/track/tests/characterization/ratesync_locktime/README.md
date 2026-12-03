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

## Re-registration (plans v3.3 and v3.4)

The first counted run (folder `b95d9ce7103e-1`, commit `b95d9ce71`) stopped
at S2: the noiseless band of 5 rms failed for rect-deriv-clean (2 exits in
50,000), so noiseless derivative records wander more than 5 rms predicts.
That folder stays as it is. One rule now holds for all six settings: `b` is
`max(S1 maximum, 0.001)`, with its source (S1 max or floor) printed. S1 and
the steady state are the first run's, copied and proved by sha256 and a
byte-for-byte re-run of 400 records per setting. The S2 records are fresh
(seed base 7e9), at df 0 and seeded at the eye like S1's: records that
start on the draws' grid and draw df measure slips and hang-ups, not the
band's width, so every draw row declares "false-late rate verified at df 0,
eye start only". Both stages discard the first 12/`bn` = 2,400 symbols,
which is later than the 10/`bn` line past which a draw is censored.

**Scoring by the settled eye.** A loop that slips through +-0.5 settles on
another symbol's eye: its timing is locked, and slipping is common at
start-up. Each draw's eye `k` is the whole symbol nearest the mean of its
error over the last 1/`bn` outputs, less the steady state; `k` is taken off
the whole unwrapped record and the draw is scored as before. A slip is
`k != 0` (eye 0 is the one the start offset in \[-0.5, 0.5) is measured
from). A draw whose tail mean is farther than `b` from its eye is
unresolved, never rounded in. The CSV keeps `eye`, the first output within
`b` of ANY eye (`first`) and that eye (`eye_first`), so a slip before first
entry (pull-in) is told from one after it. `last` is -3 for a draw whose
record would pass the stimulus' fixed 64-sample slack (record limit), which
is counted, never run, and never stops a sweep. If a setting fails S2 its
row says so, with the Clopper-Pearson upper bound as its false-late rate,
and its survival is read only down to ten times that bound.

## The kept result

`results/report.md` and its images are the report of the counted run (the
data is not kept: the report's "Reproduce" section names the commit, the
commands, the seed bases and the sha256 of the data it was drawn from).
Regenerate with `make report-ratesync-locktime SWEEP=<folder>`.
