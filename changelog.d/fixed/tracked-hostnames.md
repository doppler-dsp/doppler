- **Tracked files describe a machine by its type, not its name**: the
    measurement pages, records and test notes that named a machine now give
    its CPU, and the pool benchmark record and two measurement scripts no
    longer write a hostname. The tracked-names gate reports entries that are
    clean as one line, and the published benchmark sets up to v0.88.0 keep
    their node by one cutoff instead of a listed line each
    ([#3776](https://github.com/doppler-dsp/doppler/issues/3776)).
