- **A C++ program owns a library object in one line.** With
    `<doppler/dp_own.hpp>`, `DP_OWN (pn, create_mls) (0, 1, 15, DP_PN_GALOIS)`
    is a `std::unique_ptr` that frees the object, and a refusal is an
    exception with the library's reason in it. See
    [the install page](docs/install/c.md#from-c)
    ([#4253](https://github.com/doppler-dsp/doppler/issues/4253)).
