- **On Windows, `make` works from a plain PowerShell.** It needs no system
    Python, Git Bash or Developer PowerShell: the Makefile runs its scripts on
    uv's interpreter, finds Git's `sh.exe`, picks clang-cl and Ninja, and loads
    the MSVC environment, or stops and names what is missing
    ([#3694](https://github.com/doppler-dsp/doppler/issues/3694)).
