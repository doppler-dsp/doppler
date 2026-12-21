- **The async DSSS receiver's report reads its harnesses strictly**: its
    validator zipped each CSV row onto its header, so a readable line the
    lock harness printed inside the `ramp` block became a misnamed row of
    `data/ramp.csv`. It now uses the shared strict reader, and the four
    receiver harnesses print their text to stderr under `--emit`
    ([#3801](https://github.com/doppler-dsp/doppler/issues/3801)).
