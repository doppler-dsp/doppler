- **CI now proves the Windows path needs no installed Python.** The
    plain-PowerShell job takes the runner's Pythons away and puts the
    Microsoft Store's python3 stub on PATH. It then fails unless `make`
    built on the Python that uv installed
    ([#3694](https://github.com/doppler-dsp/doppler/issues/3694)).
