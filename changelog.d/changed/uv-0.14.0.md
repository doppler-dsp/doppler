- **uv is pinned at 0.14.0** (was 0.13.6), `uv.lock` unchanged. CI installs
    it with `setup-uv` 10.4.2, which refuses a download whose checksum is
    missing or wrong, and keeps no cache on a tag's release build
    ([#4152](https://github.com/doppler-dsp/doppler/issues/4152)).
