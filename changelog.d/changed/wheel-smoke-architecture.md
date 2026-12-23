- **`make wheel-smoke` and `make release-smoke-pypi` fail on Windows when the
    installed wheel is not for the architecture asked for.** An x64 Python also
    runs on Windows on Arm, and the smoke then passed on the x64 wheel.
