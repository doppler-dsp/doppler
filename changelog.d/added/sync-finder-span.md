- **`SyncFinder.find()` takes a `span`, for a marker that repeats.** An
    alternating run ahead of a start word is within tolerance before its true
    offset, and the search stopped there. With a span it returns the offset
    with the fewest errors. In C it is the new `dp_syncword_find_span()`;
    `dp_syncword_find()` is unchanged
    ([#3978](https://github.com/doppler-dsp/doppler/issues/3978)).
