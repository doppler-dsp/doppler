- **`LockCombine`: one lock answer from several locks**
    ([#4046](https://github.com/doppler-dsp/doppler/issues/4046)). `watch()` a
    receiver's tracking objects, then read `locked` and `down`; no numbers are
    asked. `size()` chooses the verify counts so the answer drops falsely at
    most once in 1,000 spans of 600 s, and `report()` says what they give. In C:
    `dp_lock_combine()` and `dp_lock_combine_size()`.
    [Guide](docs/guide/lock-detection.md#one-answer-from-several-locks).
