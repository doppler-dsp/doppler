# RateSync lock time under a clock-rate offset

Commit `b0041d5c8f27`, x86_64, 2026-12-03T12:05:05Z to 2026-12-03T13:48:19Z, 3 workers at nice 10. Random data only; unchanging symbols are an open limit. No limit is stated or implied: this is a characterization.

**What a lock time is.** The loop settles on an EYE, a whole symbol (`k`, the one its error is nearest at the end of the record), and the draw is scored with `k` taken off the whole record: the lock time is the last output of the 1/bn-centered smoothed error outside the band `b` of that eye, plus one, counted from the first input sample (acquisition rows include the attempt), on a record of 12/bn = 2400 outputs; later than 10/bn is censored. A draw whose tail is farther than `b` from its eye is unresolved (a hang-up, or a loop that never pulled in), never rounded in. Counted, never dropped: settled, censored, unresolved, record limit.

**Slips are normal start-up behavior** and are reported for information, not as failed draws: a slip is `k != 0`, eye 0 being the one the start offset in \[-0.5, 0.5) is measured from. Only a slip AFTER a draw has settled would be a finding: the first dwell is 200 outputs (1/bn) within `b` of one eye, and a draw whose final eye is not that one slipped after settling.

**Start offset** is the error of the loop's first output, on a 64-point grid one symbol wide (4 points of 1/4 for the RRC): a grid and not continuous. The grid index is NOT the offset. Rectangle: `-3/128 + o/64 - pad/8` for grid point 8 pad + o (pad moves the stream a sample, 1/8 symbol, the other way), wrapped to \[-0.5, 0.5); RRC: +0.4978, +0.2478, -0.0022, -0.2522 for tau 0, 1/4, 1/2, 3/4, so tau 0 starts at the hang-up point and tau 1/2 on the eye. Both measured by the C program's development modes (`--rect-start`, `--rrc-start`) after the run: the draws were run and counted by grid point, and only this report's labels changed. That is why every rrc-deriv-clean draw at tau 0 settles one symbol away (it starts at +0.4978): a start at the hang-up point, not a slip of a loop started on the eye. The derivative's pair check holds at +-1250 ppm only; it does not pull in at +-2500 ppm (df 0.5 bn).

**What is verified.** The false-late rate of each band is verified at df 0, eye start only (S2 below): its records start at the eye, locked. A start from the draws' grid with a rate offset measures slips and hang-ups, not the band's width.

**The two RRC rows' draws are NOT independent.** Their data is one 15-bit sequence (32,767 symbols, cyclic), and a draw is a window of 2460 consecutive symbols of it, starting at symbol `1 + (seed mod 32766)`, seed `2e9 + 3 (10,000 row + k)`. Two draws overlap when their starts are closer than the window, and then share that stretch of data symbol for symbol. Row 56 (rrc-gardner-clean): 1000 distinct starts of 1000 draws, consecutive draws 3 symbols apart; 96.7% of draw pairs overlap and 59.5% of a window is shared on average over all pairs. Row 57 (rrc-deriv-clean): 1000 distinct starts of 1000 draws, consecutive draws 3 symbols apart; 96.7% of draw pairs overlap and 59.5% of a window is shared on average over all pairs. Every interval assumes independent draws, so those two rows carry counts and empirical figures only: no order-statistic, Clopper-Pearson or Wilson interval is given for them, and none would be valid as stated.

## Bands and their check

A band is `max(S1 maximum, 0.001)` for every setting, its source printed. The first counted run (`b95d9ce7103e-1`, commit `b95d9ce7103e`) took 5 rms for a noiseless setting and stopped at S2 (rect-deriv-clean, 2 exits in 50,000): noiseless derivative records wander more than 5 rms predicts. Its steady and S1 files are this run's, proved the same bytes (sha256 `2b73501c21df8b51`, and 400 records per setting re-run byte for byte). S2 is fresh. A setting whose S2 failed (more than 1 exit in 50,000) carries its measured exit count and the Clopper-Pearson 95% upper bound as its false-late rate; its rows are marked † and its survival is read no deeper than ten times that bound.

| setting            | steady    | band b   | b set by | S1 records | S1 max   | S1 99.9% | S2 records | S2 exits | S2   | false-late 95% upper | read depth                      |
| ------------------ | --------- | -------- | -------- | ---------- | -------- | -------- | ---------- | -------- | ---- | -------------------- | ------------------------------- |
| rect-gardner-clean | 0.000133  | 0.001000 | floor    | 200000     | 0.000133 | 0.000087 | 50000      | 0        | pass | 5.99e-05             | to the draws                    |
| rect-gardner-4dB   | 0.000133  | 0.206452 | S1 max   | 200000     | 0.206452 | 0.150183 | 50000      | 0        | pass | 5.99e-05             | to the draws                    |
| rect-deriv-clean   | 0.001848  | 0.017270 | S1 max   | 200000     | 0.017270 | 0.013212 | 50000      | 0        | pass | 5.99e-05             | to the draws                    |
| rect-deriv-4dB     | 0.001848  | 0.084458 | S1 max   | 200000     | 0.084458 | 0.069511 | 50000      | 1        | pass | 9.49e-05             | to the draws                    |
| rrc-gardner-clean  | -0.002229 | 0.012371 | S1 max   | 200000     | 0.012371 | 0.011901 | 50000      | 5        | FAIL | 2.10e-04             | survival no deeper than 2.1e-03 |
| rrc-deriv-clean    | 0.003898  | 0.043025 | S1 max   | 200000     | 0.043025 | 0.041117 | 50000      | 0        | pass | 5.99e-05             | to the draws                    |

The two RRC settings' S1 and S2 records draw their data from the same one 15-bit sequence, their seeds 3 apart (a record is 4,860 symbols long, so neighbours share almost all of it): their exit counts, including the S2 failure of rrc-gardner-clean, come from overlapping data, not independent records, and no interval is claimed for them.

## Lock time by row

**Lock times are measured to each setting's own band: rect-gardner-clean to 0.001 symbol, rect-gardner-4dB to 0.2065 symbol, rect-deriv-clean to 0.01727 symbol, rect-deriv-4dB to 0.08446 symbol, rrc-gardner-clean to 0.01237 symbol, rrc-deriv-clean to 0.04303 symbol. The tolerances differ by up to 206x, so no row is a comparison of one detector with another.** A lock time of 100 symbols (0.50/bn) is the centered window's unscored edge (W/2), not a measured settle: a draw with no exit settled by the first scored output. The median leads; its interval and the quantile ranks are distribution-free. The mean is not given where anything did not settle. Everything that did not settle is counted, none dropped; a maximum is never a bound. Rows of a setting whose band failed S2 are marked †.

