- **uv is pinned at 0.14.0** (was 0.13.6), `uv.lock` unchanged, and CI
    installs it with `setup-uv` 10.4.2, which checks every download's
    checksum and keeps no cache on a tag's release build
    ([#4152](https://github.com/doppler-dsp/doppler/issues/4152)).
