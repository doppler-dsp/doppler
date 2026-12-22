# pocketfft (C99), vendored

Martin Reinecke's pure-C99 pocketfft, compiled into `fft_core` by
`native/src/fft/CMakeLists.txt`. Its license, upstream revision and the line
range of every local change are stated once, in
[`VENDORED.md`](VENDORED.md), which `scripts/vendor_notices.py` generates from
[`vendor/components.toml`](../components.toml). This page says why the
changes are there and how to re-vendor them.

Every doppler change is marked in the source with a `doppler:` comment.
There are six:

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
4. **A transform allocates nothing** (#3767). Upstream's `pass_all`
   mallocs a length-n buffer and `passg` a factor-length one on every
   call; at a short length that is most of the transform's cost, and
   how long it takes depends on the process's allocator state. Both
   plans (`cfftp_plan_i` and the four-float `cfft4_plan_i`) carry the
   two buffers, made by `make_cfftp_plan` / `make_cfft4_plan` and freed
   with the plan, and `passg` takes its buffer as an argument. A plan is
   therefore one transform at a time; doppler never shares one between
   threads (each `dp_pocketfft_plan_1d` owns its own). Bluestein's
   per-call buffer in `fftblue_fft` is left as upstream has it: moving it
   into the plan changed how GCC 15 vectorized the remainder iterations
   of its multiply loops, and under `-ffast-math` that moved the last
   bits of prime-length transforms (step 5 found it). That one
   allocation per Bluestein transform is
   [#3769](https://github.com/doppler-dsp/doppler/issues/3769).
5. **The first pass runs ahead of the loop.** Upstream's `pass_all` runs
   every factor in one loop. Its body is the macro `PF_ONE_PASS` here,
   used once for the first factor and once in the loop for the rest, so
   the first factor has branches of its own. With the allocation gone,
   GCC 15.2's one loop took 1.41 times as long as upstream's code at
   length 6 and 1.36 at length 8, forward, on a Snapdragon X2 Elite. The
   cause inside the processor is not established. A macro and not a
   function, because Clang 21.1 did not inline the function.
6. **A third instantiation, over two doubles** (#3768), beside change 3
   and behind the same `#if`: `make_cfft2d_plan` and its two transforms.
   A twiddle is the double plan's own, so this plan points into that
   plan's tables instead of copying them, and is destroyed first.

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
3. Append changes 3 and 6 unchanged, from the previous `pocketfft_c99.c`, and
   redo change 4: the `scratch` and `wal` fields of `cfftp_plan_i`, their
   allocation at the end of `make_cfftp_plan` (`wal` sized by the
   largest factor) and their release in `destroy_cfftp_plan`, declared
   ahead of it; in the template, `pass_all`'s `ch` is `plan->scratch`
   and `passg` takes `plan->wal`. Then redo change 5: the loop's body
   becomes `PF_ONE_PASS`, above `pass_all` and otherwise unchanged, and
   `pass_all` uses it for `k1` = 0 and then in a loop from 1.
4. **Prove the double build unchanged by changes 1-3.** Compile the
   new upstream file untouched (`up.o`) and the re-vendored one (`re.o`)
   with the flags
   `build/` uses for `pocketfft_c99.c` (in `compile_commands.json`). Then
   compare them function by function, over the functions upstream has,
   after dropping what changes 3 and 6 are allowed to move: addresses, branch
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
5. **Prove changes 4 and 5 change no output byte.** They move real
   instructions, so step 4's loop names its functions; what must hold
   instead is that every transform gives the bytes it gave before. Build
   one program against the previous `pocketfft_c99.c` and one against
   the new, with the flags `build/` uses, run both and compare:

   ```c
   /* proof.c: every complex transform, forward and backward, at every
      length 1..4100 and six long ones, the double plan and (where it
      builds) the four-float lane plan, raw output bytes to stdout. */
   #include "pocketfft/pocketfft_c99.h"
   #include <stdint.h>
   #include <stdio.h>
   #include <stdlib.h>
   static uint32_t st = 12345u;
   static double r (void)
   { st = st * 1664525u + 1013904223u;
     return (double)(st >> 8) / 16777216.0 - 0.5; }
   int main (void)
   {
     static const size_t extra[] = { 8191, 8192, 10007, 65536, 65537, 99991 };
     double *c = malloc (sizeof (double) * 2 * 100000);
     float *g = malloc (sizeof (float) * 8 * 100000);
     for (size_t i = 0; i < 4100 + 6; i++)
       {
         size_t n = i < 4100 ? i + 1 : extra[i - 4100];
         cfft_plan p = make_cfft_plan (n);
         if (!p) return 1;
         for (int dir = 0; dir < 2; dir++)
           {
             for (size_t k = 0; k < 2 * n; k++) c[k] = r ();
             if (dir ? cfft_backward (p, c, 1.0) : cfft_forward (p, c, 1.0))
               return 1;
             fwrite (c, sizeof (double), 2 * n, stdout);
           }
         cfft4_plan q = make_cfft4_plan (p);
         if (q)
           for (int dir = 0; dir < 2; dir++)
             {
               for (size_t k = 0; k < 8 * n; k++) g[k] = (float)r ();
               if (dir ? cfft4_backward (q, g) : cfft4_forward (q, g))
                 return 1;
               fwrite (g, sizeof (float), 8 * n, stdout);
             }
         destroy_cfft4_plan (q);
         destroy_cfft_plan (p);
       }
     return 0;
   }
   ```

   with `old/pocketfft/` and `new/pocketfft/` each holding the three
   files:

   ```sh
   F="-D_GNU_SOURCE -O3 -DNDEBUG -std=gnu99 -fPIC"
   F="$F -ffast-math -fno-finite-math-only"
   for v in old new; do
     cc $F -I$v -o p_$v proof.c $v/pocketfft/pocketfft_c99.c -lm
   done
   ./p_old > old.bin && ./p_new > new.bin && cmp old.bin new.bin
   ```

   `cmp` must print nothing. Run 2026-12-19 for changes 4 and 5
   together, against the file without them: identical, 547,447,232 bytes
   each, on aarch64 (GCC 15.2, Clang 21.1), on x86 (GCC 15.2, Clang 21.1,
   each portable and `-march=native`) and in the CI image (GCC 16.2, the
   same two). It was red first: with Bluestein's buffer moved into the
   plan too, 458 forward and 1,856 backward prime lengths differed under
   GCC, and identical with `-ffp-contract=off`, which is how the cause
   was found. Under `-ffast-math` this is a fact about a compiler, not
   about the source.
   Run again 2026-12-21 when change 6 was added: identical, the same
   count, on aarch64 and x86 (GCC 15, Clang 21.1).
6. Run `make test`. `test_fft_core` holds the lanes and the double path
   to the error bound in `fft_core.h`, and `test_fft_core_novec` holds the
   stubs.
