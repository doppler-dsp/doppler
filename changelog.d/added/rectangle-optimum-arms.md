- **A matched rectangle can be built on its optimum arms.**
    `dp_RateConverter_create_matched_scaled()` takes `RC_ARM_SYMBOL` or
    `RC_ARM_UNIT_NOISE`: each arm is solved from the converter's own
    response ahead of it, and the group delay reads the arms' designed
    position. The default, `RC_ARM_SAMPLED`, is unchanged
    ([design](docs/design/ratesync-timing.md)).
