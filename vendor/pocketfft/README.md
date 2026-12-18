# pocketfft (C99), vendored

Martin Reinecke's pure-C99 pocketfft, BSD-3-Clause (`LICENSE.md`,
Copyright (C) 2010-2019 Max-Planck-Society), compiled into `fft_core` by
`native/src/fft/CMakeLists.txt`.

**Upstream revision.** <https://github.com/mreineck/pocketfft>, branch
`master`: `pocketfft.c` as of c314ef4 (2018-11-13), its last change,
unchanged through 81d171a (2019-05-10), and `pocketfft.h` and
`LICENSE.md` at 81d171a. Before the changes below, the vendored files
differed from those only by change 1, checked by diff on 2026-12-17.

Every doppler change is marked in the source with a `doppler:` comment.
There is one:

1. **The header's name.** Upstream's `pocketfft.h` is `pocketfft_c99.h`
   here, and `pocketfft_c99.c` includes it as `"pocketfft/pocketfft_c99.h"`,
   so it does not collide with doppler's own
   `native/inc/doppler/pocketfft/pocketfft.h`.

## Re-vendoring

1. Copy upstream's `pocketfft.c` over `pocketfft_c99.c`, `pocketfft.h`
   over `pocketfft_c99.h` and `LICENSE.md` over `LICENSE.md`, and redo
   change 1 (the include).
2. Run `make test`.
