- **An upgrade with `jrx get-doppler` no longer takes other programs' files
    away.** In a prefix they share, such as `/usr/local`, it moved all of
    `include/`, `lib/` and `bin/` into its backup, and the next upgrade
    deleted that backup. Now only files that doppler installed are touched.
    **If you upgraded once in such a prefix, your files are in
    `<prefix>/.get-doppler-backup`: copy back what you miss before you run an
    earlier `get-doppler` again.** The new one never touches that folder
    ([#4290](https://github.com/doppler-dsp/doppler/issues/4290)).