| row                                                                          | n     | settled | censored | unresolved | record limit | median, symbols (1/bn) [95% order-stat interval] | 95%                             | 99%                             | 99.9%                           | settled by 5/bn [Wilson 95%] |
| ---------------------------------------------------------------------------- | ----- | ------- | -------- | ---------- | ------------ | ------------------------------------------------ | ------------------------------- | ------------------------------- | ------------------------------- | ---------------------------- |
| rect-gardner-clean acq off df +0.00 bn                                       | 10000 | 10000   | 0        | 0          | 0            | 948 (4.74) [945 (4.73), 952 (4.76)]              | 1131 (5.66) (ranks 9457-9543)   | 1200 (6.00) (ranks 9880-9920)   | 1252 (6.26) (ranks 9983-9997)   | 0.6767 [0.6675, 0.6858]      |
| rect-gardner-clean acq off df +0.10 bn                                       | 10000 | 10000   | 0        | 0          | 0            | 953 (4.76) [950 (4.75), 956 (4.78)]              | 1128 (5.64) (ranks 9457-9543)   | 1212 (6.06) (ranks 9880-9920)   | 1290 (6.45) (ranks 9983-9997)   | 0.6682 [0.6589, 0.6774]      |
| rect-gardner-clean acq off df -0.10 bn                                       | 10000 | 10000   | 0        | 0          | 0            | 948 (4.74) [944 (4.72), 951 (4.75)]              | 1135 (5.67) (ranks 9457-9543)   | 1232 (6.16) (ranks 9880-9920)   | 1396 (6.98) (ranks 9983-9997)   | 0.6751 [0.6659, 0.6842]      |
| rect-gardner-clean acq off df +0.25 bn                                       | 10000 | 10000   | 0        | 0          | 0            | 961 (4.80) [959 (4.79), 964 (4.82)]              | 1164 (5.82) (ranks 9457-9543)   | 1281 (6.41) (ranks 9880-9920)   | 1408 (7.04) (ranks 9983-9997)   | 0.6347 [0.6252, 0.6441]      |
| rect-gardner-clean acq off df -0.25 bn                                       | 10000 | 10000   | 0        | 0          | 0            | 955 (4.78) [952 (4.76), 959 (4.79)]              | 1172 (5.86) (ranks 9457-9543)   | 1310 (6.55) (ranks 9880-9920)   | 1435 (7.17) (ranks 9983-9997)   | 0.6515 [0.6421, 0.6608]      |
| rect-gardner-clean acq off df +0.50 bn                                       | 10000 | 10000   | 0        | 0          | 0            | 1068 (5.34) [1061 (5.30), 1074 (5.37)]           | 1393 (6.96) (ranks 9457-9543)   | 1485 (7.42) (ranks 9880-9920)   | 1587 (7.94) (ranks 9983-9997)   | 0.4001 [0.3905, 0.4097]      |
| rect-gardner-clean acq off df -0.50 bn                                       | 10000 | 10000   | 0        | 0          | 0            | 1076 (5.38) [1069 (5.34), 1083 (5.42)]           | 1394 (6.97) (ranks 9457-9543)   | 1472 (7.36) (ranks 9880-9920)   | 1575 (7.88) (ranks 9983-9997)   | 0.4064 [0.3968, 0.4161]      |
| rect-gardner-clean acq on df +0.00 bn                                        | 10000 | 10000   | 0        | 0          | 0            | 234 (1.17) [234 (1.17), 234 (1.17)]              | 234 (1.17) (ranks 9457-9543)    | 251 (1.26) (ranks 9880-9920)    | 469 (2.35) (ranks 9983-9997)    | 1.0000 [0.9996, 1.0000]      |
| rect-gardner-clean acq on df +0.10 bn                                        | 10000 | 10000   | 0        | 0          | 0            | 804 (4.02) [803 (4.01), 804 (4.02)]              | 860 (4.30) (ranks 9457-9543)    | 883 (4.42) (ranks 9880-9920)    | 906 (4.53) (ranks 9983-9997)    | 1.0000 [0.9996, 1.0000]      |
| rect-gardner-clean acq on df -0.10 bn                                        | 10000 | 10000   | 0        | 0          | 0            | 770 (3.85) [769 (3.85), 771 (3.85)]              | 831 (4.16) (ranks 9457-9543)    | 854 (4.27) (ranks 9880-9920)    | 880 (4.40) (ranks 9983-9997)    | 1.0000 [0.9996, 1.0000]      |
| rect-gardner-clean acq on df +0.25 bn                                        | 10000 | 10000   | 0        | 0          | 0            | 899 (4.50) [899 (4.50), 900 (4.50)]              | 945 (4.73) (ranks 9457-9543)    | 962 (4.81) (ranks 9880-9920)    | 1007 (5.04) (ranks 9983-9997)   | 0.9989 [0.9980, 0.9994]      |
| rect-gardner-clean acq on df -0.25 bn                                        | 10000 | 10000   | 0        | 0          | 0            | 878 (4.39) [878 (4.39), 879 (4.40)]              | 927 (4.63) (ranks 9457-9543)    | 948 (4.74) (ranks 9880-9920)    | 997 (4.99) (ranks 9983-9997)    | 0.9990 [0.9982, 0.9995]      |
| rect-gardner-clean acq on df +0.50 bn                                        | 10000 | 10000   | 0        | 0          | 0            | 1122 (5.61) [1105 (5.53), 1133 (5.67)]           | 1295 (6.48) (ranks 9457-9543)   | 1343 (6.71) (ranks 9880-9920)   | 1403 (7.02) (ranks 9983-9997)   | 0.4343 [0.4246, 0.4440]      |
| rect-gardner-clean acq on df -0.50 bn                                        | 10000 | 10000   | 0        | 0          | 0            | 1146 (5.73) [1142 (5.71), 1151 (5.75)]           | 1293 (6.46) (ranks 9457-9543)   | 1341 (6.71) (ranks 9880-9920)   | 1422 (7.11) (ranks 9983-9997)   | 0.4276 [0.4179, 0.4373]      |
| rect-gardner-4dB acq off df +0.00 bn                                         | 10000 | 10000   | 0        | 0          | 0            | 100 (0.50) [100 (0.50), 100 (0.50)]              | 191 (0.96) (ranks 9457-9543)    | 294 (1.47) (ranks 9880-9920)    | 521 (2.60) (ranks 9983-9997)    | 1.0000 [0.9996, 1.0000]      |
| rect-gardner-4dB acq off df +0.10 bn                                         | 10000 | 10000   | 0        | 0          | 0            | 100 (0.50) [100 (0.50), 100 (0.50)]              | 206 (1.03) (ranks 9457-9543)    | 370 (1.85) (ranks 9880-9920)    | 573 (2.87) (ranks 9983-9997)    | 0.9999 [0.9994, 1.0000]      |
| rect-gardner-4dB acq off df -0.10 bn                                         | 10000 | 10000   | 0        | 0          | 0            | 100 (0.50) [100 (0.50), 100 (0.50)]              | 190 (0.95) (ranks 9457-9543)    | 327 (1.64) (ranks 9880-9920)    | 558 (2.79) (ranks 9983-9997)    | 1.0000 [0.9996, 1.0000]      |
| rect-gardner-4dB acq off df +0.25 bn                                         | 10000 | 10000   | 0        | 0          | 0            | 100 (0.50) [100 (0.50), 100 (0.50)]              | 304 (1.52) (ranks 9457-9543)    | 509 (2.54) (ranks 9880-9920)    | 788 (3.94) (ranks 9983-9997)    | 0.9999 [0.9994, 1.0000]      |
| rect-gardner-4dB acq off df -0.25 bn                                         | 10000 | 9999    | 1        | 0          | 0            | 100 (0.50) [100 (0.50), 100 (0.50)]              | 264 (1.32) (ranks 9457-9543)    | 487 (2.44) (ranks 9880-9920)    | 654 (3.27) (ranks 9983-9997)    | 0.9998 [0.9993, 0.9999]      |
| rect-gardner-4dB acq off df +0.50 bn                                         | 10000 | 10000   | 0        | 0          | 0            | 153 (0.77) [144 (0.72), 164 (0.82)]              | 655 (3.27) (ranks 9457-9543)    | 995 (4.98) (ranks 9880-9920)    | 1554 (7.77) (ranks 9983-9997)   | 0.9904 [0.9883, 0.9921]      |
| rect-gardner-4dB acq off df -0.50 bn                                         | 10000 | 10000   | 0        | 0          | 0            | 100 (0.50) [100 (0.50), 103 (0.52)]              | 567 (2.83) (ranks 9457-9543)    | 846 (4.23) (ranks 9880-9920)    | 1181 (5.91) (ranks 9983-9997)   | 0.9955 [0.9940, 0.9966]      |
| rect-gardner-4dB acq on df +0.00 bn                                          | 10000 | 10000   | 0        | 0          | 0            | 100 (0.50) [100 (0.50), 100 (0.50)]              | 422 (2.11) (ranks 9457-9543)    | 704 (3.52) (ranks 9880-9920)    | 1030 (5.15) (ranks 9983-9997)   | 0.9986 [0.9977, 0.9992]      |
| rect-gardner-4dB acq on df +0.10 bn                                          | 10000 | 10000   | 0        | 0          | 0            | 106 (0.53) [104 (0.52), 110 (0.55)]              | 468 (2.34) (ranks 9457-9543)    | 692 (3.46) (ranks 9880-9920)    | 1031 (5.16) (ranks 9983-9997)   | 0.9984 [0.9974, 0.9990]      |
| rect-gardner-4dB acq on df -0.10 bn                                          | 10000 | 10000   | 0        | 0          | 0            | 104 (0.52) [100 (0.50), 105 (0.53)]              | 457 (2.29) (ranks 9457-9543)    | 707 (3.54) (ranks 9880-9920)    | 1116 (5.58) (ranks 9983-9997)   | 0.9979 [0.9968, 0.9986]      |
| rect-gardner-4dB acq on df +0.25 bn                                          | 10000 | 10000   | 0        | 0          | 0            | 135 (0.68) [130 (0.65), 142 (0.71)]              | 609 (3.04) (ranks 9457-9543)    | 904 (4.52) (ranks 9880-9920)    | 1345 (6.73) (ranks 9983-9997)   | 0.9933 [0.9915, 0.9947]      |
| rect-gardner-4dB acq on df -0.25 bn                                          | 10000 | 10000   | 0        | 0          | 0            | 130 (0.65) [128 (0.64), 136 (0.68)]              | 586 (2.93) (ranks 9457-9543)    | 885 (4.42) (ranks 9880-9920)    | 1322 (6.61) (ranks 9983-9997)   | 0.9941 [0.9924, 0.9954]      |
| rect-gardner-4dB acq on df +0.50 bn                                          | 10000 | 9708    | 183      | 109        | 0            | 537 (2.69) [524 (2.62), 550 (2.75)]              | 1722 (8.61) (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.8014 [0.7935, 0.8091]      |
| rect-gardner-4dB acq on df -0.50 bn                                          | 10000 | 9752    | 151      | 97         | 0            | 490 (2.45) [484 (2.42), 499 (2.50)]              | 1638 (8.19) (ranks 9457-9543)   | >2000 (>10.0) (ranks 9880-9920) | not settled (ranks 9983-9997)   | 0.8271 [0.8196, 0.8344]      |
| rect-deriv-clean acq off df +0.00 bn                                         | 10000 | 9185    | 37       | 778        | 0            | 603 (3.02) [598 (2.99), 608 (3.04)]              | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.8495 [0.8424, 0.8564]      |
| rect-deriv-clean acq off df +0.10 bn                                         | 10000 | 7920    | 560      | 1520       | 0            | 708 (3.54) [694 (3.47), 729 (3.65)]              | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.6131 [0.6035, 0.6226]      |
| rect-deriv-clean acq off df -0.10 bn                                         | 10000 | 7990    | 612      | 1398       | 0            | 690 (3.45) [678 (3.39), 703 (3.52)]              | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.6385 [0.6290, 0.6479]      |
| rect-deriv-clean acq off df +0.25 bn                                         | 10000 | 4633    | 467      | 4900       | 0            | >2000 (>10.0) [>2000 (>10.0), >2000 (>10.0)]     | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.2931 [0.2843, 0.3021]      |
| rect-deriv-clean acq off df -0.25 bn                                         | 10000 | 4924    | 443      | 4633       | 0            | >2000 (>10.0) [1971 (9.86), >2000 (>10.0)]       | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.3249 [0.3158, 0.3341]      |
| rect-deriv-clean acq off df +0.50 bn                                         | 10000 | 0       | 349      | 9651       | 0            | not settled [not settled, not settled]           | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.0000 [0.0000, 0.0004]      |
| rect-deriv-clean acq off df -0.50 bn                                         | 10000 | 0       | 378      | 9622       | 0            | not settled [not settled, not settled]           | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.0000 [0.0000, 0.0004]      |
| rect-deriv-clean acq on df +0.00 bn                                          | 10000 | 9961    | 31       | 8          | 0            | 221 (1.10) [221 (1.10), 221 (1.10)]              | 229 (1.15) (ranks 9457-9543)    | 1528 (7.64) (ranks 9880-9920)   | >2000 (>10.0) (ranks 9983-9997) | 0.9847 [0.9821, 0.9869]      |
| rect-deriv-clean acq on df +0.10 bn                                          | 10000 | 9998    | 2        | 0          | 0            | 335 (1.68) [333 (1.67), 337 (1.69)]              | 468 (2.34) (ranks 9457-9543)    | 1050 (5.25) (ranks 9880-9920)   | 1679 (8.39) (ranks 9983-9997)   | 0.9891 [0.9869, 0.9910]      |
| rect-deriv-clean acq on df -0.10 bn                                          | 10000 | 9994    | 3        | 3          | 0            | 356 (1.78) [354 (1.77), 357 (1.79)]              | 474 (2.37) (ranks 9457-9543)    | 977 (4.88) (ranks 9880-9920)    | 1764 (8.82) (ranks 9983-9997)   | 0.9904 [0.9883, 0.9921]      |
| rect-deriv-clean acq on df +0.25 bn                                          | 10000 | 7831    | 176      | 1993       | 0            | 979 (4.90) [970 (4.85), 988 (4.94)]              | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.5248 [0.5150, 0.5346]      |
| rect-deriv-clean acq on df -0.25 bn                                          | 10000 | 7924    | 199      | 1877       | 0            | 942 (4.71) [934 (4.67), 951 (4.75)]              | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.5590 [0.5492, 0.5687]      |
| rect-deriv-clean acq on df +0.50 bn                                          | 10000 | 0       | 75       | 9925       | 0            | not settled [not settled, not settled]           | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.0000 [0.0000, 0.0004]      |
| rect-deriv-clean acq on df -0.50 bn                                          | 10000 | 0       | 69       | 9931       | 0            | not settled [not settled, not settled]           | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.0000 [0.0000, 0.0004]      |
| rect-deriv-4dB acq off df +0.00 bn                                           | 10000 | 9221    | 52       | 727        | 0            | 176 (0.88) [170 (0.85), 182 (0.91)]              | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.8891 [0.8828, 0.8951]      |
| rect-deriv-4dB acq off df +0.10 bn                                           | 10000 | 9474    | 241      | 285        | 0            | 361 (1.80) [343 (1.72), 376 (1.88)]              | >2000 (>10.0) (ranks 9457-9543) | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.8029 [0.7950, 0.8106]      |
| rect-deriv-4dB acq off df -0.10 bn                                           | 10000 | 9560    | 219      | 221        | 0            | 338 (1.69) [323 (1.61), 353 (1.77)]              | 1914 (9.57) (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.8222 [0.8146, 0.8296]      |
| rect-deriv-4dB acq off df +0.25 bn                                           | 10000 | 7135    | 822      | 2043       | 0            | 1059 (5.29) [1026 (5.13), 1090 (5.45)]           | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.4819 [0.4721, 0.4917]      |
| rect-deriv-4dB acq off df -0.25 bn                                           | 10000 | 7596    | 765      | 1639       | 0            | 897 (4.49) [873 (4.37), 923 (4.62)]              | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.5375 [0.5277, 0.5473]      |
| rect-deriv-4dB acq off df +0.50 bn                                           | 10000 | 291     | 1698     | 8011       | 0            | not settled [not settled, not settled]           | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.0008 [0.0004, 0.0016]      |
| rect-deriv-4dB acq off df -0.50 bn                                           | 10000 | 407     | 1607     | 7986       | 0            | not settled [not settled, not settled]           | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.0022 [0.0015, 0.0033]      |
| rect-deriv-4dB acq on df +0.00 bn                                            | 10000 | 10000   | 0        | 0          | 0            | 189 (0.95) [188 (0.94), 190 (0.95)]              | 560 (2.80) (ranks 9457-9543)    | 802 (4.01) (ranks 9880-9920)    | 1225 (6.12) (ranks 9983-9997)   | 0.9969 [0.9956, 0.9978]      |
| rect-deriv-4dB acq on df +0.10 bn                                            | 10000 | 9975    | 14       | 11         | 0            | 204 (1.02) [202 (1.01), 206 (1.03)]              | 715 (3.58) (ranks 9457-9543)    | 1363 (6.82) (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.9803 [0.9774, 0.9828]      |
| rect-deriv-4dB acq on df -0.10 bn                                            | 10000 | 9988    | 5        | 7          | 0            | 205 (1.02) [203 (1.02), 207 (1.03)]              | 686 (3.43) (ranks 9457-9543)    | 1177 (5.88) (ranks 9880-9920)   | >2000 (>10.0) (ranks 9983-9997) | 0.9845 [0.9819, 0.9867]      |
| rect-deriv-4dB acq on df +0.25 bn                                            | 10000 | 8447    | 495      | 1058       | 0            | 717 (3.58) [707 (3.54), 728 (3.64)]              | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.6678 [0.6585, 0.6770]      |
| rect-deriv-4dB acq on df -0.25 bn                                            | 10000 | 8719    | 405      | 876        | 0            | 685 (3.43) [674 (3.37), 695 (3.48)]              | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.7028 [0.6938, 0.7117]      |
| rect-deriv-4dB acq on df +0.50 bn                                            | 10000 | 40      | 1606     | 8354       | 0            | not settled [not settled, not settled]           | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.0000 [0.0000, 0.0004]      |
| rect-deriv-4dB acq on df -0.50 bn                                            | 10000 | 50      | 1672     | 8278       | 0            | not settled [not settled, not settled]           | not settled (ranks 9457-9543)   | not settled (ranks 9880-9920)   | not settled (ranks 9983-9997)   | 0.0000 [0.0000, 0.0004]      |
| rrc-gardner-clean df +0.00 bn† (draws share one data sequence; no intervals) | 1000  | 1000    | 0        | 0          | 0            | 482 (2.41)                                       | 988 (4.94)                      | 1098 (5.49)                     | 1183 (5.92)                     | 0.9580                       |
| rrc-deriv-clean df +0.00 bn (draws share one data sequence; no intervals)    | 1000  | 1000    | 0        | 0          | 0            | 316 (1.58)                                       | 591 (2.96)                      | 626 (3.13)                      | 650 (3.25)                      | 1.0000                       |

![acquisition off](survival_acq_off.png)

![acquisition on](survival_acq_on.png)

![start offset](start_offset.png)

## Slips (information)

Among the SETTLED draws of each row. The first column of counts is the net slips (`k != 0`) with a Wilson 95% interval; 'before the first dwell' is slips during pull-in; 'AFTER the first dwell' is the finding category.

| row                                    | settled | net slips (k != 0) [Wilson 95%]                  | before the first dwell | AFTER the first dwell | no dwell |
| -------------------------------------- | ------- | ------------------------------------------------ | ---------------------- | --------------------- | -------- |
| rect-gardner-clean acq off df +0.00 bn | 10000   | 0/10000 = 0.0000 [0.0000, 0.0004]                | 0                      | 0                     | 0        |
| rect-gardner-clean acq off df +0.10 bn | 10000   | 285/10000 = 0.0285 [0.0254, 0.0319]              | 285                    | 0                     | 0        |
| rect-gardner-clean acq off df -0.10 bn | 10000   | 297/10000 = 0.0297 [0.0265, 0.0332]              | 297                    | 0                     | 0        |
| rect-gardner-clean acq off df +0.25 bn | 10000   | 833/10000 = 0.0833 [0.0780, 0.0889]              | 833                    | 0                     | 0        |
| rect-gardner-clean acq off df -0.25 bn | 10000   | 758/10000 = 0.0758 [0.0708, 0.0812]              | 758                    | 0                     | 0        |
| rect-gardner-clean acq off df +0.50 bn | 10000   | 1834/10000 = 0.1834 [0.1759, 0.1911]             | 1834                   | 0                     | 0        |
| rect-gardner-clean acq off df -0.50 bn | 10000   | 1784/10000 = 0.1784 [0.1710, 0.1860]             | 1784                   | 0                     | 0        |
| rect-gardner-clean acq on df +0.00 bn  | 10000   | 0/10000 = 0.0000 [0.0000, 0.0004]                | 0                      | 0                     | 0        |
| rect-gardner-clean acq on df +0.10 bn  | 10000   | 330/10000 = 0.0330 [0.0297, 0.0367]              | 330                    | 0                     | 0        |
| rect-gardner-clean acq on df -0.10 bn  | 10000   | 352/10000 = 0.0352 [0.0318, 0.0390]              | 352                    | 0                     | 0        |
| rect-gardner-clean acq on df +0.25 bn  | 10000   | 875/10000 = 0.0875 [0.0821, 0.0932]              | 875                    | 0                     | 0        |
| rect-gardner-clean acq on df -0.25 bn  | 10000   | 819/10000 = 0.0819 [0.0767, 0.0874]              | 819                    | 0                     | 0        |
| rect-gardner-clean acq on df +0.50 bn  | 10000   | 1695/10000 = 0.1695 [0.1623, 0.1770]             | 1695                   | 0                     | 0        |
| rect-gardner-clean acq on df -0.50 bn  | 10000   | 1594/10000 = 0.1594 [0.1524, 0.1667]             | 1594                   | 0                     | 0        |
| rect-gardner-4dB acq off df +0.00 bn   | 10000   | 296/10000 = 0.0296 [0.0265, 0.0331]              | 296                    | 0                     | 0        |
| rect-gardner-4dB acq off df +0.10 bn   | 10000   | 446/10000 = 0.0446 [0.0407, 0.0488]              | 446                    | 0                     | 0        |
| rect-gardner-4dB acq off df -0.10 bn   | 10000   | 349/10000 = 0.0349 [0.0315, 0.0387]              | 349                    | 0                     | 0        |
| rect-gardner-4dB acq off df +0.25 bn   | 10000   | 823/10000 = 0.0823 [0.0771, 0.0878]              | 823                    | 0                     | 0        |
| rect-gardner-4dB acq off df -0.25 bn   | 9999    | 832/9999 = 0.0832 [0.0780, 0.0888]               | 832                    | 0                     | 0        |
| rect-gardner-4dB acq off df +0.50 bn   | 10000   | 2437/10000 = 0.2437 [0.2354, 0.2522]             | 2437                   | 2                     | 0        |
| rect-gardner-4dB acq off df -0.50 bn   | 10000   | 2059/10000 = 0.2059 [0.1981, 0.2139]             | 2059                   | 1                     | 0        |
| rect-gardner-4dB acq on df +0.00 bn    | 10000   | 152/10000 = 0.0152 [0.0130, 0.0178]              | 152                    | 0                     | 0        |
| rect-gardner-4dB acq on df +0.10 bn    | 10000   | 881/10000 = 0.0881 [0.0827, 0.0938]              | 880                    | 1                     | 0        |
| rect-gardner-4dB acq on df -0.10 bn    | 10000   | 777/10000 = 0.0777 [0.0726, 0.0831]              | 774                    | 3                     | 0        |
| rect-gardner-4dB acq on df +0.25 bn    | 10000   | 2671/10000 = 0.2671 [0.2585, 0.2759]             | 2526                   | 194                   | 0        |
| rect-gardner-4dB acq on df -0.25 bn    | 10000   | 2525/10000 = 0.2525 [0.2441, 0.2611]             | 2407                   | 164                   | 0        |
| rect-gardner-4dB acq on df +0.50 bn    | 9708    | 6789/9708 = 0.6993 [0.6901, 0.7084]              | 6789                   | 16                    | 0        |
| rect-gardner-4dB acq on df -0.50 bn    | 9752    | 6687/9752 = 0.6857 [0.6764, 0.6948]              | 6687                   | 7                     | 0        |
| rect-deriv-clean acq off df +0.00 bn   | 9185    | 0/9185 = 0.0000 [0.0000, 0.0004]                 | 0                      | 0                     | 0        |
| rect-deriv-clean acq off df +0.10 bn   | 7920    | 731/7920 = 0.0923 [0.0861, 0.0989]               | 731                    | 0                     | 0        |
| rect-deriv-clean acq off df -0.10 bn   | 7990    | 807/7990 = 0.1010 [0.0946, 0.1078]               | 807                    | 0                     | 0        |
| rect-deriv-clean acq off df +0.25 bn   | 4633    | 852/4633 = 0.1839 [0.1730, 0.1953]               | 852                    | 0                     | 0        |
| rect-deriv-clean acq off df -0.25 bn   | 4924    | 1086/4924 = 0.2206 [0.2092, 0.2323]              | 1086                   | 0                     | 0        |
| rect-deriv-clean acq off df +0.50 bn   | 0       | n/a                                              | 0                      | 0                     | 0        |
| rect-deriv-clean acq off df -0.50 bn   | 0       | n/a                                              | 0                      | 0                     | 0        |
| rect-deriv-clean acq on df +0.00 bn    | 9961    | 0/9961 = 0.0000 [0.0000, 0.0004]                 | 0                      | 0                     | 0        |
| rect-deriv-clean acq on df +0.10 bn    | 9998    | 395/9998 = 0.0395 [0.0359, 0.0435]               | 395                    | 0                     | 0        |
| rect-deriv-clean acq on df -0.10 bn    | 9994    | 396/9994 = 0.0396 [0.0360, 0.0436]               | 396                    | 0                     | 0        |
| rect-deriv-clean acq on df +0.25 bn    | 7831    | 998/7831 = 0.1274 [0.1202, 0.1350]               | 998                    | 0                     | 0        |
| rect-deriv-clean acq on df -0.25 bn    | 7924    | 920/7924 = 0.1161 [0.1092, 0.1233]               | 920                    | 0                     | 0        |
| rect-deriv-clean acq on df +0.50 bn    | 0       | n/a                                              | 0                      | 0                     | 0        |
| rect-deriv-clean acq on df -0.50 bn    | 0       | n/a                                              | 0                      | 0                     | 0        |
| rect-deriv-4dB acq off df +0.00 bn     | 9221    | 161/9221 = 0.0175 [0.0150, 0.0203]               | 161                    | 0                     | 0        |
| rect-deriv-4dB acq off df +0.10 bn     | 9474    | 1579/9474 = 0.1667 [0.1593, 0.1743]              | 1545                   | 37                    | 0        |
| rect-deriv-4dB acq off df -0.10 bn     | 9560    | 1516/9560 = 0.1586 [0.1514, 0.1660]              | 1497                   | 21                    | 0        |
| rect-deriv-4dB acq off df +0.25 bn     | 7135    | 2830/7135 = 0.3966 [0.3853, 0.4080]              | 2830                   | 0                     | 0        |
| rect-deriv-4dB acq off df -0.25 bn     | 7596    | 2886/7596 = 0.3799 [0.3691, 0.3909]              | 2886                   | 0                     | 0        |
| rect-deriv-4dB acq off df +0.50 bn     | 291     | 285/291 = 0.9794 [0.9558, 0.9905]                | 285                    | 0                     | 0        |
| rect-deriv-4dB acq off df -0.50 bn     | 407     | 391/407 = 0.9607 [0.9371, 0.9757]                | 391                    | 0                     | 0        |
| rect-deriv-4dB acq on df +0.00 bn      | 10000   | 161/10000 = 0.0161 [0.0138, 0.0188]              | 161                    | 0                     | 0        |
| rect-deriv-4dB acq on df +0.10 bn      | 9975    | 948/9975 = 0.0950 [0.0894, 0.1009]               | 943                    | 5                     | 0        |
| rect-deriv-4dB acq on df -0.10 bn      | 9988    | 820/9988 = 0.0821 [0.0769, 0.0876]               | 817                    | 3                     | 0        |
| rect-deriv-4dB acq on df +0.25 bn      | 8447    | 2956/8447 = 0.3499 [0.3398, 0.3602]              | 2956                   | 0                     | 0        |
| rect-deriv-4dB acq on df -0.25 bn      | 8719    | 3056/8719 = 0.3505 [0.3406, 0.3606]              | 3055                   | 1                     | 0        |
| rect-deriv-4dB acq on df +0.50 bn      | 40      | 40/40 = 1.0000 [0.9124, 1.0000]                  | 40                     | 0                     | 0        |
| rect-deriv-4dB acq on df -0.50 bn      | 50      | 50/50 = 1.0000 [0.9287, 1.0000]                  | 50                     | 0                     | 0        |
| rrc-gardner-clean df +0.00 bn          | 1000    | 1/1000 = 0.0010 (no interval: shared sequence)   | 1                      | 0                     | 0        |
| rrc-deriv-clean df +0.00 bn            | 1000    | 236/1000 = 0.2360 (no interval: shared sequence) | 236                    | 0                     | 0        |

Net slips by start octant of the start offset (settled draws, rows pooled per setting):

| setting            | \[-0.500, -0.375) | \[-0.375, -0.250) | \[-0.250, -0.125) | \[-0.125, +0.000) | \[+0.000, +0.125) | \[+0.125, +0.250) | \[+0.250, +0.375) | \[+0.375, +0.500) |
| ------------------ | ----------------- | ----------------- | ----------------- | ----------------- | ----------------- | ----------------- | ----------------- | ----------------- |
| rect-gardner-clean | 4670/17593        | 896/17343         | 19/17554          | 19/17546          | 24/17562          | 19/17439          | 1026/17587        | 4783/17376        |
| rect-gardner-4dB   | 6205/17419        | 3179/17567        | 2278/17525        | 2031/17234        | 1994/17344        | 2292/17467        | 3257/17533        | 6488/17370        |
| rect-deriv-clean   | 2346/8478         | 393/9521          | 311/10762         | 95/11513          | 119/11632         | 280/10722         | 353/9418          | 2288/8314         |
| rect-deriv-4dB     | 4299/10742        | 2442/11040        | 1343/11913        | 907/11902         | 893/12045         | 1233/11579        | 2378/11218        | 4184/10464        |
| rrc-gardner-clean  | -                 | 0/246             | -                 | 0/238             | -                 | 0/239             | -                 | 1/277             |
| rrc-deriv-clean    | -                 | 0/242             | -                 | 0/253             | -                 | 0/269             | -                 | 236/236           |

## Draws that start inside the band

A draw whose start offset is already within `b` of eye 0 may never exit, so its lock time is not a time to settle. The 4 dB bands are wide (S1 maxima against a start uniform on \[-0.5, 0.5)), so the lock time of the draws that start OUTSIDE `b` is given as its own (labelled) figure:

| row                                    | draws starting inside b                          | outside b: n | settled | censored | unresolved | median, symbols (1/bn) | 95%           | settled by 5/bn [Wilson 95%] |
| -------------------------------------- | ------------------------------------------------ | ------------ | ------- | -------- | ---------- | ---------------------- | ------------- | ---------------------------- |
| rect-gardner-clean acq off df +0.00 bn | 0/10000 = 0.0000 [0.0000, 0.0004]                | 10000        | 10000   | 0        | 0          | 948 (4.74)             | 1131 (5.66)   | 0.6767 [0.6675, 0.6858]      |
| rect-gardner-clean acq off df +0.10 bn | 0/10000 = 0.0000 [0.0000, 0.0004]                | 10000        | 10000   | 0        | 0          | 953 (4.76)             | 1128 (5.64)   | 0.6682 [0.6589, 0.6774]      |
| rect-gardner-clean acq off df -0.10 bn | 0/10000 = 0.0000 [0.0000, 0.0004]                | 10000        | 10000   | 0        | 0          | 948 (4.74)             | 1135 (5.67)   | 0.6751 [0.6659, 0.6842]      |
| rect-gardner-clean acq off df +0.25 bn | 0/10000 = 0.0000 [0.0000, 0.0004]                | 10000        | 10000   | 0        | 0          | 961 (4.80)             | 1164 (5.82)   | 0.6347 [0.6252, 0.6441]      |
| rect-gardner-clean acq off df -0.25 bn | 0/10000 = 0.0000 [0.0000, 0.0004]                | 10000        | 10000   | 0        | 0          | 955 (4.78)             | 1172 (5.86)   | 0.6515 [0.6421, 0.6608]      |
| rect-gardner-clean acq off df +0.50 bn | 0/10000 = 0.0000 [0.0000, 0.0004]                | 10000        | 10000   | 0        | 0          | 1068 (5.34)            | 1393 (6.96)   | 0.4001 [0.3905, 0.4097]      |
| rect-gardner-clean acq off df -0.50 bn | 0/10000 = 0.0000 [0.0000, 0.0004]                | 10000        | 10000   | 0        | 0          | 1076 (5.38)            | 1394 (6.97)   | 0.4064 [0.3968, 0.4161]      |
| rect-gardner-clean acq on df +0.00 bn  | 0/10000 = 0.0000 [0.0000, 0.0004]                | 10000        | 10000   | 0        | 0          | 234 (1.17)             | 234 (1.17)    | 1.0000 [0.9996, 1.0000]      |
| rect-gardner-clean acq on df +0.10 bn  | 0/10000 = 0.0000 [0.0000, 0.0004]                | 10000        | 10000   | 0        | 0          | 804 (4.02)             | 860 (4.30)    | 1.0000 [0.9996, 1.0000]      |
| rect-gardner-clean acq on df -0.10 bn  | 0/10000 = 0.0000 [0.0000, 0.0004]                | 10000        | 10000   | 0        | 0          | 770 (3.85)             | 831 (4.16)    | 1.0000 [0.9996, 1.0000]      |
| rect-gardner-clean acq on df +0.25 bn  | 0/10000 = 0.0000 [0.0000, 0.0004]                | 10000        | 10000   | 0        | 0          | 899 (4.50)             | 945 (4.73)    | 0.9989 [0.9980, 0.9994]      |
| rect-gardner-clean acq on df -0.25 bn  | 0/10000 = 0.0000 [0.0000, 0.0004]                | 10000        | 10000   | 0        | 0          | 878 (4.39)             | 927 (4.63)    | 0.9990 [0.9982, 0.9995]      |
| rect-gardner-clean acq on df +0.50 bn  | 0/10000 = 0.0000 [0.0000, 0.0004]                | 10000        | 10000   | 0        | 0          | 1122 (5.61)            | 1295 (6.48)   | 0.4343 [0.4246, 0.4440]      |
| rect-gardner-clean acq on df -0.50 bn  | 0/10000 = 0.0000 [0.0000, 0.0004]                | 10000        | 10000   | 0        | 0          | 1146 (5.73)            | 1293 (6.46)   | 0.4276 [0.4179, 0.4373]      |
| rect-gardner-4dB acq off df +0.00 bn   | 4013/10000 = 0.4013 [0.3917, 0.4109]             | 5987         | 5987    | 0        | 0          | 100 (0.50)             | 222 (1.11)    | 1.0000 [0.9994, 1.0000]      |
| rect-gardner-4dB acq off df +0.10 bn   | 3965/10000 = 0.3965 [0.3870, 0.4061]             | 6035         | 6035    | 0        | 0          | 100 (0.50)             | 246 (1.23)    | 0.9998 [0.9991, 1.0000]      |
| rect-gardner-4dB acq off df -0.10 bn   | 4072/10000 = 0.4072 [0.3976, 0.4169]             | 5928         | 5928    | 0        | 0          | 100 (0.50)             | 225 (1.12)    | 1.0000 [0.9994, 1.0000]      |
| rect-gardner-4dB acq off df +0.25 bn   | 4122/10000 = 0.4122 [0.4026, 0.4219]             | 5878         | 5878    | 0        | 0          | 100 (0.50)             | 404 (2.02)    | 0.9998 [0.9990, 1.0000]      |
| rect-gardner-4dB acq off df -0.25 bn   | 4006/10000 = 0.4006 [0.3910, 0.4102]             | 5994         | 5994    | 0        | 0          | 100 (0.50)             | 364 (1.82)    | 0.9998 [0.9991, 1.0000]      |
| rect-gardner-4dB acq off df +0.50 bn   | 4031/10000 = 0.4031 [0.3935, 0.4127]             | 5969         | 5969    | 0        | 0          | 297 (1.49)             | 762 (3.81)    | 0.9849 [0.9815, 0.9877]      |
| rect-gardner-4dB acq off df -0.50 bn   | 4078/10000 = 0.4078 [0.3982, 0.4175]             | 5922         | 5922    | 0        | 0          | 218 (1.09)             | 659 (3.29)    | 0.9927 [0.9902, 0.9946]      |
| rect-gardner-4dB acq on df +0.00 bn    | 4122/10000 = 0.4122 [0.4026, 0.4219]             | 5878         | 5878    | 0        | 0          | 147 (0.73)             | 525 (2.62)    | 0.9976 [0.9960, 0.9986]      |
| rect-gardner-4dB acq on df +0.10 bn    | 4010/10000 = 0.4010 [0.3914, 0.4106]             | 5990         | 5990    | 0        | 0          | 142 (0.71)             | 448 (2.24)    | 0.9998 [0.9991, 1.0000]      |
| rect-gardner-4dB acq on df -0.10 bn    | 4108/10000 = 0.4108 [0.4012, 0.4205]             | 5892         | 5892    | 0        | 0          | 142 (0.71)             | 447 (2.23)    | 0.9992 [0.9980, 0.9996]      |
| rect-gardner-4dB acq on df +0.25 bn    | 3993/10000 = 0.3993 [0.3897, 0.4089]             | 6007         | 6007    | 0        | 0          | 161 (0.81)             | 641 (3.21)    | 0.9933 [0.9909, 0.9951]      |
| rect-gardner-4dB acq on df -0.25 bn    | 4053/10000 = 0.4053 [0.3957, 0.4150]             | 5947         | 5947    | 0        | 0          | 154 (0.77)             | 540 (2.70)    | 0.9938 [0.9914, 0.9955]      |
| rect-gardner-4dB acq on df +0.50 bn    | 4013/10000 = 0.4013 [0.3917, 0.4109]             | 5987         | 5800    | 118      | 69         | 525 (2.62)             | 1730 (8.65)   | 0.8079 [0.7977, 0.8177]      |
| rect-gardner-4dB acq on df -0.50 bn    | 4032/10000 = 0.4032 [0.3936, 0.4128]             | 5968         | 5801    | 96       | 71         | 491 (2.46)             | 1696 (8.48)   | 0.8293 [0.8195, 0.8386]      |
| rect-deriv-clean acq off df +0.00 bn   | 293/10000 = 0.0293 [0.0262, 0.0328]              | 9707         | 8897    | 33       | 777        | 609 (3.04)             | not settled   | 0.8468 [0.8395, 0.8538]      |
| rect-deriv-clean acq off df +0.10 bn   | 351/10000 = 0.0351 [0.0317, 0.0389]              | 9649         | 7573    | 560      | 1516       | 749 (3.75)             | not settled   | 0.5995 [0.5897, 0.6093]      |
| rect-deriv-clean acq off df -0.10 bn   | 288/10000 = 0.0288 [0.0257, 0.0323]              | 9712         | 7702    | 612      | 1398       | 711 (3.56)             | not settled   | 0.6278 [0.6181, 0.6373]      |
| rect-deriv-clean acq off df +0.25 bn   | 316/10000 = 0.0316 [0.0283, 0.0352]              | 9684         | 4330    | 467      | 4887       | not settled            | not settled   | 0.2718 [0.2630, 0.2807]      |
| rect-deriv-clean acq off df -0.25 bn   | 305/10000 = 0.0305 [0.0273, 0.0341]              | 9695         | 4619    | 443      | 4633       | >2000 (>10.0)          | not settled   | 0.3037 [0.2946, 0.3129]      |
| rect-deriv-clean acq off df +0.50 bn   | 300/10000 = 0.0300 [0.0268, 0.0335]              | 9700         | 0       | 346      | 9354       | not settled            | not settled   | 0.0000 [-0.0000, 0.0004]     |
| rect-deriv-clean acq off df -0.50 bn   | 296/10000 = 0.0296 [0.0265, 0.0331]              | 9704         | 0       | 378      | 9326       | not settled            | not settled   | 0.0000 [-0.0000, 0.0004]     |
| rect-deriv-clean acq on df +0.00 bn    | 340/10000 = 0.0340 [0.0306, 0.0377]              | 9660         | 9625    | 27       | 8          | 221 (1.10)             | 229 (1.15)    | 0.9858 [0.9833, 0.9880]      |
| rect-deriv-clean acq on df +0.10 bn    | 335/10000 = 0.0335 [0.0301, 0.0372]              | 9665         | 9663    | 2        | 0          | 336 (1.68)             | 471 (2.35)    | 0.9887 [0.9864, 0.9906]      |
| rect-deriv-clean acq on df -0.10 bn    | 300/10000 = 0.0300 [0.0268, 0.0335]              | 9700         | 9695    | 3        | 2          | 356 (1.78)             | 475 (2.38)    | 0.9905 [0.9884, 0.9923]      |
| rect-deriv-clean acq on df +0.25 bn    | 290/10000 = 0.0290 [0.0259, 0.0325]              | 9710         | 7668    | 167      | 1875       | 970 (4.85)             | not settled   | 0.5352 [0.5253, 0.5451]      |
| rect-deriv-clean acq on df -0.25 bn    | 339/10000 = 0.0339 [0.0305, 0.0376]              | 9661         | 7719    | 182      | 1760       | 932 (4.66)             | not settled   | 0.5706 [0.5607, 0.5805]      |
| rect-deriv-clean acq on df +0.50 bn    | 309/10000 = 0.0309 [0.0277, 0.0345]              | 9691         | 0       | 75       | 9616       | not settled            | not settled   | 0.0000 [0.0000, 0.0004]      |
| rect-deriv-clean acq on df -0.50 bn    | 353/10000 = 0.0353 [0.0319, 0.0391]              | 9647         | 0       | 64       | 9583       | not settled            | not settled   | 0.0000 [0.0000, 0.0004]      |
| rect-deriv-4dB acq off df +0.00 bn     | 1606/10000 = 0.1606 [0.1535, 0.1679]             | 8394         | 7615    | 52       | 727        | 238 (1.19)             | not settled   | 0.8679 [0.8605, 0.8750]      |
| rect-deriv-4dB acq off df +0.10 bn     | 1492/10000 = 0.1492 [0.1424, 0.1563]             | 8508         | 7991    | 239      | 278        | 474 (2.37)             | >2000 (>10.0) | 0.7717 [0.7627, 0.7805]      |
| rect-deriv-4dB acq off df -0.10 bn     | 1602/10000 = 0.1602 [0.1531, 0.1675]             | 8398         | 7965    | 214      | 219        | 461 (2.31)             | >2000 (>10.0) | 0.7908 [0.7820, 0.7993]      |
| rect-deriv-4dB acq off df +0.25 bn     | 1506/10000 = 0.1506 [0.1437, 0.1577]             | 8494         | 5739    | 797      | 1958       | 1275 (6.38)            | not settled   | 0.4159 [0.4055, 0.4265]      |
| rect-deriv-4dB acq off df -0.25 bn     | 1599/10000 = 0.1599 [0.1528, 0.1672]             | 8401         | 6076    | 744      | 1581       | 1073 (5.37)            | not settled   | 0.4701 [0.4594, 0.4807]      |
| rect-deriv-4dB acq off df +0.50 bn     | 1530/10000 = 0.1530 [0.1461, 0.1602]             | 8470         | 189     | 1446     | 6835       | not settled            | not settled   | 0.0004 [0.0001, 0.0010]      |
| rect-deriv-4dB acq off df -0.50 bn     | 1526/10000 = 0.1526 [0.1457, 0.1598]             | 8474         | 259     | 1385     | 6830       | not settled            | not settled   | 0.0015 [0.0009, 0.0026]      |
| rect-deriv-4dB acq on df +0.00 bn      | 1556/10000 = 0.1556 [0.1486, 0.1628]             | 8444         | 8444    | 0        | 0          | 197 (0.98)             | 574 (2.87)    | 0.9963 [0.9948, 0.9974]      |
| rect-deriv-4dB acq on df +0.10 bn      | 1539/10000 = 0.1539 [0.1470, 0.1611]             | 8461         | 8441    | 11       | 9          | 208 (1.04)             | 703 (3.52)    | 0.9797 [0.9764, 0.9825]      |
| rect-deriv-4dB acq on df -0.10 bn      | 1478/10000 = 0.1478 [0.1410, 0.1549]             | 8522         | 8513    | 4        | 5          | 208 (1.04)             | 673 (3.37)    | 0.9842 [0.9813, 0.9866]      |
| rect-deriv-4dB acq on df +0.25 bn      | 1586/10000 = 0.1586 [0.1516, 0.1659]             | 8414         | 7091    | 423      | 900        | 719 (3.60)             | not settled   | 0.6651 [0.6549, 0.6751]      |
| rect-deriv-4dB acq on df -0.25 bn      | 1521/10000 = 0.1521 [0.1452, 0.1593]             | 8479         | 7393    | 342      | 744        | 687 (3.44)             | not settled   | 0.6996 [0.6898, 0.7093]      |
| rect-deriv-4dB acq on df +0.50 bn      | 1557/10000 = 0.1557 [0.1487, 0.1629]             | 8443         | 32      | 1386     | 7025       | not settled            | not settled   | 0.0000 [0.0000, 0.0005]      |
| rect-deriv-4dB acq on df -0.50 bn      | 1561/10000 = 0.1561 [0.1491, 0.1633]             | 8439         | 43      | 1414     | 6982       | not settled            | not settled   | 0.0000 [0.0000, 0.0005]      |
| rrc-gardner-clean df +0.00 bn          | 238/1000 = 0.2380 (no interval: shared sequence) | 762          | 762     | 0        | 0          | 497 (2.48)             | 1007 (5.04)   | 0.9449 (no interval)         |
| rrc-deriv-clean df +0.00 bn            | 253/1000 = 0.2530 (no interval: shared sequence) | 747          | 747     | 0        | 0          | 344 (1.72)             | 597 (2.98)    | 1.0000 (no interval)         |

## Acquisition-on rows

The output index of the handoff to closed-loop tracking, from the first input sample, and the record limit: the stimulus' output buffer has 64 samples of slack; a draw of 2460 symbols at -0.5 bn uses 49.7. A draw that would pass it is not run and is counted as 'record limit'.

| row                                   | draws with a handoff | median | 99%  | max  |
| ------------------------------------- | -------------------- | ------ | ---- | ---- |
| rect-gardner-clean acq on df +0.00 bn | 10000 of 10000       | 136    | 136  | 264  |
| rect-gardner-clean acq on df +0.10 bn | 10000 of 10000       | 136    | 136  | 264  |
| rect-gardner-clean acq on df -0.10 bn | 10000 of 10000       | 136    | 136  | 264  |
| rect-gardner-clean acq on df +0.25 bn | 10000 of 10000       | 136    | 136  | 264  |
| rect-gardner-clean acq on df -0.25 bn | 10000 of 10000       | 136    | 136  | 264  |
| rect-gardner-clean acq on df +0.50 bn | 10000 of 10000       | 136    | 264  | 392  |
| rect-gardner-clean acq on df -0.50 bn | 10000 of 10000       | 136    | 264  | 392  |
| rect-gardner-4dB acq on df +0.00 bn   | 10000 of 10000       | 136    | 776  | 1799 |
| rect-gardner-4dB acq on df +0.10 bn   | 10000 of 10000       | 136    | 776  | 1544 |
| rect-gardner-4dB acq on df -0.10 bn   | 10000 of 10000       | 136    | 776  | 1672 |
| rect-gardner-4dB acq on df +0.25 bn   | 10000 of 10000       | 264    | 1032 | 1800 |
| rect-gardner-4dB acq on df -0.25 bn   | 10000 of 10000       | 263    | 904  | 1800 |
| rect-gardner-4dB acq on df +0.50 bn   | 9903 of 10000        | 392    | 2056 | 2312 |
| rect-gardner-4dB acq on df -0.50 bn   | 9907 of 10000        | 392    | 2056 | 2312 |
| rect-deriv-clean acq on df +0.00 bn   | 10000 of 10000       | 136    | 136  | 264  |
| rect-deriv-clean acq on df +0.10 bn   | 10000 of 10000       | 136    | 136  | 264  |
| rect-deriv-clean acq on df -0.10 bn   | 10000 of 10000       | 136    | 136  | 264  |
| rect-deriv-clean acq on df +0.25 bn   | 10000 of 10000       | 136    | 136  | 264  |
| rect-deriv-clean acq on df -0.25 bn   | 10000 of 10000       | 136    | 136  | 264  |
| rect-deriv-clean acq on df +0.50 bn   | 10000 of 10000       | 136    | 264  | 520  |
| rect-deriv-clean acq on df -0.50 bn   | 10000 of 10000       | 136    | 264  | 392  |
| rect-deriv-4dB acq on df +0.00 bn     | 10000 of 10000       | 136    | 776  | 1543 |
| rect-deriv-4dB acq on df +0.10 bn     | 10000 of 10000       | 136    | 776  | 1416 |
| rect-deriv-4dB acq on df -0.10 bn     | 10000 of 10000       | 136    | 776  | 1544 |
| rect-deriv-4dB acq on df +0.25 bn     | 9999 of 10000        | 263    | 1032 | 1928 |
| rect-deriv-4dB acq on df -0.25 bn     | 10000 of 10000       | 263    | 1032 | 2056 |
| rect-deriv-4dB acq on df +0.50 bn     | 9899 of 10000        | 392    | 2056 | 2312 |
| rect-deriv-4dB acq on df -0.50 bn     | 9915 of 10000        | 392    | 2055 | 2312 |

## Loop filter output

The loop filter output (proportional + integral), `loop.ctrl / term_rate`, in ppm of the symbol rate, at each emitted symbol, for the 560000 rectangle draws re-run by `envelope.py`: the SAME draws (seeds, code path), proved the same because every re-run draw line equals `draws.csv` byte for byte. The line is the mean over all draws at that output, the band the minimum and maximum: **the extremes of 10000 draws, which widen with n and are not bounds.** The plateau of the output equals the clock offset (chain-dotted line): once the loop has settled, its integrator carries the rate offset. At |df| >= 0.25 bn the dashed line is the mean over the settled draws and the dotted line over every other draw (censored or unresolved), so a mean that hides two populations (slipped against not, a derivative that never pulls in) shows. A mean of a single realization per draw is not the loop's response to anything but its own start.

![loop filter output, acquisition off](loop_filter_output_acq_off.png)

![loop filter output, acquisition on](loop_filter_output_acq_on.png)

The same draws' per-symbol extremes, full scale (the data pattern and, at 4 dB, the noise scatter the output over tens of thousands of ppm; the means above are a few thousand):

![extremes, acquisition off](loop_filter_extremes_acq_off.png)

![extremes, acquisition on](loop_filter_extremes_acq_on.png)

Plateau check: the mean of the loop filter output over the last 400 outputs against the clock offset, per row (4 dB rows carry the noise's own scatter; the mean of a diverged draw is included).

| row                                    | draws | mean of the last 400 outputs, ppm | clock offset df, ppm | difference, ppm |
| -------------------------------------- | ----- | --------------------------------- | -------------------- | --------------- |
| rect-gardner-clean acq off df +0.00 bn | 10000 | +0.0                              | +0                   | +0.0            |
| rect-gardner-4dB acq off df +0.00 bn   | 10000 | +45.5                             | +0                   | +45.5           |
| rect-deriv-clean acq off df +0.00 bn   | 10000 | +0.4                              | +0                   | +0.4            |
| rect-deriv-4dB acq off df +0.00 bn     | 10000 | +3.6                              | +0                   | +3.6            |
| rect-gardner-clean acq off df +0.10 bn | 10000 | +500.0                            | +500                 | +0.0            |
| rect-gardner-4dB acq off df +0.10 bn   | 10000 | +545.8                            | +500                 | +45.8           |
| rect-deriv-clean acq off df +0.10 bn   | 10000 | +432.3                            | +500                 | -67.7           |
| rect-deriv-4dB acq off df +0.10 bn     | 10000 | +488.3                            | +500                 | -11.7           |
| rect-gardner-clean acq off df -0.10 bn | 10000 | -500.0                            | -500                 | +0.0            |
| rect-gardner-4dB acq off df -0.10 bn   | 10000 | -455.4                            | -500                 | +44.6           |
| rect-deriv-clean acq off df -0.10 bn   | 10000 | -441.6                            | -500                 | +58.4           |
| rect-deriv-4dB acq off df -0.10 bn     | 10000 | -485.0                            | -500                 | +15.0           |
| rect-gardner-clean acq off df +0.25 bn | 10000 | +1250.0                           | +1250                | +0.0            |
| rect-gardner-4dB acq off df +0.25 bn   | 10000 | +1294.0                           | +1250                | +44.0           |
| rect-deriv-clean acq off df +0.25 bn   | 10000 | +584.0                            | +1250                | -666.0          |
| rect-deriv-4dB acq off df +0.25 bn     | 10000 | +990.4                            | +1250                | -259.6          |
| rect-gardner-clean acq off df -0.25 bn | 10000 | -1250.0                           | -1250                | +0.0            |
| rect-gardner-4dB acq off df -0.25 bn   | 10000 | -1202.6                           | -1250                | +47.4           |
| rect-deriv-clean acq off df -0.25 bn   | 10000 | -627.7                            | -1250                | +622.3          |
| rect-deriv-4dB acq off df -0.25 bn     | 10000 | -1044.1                           | -1250                | +205.9          |
| rect-gardner-clean acq off df +0.50 bn | 10000 | +2500.1                           | +2500                | +0.1            |
| rect-gardner-4dB acq off df +0.50 bn   | 10000 | +2543.3                           | +2500                | +43.3           |
| rect-deriv-clean acq off df +0.50 bn   | 10000 | -30.7                             | +2500                | -2530.7         |
| rect-deriv-4dB acq off df +0.50 bn     | 10000 | +299.6                            | +2500                | -2200.4         |
| rect-gardner-clean acq off df -0.50 bn | 10000 | -2500.0                           | -2500                | +0.0            |
| rect-gardner-4dB acq off df -0.50 bn   | 10000 | -2452.7                           | -2500                | +47.3           |
| rect-deriv-clean acq off df -0.50 bn   | 10000 | +13.3                             | -2500                | +2513.3         |
| rect-deriv-4dB acq off df -0.50 bn     | 10000 | -427.7                            | -2500                | +2072.3         |
| rect-gardner-clean acq on df +0.00 bn  | 10000 | +0.0                              | +0                   | +0.0            |
| rect-gardner-4dB acq on df +0.00 bn    | 10000 | +49.3                             | +0                   | +49.3           |
| rect-deriv-clean acq on df +0.00 bn    | 10000 | +0.3                              | +0                   | +0.3            |
| rect-deriv-4dB acq on df +0.00 bn      | 10000 | +3.8                              | +0                   | +3.8            |
| rect-gardner-clean acq on df +0.10 bn  | 10000 | +500.0                            | +500                 | +0.0            |
| rect-gardner-4dB acq on df +0.10 bn    | 10000 | +542.1                            | +500                 | +42.1           |
| rect-deriv-clean acq on df +0.10 bn    | 10000 | +500.8                            | +500                 | +0.8            |
| rect-deriv-4dB acq on df +0.10 bn      | 10000 | +502.7                            | +500                 | +2.7            |
| rect-gardner-clean acq on df -0.10 bn  | 10000 | -500.0                            | -500                 | +0.0            |
| rect-gardner-4dB acq on df -0.10 bn    | 10000 | -453.6                            | -500                 | +46.4           |
| rect-deriv-clean acq on df -0.10 bn    | 10000 | -499.4                            | -500                 | +0.6            |
| rect-deriv-4dB acq on df -0.10 bn      | 10000 | -497.1                            | -500                 | +2.9            |
| rect-gardner-clean acq on df +0.25 bn  | 10000 | +1250.0                           | +1250                | +0.0            |
| rect-gardner-4dB acq on df +0.25 bn    | 10000 | +1294.9                           | +1250                | +44.9           |
| rect-deriv-clean acq on df +0.25 bn    | 10000 | +990.8                            | +1250                | -259.2          |
| rect-deriv-4dB acq on df +0.25 bn      | 10000 | +1132.6                           | +1250                | -117.4          |
| rect-gardner-clean acq on df -0.25 bn  | 10000 | -1250.0                           | -1250                | +0.0            |
| rect-gardner-4dB acq on df -0.25 bn    | 10000 | -1203.1                           | -1250                | +46.9           |
| rect-deriv-clean acq on df -0.25 bn    | 10000 | -1006.5                           | -1250                | +243.5          |
| rect-deriv-4dB acq on df -0.25 bn      | 10000 | -1151.6                           | -1250                | +98.4           |
| rect-gardner-clean acq on df +0.50 bn  | 10000 | +2500.0                           | +2500                | +0.0            |
| rect-gardner-4dB acq on df +0.50 bn    | 10000 | +2512.1                           | +2500                | +12.1           |
| rect-deriv-clean acq on df +0.50 bn    | 10000 | -42.8                             | +2500                | -2542.8         |
| rect-deriv-4dB acq on df +0.50 bn      | 10000 | +90.1                             | +2500                | -2409.9         |
| rect-gardner-clean acq on df -0.50 bn  | 10000 | -2500.0                           | -2500                | +0.0            |
| rect-gardner-4dB acq on df -0.50 bn    | 10000 | -2424.3                           | -2500                | +75.7           |
| rect-deriv-clean acq on df -0.50 bn    | 10000 | +21.8                             | -2500                | +2521.8         |
| rect-deriv-4dB acq on df -0.50 bn      | 10000 | -171.3                            | -2500                | +2328.7         |

## Lifecycle: fallbacks and false lock

Per acquisition-on row (the lifecycle only falls back there), from the same 280000 draws re-run by `envelope.py --lifecycle` and proved equal to `draws.csv` byte for byte. A fallback is the loop leaving TRACKING for ACQUIRING and handing off again. A false lock is the lock flag up at the end of the record on a draw that did not settle: a finding about the lock detector, not about the draws' timing.

| row                                   | draws | fallbacks: 0 | 1    | 2   | 3 or more | did not settle | false lock, of all draws [Wilson 95%] | false lock, of the unsettled        |
| ------------------------------------- | ----- | ------------ | ---- | --- | --------- | -------------- | ------------------------------------- | ----------------------------------- |
| rect-gardner-clean acq on df +0.00 bn | 10000 | 10000        | 0    | 0   | 0         | 0              | 0/10000 = 0.0000 [0.0000, 0.0004]     | n/a                                 |
| rect-gardner-clean acq on df +0.10 bn | 10000 | 10000        | 0    | 0   | 0         | 0              | 0/10000 = 0.0000 [0.0000, 0.0004]     | n/a                                 |
| rect-gardner-clean acq on df -0.10 bn | 10000 | 10000        | 0    | 0   | 0         | 0              | 0/10000 = 0.0000 [0.0000, 0.0004]     | n/a                                 |
| rect-gardner-clean acq on df +0.25 bn | 10000 | 10000        | 0    | 0   | 0         | 0              | 0/10000 = 0.0000 [0.0000, 0.0004]     | n/a                                 |
| rect-gardner-clean acq on df -0.25 bn | 10000 | 10000        | 0    | 0   | 0         | 0              | 0/10000 = 0.0000 [0.0000, 0.0004]     | n/a                                 |
| rect-gardner-clean acq on df +0.50 bn | 10000 | 10000        | 0    | 0   | 0         | 0              | 0/10000 = 0.0000 [0.0000, 0.0004]     | n/a                                 |
| rect-gardner-clean acq on df -0.50 bn | 10000 | 10000        | 0    | 0   | 0         | 0              | 0/10000 = 0.0000 [0.0000, 0.0004]     | n/a                                 |
| rect-gardner-4dB acq on df +0.00 bn   | 10000 | 10000        | 0    | 0   | 0         | 0              | 0/10000 = 0.0000 [0.0000, 0.0004]     | n/a                                 |
| rect-gardner-4dB acq on df +0.10 bn   | 10000 | 10000        | 0    | 0   | 0         | 0              | 0/10000 = 0.0000 [0.0000, 0.0004]     | n/a                                 |
| rect-gardner-4dB acq on df -0.10 bn   | 10000 | 10000        | 0    | 0   | 0         | 0              | 0/10000 = 0.0000 [0.0000, 0.0004]     | n/a                                 |
| rect-gardner-4dB acq on df +0.25 bn   | 10000 | 10000        | 0    | 0   | 0         | 0              | 0/10000 = 0.0000 [0.0000, 0.0004]     | n/a                                 |
| rect-gardner-4dB acq on df -0.25 bn   | 10000 | 10000        | 0    | 0   | 0         | 0              | 0/10000 = 0.0000 [0.0000, 0.0004]     | n/a                                 |
| rect-gardner-4dB acq on df +0.50 bn   | 10000 | 9936         | 64   | 0   | 0         | 292            | 24/10000 = 0.0024 [0.0016, 0.0036]    | 24/292 = 0.0822 [0.0559, 0.1194]    |
| rect-gardner-4dB acq on df -0.50 bn   | 10000 | 9968         | 32   | 0   | 0         | 248            | 11/10000 = 0.0011 [0.0006, 0.0020]    | 11/248 = 0.0444 [0.0249, 0.0777]    |
| rect-deriv-clean acq on df +0.00 bn   | 10000 | 10000        | 0    | 0   | 0         | 39             | 39/10000 = 0.0039 [0.0029, 0.0053]    | 39/39 = 1.0000 [0.9103, 1.0000]     |
| rect-deriv-clean acq on df +0.10 bn   | 10000 | 9927         | 73   | 0   | 0         | 2              | 2/10000 = 0.0002 [0.0001, 0.0007]     | 2/2 = 1.0000 [0.3424, 1.0000]       |
| rect-deriv-clean acq on df -0.10 bn   | 10000 | 9944         | 56   | 0   | 0         | 6              | 6/10000 = 0.0006 [0.0003, 0.0013]     | 6/6 = 1.0000 [0.6097, 1.0000]       |
| rect-deriv-clean acq on df +0.25 bn   | 10000 | 9560         | 431  | 9   | 0         | 2169           | 2121/10000 = 0.2121 [0.2042, 0.2202]  | 2121/2169 = 0.9779 [0.9708, 0.9833] |
| rect-deriv-clean acq on df -0.25 bn   | 10000 | 9558         | 428  | 14  | 0         | 2076           | 2026/10000 = 0.2026 [0.1948, 0.2106]  | 2026/2076 = 0.9759 [0.9684, 0.9817] |
| rect-deriv-clean acq on df +0.50 bn   | 10000 | 10000        | 0    | 0   | 0         | 10000          | 718/10000 = 0.0718 [0.0669, 0.0770]   | 718/10000 = 0.0718 [0.0669, 0.0770] |
| rect-deriv-clean acq on df -0.50 bn   | 10000 | 10000        | 0    | 0   | 0         | 10000          | 836/10000 = 0.0836 [0.0783, 0.0892]   | 836/10000 = 0.0836 [0.0783, 0.0892] |
| rect-deriv-4dB acq on df +0.00 bn     | 10000 | 10000        | 0    | 0   | 0         | 0              | 0/10000 = 0.0000 [0.0000, 0.0004]     | n/a                                 |
| rect-deriv-4dB acq on df +0.10 bn     | 10000 | 9914         | 86   | 0   | 0         | 25             | 21/10000 = 0.0021 [0.0014, 0.0032]    | 21/25 = 0.8400 [0.6535, 0.9360]     |
| rect-deriv-4dB acq on df -0.10 bn     | 10000 | 9953         | 47   | 0   | 0         | 12             | 11/10000 = 0.0011 [0.0006, 0.0020]    | 11/12 = 0.9167 [0.6461, 0.9851]     |
| rect-deriv-4dB acq on df +0.25 bn     | 10000 | 8528         | 1364 | 108 | 0         | 1553           | 644/10000 = 0.0644 [0.0598, 0.0694]   | 644/1553 = 0.4147 [0.3904, 0.4394]  |
| rect-deriv-4dB acq on df -0.25 bn     | 10000 | 8724         | 1189 | 87  | 0         | 1281           | 538/10000 = 0.0538 [0.0495, 0.0584]   | 538/1281 = 0.4200 [0.3932, 0.4472]  |
| rect-deriv-4dB acq on df +0.50 bn     | 10000 | 4424         | 5229 | 347 | 0         | 9960           | 134/10000 = 0.0134 [0.0113, 0.0158]   | 134/9960 = 0.0135 [0.0114, 0.0159]  |
| rect-deriv-4dB acq on df -0.50 bn     | 10000 | 4371         | 5296 | 333 | 0         | 9950           | 144/10000 = 0.0144 [0.0122, 0.0169]   | 144/9950 = 0.0145 [0.0123, 0.0170]  |

## Reproduce

Only this report is kept. Every number regenerates from the C program's seeds:

- commit `b0041d5c8f27188adaf2aed173e1c46cd42802f8` (x86_64); `make validate-ratesync-locktime` runs steady, S1, S2 and the draws into a new folder under `sweeps/`. This run reused the steady and S1 files of an earlier run (commit `b95d9ce7103e`, whose S1 does not depend on the band rule); `make validate-ratesync-locktime RATESYNC_LOCKTIME_ARGS="--reuse <that folder>"` is the command, and the 400 records per setting it re-runs byte for byte prove the reuse. Rerunning without `--reuse` regenerates S1 from the same seeds.

- seed bases: LT_DRAW0 2,000,000,000, LT_STEADY0 3,000,000,000, LT_S1_0 5,000,000,000, LT_S2_0 6,000,000,000, LT_S2B_0 7,000,000,000, LT_PROBE_0 7,006,300,000; each stage's seeds step by 3 per record, and none is in 1,730,600,001 to 1,730,600,400.

- this report: `make report-ratesync-locktime SWEEP=<folder>`; the loop filter output plots: `make envelope-ratesync-locktime SWEEP=<folder>` (and `SWEEP="<folder> --lifecycle"`), which re-run the same draws and refuse unless every draw line equals `draws.csv` byte for byte; one draw's telemetry: `trace.py <folder> <row> <draw>`.

- sha256 of the data this report was drawn from:

    - `draws.csv` `90fcc74c16eddf4d9e79d53a14f77138f7fa6c91b57262b267ccad3059532cdf`
    - `raw/steady.csv` `52d3a89dac422e41f2da789504a93cd391d51d14da59fa706b47c75a2722db52`
    - `raw/band_s1.csv` `2b73501c21df8b51da4b93d91f186269c1612aa36513caec1ed35ea46dc4b5e3`
    - `raw/band_s2.csv` `5ee9a689c290270d9dda145e070c6623389bd5b8d81d33fbdca3fc1124445453`
    - `bands.csv` `a0573b681ee8d7a86a718a61dd9d2bd9db06fc25bf9378d6510e61e5667eec0e`

The first run (commit `b95d9ce7103e`) took `5 x rms` for a noiseless setting's band and STOPPED at S2: rect-deriv-clean had 2 exits in 50,000 records (limit 1); the other settings had rect-gardner-clean 0, rect-gardner-4dB 1, rect-deriv-4dB 0, rrc-gardner-clean 0, rrc-deriv-clean 0. No draws were run. Its folder is not kept; it is the reason for the band rule used here.
