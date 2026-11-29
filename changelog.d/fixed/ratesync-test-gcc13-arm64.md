- **The RateSync state test builds clean under gcc 13 on arm64.** Its
    two output symbols are initialized where they are declared, so gcc
    13's `-Wmaybe-uninitialized` no longer fires on a read the step's own
    return value guards (`test_ratesync_core.c`).
