- **`AsyncDsssReceiver` accepts some long rate searches it used to refuse.**
    Its limit on one hand-over estimate is now the most transform points the
    estimate can take, about 2 s on one x86-64 core and up to twice that for
    the longest transforms. The estimator states them
    (`dp_ppe_cost()` in C), and every design v0.94.0 accepted still is
    ([#982](https://github.com/doppler-dsp/doppler/issues/982)).
