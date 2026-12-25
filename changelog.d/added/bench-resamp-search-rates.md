- The `resamp` benchmark has a row at each rate the CCSDS 415.1-B-1 search
    resamples by, 0.58504 and 0.74459 (#3986). Its four `block=819200` rows
    now count the samples they run; before, they counted 25% too many, so
    those rows read 20% slower than in 0.92.0 at the same speed.
