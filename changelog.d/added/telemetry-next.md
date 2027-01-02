- **`set_cadence(..., "next")` is telemetry to leave on**: it records the first
    value on each multiple or after it, and an object works out nothing that
    nobody asked for. At a slow cadence, 10 rows a second, it costs the 415
    receiver up to 3.2 %, a pool of them up to 3.3 % and anything else less than
    1 %. `"change"` records a probe only when its value differs
    ([#4309](https://github.com/doppler-dsp/doppler/issues/4309)).
