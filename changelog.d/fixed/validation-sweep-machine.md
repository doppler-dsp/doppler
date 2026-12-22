- **The async DSSS receiver's sweep record names its machine by CPU**:
    `--sweep` wrote the hostname into two tracked data files and the report
    repeated it; it now writes the CPU model the record stamps use, and the
    tracked-names gate refuses tracked code that reads the hostname, in CI
    too ([#3858](https://github.com/doppler-dsp/doppler/issues/3858)).
