- **A pool with a receiver free costs up to a quarter less.** On two or more
    threads the search runs beside the receivers instead of before them, and
    before them, on workers of its own, only in the step where a dwell ends.
    Results are the same to the byte. `threads` may now run one worker more
    than there are receivers: the search is one more task
    ([#3359](https://github.com/doppler-dsp/doppler/issues/3359)).
