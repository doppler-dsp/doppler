- **`lock_combine`: one lock answer from several flags**
    ([#4046](https://github.com/doppler-dsp/doppler/issues/4046)):
    `dp_lock_combine_size()` sets every flag's verify counts so that the answer
    drops falsely at most once in 1,000 spans of 600 s, and reports how long a
    real loss takes to show. `dp_lock_combine()` reads the answer and which
    flags are down.
