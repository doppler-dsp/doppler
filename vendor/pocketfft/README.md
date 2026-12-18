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
There are two:

1. **The header's name.** Upstream's `pocketfft.h` is `pocketfft_c99.h`
   here, and `pocketfft_c99.c` includes it as `"pocketfft/pocketfft_c99.h"`,
   so it does not collide with doppler's own
   `native/inc/doppler/pocketfft/pocketfft.h`.
2. **The complex passes are a template** (#3746 item 8). Upstream's block
   from `#define PMC(` through the `#undef PMC` after `pass_all` lives in
   `pocketfft_cpass.inc`, with its types and names made parameters, and
   `pocketfft_c99.c` includes it where the block was, over `double`
   exactly as upstream has it.
## Re-vendoring

1. Copy upstream's `pocketfft.c` over `pocketfft_c99.c`, `pocketfft.h`
   over `pocketfft_c99.h` and `LICENSE.md` over `LICENSE.md`, and redo
   change 1 (the include).
2. Redo change 2 mechanically. Cut the block from `#define PMC(` through
   the `#undef PMC` after `pass_all` into `pocketfft_cpass.inc`, under its
   header comment, and in that block:
   - `cmplx` becomes `PF_W` where it holds a twiddle (the `wa` and `csarr`
     parameters, `wal` and its `RALLOC`, `xwal`, `xwal2`, `wa0..wa2` and
     the `(cmplx){...}` literals), and `PF_C` everywhere else;
   - `double` becomes `PF_E` in `ROT90`'s and `ROTM90`'s `tmp_` and
     `MULPMSIGNCEQ`'s `xtmp`, and `PF_S` everywhere else;
   - each of `pass2b` … `pass11`, `passg` and `pass_all` becomes
     `PF_NAME(name)`, and `pass_all`'s `cfftp_plan plan` becomes
     `PF_PLAN plan`;
   - the macros upstream leaves defined are `#undef`'d at the end, with
     the six parameters.

   In `pocketfft_c99.c`, the block is replaced by the six `#define`s for
   double and the `#include "pocketfft_cpass.inc"`.
3. **Prove the double build unchanged.** Compile the new upstream file
   untouched and the re-vendored one with the flags `build/` uses for
   `pocketfft_c99.c` (in `compile_commands.json`), disassemble both
   with `objdump -d --no-show-raw-insn`, strip the addresses and symbol
   annotations, and compare: they must be identical. Making the
   template (2026-12-17) gave identical code for all 60 functions on
   aarch64 with GCC 15.2 at `-O3 -ffast-math`.
4. Run `make test`.
