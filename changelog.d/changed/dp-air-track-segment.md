- **The measurement scene finds its track's segment by bisection.** `dp_air`
    scanned the carrier/level track from its first knot for every sample, so
    a 24 s scene took 65 s to generate; it now takes 15 s, with the same
    stream bit for bit (`test_dp_air`). Test infrastructure only.
