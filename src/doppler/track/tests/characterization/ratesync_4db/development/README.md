# Development records

Runs made while the 4 dB harness was built. None of them is part of the
300 signals' result. Each file is named by the local commit it ran on. `585f88b19` is from before
a rebase and is not on the branch; the same change is on it under a later
hash. x86_64, the default build.

| file                                  | command (`validate_timing_loop_noise ...`) | what it shows                                                                                                                                                                                                                                                                                                                                          |
| ------------------------------------- | ------------------------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `planned_check_585f88b19.csv`, `.txt` | `--planned-check`                          | The first short check from the estimator's start: 8 signals of 20,000 symbols, rms 0.01581 symbol, one-sided 95% bounds 0.01401 to 0.01743, verdict UNDECIDED against 0.0159; 4 of the 8 signals over. Gardner on the first signal, at the same bn: 0.03977. It failed then because it asked for PASS; the gate now asks that the verdict is not FAIL. |
| `levels_52bedfc76.csv`                | `--planned-levels`                         | The level-difference limit on noiseless 60 s signals: 24 of 24 within it, the worst at 0.244 of it.                                                                                                                                                                                                                                                    |

The timing verdict is against the provisional timing reference. The data are
random only, and unchanging symbols are an open limit. Timing is after the
planned settling time; not proven settled. "No slips" says the recorded
symbols' places step by one; it can't see what the record doesn't hold.

## Finding: the jitter limit alone can't see a loop that is too slow

With the derivative detector's scale halved (a sabotage of the short check,
not a configuration), the loop gain halves and the jitter FALLS: rms 0.01306,
upper bound 0.01484, verdict PASS. Doubled: rms 0.02146, lower bound
0.01988, FAIL. So a limit on jitter rewards a narrower loop. The bandwidth
the loop delivers is not measured
([#3525](https://github.com/doppler-dsp/doppler/issues/3525)). The halved
scale is caught by `test_derivative_settles_reduced` and
`test_derivative_scale_is_the_tables`, not by the short check. A jitter limit
needs a bandwidth or settling partner.
