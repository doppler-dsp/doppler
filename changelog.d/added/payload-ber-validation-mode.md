- **A per-trial payload-bit record and summary for the DTTL BER plan.**
    `validate_payload_ber_trial` writes one trial's per-frame record, with
    the raw BER as the headline and the first payload symbols after each
    frame's gap counted on their own. `summarize_payload_ber.py` prints one
    row per SNR, with intervals over trials. Four gates run under
    `make test-sweep`: the mapping proof and its slip, and the gap-recovery
    check and its disturbed case. Not citable until the receiver's polarity
    fix and the DTTL build land.
