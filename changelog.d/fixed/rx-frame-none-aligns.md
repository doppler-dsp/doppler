- **`validate_rx_frame_fer`'s unframed baseline aligns, and `--check` holds
    it.** `RX_FRAME_NONE` repeated every 304 bits, inside the 401-lag
    alignment search, so each marker fitted at two lags and none of its 60
    bursts could be scored. It now runs its register's whole 2047-bit
    period, aligns in every burst, and measures 0.07 dB from theory (#4114).
