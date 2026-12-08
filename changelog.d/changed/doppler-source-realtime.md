- **`doppler-source` now sends in real time by default, at `--fs`.** It used
    to send as fast as the broker stored blocks, so a consumer that could
    not keep up left a backlog on the broker's disk. The `tone` block of
    `doppler compose` changes too. Pass `--no-realtime` to `doppler-source`
    for the old behavior. On exit it logs how many blocks were late. SIGTERM
    and Ctrl-C end a pacing wait early.
