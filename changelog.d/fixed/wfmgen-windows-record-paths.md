- **A `wfmgen --record` with a data file replays on Windows.** A record or
    scene given by a path with backslashes resolved its relative
    `data_from_file` against the working directory, not the record's, and
    was refused; a data file on a named drive was not taken as absolute
    ([#3694](https://github.com/doppler-dsp/doppler/issues/3694)).
