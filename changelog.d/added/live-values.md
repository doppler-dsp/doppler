- **A running C program can show its receivers' state to another program.**
    `dp_live` publishes named values five times a second, in a small file
    that any program on the machine can read, and
    `dp_async_dsss_receiver_live()` and `dp_async_dsss_pool_live()` set a
    receiver's: lock, C/N0, Doppler, code phase, frames and their fields.
    [How to use it](docs/guide/dsss-receivers.md#live-values)
    ([#4303](https://github.com/doppler-dsp/doppler/issues/4303)).
