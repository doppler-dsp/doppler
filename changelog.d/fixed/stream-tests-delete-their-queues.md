- **The stream tests delete the work queues they make, and a suite that
    leaves one fails**: thirteen tests (two in C, eleven in Python) left a
    `DP_WORK_*` JetStream stream on the broker every run, 472 of them on one
    machine before `make nats-purge`. Each now deletes its queue on every
    exit path (`owns_work_queue()` in Python, `dp_ctx_delete_stream()` in
    C), and `make test`, `make test-python` and the three sanitizer suites
    run under `scripts/nats_streams.py --around`, which fails a passing run
    that left one and names it
    ([#3908](https://github.com/doppler-dsp/doppler/issues/3908)).
