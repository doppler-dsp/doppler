- **The M-PSK receiver page's noise-only lock numbers are re-measured, by
    an example that prints and asserts them.** `mpsk_lock_noise_demo.py`
    measures the carrier lock statistic on noise at M = 2, 4 and 8 and
    checks its spread against the analytic `σ_H0`; the flag went high 0 of
    100 times at every order. The values no current code can re-run (the
    raw-against-limited d′ table, one slewing trial's SER) are marked as
    dated records
    ([#3539](https://github.com/doppler-dsp/doppler/issues/3539)).
