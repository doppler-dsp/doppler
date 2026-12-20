- **On Windows, `make` no longer needs a system Python or a Git Bash.** The
    Makefile runs its scripts on uv's interpreter and finds Git's `sh.exe`
    itself, or stops and names it
    ([#3694](https://github.com/doppler-dsp/doppler/issues/3694)).
