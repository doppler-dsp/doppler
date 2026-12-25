- **A refused send no longer leaves its timestamp for the next one.** After
    `send(..., timestamp_ns=t)` was refused, for a wrong dtype, an empty
    frame or one too large, the next send went out stamped `t`. In C the
    same held for `dp_ctx_set_timestamp_ns()` before an empty or too large
    frame ([#2063](https://github.com/doppler-dsp/doppler/issues/2063)).
