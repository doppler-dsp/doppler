- **The payload-BER trial reads a genie and the timing error.**
    `validate_payload_ber_trial` decides each symbol with the truth's chips
    and carrier, nothing acquired or tracked: its band loss, 0.35 dB at
    2.2 GHz and 0.71 dB at 2.8 GHz, is the receiver's floor. It also reads
    each strobe's place in its symbol, whose spread over 5 s trials is
    DTTL's open-loop prediction to within 1 %
    (`validate_ratesync_pulse_model` measures the figure at the
    receiver's plan). Four gates pin the genie and one the meter's zero
    ([#3586](https://github.com/doppler-dsp/doppler/issues/3586)).
