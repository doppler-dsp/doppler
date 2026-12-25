- **Size a lock from its own numbers.** `lock_interval` on `Dll`, `CarrierNda`
    and `RateSync` is the samples between two lock decisions, which
    [`LockCombine`](docs/guide/lock-detection.md) asks for.
    `detection.det_ratio_lock_len()` gives the shortest block that detects a
    signal and whose threshold stays under a level you name, so a strong
    signal a few degrees off still locks
    ([#4098](https://github.com/doppler-dsp/doppler/issues/4098)).
