- **The DSSS receiver tests measure their error rate instead of searching
    for it.** `dp_dsss_test.h`'s `dp_dsss_sync_ber()` aligns once with the BER
    meter's sync and scores there, and returns no rate for a link it cannot
    align. It replaces the best-lag search `dp_dsss_best_ber()`, whose two
    budget-window exemptions are gone
    ([#3396](https://github.com/doppler-dsp/doppler/issues/3396)).
