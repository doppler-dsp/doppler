- **`make lint` refuses a benchmark rate the report cannot read, and
    published benchmark sets no longer record the machine's hostname.** A
    Python benchmark's rate key is now checked against the keys the report
    reads, so v0.88.0's `MSa/s` would fail on its pull request rather than
    at the release
    ([#3540](https://github.com/doppler-dsp/doppler/issues/3540)). Sets
    from v0.89.0 on leave out `machine_info.node`
    ([#3545](https://github.com/doppler-dsp/doppler/issues/3545)).
