#include "doppler/dp_complex.h"
#include "doppler/mpsk/mpsk_core.h"
#include "doppler/wfm/wfm_frame.h" /* the burst: dp_wfm_frame_fixed + spread */
#include "doppler/wfm_synth/wfm_synth_core.h"
#include "dp_chunk_inv.h"
#include "dp_rng_test.h"
#include "dp_state_test.h"
#include "dp_swept_test.h"
#include "dp_test.h"
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A pinned chirp as a chunk-invariance source (dp_chunk_inv.h): no input,
   n elements out. Config rides in the arg so every partition gets a FRESH,
   identical synth. */
typedef struct
{
  double fs, f0, f1;
  size_t span;
} chirp_cfg_t;

static void *
chirp_create (void *arg)
{
  const chirp_cfg_t    *c = arg;
  dp_wfm_synth_state_t *s = dp_wfm_synth_create (
      DP_WFM_SYNTH_CHIRP, c->fs, c->f0, 100.0, 0, 1, 8, 7, 0, 0, c->f1);
  if (s)
    dp_wfm_synth_set_chirp_span (s, c->span);
  return s;
}

static size_t
chirp_steps (void *o, const void *in, size_t n, void *out, size_t out_cap)
{
  (void)in;
  (void)out_cap;
  dp_wfm_synth_steps (o, out, n);
  return n;
}

/* Floating-point helpers — use inline functions, not macros, so arguments
 * are evaluated exactly once.  Safe to call with stateful step() results. */
/* Two ways of computing the same product agree to ROUNDING, not to the bit.
 * dp_wfm_synth_prod, a split call sequence, an in-place call and the test's
 * own `steps() * in` reference all multiply the same two numbers, but the
 * compiler may contract the multiply (and the noise-add inside steps) into
 * fused multiply-adds differently on the vector body and the scalar tail and
 * in place vs out of place -- the repo's -ffast-math builds do on arm64, and
 * dp_wfm_synth_steps' own comment (wfm_synth_core.c, "an ULP on FMA targets
 * (arm64)") already says callers needing byte-for-byte must drive one path.
 * So the product is compared with a RELATIVE tolerance: a few ulp of the
 * product's magnitude |in| * |y| (y = the synth's sample), per element, since
 * noisy BPSK is not unit-modulus. What IS exact stays exact: the synth's
 * state after any call sequence is compared byte for byte. A wrong answer
 * (a dropped `in`, a missed or extra advance, a reset) errs by O(1) of that
 * magnitude, about a million times the tolerance. */
#define PROD_RTOL (8.0 * (double)FLT_EPSILON)

static double
prod_worst_rel_err (const float _Complex *a, const float _Complex *b,
                    const float _Complex *x, const float _Complex *y, size_t n)
{
  double worst = 0.0;
  for (size_t i = 0; i < n; i++)
    {
      const double scale = (double)cabsf (x[i]) * (double)cabsf (y[i]);
      const double err   = (double)cabsf (a[i] - b[i]);
      const double rel = scale > 0.0 ? err / scale : (err > 0.0 ? 1e30 : 0.0);
      if (rel > worst)
        worst = rel;
    }
  return worst;
}

/* The symbol a continuous-DSSS stream is on after chip_n chips: the one the
   kernel would hold, found from the one symbol clock. */
static uint64_t
clock_sym_after (uint64_t chip_n, double cps)
{
  const uint64_t c = chip_n - 1u;
  uint64_t       k = (uint64_t)((double)c / cps);
  while (dp_wfm_dsss_cont_edge (k + 1u, cps) <= c)
    k++;
  while (dp_wfm_dsss_cont_edge (k, cps) > c)
    k--;
  return k;
}

