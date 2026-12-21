- **A validator says what it did to `results.md`**: `python validate.py`
    printed "wrote results.md" even when `build()` returned before writing
    it. It now says wrote, unchanged, or did not write and why, and exits 1
    when it did not write
    ([#3799](https://github.com/doppler-dsp/doppler/issues/3799)).
