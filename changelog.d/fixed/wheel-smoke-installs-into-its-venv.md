- **The post-release PyPI smoke installs into the venv it imports from.**
    The install named its target only through `VIRTUAL_ENV`, which uv reads
    after `UV_PYTHON`; with the Makefile's own `UV_PYTHON` exported the wheel
    went to another Python, and nine legs of v0.89.0's release run failed on
    a release that was sound
    ([#3651](https://github.com/doppler-dsp/doppler/issues/3651)).
