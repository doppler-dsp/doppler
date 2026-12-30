- **The check for C++ linkage in the installed headers works with clang 23.**
    A new word in that compiler's output made it find nothing in any header.
    `make cxx-headers-check` now fails when it cannot read a compiler's output
    ([#4261](https://github.com/doppler-dsp/doppler/issues/4261)).
