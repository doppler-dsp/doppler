- **`AsyncDsssReceiver`, `AsyncDsssPool` and the `Ccsds415` classes read
    frames themselves.** `frames()` gives each good frame, `frame_data()` and
    `frame_bits()` its data and its bits, `good_frames`, `bad_frames` and
    `fer()` the count and the frame error rate with its interval, and `enough`
    says when that is known well enough. Every argument given at the create
    reads back as a property
    ([Reading Frames](https://doppler-dsp.github.io/doppler/guide/reading-frames/#frames-straight-from-a-receiver),
    [#4214](https://github.com/doppler-dsp/doppler/issues/4214)).
