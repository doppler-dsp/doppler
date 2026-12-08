- **`doppler.wfm.zadoff_chu(u, n_zc)` builds a Zadoff-Chu sequence.**
    3GPP's definition at either parity, up to `2**20`; a root not coprime
    to the length is refused by name. The LTE primary sync signal is the
    length-63 sequence less index 31. Every hand-typed copy in tests,
    validators, header examples and the
    [acquisition guide](docs/guide/acquisition.md) now calls it (C:
    `dp_wfm_zadoff_chu`).
