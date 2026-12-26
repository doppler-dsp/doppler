- **`make bench-ab` calls a row SLOWER or FASTER only when its medians agree.**
    The fastest pass of each side decided alone, so one unusually quick pass
    read as a slowdown, twice in a row on one search benchmark. Such a row is
    UNSETTLED now and does not fail; so is one whose median is over 5 % slower
    while its fastest passes tie. On identical code that halves the false
    SLOWER rows. The table prints the median and the spread, and
    `make bench-ab-replay` replays the rules on saved runs (#4158).
