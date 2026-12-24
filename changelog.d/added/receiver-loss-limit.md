- **`Ccsds415Receiver` states its loss: within 1 dB of the BPSK bound**, at
    99% confidence at each of Es/N0 4, 5, 6 and 7 dB, at 2.2 and 2.8 GHz,
    with the carrier moving at R_env, from when every lock flag is up and the
    polarity is declared until a slip ([#3157](https://github.com/doppler-dsp/doppler/issues/3157)).
    `validate_async_dsss_receiver_ber --check` holds the 4 dB floor at both
    carriers to it on every push, and shows the limit can be missed. The
    report gains a histogram of the loss per burst, and
    `make validate-async-receiver-ber` re-records its sweep.
