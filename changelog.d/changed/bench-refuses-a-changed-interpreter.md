- **The release benchmark refuses an interpreter the last published set was
    not measured on.** `make bench-interleaved` checks the `.venv` its builds
    made, and `make bench-publish` checks the snapshot it stamps, against the
    newest published set's `python_version` and `python_compiler`, after the
    builds and before the first pass. A difference refuses, naming both;
    `BENCH_PYTHON_CHANGE=1` on the make command publishes the change on
    purpose and records it in `doppler_meta.interpreter_changed`
    ([#3648](https://github.com/doppler-dsp/doppler/issues/3648)).