int
main (void)
{
  dp_wfm_synth_state_t *obj
      = dp_wfm_synth_create (0, 1000000.0, 0.0, 100.0, 0, 1, 8, 7, 0, 0, 0.0);
  DP_CHECK (obj != NULL);
  if (!obj)
    return 1;

  /* destroy(NULL) is a no-op, as across the library (#2647); it used to
     dereference state->fir first and crash. */
  dp_wfm_synth_destroy (NULL);

  /* step: verify it runs without crashing */
  (void)dp_wfm_synth_step (obj);

  /* reset */
  dp_wfm_synth_reset (obj);

  /* ── clean (snr >= DP_WFM_SYNTH_SNR_CLEAN) generates no AWGN; baseband no LO
   * ──
   */
  {
    /* clean tone with a freq offset: LO present, no AWGN */
    dp_wfm_synth_state_t *c = dp_wfm_synth_create (
        DP_WFM_SYNTH_TONE, 1e6, 1e5, 100.0, 0, 1, 8, 7, 0, 0, 0.0);
    DP_CHECK (c && c->awgn == NULL && c->lo != NULL);
    if (c)
      dp_wfm_synth_destroy (c);

    /* noisy tone: AWGN present */
    dp_wfm_synth_state_t *nz = dp_wfm_synth_create (
        DP_WFM_SYNTH_TONE, 1e6, 1e5, 10.0, 0, 1, 8, 7, 0, 0, 0.0);
    DP_CHECK (nz && nz->awgn != NULL);
    if (nz)
      dp_wfm_synth_destroy (nz);

    /* baseband (freq 0): no LO */
    dp_wfm_synth_state_t *bb = dp_wfm_synth_create (
        DP_WFM_SYNTH_TONE, 1e6, 0.0, 100.0, 0, 1, 8, 7, 0, 0, 0.0);
    DP_CHECK (bb && bb->lo == NULL && bb->awgn == NULL);
    if (bb)
      dp_wfm_synth_destroy (bb);

    /* noise type always has AWGN, even at high snr */
    dp_wfm_synth_state_t *ns = dp_wfm_synth_create (
        DP_WFM_SYNTH_NOISE, 1e6, 0.0, 100.0, 0, 1, 8, 7, 0, 0, 0.0);
    DP_CHECK (ns && ns->awgn != NULL);
    if (ns)
      dp_wfm_synth_destroy (ns);
  }

  /* ── RRC pulse shaping: step()==steps(), shaping changes the output ────────
   */
  {
    /* a small symmetric low-pass FIR stands in for the RRC taps here */
    const float           taps[5] = { 0.1f, 0.2f, 0.4f, 0.2f, 0.1f };
    dp_wfm_synth_state_t *rs      = dp_wfm_synth_create (
        DP_WFM_SYNTH_QPSK, 1e6, 0.0, 100.0, 0, 7, 4, 7, 0, 0, 0.0);
    DP_CHECK (rs && rs->fir == NULL);
    DP_CHECK (dp_wfm_synth_set_rrc (rs, taps, 5) == 0);
    DP_CHECK (rs->shaper != NULL && rs->fir == NULL);
    float _Complex y[256];
    dp_wfm_synth_steps (rs, y, 256);

    /* step() must reproduce steps() bit-for-bit */
    dp_wfm_synth_state_t *rs2 = dp_wfm_synth_create (
        DP_WFM_SYNTH_QPSK, 1e6, 0.0, 100.0, 0, 7, 4, 7, 0, 0, 0.0);
    dp_wfm_synth_set_rrc (rs2, taps, 5);
    int match = 1;
    for (int i = 0; i < 256; i++)
      if (dp_wfm_synth_step (rs2) != y[i])
        match = 0;
    DP_CHECK (match);

    /* shaping changes the output vs the unshaped (rect) synth */
    dp_wfm_synth_state_t *rect = dp_wfm_synth_create (
        DP_WFM_SYNTH_QPSK, 1e6, 0.0, 100.0, 0, 7, 4, 7, 0, 0, 0.0);
    float _Complex r[256];
    dp_wfm_synth_steps (rect, r, 256);
    int differs = 0;
    for (int i = 0; i < 256; i++)
      if (r[i] != y[i])
        differs = 1;
    DP_CHECK (differs);

    /* set_rrc is a no-op on a non-modulated synth, and rejects bad args */
    DP_CHECK (dp_wfm_synth_set_rrc (obj, taps, 5) == 0); /* obj is a tone */
    DP_CHECK (dp_wfm_synth_set_rrc (rs, NULL, 0) == -1);
    /* A tap count whose byte size wraps is refused, never a short buffer:
       unchecked, `ntaps * sizeof (float)` asked malloc for 4 bytes and the
       scaling loop then ran 2^62 taps past it. The taps are never read.
       The refusal must come from the count: rs is a QPSK synth that shapes,
       and the same taps at a sane count still install. */
    DP_REQUIRE (rs && rs->wtype == DP_WFM_SYNTH_QPSK);
    DP_CHECK (dp_wfm_synth_set_rrc (rs, taps, SIZE_MAX / sizeof taps[0] + 2)
              == -1);
    DP_CHECK (dp_wfm_synth_set_rrc (rs, taps, 5) == 0);

    dp_wfm_synth_destroy (rs);
    dp_wfm_synth_destroy (rs2);
    dp_wfm_synth_destroy (rect);
  }

  /* ── RRC at a NON-power-of-two sps: the dense-FIR fallback (resamp's branch
   *    select needs a pow-2 phase count), and step()==steps() still holds. */
  {
    const float           taps[5] = { 0.1f, 0.2f, 0.4f, 0.2f, 0.1f };
    dp_wfm_synth_state_t *fs3     = dp_wfm_synth_create (
        DP_WFM_SYNTH_PN, 1e6, 0.0, 100.0, 0, 7, 3, 7, 0, 0, 0.0); /* sps=3 */
    DP_CHECK (fs3 && dp_wfm_synth_set_rrc (fs3, taps, 5) == 0);
    DP_CHECK (fs3 && fs3->fir != NULL
              && fs3->shaper == NULL); /* dense fallback */
    float _Complex y3[192];
    dp_wfm_synth_steps (fs3, y3, 192);
    dp_wfm_synth_state_t *fs3b = dp_wfm_synth_create (
        DP_WFM_SYNTH_PN, 1e6, 0.0, 100.0, 0, 7, 3, 7, 0, 0, 0.0);
    dp_wfm_synth_set_rrc (fs3b, taps, 5);
    int m3 = 1;
    for (int i = 0; i < 192; i++)
      if (dp_wfm_synth_step (fs3b) != y3[i])
        m3 = 0;
    DP_CHECK (m3); /* step()==steps() on the dense-FIR fallback path */
    dp_wfm_synth_destroy (fs3);
    dp_wfm_synth_destroy (fs3b);
  }

  /* ── bits and symbols + RRC at a NON-power-of-two sps: the same dense-FIR
   *    fallback, reached from the bits/dsss and symbols branches of step().
   *    The pow-2 tests below take the polyphase shaper and never get here. */
  {
    const float   taps[5] = { 0.1f, 0.2f, 0.4f, 0.2f, 0.1f };
    const uint8_t pat[6]  = { 1, 0, 1, 1, 0, 0 };
    const float _Complex syms[3]
        = { 1.0f + 1.0f * I, -1.0f + 1.0f * I, 1.0f - 1.0f * I };
    const int wt[2] = { DP_WFM_SYNTH_BITS, DP_WFM_SYNTH_SYMBOLS };
    for (int k = 0; k < 2; k++)
      {
        dp_wfm_synth_state_t *a[2];
        for (int j = 0; j < 2; j++)
          {
            a[j] = dp_wfm_synth_create (wt[k], 1e6, 0.0, 100.0, 0, 1, 3, 7, 0,
                                        0, 0.0); /* sps=3 */
            if (wt[k] == DP_WFM_SYNTH_BITS)
              DP_CHECK (dp_wfm_synth_set_bits (a[j], pat, 6, 1) == 0);
            else
              DP_CHECK (dp_wfm_synth_set_symbols (a[j], syms, 3) == 0);
            DP_CHECK (dp_wfm_synth_set_rrc (a[j], taps, 5) == 0);
          }
        DP_CHECK (a[0]->fir != NULL && a[0]->shaper == NULL);
        float _Complex y[192];
        dp_wfm_synth_steps (a[0], y, 192);
        int m = 1;
        for (int i = 0; i < 192; i++)
          if (dp_wfm_synth_step (a[1]) != y[i])
            m = 0;
        DP_CHECK (m); /* step()==steps() on the bits/symbols FIR path */
        dp_wfm_synth_destroy (a[0]);
        dp_wfm_synth_destroy (a[1]);
      }
  }

  /* ── bits: user pattern, mapping, sent once, step()==steps() ─────────────
   */
  {
    const uint8_t pat[6] = { 1, 0, 1, 1, 0, 0 };
    /* bpsk, sps=2 → 12 samples for one pass; build via steps() */
    dp_wfm_synth_state_t *bs = dp_wfm_synth_create (
        DP_WFM_SYNTH_BITS, 1e6, 0.0, 100.0, 0, 1, 2, 7, 0, 0, 0.0);
    DP_CHECK (bs && bs->lo == NULL && bs->awgn == NULL && bs->pn == NULL);
    DP_CHECK (dp_wfm_synth_set_bits (bs, pat, 6, 1) == 0); /* 1 = bpsk */
    float _Complex y[24];
    dp_wfm_synth_steps (bs, y, 24); /* one pass, then past its end */
    /* bpsk: bit 1 -> -1, bit 0 -> +1; symbol centre at each sps-block */
    DP_CHECK (dp_nearf (crealf (y[0]), -1.0f, 1e-5f)); /* bit 1 */
    DP_CHECK (dp_nearf (crealf (y[2]), 1.0f, 1e-5f));  /* bit 0 */
    DP_CHECK (dp_nearf (crealf (y[11]), 1.0f, 1e-5f)); /* the last bit, 0 */
    int quiet = 1;
    for (int i = 12; i < 24; i++)
      if (y[i] != 0.0f)
        quiet = 0;
    DP_CHECK (quiet); /* sent ONCE, then silence -- never cycled (#1718) */
    /* the end of a pattern is the end of the data: latched, as a source's */
    DP_CHECK (dp_wfm_synth_data_ended (bs));

    /* step() must match steps() bit-for-bit */
    dp_wfm_synth_state_t *bs2 = dp_wfm_synth_create (
        DP_WFM_SYNTH_BITS, 1e6, 0.0, 100.0, 0, 1, 2, 7, 0, 0, 0.0);
    dp_wfm_synth_set_bits (bs2, pat, 6, 1);
    int match = 1;
    for (int i = 0; i < 24; i++)
      if (dp_wfm_synth_step (bs2) != y[i])
        match = 0;
    DP_CHECK (match);

    /* reset rewinds the pattern, and un-ends it: with no source behind
       it, the pattern IS the data, whole again */
    dp_wfm_synth_reset (bs);
    DP_CHECK (!dp_wfm_synth_data_ended (bs));
    DP_CHECK (dp_wfm_synth_step (bs) == y[0]);

    /* set_bits is a no-op on a non-bits synth, and rejects bad args */
    DP_CHECK (dp_wfm_synth_set_bits (obj, pat, 6, 1) == 0); /* obj is a tone */
    DP_CHECK (dp_wfm_synth_set_bits (bs, pat, 6, 9)
              == -1); /* bad modulation */
    DP_CHECK (dp_wfm_synth_set_bits (bs, NULL, 0, 1) == -1); /* empty */

    dp_wfm_synth_destroy (bs);
    dp_wfm_synth_destroy (bs2);
  }

  /* ── the bits->symbol map is the LIBRARY's, at every order ───────────────
     The property no agreement between two copies can establish. `set_bits`
     had four inlined copies of this map and the QPSK one disagreed with
     `dp_mpsk_constellation()` on two of its four labels -- same constellation,
     swapped assignment. Every copy agreed with every other, so a consistency
     check passed; what fails is a round trip through the CANONICAL demapper,
     which is the thing that actually scores bit errors (dp_ber_score).
     Sabotage `dp_wfm_synth_bit_symbol`'s label packing and this goes red. */
  {
    const int mods[3] = { 1, 2, 3 }; /* bits/symbol: BPSK, QPSK, 8PSK */
    for (int mi = 0; mi < 3; mi++)
      {
        int bmod = mods[mi];
        int m    = 1 << bmod;
        /* 24 bits divides by 1, 2 and 3, so the pattern is a whole number of
           symbols at every order and the cycling never straddles one. The
           bits COUNT UP so every one of the M labels is exercised -- an
           alternating pattern makes each order emit one or two labels for
           ever, and a label the test never produces is a label the mapping
           can get wrong undetected. */
        uint8_t bp[24];
        for (int i = 0; i < 24; i++)
          bp[i] = (uint8_t)((i / bmod >> (bmod - 1 - i % bmod)) & 1);
        dp_wfm_synth_state_t *b = dp_wfm_synth_create (
            DP_WFM_SYNTH_BITS, 1e6, 0.0, 100.0, 0, 1, 1, 7, 0, 0, 0.0);
        DP_CHECK (b != NULL);
        DP_CHECK (dp_wfm_synth_set_bits (b, bp, 24, bmod) == 0);
        {
          size_t nsym = 24u / (size_t)bmod;
          float _Complex y[24];
          dp_wfm_synth_steps (b, y, nsym); /* sps = 1: one sample per symbol */
          for (size_t k = 0; k < nsym; k++)
            {
              unsigned g = 0u;
              for (int t = 0; t < bmod; t++) /* MSB-first, as documented */
                g = (g << 1) | (unsigned)bp[k * (size_t)bmod + (size_t)t];
              {
                float _Complex ahat;
                unsigned got = dp_mpsk_slice (y[k], m, &ahat);
                DP_CHECK (got == g);
                DP_CHECK (dp_nearf (cabsf (y[k]), 1.0f, 1e-5f));
              }
            }
        }
        dp_wfm_synth_destroy (b);
      }
  }

  /* ── bits + RRC: set_rrc shapes the bit stream, step()==steps() ───────────
   * Regression for the silent no-op where bits accepted RRC but emitted
   * rectangular pulses (set_rrc gated out bits; the bits paths ignored fir).
   */
  {
    const float           taps[5] = { 0.1f, 0.2f, 0.4f, 0.2f, 0.1f };
    const uint8_t         pat[6]  = { 1, 0, 1, 1, 0, 0 };
    dp_wfm_synth_state_t *bs      = dp_wfm_synth_create (
        DP_WFM_SYNTH_BITS, 1e6, 0.0, 100.0, 0, 1, 4, 7, 0, 0, 0.0);
    DP_CHECK (dp_wfm_synth_set_bits (bs, pat, 6, 1) == 0); /* bpsk */
    DP_CHECK (dp_wfm_synth_set_rrc (bs, taps, 5)
              == 0); /* now accepted on bits */
    DP_CHECK (bs->shaper != NULL && bs->fir == NULL);
    float _Complex y[256];
    dp_wfm_synth_steps (bs, y, 256);

    /* step() must reproduce steps() bit-for-bit (chunk-invariant FIR) */
    dp_wfm_synth_state_t *bs2 = dp_wfm_synth_create (
        DP_WFM_SYNTH_BITS, 1e6, 0.0, 100.0, 0, 1, 4, 7, 0, 0, 0.0);
    dp_wfm_synth_set_bits (bs2, pat, 6, 1);
    dp_wfm_synth_set_rrc (bs2, taps, 5);
    int match = 1;
    for (int i = 0; i < 256; i++)
      if (dp_wfm_synth_step (bs2) != y[i])
        match = 0;
    DP_CHECK (match);

    /* shaping changes the output vs the unshaped (rect) bits synth */
    dp_wfm_synth_state_t *rect = dp_wfm_synth_create (
        DP_WFM_SYNTH_BITS, 1e6, 0.0, 100.0, 0, 1, 4, 7, 0, 0, 0.0);
    dp_wfm_synth_set_bits (rect, pat, 6, 1);
    float _Complex r[256];
    dp_wfm_synth_steps (rect, r, 256);
    int differs = 0;
    for (int i = 0; i < 256; i++)
      if (r[i] != y[i])
        differs = 1;
    DP_CHECK (differs);

    dp_wfm_synth_destroy (bs);
    dp_wfm_synth_destroy (bs2);
    dp_wfm_synth_destroy (rect);
  }

  /* ── symbols: user complex-symbol stream, mapping, cycling, step()==steps()
   * ─
   */
  {
    /* Four-point constellation; the symbol IS the output (no bit mapping). */
    const float _Complex syms[4] = { 1.0f + 0.0f * I, 0.0f + 1.0f * I,
                                     -1.0f + 0.0f * I, 0.0f - 1.0f * I };
    dp_wfm_synth_state_t *ss     = dp_wfm_synth_create (
        DP_WFM_SYNTH_SYMBOLS, 1e6, 0.0, 100.0, 0, 1, 2, 7, 0, 0, 0.0);
    DP_CHECK (ss && ss->lo == NULL && ss->awgn == NULL && ss->pn == NULL);
    DP_CHECK (dp_wfm_synth_set_symbols (ss, syms, 4) == 0);
    float _Complex y[16];
    dp_wfm_synth_steps (ss, y, 16); /* 4 syms * 2 sps = 8/pass → two passes */
    /* symbol centre at each sps-block equals the symbol itself */
    DP_CHECK (dp_cnearf (y[0], syms[0], 1e-5f));
    DP_CHECK (dp_cnearf (y[2], syms[1], 1e-5f));
    DP_CHECK (dp_cnearf (y[4], syms[2], 1e-5f));
    DP_CHECK (dp_cnearf (y[6], syms[3], 1e-5f));
    DP_CHECK (dp_cnearf (y[8], syms[0], 1e-5f)); /* cycled */
    int cyc = 1;
    for (int i = 0; i < 8; i++)
      if (y[i] != y[i + 8])
        cyc = 0;
    DP_CHECK (cyc); /* the stream repeats every 8 samples */

    /* step() must match steps() bit-for-bit */
    dp_wfm_synth_state_t *ss2 = dp_wfm_synth_create (
        DP_WFM_SYNTH_SYMBOLS, 1e6, 0.0, 100.0, 0, 1, 2, 7, 0, 0, 0.0);
    dp_wfm_synth_set_symbols (ss2, syms, 4);
    int match = 1;
    for (int i = 0; i < 16; i++)
      if (dp_wfm_synth_step (ss2) != y[i])
        match = 0;
    DP_CHECK (match);

    /* reset rewinds the stream */
    dp_wfm_synth_reset (ss);
    DP_CHECK (dp_wfm_synth_step (ss) == y[0]);

    /* set_symbols is a no-op on a non-symbols synth, and rejects bad args */
    DP_CHECK (dp_wfm_synth_set_symbols (obj, syms, 4)
              == 0); /* obj is a tone */
    DP_CHECK (dp_wfm_synth_set_symbols (ss, NULL, 0) == -1);
    /* A symbol count whose byte size wraps is refused, never a short copy:
       unchecked, `n * sizeof *copy` asked malloc for 8 bytes and the copy
       loop then ran 2^61 symbols past it. The refusal leaves the stream it
       had: the next sample is still y[1]. The refusal must come from the
       count: ss is a symbols synth, and the same symbols at a sane count
       still install. */
    DP_REQUIRE (ss && ss->wtype == DP_WFM_SYNTH_SYMBOLS);
    DP_CHECK (
        dp_wfm_synth_set_symbols (ss, syms, SIZE_MAX / sizeof syms[0] + 2)
        == -1);
    DP_CHECK (dp_wfm_synth_step (ss) == y[1]);
    DP_CHECK (dp_wfm_synth_set_symbols (ss, syms, 4) == 0);

    dp_wfm_synth_destroy (ss);
    dp_wfm_synth_destroy (ss2);
  }

  /* ── symbols + RRC: set_rrc shapes the symbol stream, step()==steps() ──────
   */
  {
    const float taps[5] = { 0.1f, 0.2f, 0.4f, 0.2f, 0.1f };
    const float _Complex syms[3]
        = { 1.0f + 1.0f * I, -1.0f + 1.0f * I, 1.0f - 1.0f * I };
    dp_wfm_synth_state_t *ss = dp_wfm_synth_create (
        DP_WFM_SYNTH_SYMBOLS, 1e6, 0.0, 100.0, 0, 1, 4, 7, 0, 0, 0.0);
    dp_wfm_synth_set_symbols (ss, syms, 3);
    DP_CHECK (dp_wfm_synth_set_rrc (ss, taps, 5)
              == 0); /* accepted on symbols */
    DP_CHECK (ss->shaper != NULL && ss->fir == NULL);
    float _Complex y[192];
    dp_wfm_synth_steps (ss, y, 192);

    dp_wfm_synth_state_t *ss2 = dp_wfm_synth_create (
        DP_WFM_SYNTH_SYMBOLS, 1e6, 0.0, 100.0, 0, 1, 4, 7, 0, 0, 0.0);
    dp_wfm_synth_set_symbols (ss2, syms, 3);
    dp_wfm_synth_set_rrc (ss2, taps, 5);
    int match = 1;
    for (int i = 0; i < 192; i++)
      if (dp_wfm_synth_step (ss2) != y[i])
        match = 0;
    DP_CHECK (match);

    dp_wfm_synth_state_t *rect = dp_wfm_synth_create (
        DP_WFM_SYNTH_SYMBOLS, 1e6, 0.0, 100.0, 0, 1, 4, 7, 0, 0, 0.0);
    dp_wfm_synth_set_symbols (rect, syms, 3);
    float _Complex r[192];
    dp_wfm_synth_steps (rect, r, 192);
    int differs = 0;
    for (int i = 0; i < 192; i++)
      if (r[i] != y[i])
        differs = 1;
    DP_CHECK (differs);

    dp_wfm_synth_destroy (ss);
    dp_wfm_synth_destroy (ss2);
    dp_wfm_synth_destroy (rect);
  }

  /* ── chirp (LFM): linear sweep, phase-continuous, byte-identical paths ────
   */
  {
    /* A clean chirp builds neither a static LO (it synthesises its own swept
     * carrier) nor AWGN; an up-chirp sweeps f_start→f_end over its span. */
    const double          fs = 1e6, f0 = 1e5, f1 = 3e5;
    const size_t          N  = 4096;
    dp_wfm_synth_state_t *cu = dp_wfm_synth_create (
        DP_WFM_SYNTH_CHIRP, fs, f0, 100.0, 0, 1, 8, 7, 0, 0, f1);
    DP_CHECK (cu && cu->lo == NULL && cu->awgn == NULL);
    dp_wfm_synth_set_chirp_span (cu, N);

    float _Complex *y = malloc (N * sizeof *y);
    DP_CHECK (y != NULL);
    dp_wfm_synth_steps (cu, y, N);

    /* unit magnitude everywhere (a pure FM tone has constant envelope) */
    DP_CHECK (dp_nearf (cabsf (y[0]), 1.0f, 1e-4f));
    DP_CHECK (dp_nearf (cabsf (y[N / 2]), 1.0f, 1e-4f));
    DP_CHECK (dp_nearf (cabsf (y[N - 1]), 1.0f, 1e-4f));

    /* instantaneous frequency rises: estimate it from the phase increment
     * (cycles/sample) at the start vs. the end of the sweep. */
    double w_lo = carg (y[1] * conjf (y[0])) / 6.283185307179586; /* ≈ f0/fs */
    double w_hi
        = carg (y[N - 1] * conjf (y[N - 2])) / 6.283185307179586; /* ≈ f1/fs */
    DP_CHECK (dp_nearf (w_lo, f0 / fs, 2e-3f));
    DP_CHECK (dp_nearf (w_hi, f1 / fs, 2e-3f));

    /* step() and steps() must agree bit-for-bit (the #67 lesson). */
    dp_wfm_synth_state_t *cs = dp_wfm_synth_create (
        DP_WFM_SYNTH_CHIRP, fs, f0, 100.0, 0, 1, 8, 7, 0, 0, f1);
    dp_wfm_synth_set_chirp_span (cs, N);
    int step_match = 1;
    for (size_t i = 0; i < N; i++)
      if (dp_wfm_synth_step (cs) != y[i])
        step_match = 0;
    DP_CHECK (step_match);

    /* reset rewinds the sweep to sample 0 (reproducible). */
    float _Complex y0 = y[0];
    dp_wfm_synth_reset (cu);
    DP_CHECK (dp_wfm_synth_step (cu) == y0);

    /* down-chirp: f_end < f_start sweeps the other way (high → low). */
    float _Complex *d = malloc (N * sizeof *d);
    DP_CHECK (d != NULL);
    dp_wfm_synth_state_t *cd = dp_wfm_synth_create (
        DP_WFM_SYNTH_CHIRP, fs, f1, 100.0, 0, 1, 8, 7, 0, 0, f0);
    dp_wfm_synth_set_chirp_span (cd, N);
    dp_wfm_synth_steps (cd, d, N);
    double wd_lo = carg (d[1] * conjf (d[0])) / 6.283185307179586;
    double wd_hi = carg (d[N - 1] * conjf (d[N - 2])) / 6.283185307179586;
    DP_CHECK (dp_nearf (wd_lo, f1 / fs, 2e-3f)); /* starts high */
    DP_CHECK (dp_nearf (wd_hi, f0 / fs, 2e-3f)); /* ends low   */

    /* #1115: the waveform may not depend on how reads are chunked. A pinned
     * chirp read in ANY partition -- single samples, 7, 64, a prime, random
     * splits -- is the one-block read, bit for bit (dp_chunk_inv.h; this was
     * a single 64-sample partition). And that one-block read is `y`, the
     * waveform every assertion above measured. */
    float _Complex *b = malloc (N * sizeof *b);
    DP_CHECK (b != NULL);
    chirp_cfg_t  cfg        = { fs, f0, f1, N };
    dp_ci_spec_t chirp_spec = {
      .name     = "wfm_synth chirp",
      .create   = chirp_create,
      .destroy  = (void (*) (void *))dp_wfm_synth_destroy,
      .process  = chirp_steps,
      .arg      = &cfg,
      .out_size = sizeof (float _Complex),
      .out_cap  = N,
    };
    DP_CHECK (dp_chunk_invariance (&chirp_spec, NULL, N) == 0);
    {
      dp_wfm_synth_state_t *one = chirp_create (&cfg);
      dp_wfm_synth_steps (one, b, N);
      DP_CHECK (memcmp (b, y, N * sizeof *b) == 0);
      dp_wfm_synth_destroy (one);
    }

    /* An UNPINNED chirp does not sweep on either path. It used to lock its
     * span to the first steps() block while step() never locked, so the two
     * disagreed by the whole waveform. Now both hold f_start, byte-identical,
     * however the reads are chunked. */
    dp_wfm_synth_state_t *un1 = dp_wfm_synth_create (
        DP_WFM_SYNTH_CHIRP, fs, f0, 100.0, 0, 1, 8, 7, 0, 0, f1);
    dp_wfm_synth_state_t *un2 = dp_wfm_synth_create (
        DP_WFM_SYNTH_CHIRP, fs, f0, 100.0, 0, 1, 8, 7, 0, 0, f1);
    dp_wfm_synth_steps (un1, b, N / 2);
    dp_wfm_synth_steps (un1, b + N / 2, N / 2);
    int un_match = 1;
    for (size_t i = 0; i < N; i++)
      if (dp_wfm_synth_step (un2) != b[i])
        un_match = 0;
    DP_CHECK (un_match);
    double wu = carg (b[N - 1] * conjf (b[N - 2])) / 6.283185307179586;
    DP_CHECK (dp_nearf (wu, f0 / fs, 2e-3f)); /* still at f_start */

    free (b);
    free (d);
    free (y);
    dp_wfm_synth_destroy (cu);
    dp_wfm_synth_destroy (cs);
    dp_wfm_synth_destroy (cd);
    dp_wfm_synth_destroy (un1);
    dp_wfm_synth_destroy (un2);
  }

  dp_wfm_synth_destroy (obj);
  /* serializable state — running scalars + present children
   * (presence-flagged). */
  {
    float _Complex out[256];
    dp_wfm_synth_state_t *a
        = dp_wfm_synth_create (0, 1e6, 1e5, 100.0, 0, 1, 8, 7, 0, 0, 0.0);
    dp_wfm_synth_state_t *b
        = dp_wfm_synth_create (0, 1e6, 1e5, 100.0, 0, 1, 8, 7, 0, 0, 0.0);
    DP_CHECK (a != NULL && b != NULL);
    dp_wfm_synth_steps (a, out, 256);
    DP_STATE_ROUNDTRIP_TEST (dp_wfm_synth, a, b);
    DP_CHECK (b->sym_pos == a->sym_pos && b->chirp_n == a->chirp_n);
    DP_CHECK (b->cur_re == a->cur_re && b->bit_idx == a->bit_idx);
    dp_wfm_synth_destroy (a);
    dp_wfm_synth_destroy (b);
  }

  /* symbols serialization: a mid-stream split resumes bit-exact, and
   * sym_read_idx survives the round-trip. */
  {
    const float _Complex syms[5]
        = { 1 + 0 * I, 0 + 1 * I, -1 + 0 * I, 0 - 1 * I, 1 + 1 * I };
    float _Complex ref[128], part[40], cont[88];
    dp_wfm_synth_state_t *a = dp_wfm_synth_create (
        DP_WFM_SYNTH_SYMBOLS, 1e6, 0.0, 100.0, 0, 1, 3, 7, 0, 0, 0.0);
    dp_wfm_synth_state_t *b = dp_wfm_synth_create (
        DP_WFM_SYNTH_SYMBOLS, 1e6, 0.0, 100.0, 0, 1, 3, 7, 0, 0, 0.0);
    dp_wfm_synth_set_symbols (a, syms, 5);
    dp_wfm_synth_set_symbols (b, syms, 5);
    dp_wfm_synth_steps (a, ref, 128); /* full reference */
    dp_wfm_synth_reset (a);
    dp_wfm_synth_steps (a, part,
                        40); /* feed a partway → sym_read_idx advances */
    size_t nb   = dp_wfm_synth_state_bytes (a);
    void  *blob = malloc (nb);
    dp_wfm_synth_get_state (a, blob);
    DP_CHECK (dp_wfm_synth_set_state (b, blob) == 0);
    DP_CHECK (b->sym_read_idx == a->sym_read_idx);
    /* A blob with the right length and a stale version: the same magic and
       endian, version 3. Forge only the version field, on a copy, so the
       VERSION check is what refuses it. */
    {
      uint8_t *old = malloc (nb);
      memcpy (old, blob, nb);
      const uint16_t v3 = 3u;
      memcpy (old + offsetof (dp_state_hdr_t, version), &v3, sizeof v3);
      DP_CHECK (dp_wfm_synth_set_state (b, old) == DP_ERR_INVALID);
      free (old);
    }
    /* The train case: a NOISY synth (snr below DP_WFM_SYNTH_SNR_CLEAN) embeds
       the AWGN child that #2084 changed, so its blob is the one a v3 blob
       from before the change would not match. The same forged version must
       be refused here too, with the length right. The clean blob has no
       AWGN child, which is why it never changed length. */
    {
      dp_wfm_synth_state_t *clean = dp_wfm_synth_create (
          DP_WFM_SYNTH_SYMBOLS, 1e6, 0.0, DP_WFM_SYNTH_SNR_CLEAN, 0, 1, 3, 7,
          0, 0, 0.0);
      dp_wfm_synth_state_t *noisy = dp_wfm_synth_create (
          DP_WFM_SYNTH_SYMBOLS, 1e6, 0.0, 10.0, 0, 1, 3, 7, 0, 0, 0.0);
      dp_wfm_synth_state_t *target = dp_wfm_synth_create (
          DP_WFM_SYNTH_SYMBOLS, 1e6, 0.0, 10.0, 0, 1, 3, 7, 0, 0, 0.0);
      DP_CHECK (clean && noisy && target);
      DP_CHECK (dp_wfm_synth_state_bytes (noisy)
                > dp_wfm_synth_state_bytes (clean));
      const size_t zb    = dp_wfm_synth_state_bytes (noisy);
      uint8_t     *zblob = malloc (zb);
      DP_REQUIRE (zblob != NULL);
      dp_wfm_synth_get_state (noisy, zblob);
      const uint16_t v3 = 3u;
      memcpy (zblob + offsetof (dp_state_hdr_t, version), &v3, sizeof v3);
      DP_CHECK (dp_wfm_synth_set_state (target, zblob) == DP_ERR_INVALID);
      free (zblob);
      dp_wfm_synth_destroy (clean);
      dp_wfm_synth_destroy (noisy);
      dp_wfm_synth_destroy (target);
    }
    dp_wfm_synth_steps (b, cont, 88); /* resume from the split */
    int ok = 1;
    for (int i = 0; i < 40; i++)
      if (part[i] != ref[i])
        ok = 0;
    for (int i = 0; i < 88; i++)
      if (cont[i] != ref[40 + i])
        ok = 0;
    DP_CHECK (ok); /* part ++ cont == ref, bit-for-bit across the split */
    /* envelope reject: clobber the magic */
    ((uint8_t *)blob)[0] ^= 0xFFu;
    DP_CHECK (dp_wfm_synth_set_state (b, blob) == DP_ERR_INVALID);
    free (blob);
    dp_wfm_synth_destroy (a);
    dp_wfm_synth_destroy (b);
  }

  /* dsss: set_dsss_chips installs the two-code burst (preamble + spread
   * frame, assembled from the common frame's description) into the bits
   * machinery, a mid-burst split resumes bit-exact (noisy, so the AWGN
   * child state is exercised too), and an empty burst is rejected. */
  {
    const uint8_t acq[8]   = { 1, 0, 1, 1, 0, 0, 1, 0 };
    const uint8_t dcode[4] = { 0, 1, 1, 0 };
    const uint8_t sync[2]  = { 1, 0 };
    const uint8_t pay[5]   = { 1, 0, 0, 1, 1 };
    /* 8*3 + (2+5+16)*4 = 116 chips × sps 2 = 232 samples per burst pass */
    float _Complex ref[232], part[100], cont[132];
    dp_wfm_synth_state_t *a = dp_wfm_synth_create (DP_WFM_SYNTH_DSSS, 1e6, 0.0,
                                                   3.0, 1, 9, 2, 7, 0, 0, 0.0);
    dp_wfm_synth_state_t *b = dp_wfm_synth_create (DP_WFM_SYNTH_DSSS, 1e6, 0.0,
                                                   3.0, 1, 9, 2, 7, 0, 0, 0.0);
    DP_CHECK (a != NULL && b != NULL);
    const dp_wfm_seq_t syn
        = { .kind = DP_WFM_SEQ_LITERAL, .bits = sync, .len = 2 };
    const dp_wfm_seq_t pl
        = { .kind = DP_WFM_SEQ_LITERAL, .bits = pay, .len = 5 };
    dp_wfm_frame_desc_t fd;
    uint8_t             chips[116];
    DP_CHECK (dp_wfm_frame_fixed (&fd, NULL, 0, &syn, &pl, 1) == 0);
    DP_CHECK (dp_wfm_dsss_desc_chips (&fd, NULL, acq, 8, 3, dcode, 4, chips,
                                      sizeof chips)
              == sizeof chips);
    DP_CHECK (dp_wfm_synth_set_dsss_chips (a, chips, sizeof chips) == 0);
    DP_CHECK (dp_wfm_synth_set_dsss_chips (b, chips, sizeof chips) == 0);
    DP_CHECK (a->n_bits == 116 && a->bit_mod == 1);
    /* the head of the pattern is the unmodulated tiled preamble */
    for (int i = 0; i < 8; i++)
      DP_CHECK (a->bits[i] == acq[i] && a->bits[8 + i] == acq[i]);
    dp_wfm_synth_steps (a, ref, 232);
    dp_wfm_synth_reset (a);
    dp_wfm_synth_steps (a, part, 100); /* split mid-burst */
    size_t nb   = dp_wfm_synth_state_bytes (a);
    void  *blob = malloc (nb);
    dp_wfm_synth_get_state (a, blob);
    DP_CHECK (dp_wfm_synth_set_state (b, blob) == 0);
    dp_wfm_synth_steps (b, cont, 132);
    int ok = 1;
    for (int i = 0; i < 100; i++)
      if (part[i] != ref[i])
        ok = 0;
    for (int i = 0; i < 132; i++)
      if (cont[i] != ref[100 + i])
        ok = 0;
    DP_CHECK (ok); /* part ++ cont == ref across the split, noise included */
    ((uint8_t *)blob)[0] ^= 0xFFu; /* envelope reject */
    DP_CHECK (dp_wfm_synth_set_state (b, blob) == DP_ERR_INVALID);
    free (blob);
    /* rejects: an empty burst (the geometry rules -- frame bits with no
     * data code, nothing to send -- are the description's, and are pinned
     * in test_wfm_frame.c); a no-op on a non-dsss synth. */
    DP_CHECK (dp_wfm_synth_set_dsss_chips (a, NULL, 0) == -1);
    DP_CHECK (dp_wfm_synth_set_dsss_chips (a, chips, 0) == -1);
    dp_wfm_synth_state_t *tn = dp_wfm_synth_create (
        DP_WFM_SYNTH_TONE, 1e6, 0.0, 100.0, 0, 1, 1, 7, 0, 0, 0.0);
    DP_CHECK (dp_wfm_synth_set_dsss_chips (tn, chips, sizeof chips)
              == 0); /* no-op for other types */
    dp_wfm_synth_destroy (tn);
    dp_wfm_synth_destroy (a);
    dp_wfm_synth_destroy (b);
  }

  /* continuous asynchronous dsss: the lazy per-sample generator (no
   * materialised burst). Covers all three data modes, the step()==steps()
   * byte-identity the shared kernel guarantees, a mid-stream resume that
   * carries the running chip/symbol clocks (and the PN child for prbs), and
   * the geometry rejects. chips_per_symbol = (fs/spc)/symbol_rate is
   * deliberately non-integer ((1e6/2)/2100 = 238.095), the asynchronicity. */
  {
    const size_t sf = 31, spc = 2;
    const double fs = 1e6, cps = (fs / (double)spc) / 2100.0;
    uint8_t      code[31];
    for (size_t i = 0; i < sf; i++)
      code[i] = (uint8_t)((i * 7 + 1) & 1u);
    const uint8_t pay[5] = { 1, 0, 1, 1, 0 };
    /* The windowed streams below carry 15 and 18 data symbols, and a
       payload is sent ONCE (doppler#1718), so they read this: the same five
       bits spelled out, long enough for every data symbol. */
    uint8_t pay18[18];
    for (size_t i = 0; i < 18; i++)
      pay18[i] = pay[i % 5];
    const int modes[3] = { DP_WFM_DSSS_DATA_NONE, DP_WFM_DSSS_DATA_BITS,
                           DP_WFM_DSSS_DATA_PRBS };

    for (int mi = 0; mi < 3; mi++)
      {
        int                   mode = modes[mi];
        dp_wfm_synth_state_t *a    = dp_wfm_synth_create (
            DP_WFM_SYNTH_DSSS, fs, 0.0, 3.0, 1, 9, (int)spc, 7, 0, 0, 0.0);
        dp_wfm_synth_state_t *b = dp_wfm_synth_create (
            DP_WFM_SYNTH_DSSS, fs, 0.0, 3.0, 1, 9, (int)spc, 7, 0, 0, 0.0);
        DP_CHECK (a != NULL && b != NULL);
        const uint8_t *d  = (mode == DP_WFM_DSSS_DATA_BITS) ? pay : NULL;
        size_t         nd = (mode == DP_WFM_DSSS_DATA_BITS) ? 5 : 0;
        DP_CHECK (dp_wfm_synth_set_dsss_cont (a, code, sf, cps, mode, d, nd)
                  == 0);
        DP_CHECK (dp_wfm_synth_set_dsss_cont (b, code, sf, cps, mode, d, nd)
                  == 0);

        /* step() and steps() must agree bit-for-bit (shared chip kernel). */
        float _Complex blk[600];
        dp_wfm_synth_steps (a, blk, 600);
        int idn = 1;
        for (int i = 0; i < 600; i++)
          if (dp_wfm_synth_step (b) != blk[i])
            {
              idn = 0;
              break;
            }
        DP_CHECK (idn); /* step()==steps() for this data mode */

        /* mid-stream resume: a's state -> a fresh c, then both run on and the
         * outputs coincide (noisy, so the AWGN child rides too; prbs also
         * carries the PN child across the split). */
        dp_wfm_synth_reset (a);
        float _Complex ref[600], part[250], cont[350];
        dp_wfm_synth_steps (a, ref, 600);
        dp_wfm_synth_reset (a);
        dp_wfm_synth_steps (a, part, 250);
        size_t nb   = dp_wfm_synth_state_bytes (a);
        void  *blob = malloc (nb);
        dp_wfm_synth_get_state (a, blob);
        dp_wfm_synth_state_t *c = dp_wfm_synth_create (
            DP_WFM_SYNTH_DSSS, fs, 0.0, 3.0, 1, 9, (int)spc, 7, 0, 0, 0.0);
        DP_CHECK (dp_wfm_synth_set_dsss_cont (c, code, sf, cps, mode, d, nd)
                  == 0);
        DP_CHECK (dp_wfm_synth_set_state (c, blob) == 0);
        dp_wfm_synth_steps (c, cont, 350);
        int ok = 1;
        for (int i = 0; i < 250; i++)
          if (part[i] != ref[i])
            ok = 0;
        for (int i = 0; i < 350; i++)
          if (cont[i] != ref[250 + i])
            ok = 0;
        DP_CHECK (ok); /* part ++ cont == ref across the split */
        ((uint8_t *)blob)[0] ^= 0xFFu; /* envelope reject */
        DP_CHECK (dp_wfm_synth_set_state (c, blob) == DP_ERR_INVALID);
        free (blob);
        dp_wfm_synth_destroy (a);
        dp_wfm_synth_destroy (b);
        dp_wfm_synth_destroy (c);
      }

    /* code-only emits the pure code at nominal polarity (+code): chip k,
     * sampled at its chip-start, is code[k] ? -1 : +1. */
    {
      dp_wfm_synth_state_t *a = dp_wfm_synth_create (
          DP_WFM_SYNTH_DSSS, fs, 0.0, 100.0, 0, 9, (int)spc, 7, 0, 0, 0.0);
      DP_CHECK (dp_wfm_synth_set_dsss_cont (a, code, sf, cps,
                                            DP_WFM_DSSS_DATA_NONE, NULL, 0)
                == 0);
      /* heap, not a `blk[sf * spc]` VLA: sf/spc are const size_t, not integer
       * constant expressions, so the array would be a (folded) VLA -- clang
       * warns -Wgnu-folding-constant. */
      float _Complex *blk = malloc (sf * spc * sizeof *blk);
      dp_wfm_synth_steps (a, blk, sf * spc);
      int ok = 1;
      for (size_t k = 0; k < sf; k++)
        {
          float want = code[k] ? -1.0f : 1.0f;
          if (crealf (blk[k * spc]) != want)
            ok = 0;
        }
      DP_CHECK (ok); /* code-only == +code */
      free (blk);
      dp_wfm_synth_destroy (a);
    }

    /* the pure-code window, on the DATA clock: of every F symbols the first
     * W carry the pure code and the rest the payload, running on across
     * frames; the symbol clock is the stream's own free-running one, so a
     * frame edge falls at no particular chip phase; F = 0 is the windowless
     * stream, bit for bit; and a state split inside a data section resumes
     * exactly into the next frame. */
    {
      const size_t W   = 3,
                   F   = 8; /* a small frame: 3 code-only symbols, 5 data */
      const size_t nfr = 3;
      /* chips covering nfr frames: every chip's symbol floor(c/cps) < nfr*F */
      const size_t          nchips = (size_t)floor ((double)(nfr * F) * cps);
      const size_t          n      = nchips * spc;
      dp_wfm_synth_state_t *plain  = dp_wfm_synth_create (
          DP_WFM_SYNTH_DSSS, fs, 0.0, 100.0, 1, 9, (int)spc, 7, 0, 0, 0.0);
      dp_wfm_synth_state_t *off = dp_wfm_synth_create (
          DP_WFM_SYNTH_DSSS, fs, 0.0, 100.0, 1, 9, (int)spc, 7, 0, 0, 0.0);
      dp_wfm_synth_state_t *win = dp_wfm_synth_create (
          DP_WFM_SYNTH_DSSS, fs, 0.0, 100.0, 1, 9, (int)spc, 7, 0, 0, 0.0);
      DP_REQUIRE (plain && off && win);
      DP_CHECK (dp_wfm_synth_set_dsss_cont (plain, code, sf, cps,
                                            DP_WFM_DSSS_DATA_BITS, pay18, 18)
                == 0);
      DP_CHECK (dp_wfm_synth_set_dsss_cont (off, code, sf, cps,
                                            DP_WFM_DSSS_DATA_BITS, pay18, 18)
                == 0);
      DP_CHECK (dp_wfm_synth_set_dsss_cont (win, code, sf, cps,
                                            DP_WFM_DSSS_DATA_BITS, pay18, 18)
                == 0);
      DP_CHECK (dp_wfm_synth_set_dsss_window (win, F + 1, F)
                == -1); /* W > F */
      DP_CHECK (dp_wfm_synth_set_dsss_window (win, W, F) == 0);
      DP_CHECK (dp_wfm_synth_set_dsss_window (off, 0, 0) == 0);

      float _Complex *a = malloc (n * sizeof *a);
      float _Complex *b = malloc (n * sizeof *b);
      DP_REQUIRE (a && b);
      dp_wfm_synth_steps (plain, a, n);
      dp_wfm_synth_steps (off, b, n);
      int same = 1;
      for (size_t i = 0; i < n; i++)
        if (a[i] != b[i])
          same = 0;
      DP_CHECK_MSG (same, "frame_symbols = 0 must be the windowless stream");

      dp_wfm_synth_steps (win, a, n);
      /* chip c of the stream, sampled at its chip start, as a data bit. */
#define CHIP_BIT(c) ((crealf (a[(c) * spc]) < 0.0f) ^ (code[(c) % sf] & 1u))
      /* every chip belongs to symbol floor(c / cps) of the free-running
       * clock -- the windowless clock, which the window must not move */
      int pure = 1, has_data = 0, contiguous = 1;
      for (size_t c = 0; c < nchips; c++)
        {
          size_t pos = (size_t)((double)c / cps) % F;
          if (pos < W)
            {
              if (CHIP_BIT (c))
                pure = 0;
            }
          else if (CHIP_BIT (c))
            has_data = 1;
        }
      DP_CHECK_MSG (pure, "the window carries the pure code and nothing else");
      DP_CHECK_MSG (has_data, "the data section carries data");
      /* The free clock and contiguity: symbol j of the stream starts at chip
       * ceil(j * cps) -- the same edge with or without a window -- and the
       * data symbols, counted over every frame, carry pay[0], pay[1], ... */
      size_t seen = 0;
      for (size_t j = 0; j < nfr * F; j++)
        {
          if (j % F < W)
            continue;
          size_t start = (size_t)ceil ((double)j * cps);
          if (start >= nchips)
            break;
          uint8_t want = pay18[seen] & 1u;
          if (CHIP_BIT (start) != want)
            contiguous = 0;
          seen++;
        }
      DP_CHECK_MSG (contiguous, "symbol edges are the free clock's and the "
                                "payload runs on across frames");

      /* a split inside frame 0's data section, resumed into frame 1 */
      const size_t cut = ((size_t)ceil ((double)W * cps) + 17) * spc;
      dp_wfm_synth_reset (win);
      dp_wfm_synth_steps (win, b, cut);
      size_t nb   = dp_wfm_synth_state_bytes (win);
      void  *blob = malloc (nb);
      dp_wfm_synth_get_state (win, blob);
      dp_wfm_synth_state_t *c = dp_wfm_synth_create (
          DP_WFM_SYNTH_DSSS, fs, 0.0, 100.0, 1, 9, (int)spc, 7, 0, 0, 0.0);
      DP_CHECK (dp_wfm_synth_set_dsss_cont (c, code, sf, cps,
                                            DP_WFM_DSSS_DATA_BITS, pay18, 18)
                == 0);
      DP_CHECK (dp_wfm_synth_set_dsss_window (c, W, F) == 0);
      DP_CHECK (dp_wfm_synth_set_state (c, blob) == 0);
      dp_wfm_synth_steps (c, b + cut, n - cut);
      int resumed = 1;
      for (size_t i = 0; i < n; i++)
        if (a[i] != b[i])
          resumed = 0;
      DP_CHECK_MSG (resumed, "part ++ cont == ref across a split in the data "
                             "section, into the next frame");

      /* The window is a setter's value, so it travels in the blob (#2022):
         a synth restored WITHOUT dp_wfm_synth_set_dsss_window resumes the
         framed stream all the same. */
      dp_wfm_synth_state_t *d = dp_wfm_synth_create (
          DP_WFM_SYNTH_DSSS, fs, 0.0, 100.0, 1, 9, (int)spc, 7, 0, 0, 0.0);
      DP_CHECK (dp_wfm_synth_set_dsss_cont (d, code, sf, cps,
                                            DP_WFM_DSSS_DATA_BITS, pay18, 18)
                == 0);
      DP_CHECK (dp_wfm_synth_set_state (d, blob) == 0);
      float _Complex *e = malloc (n * sizeof *e);
      memcpy (e, b, cut * sizeof *e);
      dp_wfm_synth_steps (d, e + cut, n - cut);
      int carried = 1;
      for (size_t i = 0; i < n; i++)
        if (a[i] != e[i])
          carried = 0;
      DP_CHECK_MSG (carried, "the blob carries the window: a synth never "
                             "given one resumes the framed stream");

      /* ...and is checked by the setter's own rule. The window's two u64s
         follow the fixed fields: wtype and sym_pos (u32 x2, wtype since
         v6), cur_re/cur_im (f32 x2), six u64 counters, then
         cur_data/primed/data_ended (one byte each). */
      const size_t at_win = sizeof (dp_state_hdr_t) + 4 + 4 + 8 + 6 * 8 + 3;
      uint64_t     got_w = 0, got_f = 0;
      memcpy (&got_w, (unsigned char *)blob + at_win, 8);
      memcpy (&got_f, (unsigned char *)blob + at_win + 8, 8);
      DP_REQUIRE_MSG (got_w == W && got_f == F,
                      "the window sits where the forge below writes it");
      const uint64_t bad_w = (uint64_t)F + 1u; /* exceeds a non-zero frame */
      memcpy ((unsigned char *)blob + at_win, &bad_w, 8);
      DP_CHECK_MSG (dp_wfm_synth_set_state (d, blob) == DP_ERR_INVALID,
                    "a blob whose window breaks set_dsss_window's rule is "
                    "refused");
      free (e);
      dp_wfm_synth_destroy (d);
#undef CHIP_BIT
      free (blob);
      free (a);
      free (b);
      dp_wfm_synth_destroy (plain);
      dp_wfm_synth_destroy (off);
      dp_wfm_synth_destroy (win);
      dp_wfm_synth_destroy (c);
    }

    /* The DIRECT-form shaper (sps not a power of two, so dp_wfm_synth_set_rrc
     * builds a plain FIR, not the polyphase bank the spc=2 cases ride): its
     * steps() reads the payload cursor through its own branch, so step() ==
     * steps() is pinned there too, and a payload sent once ends in silence
     * -- exact zeros once the FIR has flushed the last chip. */
    {
      const size_t  sps3     = 3;
      const double  cps3     = (fs / (double)sps3) / 2100.0;
      const float   taps[5]  = { 0.1f, 0.2f, 0.4f, 0.2f, 0.1f };
      const uint8_t bits3[3] = { 1, 0, 1 };
      /* 3 data symbols, then well past the FIR's flush */
      const size_t          ndata = (size_t)ceil (3.0 * cps3) * sps3;
      const size_t          n     = ndata + 400;
      dp_wfm_synth_state_t *a     = dp_wfm_synth_create (
          DP_WFM_SYNTH_DSSS, fs, 0.0, 100.0, 0, 9, (int)sps3, 7, 0, 0, 0.0);
      dp_wfm_synth_state_t *b = dp_wfm_synth_create (
          DP_WFM_SYNTH_DSSS, fs, 0.0, 100.0, 0, 9, (int)sps3, 7, 0, 0, 0.0);
      DP_REQUIRE (a && b);
      DP_CHECK (dp_wfm_synth_set_dsss_cont (a, code, sf, cps3,
                                            DP_WFM_DSSS_DATA_BITS, bits3, 3)
                == 0);
      DP_CHECK (dp_wfm_synth_set_dsss_cont (b, code, sf, cps3,
                                            DP_WFM_DSSS_DATA_BITS, bits3, 3)
                == 0);
      DP_CHECK (dp_wfm_synth_set_rrc (a, taps, 5) == 0);
      DP_CHECK (dp_wfm_synth_set_rrc (b, taps, 5) == 0);
      float _Complex *blk = malloc (n * sizeof *blk);
      DP_REQUIRE (blk);
      /* in uneven blocks: the cursor is written back between calls, so a
         stale block-local copy of it only shows across a call boundary */
      for (size_t at = 0; at < n; at += 97)
        dp_wfm_synth_steps (a, blk + at, n - at < 97 ? n - at : 97);
      int same = 1, live = 0, silent = 1;
      for (size_t i = 0; i < n; i++)
        {
          if (dp_wfm_synth_step (b) != blk[i])
            same = 0;
          if (i < ndata / 2 && blk[i] != 0.0f)
            live = 1;
          if (i >= ndata + 16 && blk[i] != 0.0f)
            silent = 0;
        }
      DP_CHECK_MSG (same, "direct-FIR continuous dsss: step() == steps()");
      DP_CHECK_MSG (live, "the payload is on the air before it ends");
      DP_CHECK_MSG (silent, "a payload sent once ends in silence, through "
                            "the direct FIR");
      free (blk);
      dp_wfm_synth_destroy (a);
      dp_wfm_synth_destroy (b);
    }

    /* No seam, at a NON-integer chips-per-symbol. On the data clock the frame
     * is nothing but a data pattern, so a windowed synth must equal, byte for
     * byte, a windowless synth whose payload spells the frame out -- W zeros
     * then the next F-W payload bits, per frame -- through the same RRC
     * shaper, with the LO on, across three frames. A symbol clock restarted
     * at the data section (the frame edge would then sit on a chip), a
     * payload indexed by the frame position, a shaper or LO restart at a
     * window edge, or a PN re-seed all break it. */
    {
      const size_t W = 3, F = 9, nfr = 3; /* 6 data symbols a frame: not a
                                             multiple of the 5-bit payload,
                                             so a cursor rewind shows */
      const float  taps[5] = { 0.1f, 0.2f, 0.4f, 0.2f, 0.1f };
      const size_t nchips  = (size_t)floor ((double)(nfr * F) * cps);
      const size_t n       = nchips * spc;
      /* the windowless payload: W zeros then the next F-W bits of `pay`,
       * per frame, the cursor running on across frames */
      uint8_t spelled[3 * 9];
      size_t  cur = 0;
      for (size_t f = 0; f < nfr; f++)
        for (size_t j = 0; j < F; j++)
          spelled[f * F + j] = (j < W) ? 0u : (uint8_t)(pay18[cur++] & 1u);

      dp_wfm_synth_state_t *win
          = dp_wfm_synth_create (DP_WFM_SYNTH_DSSS, fs, 0.01 * fs, 100.0, 1, 9,
                                 (int)spc, 7, 0, 0, 0.0);
      dp_wfm_synth_state_t *flat
          = dp_wfm_synth_create (DP_WFM_SYNTH_DSSS, fs, 0.01 * fs, 100.0, 1, 9,
                                 (int)spc, 7, 0, 0, 0.0);
      DP_REQUIRE (win && flat);
      DP_CHECK (dp_wfm_synth_set_dsss_cont (win, code, sf, cps,
                                            DP_WFM_DSSS_DATA_BITS, pay18, 18)
                == 0);
      DP_CHECK (dp_wfm_synth_set_dsss_window (win, W, F) == 0);
      DP_CHECK (dp_wfm_synth_set_dsss_cont (flat, code, sf, cps,
                                            DP_WFM_DSSS_DATA_BITS, spelled,
                                            nfr * F)
                == 0);
      DP_CHECK (dp_wfm_synth_set_rrc (win, taps, 5) == 0);
      DP_CHECK (dp_wfm_synth_set_rrc (flat, taps, 5) == 0);
      float _Complex *a = malloc (n * sizeof *a);
      float _Complex *b = malloc (n * sizeof *b);
      DP_REQUIRE (a && b);
      dp_wfm_synth_steps (win, a, n);
      dp_wfm_synth_steps (flat, b, n);
      int identical = 1;
      for (size_t i = 0; i < n; i++)
        if (a[i] != b[i])
          identical = 0;
      DP_CHECK_MSG (identical, "a windowed synth equals a windowless one "
                               "spelling the same frame -- no seam");
      free (a);
      free (b);
      dp_wfm_synth_destroy (win);
      dp_wfm_synth_destroy (flat);
    }

    /* geometry rejects: no code; cps < 1; prbs with a bad pn_length (no PN);
     * BITS with no payload; no-op on a non-dsss synth. */
    {
      dp_wfm_synth_state_t *a = dp_wfm_synth_create (
          DP_WFM_SYNTH_DSSS, fs, 0.0, 100.0, 0, 9, (int)spc, 7, 0, 0, 0.0);
      DP_CHECK (dp_wfm_synth_set_dsss_cont (a, NULL, 0, cps,
                                            DP_WFM_DSSS_DATA_NONE, NULL, 0)
                == -1);
      DP_CHECK (dp_wfm_synth_set_dsss_cont (a, code, sf, 0.5,
                                            DP_WFM_DSSS_DATA_NONE, NULL, 0)
                == -1); /* cps < 1 */
      DP_CHECK (dp_wfm_synth_set_dsss_cont (a, code, sf, cps,
                                            DP_WFM_DSSS_DATA_BITS, NULL, 0)
                == -1); /* BITS without payload */
      dp_wfm_synth_destroy (a);
      /* prbs with an out-of-table pn_length leaves the PN NULL -> reject. */
      dp_wfm_synth_state_t *bad = dp_wfm_synth_create (
          DP_WFM_SYNTH_DSSS, fs, 0.0, 100.0, 0, 9, (int)spc, 99, 0, 0, 0.0);
      DP_CHECK (bad
                != NULL); /* burst dsss still builds over a bad pn_length */
      DP_CHECK (bad->pn == NULL);
      DP_CHECK (dp_wfm_synth_set_dsss_cont (bad, code, sf, cps,
                                            DP_WFM_DSSS_DATA_PRBS, NULL, 0)
                == -1);
      dp_wfm_synth_destroy (bad);
      dp_wfm_synth_state_t *tn = dp_wfm_synth_create (
          DP_WFM_SYNTH_TONE, fs, 0.0, 100.0, 0, 1, 1, 7, 0, 0, 0.0);
      DP_CHECK (dp_wfm_synth_set_dsss_cont (tn, code, sf, cps,
                                            DP_WFM_DSSS_DATA_NONE, NULL, 0)
                == 0); /* no-op for other types */
      dp_wfm_synth_destroy (tn);
    }
  }

  /* ── polyphase shaper serialization: the resamp shaper child + the `primed`
   *    latency flag resume bit-for-bit mid-stream, alongside the lo/awgn/pn
   *    children (pn carrier + noise + RRC shaping at a power-of-two sps). */
  {
    const float           taps[5] = { 0.1f, 0.2f, 0.4f, 0.2f, 0.1f };
    dp_wfm_synth_state_t *a       = dp_wfm_synth_create (
        DP_WFM_SYNTH_PN, 1e6, 1000.0, 5.0, 1, 7, 4, 7, 0, 0, 0.0);
    DP_CHECK (a && dp_wfm_synth_set_rrc (a, taps, 5) == 0);
    DP_CHECK (a && a->shaper != NULL && a->lo != NULL && a->awgn != NULL
              && a->pn != NULL);
    float _Complex ref[512], part[200], cont[312];
    dp_wfm_synth_steps (a, ref, 512);  /* uninterrupted reference */
    dp_wfm_synth_reset (a);            /* re-arm priming + rewind children */
    dp_wfm_synth_steps (a, part, 200); /* first leg, past the sps priming */
    size_t nb   = dp_wfm_synth_state_bytes (a);
    void  *blob = malloc (nb);
    dp_wfm_synth_get_state (a, blob);
    dp_wfm_synth_state_t *c = dp_wfm_synth_create (
        DP_WFM_SYNTH_PN, 1e6, 1000.0, 5.0, 1, 7, 4, 7, 0, 0, 0.0);
    DP_CHECK (c && dp_wfm_synth_set_rrc (c, taps, 5) == 0);
    DP_CHECK (dp_wfm_synth_set_state (c, blob) == 0);
    dp_wfm_synth_steps (c, cont, 312); /* resume from the handed-off state */
    int ok = 1;
    for (int i = 0; i < 200; i++)
      if (part[i] != ref[i])
        ok = 0;
    for (int i = 0; i < 312; i++)
      if (cont[i] != ref[200 + i])
        ok = 0;
    DP_CHECK (
        ok); /* shaper + primed resume: part ++ cont == ref bit-for-bit */
    ((uint8_t *)blob)[0] ^= 0xFFu; /* envelope reject leaves c untouched */
    DP_CHECK (dp_wfm_synth_set_state (c, blob) == DP_ERR_INVALID);
    free (blob);
    dp_wfm_synth_destroy (a);
    dp_wfm_synth_destroy (c);
  }

  /* ── §A  dp_wfm_synth_snr_over_fs / dp_wfm_synth_bps: the ONE SNR conversion
   * ────
   *
   * The header calls dp_wfm_synth_snr_over_fs "the one place this arithmetic
   * lives" and says getting it wrong is SILENT — the waveform is still a
   * waveform, at an SNR nobody asked for. Both it and dp_wfm_synth_bps had
   * ZERO mentions in any C test in the tree: the only thing pinning either was
   * test_wfm_compose.c's noise-power table, which reaches them through
   * dp_wfm_snr_over_fs() and only for the six segment-level cases it lists.
   *
   * The expected values below are LITERALS derived by hand from the formula
   * in the doc comment, never by calling the function — the same rule the
   * compose test learned. 10*log10(2) = 3.010299956639812 and
   * 10*log10(8) = 9.030899869919435; the rest is addition.
   */
  {
    const double fs_db = 12.0;
    /* mode 1 (over fs): the figure passes through untouched, whatever the
       span or the bits-per-symbol — those terms belong to the other modes. */
    DP_CHECK_NEAR (dp_wfm_synth_snr_over_fs (1, 1, 8.0, fs_db), 12.0, 1e-12);
    DP_CHECK_NEAR (dp_wfm_synth_snr_over_fs (1, 2, 8.0, fs_db), 12.0, 1e-12);
    DP_CHECK_NEAR (dp_wfm_synth_snr_over_fs (1, 2, 1.0, fs_db), 12.0, 1e-12);
    /* mode 3 (Es/No): snr − 10log10(span). The header's own worked example
       says 12 dB at 8 samples/symbol is 2.969 dB over fs. */
    DP_CHECK_NEAR (dp_wfm_synth_snr_over_fs (3, 1, 8.0, fs_db),
                   2.969100130080565, 1e-12);
    DP_CHECK_NEAR (dp_wfm_synth_snr_over_fs (3, 2, 8.0, fs_db),
                   2.969100130080565, 1e-12); /* bps is NOT in the Es branch */
    DP_CHECK_NEAR (dp_wfm_synth_snr_over_fs (3, 1, 5.0, 3.0),
                   -3.989700043360187, 1e-12);
    /* mode 2 (Eb/No): snr + 10log10(bps) − 10log10(span). The same figure
       read as Eb/No on QPSK is exactly 10log10(2) = 3.010 dB hotter. */
    DP_CHECK_NEAR (dp_wfm_synth_snr_over_fs (2, 2, 8.0, fs_db),
                   5.979400086720377, 1e-12);
    DP_CHECK_NEAR (dp_wfm_synth_snr_over_fs (2, 1, 8.0, fs_db),
                   2.969100130080565, 1e-12); /* bps 1: Eb/No == Es/No */
    DP_CHECK_NEAR (dp_wfm_synth_snr_over_fs (2, 1, 1.0, 7.0), 7.0, 1e-12);
    /* the span guard: a non-positive span is treated as 1 sample, so the
       conversion degenerates to the identity rather than to −inf/NaN. */
    DP_CHECK_NEAR (dp_wfm_synth_snr_over_fs (3, 1, 0.0, fs_db), 12.0, 1e-12);
    DP_CHECK_NEAR (dp_wfm_synth_snr_over_fs (3, 1, -5.0, fs_db), 12.0, 1e-12);
    DP_CHECK_NEAR (dp_wfm_synth_snr_over_fs (2, 2, 0.0, fs_db),
                   15.010299956639812, 1e-12);
    /* bps: QPSK carries two bits, EVERY other type carries one — including
       dsss, which is what makes ebno == esno for a DSSS source. Asserted
       over the whole enum, so a tenth type cannot be added without a
       deliberate answer here. */
    for (int t = DP_WFM_SYNTH_TONE; t <= DP_WFM_SYNTH_DSSS; t++)
      DP_CHECK (dp_wfm_synth_bps (t) == (t == DP_WFM_SYNTH_QPSK ? 2 : 1));
  }

  /* ── Eb/N0 on a bits synth follows the modulation set_bits names (#4326)
   *
   * create() cannot know it, so the noise it places is for one bit a symbol.
   * At 10 dB and 8 samples a symbol the noise power is 8 / (10 * bits a
   * symbol): 0.8, 0.4 for QPSK and 0.266667 for 8PSK. Es/N0 stays at 0.8
   * for every modulation. Literals, as above. */
  {
    static const uint8_t pat[6]  = { 1, 0, 1, 1, 0, 0 };
    static const double  want[4] = { 0.8, 0.8, 0.4, 0.8 / 3.0 };
    for (int mode = 2; mode <= 3; mode++)
      {
        dp_wfm_synth_state_t *s = dp_wfm_synth_create (
            DP_WFM_SYNTH_BITS, 1.0, 0.0, 10.0, mode, 1, 8, 7, 0, 0, 0.0);
        DP_CHECK (s != NULL);
        /* Down as well as up: each pattern replaces the one before it. */
        static const int order[6] = { 2, 3, 1, 2, 0, 2 };
        for (size_t k = 0; s && k < 6; k++)
          {
            const int m = order[k];
            DP_CHECK (dp_wfm_synth_set_bits (s, pat, 6, m) == 0);
            const double a = dp_awgn_get_amplitude (s->awgn);
            DP_CHECK_NEAR (2.0 * a * a, mode == 2 ? want[m] : 0.8, 1e-6);
          }
        dp_wfm_synth_destroy (s);
      }
    /* A synth made as QPSK already has the noise of two bits a symbol;
       turned into a bits synth, its first pattern must not count them
       again. */
    dp_wfm_synth_state_t *q = dp_wfm_synth_create (
        DP_WFM_SYNTH_QPSK, 1.0, 0.0, 10.0, 2, 1, 8, 7, 0, 0, 0.0);
    DP_CHECK (q && dp_wfm_synth_set_wtype (q, DP_WFM_SYNTH_BITS) == DP_OK);
    if (q)
      for (int m = 2; m >= 1; m--)
        {
          DP_CHECK (dp_wfm_synth_set_bits (q, pat, 6, m) == 0);
          const double a = dp_awgn_get_amplitude (q->awgn);
          DP_CHECK_NEAR (2.0 * a * a, want[m], 1e-6);
        }
    dp_wfm_synth_destroy (q);
    /* The blob carries the noise level, so it goes only into a synth with
       the modulation the level was placed for. */
    dp_wfm_synth_state_t *w[2];
    for (int k = 0; k < 2; k++)
      {
        w[k] = dp_wfm_synth_create (DP_WFM_SYNTH_BITS, 1.0, 0.0, 10.0, 2, 1, 8,
                                    7, 0, 0, 0.0);
        DP_CHECK (w[k] && dp_wfm_synth_set_bits (w[k], pat, 6, k + 1) == 0);
      }
    void *blob = malloc (dp_wfm_synth_state_bytes (w[0]));
    DP_CHECK (blob != NULL);
    dp_wfm_synth_get_state (w[0], blob);
    DP_CHECK (dp_wfm_synth_set_state (w[0], blob) == DP_OK);
    DP_CHECK (dp_wfm_synth_set_state (w[1], blob) == DP_ERR_INVALID);
    DP_CHECK_NEAR (2.0 * pow (dp_awgn_get_amplitude (w[1]->awgn), 2), 0.4,
                   1e-6);
    free (blob);
    dp_wfm_synth_destroy (w[0]);
    dp_wfm_synth_destroy (w[1]);
  }

  /* ── §B  create()'s `auto` resolves DSSS to fs, and that is DELIBERATE ────
   *
   * The generator and the composer resolve `auto` DIFFERENTLY for dsss: the
   * composer says Es/No because only it knows the spreading factor, while
   * create() says fs because the codes attach afterwards. The divergence is
   * documented in both files and asserted in neither, so nothing would have
   * noticed the two agreeing (which would silently move every bundled DSSS
   * source's noise by 10log10(sf·sps)).
   *
   * A codeless dsss synth holds cur_re = 0, so its output IS the noise term
   * and the measured power is the noise power directly. At snr = 9 dB the
   * two candidate answers are far apart: fs gives 10^(−0.9) = 0.125893,
   * while Es/No at sps = 8 would give 10^(−(9−9.0309)/10) = 1.00714.
   */
  {
    const size_t          n  = 200000;
    dp_wfm_synth_state_t *ds = dp_wfm_synth_create (
        DP_WFM_SYNTH_DSSS, 1e6, 0.0, 9.0, 0, 11, 8, 9, 0, 0, 0.0);
    DP_REQUIRE_MSG (ds != NULL, "auto/dsss: create");
    float _Complex *y = malloc (n * sizeof *y);
    DP_REQUIRE_MSG (y != NULL, "auto/dsss: alloc");
    dp_wfm_synth_steps (ds, y, n);
    double p = 0.0;
    for (size_t i = 0; i < n; i++)
      p += (double)(crealf (y[i]) * crealf (y[i])
                    + cimagf (y[i]) * cimagf (y[i]));
    p /= (double)n;
    DP_CHECK_NEAR (p, 0.125893, 0.005); /* fs, NOT the 1.007 of Es/No */
    free (y);
    dp_wfm_synth_destroy (ds);
  }

  /* ── §C  set_dsss_chips: the install path a dp_wfm_frame_desc_t burst takes
   * ──
   *
   * A public entry point with zero mentions anywhere in the tree. It is the
   * spreading half of set_dsss(), split out so a caller who assembled the
   * frame himself installs it through the SAME path — so the properties that
   * matter are the BPSK mapping, that the chips are copied (the header says
   * "@p chips stays the caller's"), and the rejects.
   */
  {
    uint8_t               chips[6] = { 1, 0, 0, 1, 1, 0 };
    dp_wfm_synth_state_t *dc       = dp_wfm_synth_create (
        DP_WFM_SYNTH_DSSS, 1e6, 0.0, 100.0, 1, 3, 2, 9, 0, 0, 0.0);
    DP_REQUIRE_MSG (dc != NULL, "set_dsss_chips: create");
    DP_CHECK (dp_wfm_synth_set_dsss_chips (dc, chips, 6) == 0);
    /* chip 1 → −1, chip 0 → +1, each held for the create-time sps (2). */
    float _Complex y[12];
    dp_wfm_synth_steps (dc, y, 12);
    for (size_t k = 0; k < 6; k++)
      {
        float want = chips[k] ? -1.0f : 1.0f;
        DP_CHECK_NEAR (crealf (y[2 * k]), want, 1e-6);
        DP_CHECK_NEAR (crealf (y[2 * k + 1]), want, 1e-6);
        DP_CHECK_NEAR (cimagf (y[2 * k]), 0.0f, 1e-6);
      }
    /* COPIED, not borrowed: mutating the caller's array after the call must
       not change a single output sample. A borrow would sail through every
       assertion above and only fail once the caller's buffer went away. */
    dp_wfm_synth_reset (dc);
    for (size_t k = 0; k < 6; k++)
      chips[k] ^= 1u; /* invert every chip in the CALLER's array */
    float _Complex y2[12];
    dp_wfm_synth_steps (dc, y2, 12);
    int same = 1;
    for (size_t i = 0; i < 12; i++)
      if (y[i] != y2[i])
        same = 0;
    DP_CHECK (same); /* the synth kept its own copy */
    /* rejects, and the documented no-op for every other type */
    DP_CHECK (dp_wfm_synth_set_dsss_chips (dc, NULL, 6) == -1);
    DP_CHECK (dp_wfm_synth_set_dsss_chips (dc, chips, 0) == -1);
    dp_wfm_synth_state_t *tn2 = dp_wfm_synth_create (
        DP_WFM_SYNTH_TONE, 1e6, 0.0, 100.0, 1, 3, 2, 9, 0, 0, 0.0);
    DP_REQUIRE_MSG (tn2 != NULL, "set_dsss_chips: tone create");
    DP_CHECK (dp_wfm_synth_set_dsss_chips (tn2, chips, 6) == 0); /* no-op */
    DP_CHECK (tn2->bits == NULL); /* and it really did nothing */
    dp_wfm_synth_destroy (tn2);
    dp_wfm_synth_destroy (dc);
  }

  /* ── §D  reseed_noise: NEW noise, and the signal must not move ───────────
   *
   * The composer calls this to give each repeat of a segment a fresh noise
   * realization while the underlying waveform stays bit-identical. Untested
   * anywhere. The falsifiable half is the SECOND clause: if the reseed
   * reached the PN as well, the symbol sequence would change too, and the
   * two runs would differ by SYMBOL scale (≈2) instead of noise scale. At
   * 40 dB over fs the noise is σ ≈ 0.007 per component, so the gap between
   * "noise moved" and "signal moved" is two orders of magnitude wide.
   */
  {
    const size_t    n = 4000;
    float _Complex *a = malloc (n * sizeof *a);
    float _Complex *b = malloc (n * sizeof *b);
    DP_REQUIRE_MSG (a && b, "reseed: alloc");
    dp_wfm_synth_state_t *ra = dp_wfm_synth_create (
        DP_WFM_SYNTH_BPSK, 1e6, 0.0, 40.0, 1, 7, 8, 7, 0, 0, 0.0);
    dp_wfm_synth_state_t *rb = dp_wfm_synth_create (
        DP_WFM_SYNTH_BPSK, 1e6, 0.0, 40.0, 1, 7, 8, 7, 0, 0, 0.0);
    DP_REQUIRE_MSG (ra && rb, "reseed: create");
    /* Advance BOTH first, so the PN is somewhere other than its initial
       register. Reseeding a synth whose LFSR has never stepped cannot show
       the signal moving — a sabotage that rewound the PN inside
       reseed_noise() passed this section until the warm-up was added. */
    dp_wfm_synth_steps (ra, a, 500);
    dp_wfm_synth_steps (rb, b, 500);
    dp_wfm_synth_steps (ra, a, n);
    dp_wfm_synth_reseed_noise (rb, 999u); /* only the noise is reseeded */
    dp_wfm_synth_steps (rb, b, n);
    double dmax = 0.0, amax = 0.0;
    for (size_t i = 0; i < n; i++)
      {
        double d = cabs ((double _Complex)a[i] - (double _Complex)b[i]);
        if (d > dmax)
          dmax = d;
        double m = cabs ((double _Complex)a[i]);
        if (m > amax)
          amax = m;
      }
    DP_CHECK (dmax > 1e-4); /* the reseed DID change the noise */
    DP_CHECK (dmax < 0.5);  /* but the symbols did not move (that is ≈2) */
    DP_CHECK (amax > 0.5);  /* precondition: there is a signal to move */
    /* a clean synth has no AWGN child, so reseeding it is a no-op — the
       output stays bit-identical rather than silently gaining noise. */
    dp_wfm_synth_state_t *cl = dp_wfm_synth_create (
        DP_WFM_SYNTH_BPSK, 1e6, 0.0, 100.0, 1, 7, 8, 7, 0, 0, 0.0);
    DP_REQUIRE_MSG (cl != NULL, "reseed/clean: create");
    float _Complex c1[64], c2[64];
    dp_wfm_synth_steps (cl, c1, 64);
    dp_wfm_synth_reset (cl);
    dp_wfm_synth_reseed_noise (cl, 12345u);
    dp_wfm_synth_steps (cl, c2, 64);
    int clean_same = 1;
    for (size_t i = 0; i < 64; i++)
      if (c1[i] != c2[i])
        clean_same = 0;
    DP_CHECK (clean_same);
    dp_wfm_synth_reseed_noise (NULL, 1u); /* documented NULL no-op */
    dp_wfm_synth_destroy (cl);
    dp_wfm_synth_destroy (ra);
    dp_wfm_synth_destroy (rb);
    free (a);
    free (b);
  }

  /* ── §E  noise_steps: a gap is the SEAMLESS continuation of the on-time ──
   *
   * The composer renders a segment's off-time through this, and the header's
   * claim is precise: it draws the identical AWGN sub-sequences the on-time
   * path would have drawn, because it chunks its dp_awgn_generate calls
   * exactly as dp_wfm_synth_steps does (the vectorized awgn path is NOT
   * block-boundary invariant, so the call PATTERN is the thing that has to
   * match, not just the sample count). The object's own test never touched it
   * — it was reachable only through test_wfm_compose.c.
   *
   * type=noise holds cur_re = 0, so the output IS the noise term and the two
   * paths can be compared bit-for-bit with no signal to subtract. The gap
   * length crosses the internal CH = 2048 chunk boundary on purpose: at 3000
   * samples a mismatched chunking diverges from sample 2048 onward, and at
   * any length below 2048 it could not.
   */
  {
    const size_t    n1 = 1000, n2 = 3000;
    float _Complex *g  = malloc (n2 * sizeof *g);
    float _Complex *on = malloc (n2 * sizeof *on);
    float _Complex *sk = malloc (n1 * sizeof *sk);
    DP_REQUIRE_MSG (g && on && sk, "noise_steps: alloc");
    dp_wfm_synth_state_t *na = dp_wfm_synth_create (
        DP_WFM_SYNTH_NOISE, 1e6, 0.0, 100.0, 1, 4, 8, 7, 0, 0, 0.0);
    dp_wfm_synth_state_t *nb = dp_wfm_synth_create (
        DP_WFM_SYNTH_NOISE, 1e6, 0.0, 100.0, 1, 4, 8, 7, 0, 0, 0.0);
    DP_REQUIRE_MSG (na && nb, "noise_steps: create");
    dp_wfm_synth_steps (na, sk, n1); /* both advance identically first */
    dp_wfm_synth_steps (nb, sk, n1);
    dp_wfm_synth_noise_steps (na, g, n2); /* the gap */
    dp_wfm_synth_steps (nb, on, n2);      /* the on-time it must match */
    int    seam      = 1;
    size_t first_bad = n2;
    for (size_t i = 0; i < n2; i++)
      if (g[i] != on[i])
        {
          if (seam)
            first_bad = i;
          seam = 0;
        }
    DP_CHECK_MSG (seam, "gap noise continues the on-time RNG stream");
    if (!seam)
      DP_TEST_ERR ("  first divergence at sample %zu of %zu\n", first_bad, n2);
    /* precondition: the stream is not all zeros, or the comparison above
       would hold for a noise_steps that generated nothing at all. */
    double e = 0.0;
    for (size_t i = 0; i < n2; i++)
      e += (double)(crealf (g[i]) * crealf (g[i]));
    DP_CHECK (e > 0.0);
    /* a clean synth has no AWGN child: exact zeros, nothing advanced. */
    dp_wfm_synth_state_t *cn = dp_wfm_synth_create (
        DP_WFM_SYNTH_TONE, 1e6, 0.0, 100.0, 1, 4, 8, 7, 0, 0, 0.0);
    DP_REQUIRE_MSG (cn != NULL, "noise_steps/clean: create");
    float _Complex z[16];
    for (size_t i = 0; i < 16; i++)
      z[i] = 7.0f + 7.0f * I; /* poison, so "wrote zeros" is falsifiable */
    dp_wfm_synth_noise_steps (cn, z, 16);
    int zeros = 1;
    for (size_t i = 0; i < 16; i++)
      if (z[i] != 0.0f + 0.0f * I)
        zeros = 0;
    DP_CHECK (zeros);
    dp_wfm_synth_noise_steps (NULL, z, 16); /* documented NULL no-op */
    dp_wfm_synth_destroy (cn);
    dp_wfm_synth_destroy (na);
    dp_wfm_synth_destroy (nb);
    free (g);
    free (on);
    free (sk);
  }

  /* ── §F  the ten accessors — read-back AND the behaviour each claims ─────
   *
   * All ten had zero mentions in any C test. Read-back alone would be
   * satisfied by a pair that stored into a field nothing reads, so each
   * setter is followed by the effect its doc comment promises.
   */
  {
    dp_wfm_synth_state_t *ac = dp_wfm_synth_create (
        DP_WFM_SYNTH_QPSK, 1e6, 0.0, 100.0, 1, 5, 4, 7, 0, 0, 0.0);
    DP_REQUIRE_MSG (ac != NULL, "accessors: create");
    DP_CHECK (dp_wfm_synth_get_wtype (ac) == DP_WFM_SYNTH_QPSK);
    DP_CHECK (dp_wfm_synth_get_nsps (ac) == 4);
    DP_CHECK (dp_wfm_synth_set_wtype (ac, DP_WFM_SYNTH_BPSK) == DP_OK);
    DP_CHECK (dp_wfm_synth_get_wtype (ac) == DP_WFM_SYNTH_BPSK);
    DP_CHECK (dp_wfm_synth_set_wtype (ac, DP_WFM_SYNTH_QPSK) == DP_OK);
    /* Not a waveform type: refused, and the type stays (#2095). */
    DP_CHECK (dp_wfm_synth_set_wtype (ac, 99) == DP_ERR_INVALID);
    DP_CHECK (dp_wfm_synth_set_wtype (ac, -1) == DP_ERR_INVALID);
    DP_CHECK (dp_wfm_synth_get_wtype (ac) == DP_WFM_SYNTH_QPSK);
    DP_CHECK (dp_wfm_synth_set_nsps (ac, 2) == DP_OK);
    DP_CHECK (dp_wfm_synth_get_nsps (ac) == 2);
    DP_CHECK (dp_wfm_synth_set_nsps (ac, 4) == DP_OK);
    /* sym_pos runs 0..nsps−1 and wraps: after k steps from a fresh reset it
       reads k mod nsps, and sym_pos == 0 means the NEXT sample starts a
       fresh symbol — which is what the doc comment offers for framing. */
    dp_wfm_synth_reset (ac);
    DP_CHECK (dp_wfm_synth_get_sym_pos (ac) == 0);
    for (int k = 1; k <= 9; k++)
      {
        (void)dp_wfm_synth_step (ac);
        DP_CHECK (dp_wfm_synth_get_sym_pos (ac) == k % 4);
      }
    /* cur_re/cur_im are the held symbol: for QPSK both legs are ±1/√2. */
    dp_wfm_synth_reset (ac);
    (void)dp_wfm_synth_step (ac);
    const float q = 0.70710678118654752f;
    DP_CHECK_NEAR (fabsf (dp_wfm_synth_get_cur_re (ac)), q, 1e-6);
    DP_CHECK_NEAR (fabsf (dp_wfm_synth_get_cur_im (ac)), q, 1e-6);
    /* an injected symbol takes effect within the current hold ... */
    dp_wfm_synth_set_cur_re (ac, 0.25f);
    dp_wfm_synth_set_cur_im (ac, -0.5f);
    DP_CHECK_NEAR (dp_wfm_synth_get_cur_re (ac), 0.25f, 1e-9);
    DP_CHECK_NEAR (dp_wfm_synth_get_cur_im (ac), -0.5f, 1e-9);
    float _Complex held
        = dp_wfm_synth_step (ac); /* sym_pos is 1..3: mid-hold */
    DP_CHECK_NEAR (crealf (held), 0.25f, 1e-6);
    DP_CHECK_NEAR (cimagf (held), -0.5f, 1e-6);
    /* ... and injecting sym_pos = 0 forces the NEXT step to latch a fresh
       symbol from the LFSR, overwriting the injected one. */
    dp_wfm_synth_set_sym_pos (ac, 0);
    DP_CHECK (dp_wfm_synth_get_sym_pos (ac) == 0);
    float _Complex fresh = dp_wfm_synth_step (ac);
    DP_CHECK_NEAR (fabsf (crealf (fresh)), q, 1e-6); /* latched, not 0.25 */
    DP_CHECK_NEAR (fabsf (cimagf (fresh)), q, 1e-6);
    dp_wfm_synth_destroy (ac);
  }

  /* ── §G  RRC shaping against an EXTERNAL truth (both branches) ───────────
   *
   * Two claims meet here, and each was pinned only against the other path:
   * set_rrc's "the taps are scaled by sqrt(sps) internally for unit transmit
   * power, so every caller passes the raw taps", and shaper_prime's "the
   * polyphase output aligns with the dense FIR to float precision". The
   * existing sections compare step() against steps() and shaped against
   * unshaped — both structurally blind to a shared error in the shaping
   * itself, exactly the trap the validation page warns about.
   *
   * The truth used here is neither path: a direct convolution of the
   * sqrt(sps)-scaled taps with the sps-upsampled symbol impulse train,
   * evaluated in double. sps = 4 takes the polyphase branch (power of two)
   * and sps = 3 the dense-FIR fallback, so ONE truth covers both.
   */
  {
    const float  taps[5]         = { 0.1f, -0.3f, 0.8f, 0.25f, -0.05f };
    const size_t ntaps           = 5;
    const float _Complex syms[4] = { 1.0f + 0.0f * I, 0.0f + 1.0f * I,
                                     -1.0f + 0.0f * I, 0.5f - 0.5f * I };
    const int sps_cases[2]       = { 4, 3 }; /* polyphase, then dense FIR */
    for (int c = 0; c < 2; c++)
      {
        const int             sps = sps_cases[c];
        const size_t          n   = 40;
        dp_wfm_synth_state_t *sh  = dp_wfm_synth_create (
            DP_WFM_SYNTH_SYMBOLS, 1e6, 0.0, 100.0, 1, 1, sps, 7, 0, 0, 0.0);
        DP_REQUIRE_MSG (sh != NULL, "rrc/truth: create");
        DP_CHECK (dp_wfm_synth_set_symbols (sh, syms, 4) == 0);
        DP_CHECK (dp_wfm_synth_set_rrc (sh, taps, ntaps) == 0);
        /* the branch actually under test, asserted so a change in set_rrc's
           selection rule cannot quietly collapse both cases onto one path */
        if (c == 0)
          DP_CHECK (sh->shaper != NULL && sh->fir == NULL);
        else
          DP_CHECK (sh->fir != NULL && sh->shaper == NULL);
        float _Complex *y = malloc (n * sizeof *y);
        DP_REQUIRE_MSG (y != NULL, "rrc/truth: alloc");
        dp_wfm_synth_steps (sh, y, n);
        const double scale = sqrt ((double)sps);
        int          ok    = 1;
        double       worst = 0.0;
        for (size_t i = 0; i < n; i++)
          {
            double _Complex want = 0.0;
            for (size_t k = 0; k < ntaps; k++)
              {
                if (k > i)
                  break;
                size_t j = i - k; /* impulse-train index */
                if (j % (size_t)sps)
                  continue; /* structural zero between symbols */
                want += (double)taps[k] * scale
                        * (double _Complex)syms[(j / (size_t)sps) % 4];
              }
            double err = cabs ((double _Complex)y[i] - want);
            if (err > worst)
              worst = err;
            if (err > 2e-6)
              ok = 0;
          }
        DP_CHECK_MSG (ok, "shaped output == scaled taps * upsampled symbols");
        if (!ok)
          DP_TEST_ERR ("  sps=%d worst |err| = %.3g\n", sps, worst);
        free (y);
        dp_wfm_synth_destroy (sh);
      }
  }

  /* The builder refuses a pn_poly with a bit at or above its register
   * (doppler#1636): dp_pn_create would mask 0x40 on a 5-bit register to no
   * feedback. Refused here, so every face that builds -- the composer, the
   * bound synth -- refuses it, whatever it asked first. */
  for (int type = DP_WFM_SYNTH_PN; type <= DP_WFM_SYNTH_QPSK; type++)
    {
      DP_CHECK_MSG (
          dp_wfm_synth_create (type, 1e6, 0.0, 100.0, 0, 1, 1, 5, 0x40, 0, 0.0)
              == NULL,
          "a pn_poly above its register is refused by the builder");
      dp_wfm_synth_state_t *ok = dp_wfm_synth_create (type, 1e6, 0.0, 100.0, 0,
                                                      1, 1, 5, 0x12, 0, 0.0);
      DP_CHECK_MSG (ok != NULL, "...and one inside it is built");
      dp_wfm_synth_destroy (ok);
    }

  /* A seed whose low pn_length bits are zero starts the register at 1, as
   * seed 0 does (doppler#1640). It used to BE the all-zero register -- a
   * constant stream at exit 0, reachable because the seed also seeds the
   * noise and scenes range it freely (plan_background's 1000 + k hit
   * 1024 on a 9-bit register). */
  {
    float _Complex a[64], b[64];
    dp_wfm_synth_state_t *s128 = dp_wfm_synth_create (
        DP_WFM_SYNTH_PN, 1e6, 0.0, 100.0, 0, 128, 1, 7, 0, 0, 0.0);
    dp_wfm_synth_state_t *s1 = dp_wfm_synth_create (
        DP_WFM_SYNTH_PN, 1e6, 0.0, 100.0, 0, 1, 1, 7, 0, 0, 0.0);
    DP_REQUIRE_MSG (s128 && s1, "seed 128 on 7 bits builds");
    dp_wfm_synth_steps (s128, a, 64);
    dp_wfm_synth_steps (s1, b, 64);
    DP_CHECK_MSG (memcmp (a, b, sizeof a) == 0,
                  "seed 128 on 7 bits is seed 1's sequence");
    int varies = 0;
    for (int i = 1; i < 64; i++)
      varies |= crealf (a[i]) != crealf (a[0]);
    DP_CHECK_MSG (varies, "...and is not constant");
    dp_wfm_synth_destroy (s128);
    dp_wfm_synth_destroy (s1);
  }

  /* -- dp_wfm_synth_prod: the waveform-multiplication operator ---------------
   * out[i] = in[i] * (the synth's next output), advancing the synth exactly as
   * steps() does. Three sources cover its three generators: a tone (LO), a
   * chirp (its own phase recurrence) and a noisy BPSK (PN + AWGN). */
  {
    enum
    {
      PN_N = 700 /* > two 256-sample scratch chunks */
    };
    static float _Complex x[PN_N], ys[PN_N], ref[PN_N], got[PN_N], b1[PN_N],
        b2[PN_N];
    uint32_t st = 91u;
    for (int i = 0; i < PN_N; i++)
      {
        const float re = (float)dp_gauss (&st);
        const float im = (float)dp_gauss (&st);
        x[i]           = re + im * I;
      }
    for (int kind = 0; kind < 3; kind++)
      {
        dp_wfm_synth_state_t *mk[4];
        for (int j = 0; j < 4; j++)
          {
            if (kind == 0)
              mk[j] = dp_wfm_synth_create (DP_WFM_SYNTH_TONE, 1e6, 1.25e5,
                                           100.0, 0, 1, 8, 7, 0, 0, 0.0);
            else if (kind == 1)
              {
                mk[j] = dp_wfm_synth_create (DP_WFM_SYNTH_CHIRP, 1e6, 1e4,
                                             100.0, 0, 1, 8, 7, 0, 0, 3e5);
                if (mk[j])
                  dp_wfm_synth_set_chirp_span (mk[j], PN_N);
              }
            else
              mk[j] = dp_wfm_synth_create (DP_WFM_SYNTH_BPSK, 1e6, 0.0, 12.0,
                                           0, 7, 4, 9, 0, 0, 0.0);
            DP_REQUIRE (mk[j] != NULL);
          }
        dp_wfm_synth_state_t *p = mk[0], *r = mk[1], *ip = mk[2], *sp = mk[3];

        /* (a) the product agrees (to rounding, see PROD_RTOL) with the
         * elementwise product of an independent steps() run from an identical
         * second synth; `ys` keeps that run's samples, the magnitude scale of
         * every comparison below. */
        dp_wfm_synth_steps (r, ys, PN_N);
        for (int i = 0; i < PN_N; i++)
          ref[i] = ys[i] * x[i];
        dp_wfm_synth_prod (p, x, PN_N, got);
        DP_CHECK_MSG (prod_worst_rel_err (ref, got, x, ys, PN_N) <= PROD_RTOL,
                      "prod == in * steps, to rounding");

        /* the synth advanced exactly as steps() would: identical state. */
        {
          size_t nb = dp_wfm_synth_state_bytes (p);
          DP_CHECK (nb == dp_wfm_synth_state_bytes (r));
          void *ba = malloc (nb), *bb = malloc (nb);
          dp_wfm_synth_get_state (p, ba);
          dp_wfm_synth_get_state (r, bb);
          DP_CHECK_MSG (memcmp (ba, bb, nb) == 0,
                        "prod leaves the state steps() would");
          free (ba);
          free (bb);
        }

        /* (b) in place == out of place, to rounding. It compares against
           `got`, the out-of-place result (a) just pinned to the independent
           reference, so it is only as strong as (a): a core that reads `out`
           instead of `in` goes red here because (a) went red first, not
           because (b) knows the right answer. What (b) adds is the aliasing
           itself -- out == in must not read an element it already
           overwrote. */
        memcpy (b1, x, sizeof x);
        dp_wfm_synth_prod (ip, b1, PN_N, b1);
        DP_CHECK_MSG (prod_worst_rel_err (b1, got, x, ys, PN_N) <= PROD_RTOL,
                      "prod in place == out of place, to rounding");

        /* (c) split calls == one call to rounding, and the state after is
           byte-for-byte the one-call state (the synth's advance is exact,
           only the product's rounding is path-dependent). */
        dp_wfm_synth_prod (sp, x, 3, b2);
        dp_wfm_synth_prod (sp, x + 3, 5, b2 + 3);
        dp_wfm_synth_prod (sp, x + 8, PN_N - 8, b2 + 8);
        DP_CHECK_MSG (prod_worst_rel_err (b2, got, x, ys, PN_N) <= PROD_RTOL,
                      "3 + 5 + rest == one call, to rounding");
        {
          size_t nb = dp_wfm_synth_state_bytes (sp);
          void  *ba = malloc (nb), *bb = malloc (nb);
          dp_wfm_synth_get_state (sp, ba);
          dp_wfm_synth_get_state (p, bb);
          DP_CHECK_MSG (memcmp (ba, bb, nb) == 0,
                        "split calls end in the one-call state");
          free (ba);
          free (bb);
        }

        /* (d) n == 0 touches nothing and does not advance the synth. */
        {
          size_t nb               = dp_wfm_synth_state_bytes (p);
          void  *ba               = malloc (nb);
          void  *bb               = malloc (nb);
          float _Complex sentinel = 7.0f + 9.0f * I;
          dp_wfm_synth_get_state (p, ba);
          dp_wfm_synth_prod (p, x, 0, &sentinel);
          dp_wfm_synth_get_state (p, bb);
          DP_CHECK_MSG (memcmp (ba, bb, nb) == 0 && crealf (sentinel) == 7.0f,
                        "n == 0 is a no-op that does not advance");
          free (ba);
          free (bb);
        }
        for (int j = 0; j < 4; j++)
          dp_wfm_synth_destroy (mk[j]);
      }
  }

  /* -- dp_wfm_synth_sweep_ends: the one home of the centering arithmetic --
   * f0 sits half a sample of slope behind f_mid - k*center (the synth's
   * increment lands after its sample); the span adds k per sample. */
  {
    double f0 = 0.0, f1 = 0.0;
    dp_wfm_synth_sweep_ends (2000.0, 300.0, 1e3, 1000, 100.0, &f0, &f1);
    DP_CHECK_MSG (fabs (f0 - (300.0 - 0.5 * (100.0 - 0.5))) < 1e-12,
                  "sweep_ends: f0 = f_mid - k*(center - 1/2)");
    DP_CHECK_MSG (fabs (f1 - (f0 + 0.5 * 1000.0)) < 1e-12,
                  "sweep_ends: f_end = f0 + k*n");
  }

  /* -- dp_swept_rotate: the special case, a rotation about a stated center --
   * The applied phase is the closed form up to ONE constant (the synth's
   * phase is 0 at sample 0, the target's at u = 0), so the check divides the
   * constant out by comparing every sample against sample 0. */
  {
    enum
    {
      RN = 1000
    };
    static float _Complex y[RN];
    /* tone at fs 1; tone at fs 2000; chirp at fs 1; chirp at fs 2000 about an
       off-center sample. */
    const double sf_[] = { 1.0, 2000.0, 1.0, 2000.0 };
    const double ff_[] = { 0.0125, 300.0, 0.05, 300.0 };
    const double r_[]  = { 0.0, 0.0, 1e-4, 1e3 };
    const double ctr_[]
        = { 0.5 * (RN - 1), 0.5 * (RN - 1), 0.5 * (RN - 1), 100.0 };
    for (int c = 0; c < 4; c++)
      {
        const double sf = sf_[c], ff = ff_[c], r = r_[c], ctr = ctr_[c];
        for (int i = 0; i < RN; i++)
          y[i] = 1.0f;
        dp_swept_rotate (y, RN, sf, ff, r, ctr);
        double worst = 0.0;
        for (int i = 0; i < RN; i++)
          {
            const double u = i - ctr, u0 = -ctr;
            const double ph = 2.0 * M_PI
                              * (ff / sf * (u - u0)
                                 + 0.5 * r / (sf * sf) * (u * u - u0 * u0));
            const double _Complex want = cexp (I * ph);
            const double _Complex have
                = (double _Complex)y[i] * conj ((double _Complex)y[0]);
            const double e = cabs (have - want);
            if (e > worst)
              worst = e;
          }
        DP_CHECK_MSG (worst < 2e-3,
                      "rotate applies the closed-form phase (to a constant)");
        /* (f) the instantaneous frequency is where claimed, at both ends:
           the angle between neighbors, cycles per sample. */
        for (int e = 0; e < 2; e++)
          {
            const int    i    = e ? RN - 2 : 0;
            const double w    = carg ((double _Complex)y[i + 1]
                                      * conj ((double _Complex)y[i]))
                                / (2.0 * M_PI);
            const double u    = (double)i + 0.5 - ctr;
            const double want = ff / sf + r / (sf * sf) * u;
            DP_CHECK_MSG (fabs (w - want) < 1e-4,
                          "instantaneous frequency matches at the ends");
          }
        /* a nonzero rate really moves the frequency between the ends. */
        if (r != 0.0)
          {
            const double a
                = carg ((double _Complex)y[1] * conj ((double _Complex)y[0]));
            const double z = carg ((double _Complex)y[RN - 1]
                                   * conj ((double _Complex)y[RN - 2]));
            DP_CHECK_MSG (fabs (z - a) / (2.0 * M_PI)
                              > 0.5 * fabs (r) / (sf * sf) * (RN - 2),
                          "the far end's frequency differs from the near's");
          }
      }
  }

  /* ---------------------------------------------------------------- *
   * #2095: set_wtype refuses a type the engine cannot run                 *
   * ---------------------------------------------------------------- */
  {
    /* A tone engine built no PN source, so PN, BPSK and QPSK are refused
       rather than read through a NULL generator on the next step: that
       step segfaulted (#2095). The engine keeps its type and still runs. */
    {
      dp_wfm_synth_state_t *tone = dp_wfm_synth_create (
          DP_WFM_SYNTH_TONE, 1e6, 1e3, 100.0, 1, 5, 4, 7, 0, 0, 0.0);
      DP_REQUIRE_MSG (tone != NULL, "accessors: tone create");
      float _Complex out[16];
      for (int t = DP_WFM_SYNTH_PN; t <= DP_WFM_SYNTH_QPSK; t++)
        DP_CHECK (dp_wfm_synth_set_wtype (tone, t) == DP_ERR_INVALID);
      DP_CHECK (dp_wfm_synth_get_wtype (tone) == DP_WFM_SYNTH_TONE);
      dp_wfm_synth_steps (tone, out, 16); /* right after the refusals */
      /* The accepted side, pinned: every type that reads no PN source. */
      for (int t = DP_WFM_SYNTH_CHIRP; t <= DP_WFM_SYNTH_DSSS; t++)
        DP_CHECK (dp_wfm_synth_set_wtype (tone, t) == DP_OK);
      DP_CHECK (dp_wfm_synth_set_wtype (tone, DP_WFM_SYNTH_NOISE) == DP_OK);
      DP_CHECK (dp_wfm_synth_set_wtype (tone, DP_WFM_SYNTH_TONE) == DP_OK);
      dp_wfm_synth_steps (tone, out, 16);

      /* With a shaper attached, every type but symbols/bits/dsss reads the
         PN source too (dp_wfm_synth_next_symbol), so a shaped engine without
         one refuses tone, noise and chirp as well. Two ways to get there:
         a tone engine switched to bits, then set_rrc; and an engine created
         as symbols, then set_rrc. Both segfaulted on the next step. */
      const float taps[1] = { 1.0f };
      DP_CHECK (dp_wfm_synth_set_wtype (tone, DP_WFM_SYNTH_BITS) == DP_OK);
      DP_CHECK (dp_wfm_synth_set_rrc (tone, taps, 1) == DP_OK);
      DP_CHECK (tone->shaper != NULL); /* the path under test exists */
      DP_CHECK (dp_wfm_synth_set_wtype (tone, DP_WFM_SYNTH_TONE)
                == DP_ERR_INVALID);
      DP_CHECK (dp_wfm_synth_get_wtype (tone) == DP_WFM_SYNTH_BITS);
      dp_wfm_synth_steps (tone, out, 16);
      dp_wfm_synth_destroy (tone);

      dp_wfm_synth_state_t *sy = dp_wfm_synth_create (
          DP_WFM_SYNTH_SYMBOLS, 1e6, 1e3, 100.0, 1, 5, 4, 7, 0, 0, 0.0);
      DP_REQUIRE_MSG (sy != NULL, "accessors: symbols create");
      DP_CHECK (dp_wfm_synth_set_rrc (sy, taps, 1) == DP_OK);
      DP_CHECK (sy->shaper != NULL);
      DP_CHECK (dp_wfm_synth_set_wtype (sy, DP_WFM_SYNTH_TONE)
                == DP_ERR_INVALID);
      DP_CHECK (dp_wfm_synth_set_wtype (sy, DP_WFM_SYNTH_NOISE)
                == DP_ERR_INVALID);
      DP_CHECK (dp_wfm_synth_set_wtype (sy, DP_WFM_SYNTH_CHIRP)
                == DP_ERR_INVALID);
      DP_CHECK (dp_wfm_synth_set_wtype (sy, DP_WFM_SYNTH_DSSS) == DP_OK);
      dp_wfm_synth_steps (sy, out, 16);
      dp_wfm_synth_destroy (sy);

      /* A dsss engine whose length has an MLS polynomial has a PN source,
         so PN is accepted there. */
      dp_wfm_synth_state_t *ds = dp_wfm_synth_create (
          DP_WFM_SYNTH_DSSS, 1e6, 1e3, 100.0, 1, 5, 4, 7, 0, 0, 0.0);
      DP_REQUIRE_MSG (ds != NULL, "accessors: dsss create");
      DP_CHECK (ds->pn != NULL);
      DP_CHECK (dp_wfm_synth_set_wtype (ds, DP_WFM_SYNTH_PN) == DP_OK);
      dp_wfm_synth_steps (ds, out, 16);
      dp_wfm_synth_destroy (ds);
    }
  }

  /* The type travels in the blob (#2095): a type set_wtype accepted is the
     type a restore gives, and a blob naming a type the target cannot run is
     refused with the target byte-identical. */
  {
    dp_wfm_synth_state_t *src = dp_wfm_synth_create (
        DP_WFM_SYNTH_TONE, 1e6, 1e3, 100.0, 1, 5, 4, 7, 0, 0, 0.0);
    dp_wfm_synth_state_t *dst = dp_wfm_synth_create (
        DP_WFM_SYNTH_TONE, 1e6, 1e3, 100.0, 1, 5, 4, 7, 0, 0, 0.0);
    DP_REQUIRE_MSG (src != NULL && dst != NULL, "wtype blob: create");
    DP_CHECK (dp_wfm_synth_set_wtype (src, DP_WFM_SYNTH_CHIRP) == DP_OK);
    void *blob = malloc (dp_wfm_synth_state_bytes (src));
    DP_REQUIRE_MSG (blob != NULL, "wtype blob: alloc");
    dp_wfm_synth_get_state (src, blob);
    DP_CHECK (dp_wfm_synth_set_state (dst, blob) == DP_OK);
    DP_CHECK (dp_wfm_synth_get_wtype (dst) == DP_WFM_SYNTH_CHIRP);
    free (blob);
    dp_wfm_synth_destroy (src);
    /* The forged word is the first payload word, where wtype is written. */
    const size_t   H     = sizeof (dp_state_hdr_t);
    const uint32_t bad[] = { (uint32_t)DP_WFM_SYNTH_PN,
                             (uint32_t)DP_WFM_SYNTH_BPSK,
                             (uint32_t)DP_WFM_SYNTH_QPSK,
                             99u,
                             UINT32_MAX,
                             0x80000000u };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
      DP_STATE_FORGE_TEST (dp_wfm_synth, dst, DP_WFM_SYNTH_STATE_MAGIC,
                           DP_WFM_SYNTH_STATE_VERSION, H, &bad[i],
                           sizeof bad[i]);
    dp_wfm_synth_destroy (dst);

    /* With a shaper attached every type but symbols, bits and dsss reads the
       PN source, so a forge to TONE is refused on a shaped engine that has
       none, though a tone engine takes the same word. */
    const float           taps[1] = { 1.0f };
    dp_wfm_synth_state_t *sh      = dp_wfm_synth_create (
        DP_WFM_SYNTH_SYMBOLS, 1e6, 1e3, 100.0, 1, 5, 4, 7, 0, 0, 0.0);
    DP_REQUIRE_MSG (sh != NULL, "wtype blob: symbols create");
    DP_CHECK (dp_wfm_synth_set_rrc (sh, taps, 1) == DP_OK);
    DP_CHECK (sh->shaper != NULL && sh->pn == NULL);
    const uint32_t tone = (uint32_t)DP_WFM_SYNTH_TONE;
    DP_STATE_FORGE_TEST (dp_wfm_synth, sh, DP_WFM_SYNTH_STATE_MAGIC,
                         DP_WFM_SYNTH_STATE_VERSION, H, &tone, sizeof tone);
    dp_wfm_synth_destroy (sh);
  }

  /* ---------------------------------------------------------------- *
   * #2142: a forged field is refused, the object untouched           *
   * ---------------------------------------------------------------- */
  /* The blob's fixed fields, from the header: wtype and sym_pos (u32),
     cur_re/cur_im (f32 x2), bit_idx and sym_read_idx (u64), chirp_ph (f64),
     chirp_n, chip_n and sym_idx (u64), cur_data/primed/data_ended (one byte
     each), the DSSS window (u64 x2), then the six child-presence bytes. */
  {
    const size_t H = sizeof (dp_state_hdr_t);
    enum
    {
      AT_WTYPE        = 0, /* v6: set_wtype's value leads the payload */
      AT_SYM_POS      = 4,
      AT_CUR_RE       = 4 + 4,
      AT_SYM_READ_IDX = 4 + 4 + 4 + 4 + 8,
      AT_CHIP_N       = 4 + 4 + 4 + 4 + 4 * 8, /* after four u64/f64 */
      AT_SYM_IDX      = AT_CHIP_N + 8,
      AT_CODE_ONLY    = 4 + 4 + 4 + 4 + 6 * 8 + 3, /* after six u64 counters */
      AT_PRES         = AT_CODE_ONLY + 16
    };

    /* The kernel reads symbols[sym_read_idx] BEFORE it wraps it. */
    dp_wfm_synth_state_t *s = dp_wfm_synth_create (
        DP_WFM_SYNTH_SYMBOLS, 1000000.0, 0.0, 100.0, 0, 1, 8, 7, 0, 0, 0.0);
    DP_CHECK (s != NULL);
    if (s)
      {
        /* With no symbols set the index must be 0. */
        const uint64_t one = 1;
        DP_STATE_FORGE_TEST (dp_wfm_synth, s, DP_WFM_SYNTH_STATE_MAGIC,
                             DP_WFM_SYNTH_STATE_VERSION, H + AT_SYM_READ_IDX,
                             &one, sizeof one);
        const float _Complex syms[3] = { 1.0f, -1.0f, 1.0f };
        DP_CHECK (dp_wfm_synth_set_symbols (s, syms, 3) == 0);
        const uint64_t bad_idx[] = { 3, UINT64_MAX };
        for (size_t i = 0; i < sizeof bad_idx / sizeof *bad_idx; i++)
          DP_STATE_FORGE_TEST (dp_wfm_synth, s, DP_WFM_SYNTH_STATE_MAGIC,
                               DP_WFM_SYNTH_STATE_VERSION, H + AT_SYM_READ_IDX,
                               &bad_idx[i], sizeof bad_idx[i]);
        dp_wfm_synth_destroy (s);
      }

    /* sym_pos indexes the one-symbol chip buffer, so a blob or a setter may
       only place it in [0, nsps), and nsps may not be 0. A refusal leaves the
       synth byte-identical (DP_STATE_FORGE_TEST proves that for the blob; the
       setters are checked by their return and by reading the field back). */
    s = dp_wfm_synth_create (DP_WFM_SYNTH_SYMBOLS, 1000000.0, 0.0, 100.0, 0, 1,
                             8, 7, 0, 0, 0.0);
    DP_CHECK (s != NULL);
    if (s)
      {
        const int      nsps = dp_wfm_synth_get_nsps (s);
        const uint32_t bad_pos[]
            = { (uint32_t)nsps, (uint32_t)-1u, 0x7FFFFFFFu, 0x80000000u };
        for (size_t i = 0; i < sizeof bad_pos / sizeof *bad_pos; i++)
          DP_STATE_FORGE_TEST (dp_wfm_synth, s, DP_WFM_SYNTH_STATE_MAGIC,
                               DP_WFM_SYNTH_STATE_VERSION, H + AT_SYM_POS,
                               &bad_pos[i], sizeof bad_pos[i]);

        /* A child-presence byte must agree with the config. Flipping the FIR
           flag is refused, and refused BEFORE the first write: the blob below
           also changes a scalar that commits (cur_re), so a commit ahead of
           the presence check leaves the synth changed. */
        const uint8_t flip = s->fir ? 0 : 1;
        DP_STATE_FORGE_TEST (dp_wfm_synth, s, DP_WFM_SYNTH_STATE_MAGIC,
                             DP_WFM_SYNTH_STATE_VERSION, H + AT_PRES, &flip,
                             sizeof flip);
        {
          const float    cre = 0.5f;
          const size_t   nb  = dp_wfm_synth_state_bytes (s);
          unsigned char *g = malloc (nb), *f = malloc (nb);
          unsigned char *pre = malloc (nb), *post = malloc (nb);
          DP_CHECK (g && f && pre && post);
          if (g && f && pre && post)
            {
              dp_wfm_synth_get_state (s, g);
              memcpy (f, g, nb);
              memcpy (f + H + AT_CUR_RE, &cre, sizeof cre);
              memcpy (f + H + AT_PRES, &flip, sizeof flip);
              dp_wfm_synth_get_state (s, pre);
              DP_CHECK (dp_wfm_synth_set_state (s, f) == DP_ERR_INVALID);
              dp_wfm_synth_get_state (s, post);
              DP_CHECK (memcmp (pre, post, nb) == 0);
            }
          free (g);
          free (f);
          free (pre);
          free (post);
        }

        /* the setters: refused values change nothing */
        DP_CHECK (dp_wfm_synth_set_sym_pos (s, 3) == DP_OK);
        DP_CHECK (dp_wfm_synth_set_sym_pos (s, nsps) == DP_ERR_INVALID);
        DP_CHECK (dp_wfm_synth_set_sym_pos (s, -1) == DP_ERR_INVALID);
        DP_CHECK (dp_wfm_synth_get_sym_pos (s) == 3);
        DP_CHECK (dp_wfm_synth_set_sym_pos (s, nsps - 1) == DP_OK);
        DP_CHECK (dp_wfm_synth_get_sym_pos (s) == nsps - 1);

        /* nsps may not be 0 (divide by zero in the kernel), nor drop to or
           below the current sym_pos */
        DP_CHECK (dp_wfm_synth_set_nsps (s, 0) == DP_ERR_INVALID);
        DP_CHECK (dp_wfm_synth_set_nsps (s, -4) == DP_ERR_INVALID);
        DP_CHECK (dp_wfm_synth_get_nsps (s) == nsps);
        DP_CHECK (dp_wfm_synth_set_nsps (s, nsps - 1) == DP_ERR_INVALID);
        DP_CHECK (dp_wfm_synth_set_sym_pos (s, 0) == DP_OK);
        DP_CHECK (dp_wfm_synth_set_nsps (s, 2) == DP_OK);
        DP_CHECK (dp_wfm_synth_get_nsps (s) == 2);
        dp_wfm_synth_destroy (s);
      }

    /* The continuous-DSSS symbol clock (#2745). set_state re-derives
       next_edge from sym_idx through dp_wfm_dsss_cont_edge, which walks chip
       by chip and never ends for a huge k, so a forged sym_idx used to hang
       it. Each forge below changes ONE of chip_n / sym_idx; a hang would
       stall the run (ctest has no timeout yet: #2786). The untouched blob is
       the positive control the macro runs itself. */
    {
      const uint8_t code[31]
          = { 1, 0, 1, 1, 0, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 0,
              1, 1, 0, 1, 0, 0, 1, 1, 1, 0, 0, 1, 0, 1, 1 };
      s = dp_wfm_synth_create (DP_WFM_SYNTH_DSSS, 1000000.0, 0.0, 3.0, 1, 9, 2,
                               7, 0, 0, 0.0);
      DP_CHECK (s != NULL);
      if (s)
        {
          DP_CHECK (dp_wfm_synth_set_dsss_cont (s, code, 31, 2.7,
                                                DP_WFM_DSSS_DATA_PRBS, NULL, 0)
                    == 0);
          float _Complex tmp[400];
          dp_wfm_synth_steps (s, tmp, 400);
          DP_REQUIRE_MSG (s->chip_n > 100 && s->sym_idx > 10,
                          "the synth has run far enough to carry a clock");
          const uint64_t sym = s->sym_idx;
          const uint64_t bad_sym[]
              = { UINT64_MAX,        (uint64_t)1 << 62, (uint64_t)1 << 53,
                  s->chip_n + 1000u, /* past chip_n / cps + 1 */
                  sym + 1u,          /* inside the bound, off the clock */
                  sym - 1u };
          for (size_t i = 0; i < sizeof bad_sym / sizeof *bad_sym; i++)
            DP_STATE_FORGE_TEST (dp_wfm_synth, s, DP_WFM_SYNTH_STATE_MAGIC,
                                 DP_WFM_SYNTH_STATE_VERSION, H + AT_SYM_IDX,
                                 &bad_sym[i], sizeof bad_sym[i]);
          const uint64_t bad_chip[]
              = { (uint64_t)1 << 60, UINT64_MAX, ((uint64_t)1 << 53) + 1u,
                  0u /* sym_idx is not 0 */ };
          for (size_t i = 0; i < sizeof bad_chip / sizeof *bad_chip; i++)
            DP_STATE_FORGE_TEST (dp_wfm_synth, s, DP_WFM_SYNTH_STATE_MAGIC,
                                 DP_WFM_SYNTH_STATE_VERSION, H + AT_CHIP_N,
                                 &bad_chip[i], sizeof bad_chip[i]);

          /* The limit itself, as a genuine-shaped (chip_n, sym_idx) pair
             (they are adjacent in the blob): 2^53 chips is accepted and the
             stream steps on promptly, 2^53 + 1 is refused. Only refusals
             were pinned there before, and the termination argument at the
             limit had been read, never run. */
          {
            const double   cps   = 2.7;
            const uint64_t lim   = (uint64_t)1 << 53;
            uint64_t       ok[2] = { lim, clock_sym_after (lim, cps) };
            uint64_t bad[2] = { lim + 1u, clock_sym_after (lim + 1u, cps) };
            uint64_t mid[2] = { lim / 2u, clock_sym_after (lim / 2u, cps) };
            DP_STATE_ACCEPT_TEST (dp_wfm_synth, s, H + AT_CHIP_N, mid,
                                  sizeof mid);
            DP_STATE_ACCEPT_TEST (dp_wfm_synth, s, H + AT_CHIP_N, ok,
                                  sizeof ok);
            DP_STATE_FORGE_TEST (dp_wfm_synth, s, DP_WFM_SYNTH_STATE_MAGIC,
                                 DP_WFM_SYNTH_STATE_VERSION, H + AT_CHIP_N,
                                 bad, sizeof bad);
            float _Complex more[64];
            dp_wfm_synth_steps (s, more, 64); /* returns, or the run stalls */
            DP_CHECK (s->chip_n > lim);
          }
          dp_wfm_synth_destroy (s);
        }
    }

    /* The DSSS window: a start past a non-zero end is what
       dp_wfm_synth_set_dsss_window refuses, so a blob carrying one is refused
       too, and refused before any other field commits. */
    s = dp_wfm_synth_create (DP_WFM_SYNTH_DSSS, 1000000.0, 0.0, 100.0, 1, 9, 4,
                             7, 0, 0, 0.0);
    DP_CHECK (s != NULL);
    if (s)
      {
        DP_CHECK (dp_wfm_synth_set_dsss_window (s, 1, 3) == 0);
        const uint64_t past_end = 4;
        DP_STATE_FORGE_TEST (dp_wfm_synth, s, DP_WFM_SYNTH_STATE_MAGIC,
                             DP_WFM_SYNTH_STATE_VERSION, H + AT_CODE_ONLY,
                             &past_end, sizeof past_end);
        dp_wfm_synth_destroy (s);
      }
  }

  /* the serialization sections above also count via CHECK — fail if any
   * tripped (the early _fails gate only covered the pre-state sections). */
  DP_TEST_END ("test_wfm_synth_core");
}
