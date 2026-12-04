- **`RateSync` has an opt-in derivative timing detector.**
    `ted="derivative"` (`RATESYNC_TED_DERIVATIVE`) reads the converter's
    derivative bank at the on-time strobe and divides by its slope from the
    converter's tables; Gardner stays the default and is unchanged. It is not
    certified, does not start itself, and its delivered bandwidth is not
    measured ([guide](docs/guide/tracking-loops.md#the-derivative-detector-opt-in-not-certified),
    #3525, #3526). The detector is a reject key in the loop's state blob, so
    the blobs that nest it move up a version (RateSync 4, MpskRxLoops 8,
    MpskReceiver 8, DsssReceiver 7, AsyncDsssReceiver 25, AsyncDsssPool 9).
