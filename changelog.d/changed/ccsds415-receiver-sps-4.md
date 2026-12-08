- **The 415.1-B-1 receiver demodulates at 4 samples a symbol.**
    `dp_ccsds_415_rx()` sets `sps` 4, where it was 8, and the demodulator's
    `m_out` follows at 4; `Ccsds415Receiver` and `Ccsds415Pool` build with
    it. `AsyncDsssReceiver`'s own default stays 8. A state blob from an
    `sps` 8 receiver is refused.
