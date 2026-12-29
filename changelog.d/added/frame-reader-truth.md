- **`FrameReader` tells the true error rates on a test bench.** Say what is
    sent, with `set_truth_pn(9)` for a PN9 or `add_truth(data)` for each frame.
    `true_ber()` and `true_fer()` then compare every frame with it, bad and
    missed ones included. `compared()` has a row for each frame, and
    `truth_counts()` says what could not be told
    ([Reading Frames](docs/guide/reading-frames.md#the-true-rates-on-a-test-bench),
    [#4214](https://github.com/doppler-dsp/doppler/issues/4214)).
