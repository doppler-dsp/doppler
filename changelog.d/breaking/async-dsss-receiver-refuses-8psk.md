- **AsyncDsssReceiver refuses `m = 8` at create.** Its DTTL timing decides
    each rail by its sign, which is the nearest decision for BPSK and QPSK but
    not for 8PSK. `m = 2` and `m = 4` are unchanged.
