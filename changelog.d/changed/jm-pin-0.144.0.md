- **just-makeit pin 0.142.0 → 0.144.0.** A class's docstring now carries the
    prose of its C header, so `help(MatchedRateConverter)` says what the object
    does and where its input must stay, not only its parameters. The type stub
    of `LockCombine` marks its optional flags `= None`, as the constructor
    always took them.
