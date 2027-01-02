- **A receiver pool reports telemetry on any number of workers.** `AsyncDsssPool` and
    `Ccsds415Pool` had to run on one worker with a context attached. Now it is the same call
    and the same one context, and the records, their order and what a full ring drops do
    not depend on the number of workers. One sample number can: a change that a full ring
    dropped, if `flush()` writes it straight after a restore
    ([#2547](https://github.com/doppler-dsp/doppler/issues/2547)).
