- **A matched rectangle can be built on its optimum arms.**
    `MatchedRateConverter(arms="symbol")` or `arms="unit_noise"`
    (`dp_RateConverter_create_matched_scaled()` with `RC_ARM_SYMBOL` or
    `RC_ARM_UNIT_NOISE` in C) solves each arm from the converter's own
    response ahead of it, and the group delay reads the arms' designed
    position. The default, `arms="sampled"`, is unchanged
    ([design](docs/design/ratesync-timing.md)).
