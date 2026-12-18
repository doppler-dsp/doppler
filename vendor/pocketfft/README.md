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
There are three:

1. **The header's name.** Upstream's `pocketfft.h` is `pocketfft_c99.h`
   here, and `pocketfft_c99.c` includes it as `"pocketfft/pocketfft_c99.h"`,
   so it does not collide with doppler's own
   `native/inc/doppler/pocketfft/pocketfft.h`.
2. **The complex passes are a template** (#3746 item 8). Upstream's block
   from `#define PMC(` through the `#undef PMC` after `pass_all` lives in
   `pocketfft_cpass.inc`, with its types and names made parameters, and
   `pocketfft_c99.c` includes it where the block was, over `double`
   exactly as upstream has it.
3. **A second instantiation over four floats**, appended to
   `pocketfft_c99.c` with its plan (`make_cfft4_plan`, which copies the
   double plan's factors and rounds its twiddles once to float) and its
   two transforms, declared at the end of `pocketfft_c99.h`. GCC and
   Clang only, behind
   `#if (defined(__GNUC__) || defined(__clang__)) && !defined(POCKETFFT_NO_VECTORS)`;
   anything else builds stubs, and `test_fft_core_novec` is that build,
   run by ctest.

## Re-vendoring

1. Copy upstream's `pocketfft.c` over `pocketfft_c99.c` and `pocketfft.h`
   over `pocketfft_c99.h`, and redo change 1 (the include).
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
3. Append change 3 unchanged, from the previous `pocketfft_c99.c`.
4. **Prove the double build unchanged.** Compile the new upstream file
   untouched (`up.o`) and the re-vendored one (`re.o`) with the flags
   `build/` uses for `pocketfft_c99.c` (in `compile_commands.json`). Then
   compare them function by function, over the functions upstream has,
   after dropping what change 3 is allowed to move: addresses, branch
   targets and alignment padding (`nop`, and x86's `nopw`/`nopl`/
   `data16`/`cs` forms):

   ```sh
   norm () {
     objdump -d --no-show-raw-insn "$1" | awk '
       /^[0-9a-f]+ <.*>:$/ { f = $2; next }
       /^ +[0-9a-f]+:\t/ {
         sub (/^ +[0-9a-f]+:\t/, ""); sub (/[ \t]*(\/\/|# ).*$/, "")
         gsub (/[0-9a-f]+ <[^>]*>/, "T")
         if ($1 ~ /^(nop[lw]?|data16|cs)$/) next
         print f "\t" $0 }'
   }
   norm up.o > up.n; norm re.o > re.n
   for fn in $(cut -f1 up.n | sort -u); do
     cmp -s <(grep -F "$fn$(printf '\t')" up.n) \
            <(grep -F "$fn$(printf '\t')" re.n) || echo "REAL $fn"
   done
   ```

   It must print nothing. Any `REAL` line is an instruction that changed,
   not padding, and the re-vendor stops there until it is explained. The
   loop was checked both ways (2026-12-17, aarch64, GCC 15.2, `-O3
   -ffast-math`): silent across all 60 upstream functions with the three
   changes applied, where only padding had moved (for example
   `cfftp_factorize.constprop.0` lost six `nop`s); and one `REAL` line,
   `largest_prime_factor`, when one constant in it was changed.
   `norm` has been run on aarch64 only: its x86 handling (the `# `
   comments and the `nopw`/`nopl`/`data16`/`cs` padding) is untested.
5. Run `make test`. `test_fft_core` holds the lanes and the double path
   to the error bound in `fft_core.h`, and `test_fft_core_novec` holds the
   stubs.
