- **The wfm path rules are pinned by tests**: an absolute data path, a
    record written in the working directory, a dotfile's extension and an
    empty path each have a test that goes red when its rule breaks, and
    `wfm_path_is_rooted` now documents that `\x` and drive-relative `C:x`
    count as rooted on Windows
    ([#3823](https://github.com/doppler-dsp/doppler/issues/3823)).
