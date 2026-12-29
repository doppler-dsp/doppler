- **`validate_mpsk_receiver_dttl --gaps`** is the new name of `--frames`. What
    it sends has the code-only gaps of a 415.1-B-1 link and no frame: no start
    sequence and no header. The rows are the same, and the MpskReceiver report
    that reads them calls them gaps too
    ([#4224](https://github.com/doppler-dsp/doppler/issues/4224)).
