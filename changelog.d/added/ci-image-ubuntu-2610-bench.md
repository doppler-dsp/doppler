- **The CI image gains an Ubuntu 26.10 base, and its `bench` group installs GCC
    16.** `[bench.apt]` makes `gcc-16` and `g++-16` the compiler through
    `update-alternatives`, so `cc`, `c++` and `gcc` resolve to GCC 16 on that
    base only. Each base's pinned hash covers its own inputs, so adding this
    base moves no other base's pin.
