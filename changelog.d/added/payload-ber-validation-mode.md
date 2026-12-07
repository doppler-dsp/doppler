- **A per-trial payload-bit record and summary for the DTTL BER plan.**
    `validate_payload_ber_trial` sends the 415.1-B-1 period a user sends
    (gap, dot pattern, start sequence, TC frame) and writes one trial's
    per-period record: the TC frame's raw BER as the headline, its first
    symbols counted on their own, the dot pattern's errors, and whole-symbol
    slips read from the receiver's strobe-time probe. Each trial reads one
    of four recovery verdicts: slipped, destroyed, degraded or recovered.
    `summarize_payload_ber.py` prints one row per SNR, with intervals over
    trials and the slipped-trial count. Six gates run under
    `make test-sweep`: the mapping proof and its slip; gap recovery with
    the dot pattern, against the same trial without it; and the slip
    count's forced slip, against the same trial undisturbed.
