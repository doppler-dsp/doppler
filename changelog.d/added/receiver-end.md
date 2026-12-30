- **`end()` on `AsyncDsssReceiver`, `AsyncDsssPool` and the `Ccsds415`
    classes: the recording is over.** A frame that ends with the recording
    comes out, instead of staying in the receiver, and one that failed its
    check is counted. One the recording stops in is in no count. So
    `good_frames`, `bad_frames` and `fer()` are final. Read `frames()` once more after it
    ([Reading Frames](https://doppler-dsp.github.io/doppler/guide/reading-frames/#frames-straight-from-a-receiver),
    [#4214](https://github.com/doppler-dsp/doppler/issues/4214)).
