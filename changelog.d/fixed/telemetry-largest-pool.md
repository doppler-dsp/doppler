- **Telemetry on a pool of more than seven receivers.** One context held 512
    probes, so `AsyncDsssPool.set_telemetry()` refused 8 receivers or more. It
    now holds the largest pool, 16, with every probe on
    ([#4177](https://github.com/doppler-dsp/doppler/issues/4177)).
