- **A per-trial payload-bit record and summary for the DTTL BER plan.**
    `validate_payload_ber_trial` sends the 415.1-B-1 period a user sends
    (gap, dot pattern, start sequence, TC frame) and writes one trial's
    per-period record: the TC frame's raw BER as the headline, its first
    symbols counted on their own, and the dot pattern's errors beside them.
    `summarize_payload_ber.py` prints one row per SNR, with intervals over
    trials. Four gates run under `make test-sweep`: the mapping proof and
    its slip, and gap recovery with a disturbed loop, against the same
    trial with the dot pattern removed. Not citable until the receiver's
    polarity fix and the DTTL build land.
