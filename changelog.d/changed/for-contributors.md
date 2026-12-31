- **For contributors.** `make bench-pool` times the pool on two real moments;
    the FFT benchmark takes a fortieth of the time, and its 256-point rows are
    not comparable with v0.95.0's
    ([#4274](https://github.com/doppler-dsp/doppler/issues/4274)). `make lint`
    refuses a frame found by hand and counts each benchmark group's rows. The
    pinned `nats-server` is 2.10.25, and Windows CI runs the `nats://` tests
    ([#3907](https://github.com/doppler-dsp/doppler/issues/3907)).
    `make cxx-headers-check` works with clang 23
    ([#4261](https://github.com/doppler-dsp/doppler/issues/4261)).
