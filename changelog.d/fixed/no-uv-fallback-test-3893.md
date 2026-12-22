- **The test of make's no-uv Python fallback runs the interpreter make
    chose**: it looked for "python3" in the path, and failed on a Windows box
    whose Python is `python.exe`
    ([#3893](https://github.com/doppler-dsp/doppler/issues/3893)).
