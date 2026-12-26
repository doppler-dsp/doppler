- **`StateFilter.settle_time()` and `CarrierNda.settle_time`** say how long
    the loop takes to settle from a phase step, to 2 %, at either order and with
    the detector's delay counted. At one bandwidth a third-order loop takes over
    twice as long as a second-order one. A loop that is off, not stable, or so near
    its edge that it takes over a million updates, reads infinity
    ([guide](https://doppler-dsp.github.io/doppler/guide/tracking-loops/),
    [#982](https://github.com/doppler-dsp/doppler/issues/982)).
