- **A 415 receiver lets go of a lock on the wrong carrier.** After another signal has
    crossed it, `Ccsds415Receiver`, alone or in `Ccsds415Pool`, could stay half the
    symbol rate off its carrier for minutes, with its symbol lock up. It now also lets
    go once `status().carrier_locked` has been 0 for 3 s without a break, and searches
    again. `fade_hold_s=0` still never lets go. In C, set the time on any
    receiver with `dp_async_dsss_receiver_configure_carrier_hold()`
    ([#4180](https://github.com/doppler-dsp/doppler/issues/4180)).
