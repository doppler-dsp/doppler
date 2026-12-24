- **`Ccsds415Receiver` and `Ccsds415Pool` take the capture's `sample_rate`**
    ([#3999](https://github.com/doppler-dsp/doppler/issues/3999)), and so does
    `ccsds415_scene()`; 11 MSa/s by default, so Python callers change nothing
    ([guide](docs/guide/dsss-receivers.md)). C callers add an argument, and
    `DP_CCSDS_415_FS` keeps what they had: `sample_rate` goes before `why` in
    `dp_ccsds_415_rx()`, `dp_async_dsss_receiver_create_ccsds415()` and
    `dp_async_dsss_pool_create_ccsds415()`, and last in
    `dp_ccsds_415_scene()`. `DP_CCSDS_415_RX_FC_MAX` is now a macro of the
    rate, `DP_CCSDS_415_RX_FC_MAX(DP_CCSDS_415_FS)`.
