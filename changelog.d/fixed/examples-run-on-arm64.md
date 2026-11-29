- **The Python examples run on arm64 in CI.** They ran on x86_64 only,
    so `mpsk_receiver_demo.py`'s lock check, which failed on aarch64
    before the rectangle bank's dead zone was removed, went unseen by CI.
    The arm64 job now runs `make test-examples-python`
    ([#3358](https://github.com/doppler-dsp/doppler/issues/3358)).
