- On Windows, `jrx install-deps -Group nats` installs the `nats-server` that
    CI tests with, on x64 and on Arm, and every Windows CI job that runs the C
    suite now runs the four `nats://` tests instead of skipping them
    ([#3907](https://github.com/doppler-dsp/doppler/issues/3907)).
