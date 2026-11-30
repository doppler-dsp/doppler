- **A matched converter's outputs as a linear map.**
    `dp_RateConverter_output_model()` gives, from the converter's tables,
    each output's response to the neighboring symbols and the outputs'
    noise covariance, which is what a timing detector's statistics are
    computed from ([design](docs/design/ratesync-timing.md)).
