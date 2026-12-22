- **`make check-artifact-licenses` works on a Linux newer than the manylinux
    tags**: it judges the wheel and sdist it builds, even when the wheel's repair
    fails, and no longer reads `dist/` unless given it. `make wheel` still fails
    there, and says where to build a wheel others can install
    ([#3929](https://github.com/doppler-dsp/doppler/issues/3929)).
