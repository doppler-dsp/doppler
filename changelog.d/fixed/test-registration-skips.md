- **No configuration drops a C test without a word**: a test that cannot
    run on a configuration is registered there as a skip that prints why
    (`dp_test_not_here`), so every build lists the same test names;
    `make lint` refuses an `if()` that registers a test in one branch only,
    a configure run by make fails when the Python a test needs does not
    run, and `make test` closes by counting the skips ctest's percentage
    includes. Windows' C suite gets a Python path CMake can run and runs
    the wfmgen flag matrix it had been leaving out
    ([#3821](https://github.com/doppler-dsp/doppler/issues/3821),
    [#3911](https://github.com/doppler-dsp/doppler/issues/3911)).
