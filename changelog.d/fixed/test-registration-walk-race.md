- **The test-registration gate no longer races a scratch build tree another
    test removes**: its walk skips build trees, hidden and vendored
    directories by name before opening them, and a directory that vanishes
    after it was listed is skipped, so a parallel `make test-python` cannot
    fail it with `FileNotFoundError`
    ([#3911](https://github.com/doppler-dsp/doppler/issues/3911)).
