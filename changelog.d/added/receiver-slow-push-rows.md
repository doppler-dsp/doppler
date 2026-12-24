- **The async DSSS receiver's slow pushes have benchmark rows**
    ([#3972](https://github.com/doppler-dsp/doppler/issues/3972)): the push
    that finds a signal, the one that starts tracking and the one that ends a
    dwell, each typical and worst, at 2.2 and 2.8 GHz, on one thread and on
    the default of every core. The search has a row for a whole dwell fed
    4,096 samples at a time.
