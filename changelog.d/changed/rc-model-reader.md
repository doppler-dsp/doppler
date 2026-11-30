- **The output model and the eyes of a matched RateConverter no longer
    rebuild their tables on every call.** A private reader builds the stages'
    response, the root-raised cosine's pulse table and the noise table once
    for a group of output-model reads, and refuses a read once the converter
    has changed. The one-call functions give the same bytes as before, and
    create and `set_rate()` are unchanged
    ([#3514](https://github.com/doppler-dsp/doppler/issues/3514)).
