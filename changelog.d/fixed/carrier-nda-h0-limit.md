- **The `CarrierNda` report no longer fails on some machines by the luck of
    one noise draw.** Its limit on the lock statistic's spread under noise
    compared two single draws with a slack of about one standard deviation. It
    now takes the mean over 19 draws against its own standard error, a count
    derived to catch a 2 % narrowing
    ([#2882](https://github.com/doppler-dsp/doppler/issues/2882)).
