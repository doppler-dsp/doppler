- **A saved `BerMeter` goes on scoring, and only against its own truth.** Its
    state blob carries the alignment and the last verdict now, not only the
    counts: give the restored meter the same symbols with `set_truth()`.
    After installing a different truth, on any meter, call `align()` or
    `measure()` before `score()`. It used to score at the old lag; it counts
    nothing now, and `align_refusal` reads `"wrong_truth"`
    ([#4110](https://github.com/doppler-dsp/doppler/issues/4110)).
