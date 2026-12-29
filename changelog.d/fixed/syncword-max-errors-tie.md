- **A marker's tolerance no longer depends on a last digit.** Asked for the
    rate of one tolerance as its limit, `dp_syncword_max_errors()` could give
    one error less, on some platforms and not on others. A rate that is the
    limit now meets it. No other answer changes
    ([#4214](https://github.com/doppler-dsp/doppler/issues/4214)).
