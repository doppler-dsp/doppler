- **Each row of `DsssBurstReceiver.events()` says how hard the frame's code
    had to work:** `checked`, `units`, `ok`, `corrected` and `symbols`, as
    `FrameDesc.check()` counts them. `symbols` climbs before frames are lost
    ([DSSS Receivers](https://doppler-dsp.github.io/doppler/guide/dsss-receivers/),
    [#4226](https://github.com/doppler-dsp/doppler/issues/4226)). In C,
    `dp_wfm_frame_rx_total()` sums one frame's counts over its stages.
