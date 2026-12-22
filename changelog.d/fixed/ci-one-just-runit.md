- **CI uses one pinned just-runit commit in every job**: the Linux and macOS
    jobs took whatever its main branch held, so a push there could fail every
    pull request here
    ([#3938](https://github.com/doppler-dsp/doppler/issues/3938)).
