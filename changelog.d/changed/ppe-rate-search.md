- **`PolynomialPhaseEstimator` searches chirp rates about 8 times faster**, so
    the longest search a CCSDS 415.1 receiver makes takes less time than the
    signal it reads: 1,085 rates in 47 ms on one x86-64 core, was about 390.
    [How, and what it can cost](docs/design/ppe.md)
    ([#4148](https://github.com/doppler-dsp/doppler/issues/4148)).
