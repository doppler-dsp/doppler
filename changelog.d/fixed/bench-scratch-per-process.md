- **Two copies of the benchmark suite can run at once.** The `wfm_reader`
    benchmark wrote its captures to fixed paths under `/tmp`, so a second
    copy truncated the first one's file mid-read and it crashed. Each
    process now writes its own files, and `make lint` refuses a fixed
    `/tmp/` path in any benchmark
    ([#3640](https://github.com/doppler-dsp/doppler/issues/3640)).
