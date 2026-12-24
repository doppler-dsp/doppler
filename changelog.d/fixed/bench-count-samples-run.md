- Four C benchmarks credited samples they did not run, or left out some they
    did (#3986). Samples a second read 25 % high at `resamp`'s `block=819200`,
    0.8 % high at `HalfbandDecimator`'s and `HalfbandDecimatorR2C`'s
    `block=32768` and `block=65536`, and 0.3 % low at `buffer`'s `chunk=1000`.
