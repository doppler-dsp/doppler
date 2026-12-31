- **One stop ends `read_follow()`; `Reader.follow_grace_ms` is gone.** It kept
    waiting for the writer to close after the first Ctrl+C, and a second one
    ended it. Delete the line that sets `follow_grace_ms`; to read a tail that
    is written after the stop, call `resume()` and read again.
    `Interrupt.interrupted()` is 0 or 1 now, and no longer counts to 2. In C the
    same holds for `dp_wfm_reader_set_follow_grace_ms()`,
    `dp_wfm_reader_get_follow_grace_ms()` and `dp_interrupted()`
    ([#4269](https://github.com/doppler-dsp/doppler/issues/4269)).
