/**
 * @file test_carrier_mpsk_core.c
 * @brief Unit tests for the M-PSK carrier-tracking loop.
 *
 * Tests:
 *   1. Lifecycle / gain math / init==create parity / m validation
 *   2. Pull-in per M — BPSK/QPSK lock a grid of residuals (pure PLL),
 *      8PSK locks with the FLL assist
 *   3. M-fold phase ambiguity is tolerated (output correct up to a rotation)
 *   4. Noise robustness — locks under AWGN
 *   5. FLL assist widens pull-in beyond the bare PLL
 *   6. Reset reproducibility
 *
 * The m=2 ≡ BPSK Costas identity (the headline anchor) is asserted in the
 * Python test (test_carrier_mpsk.py), where both types live in track.so.
 */
#include "doppler/carrier_mpsk/carrier_mpsk_core.h"
#include "doppler/dp_complex.h"
#include "dp_rng_test.h"
#include "dp_state_test.h"
#include "dp_test.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Continuous M-PSK-at-symbol-rate signal with carrier residual f0
 * (cycles/sample), optional per-sample frequency ramp, and optional AWGN
 * sigma per component.  Records the Gray labels used in `labels`. */
static void
make_signal (float _Complex *rx, int *labels, size_t nsym, size_t tsamps,
             int m, double f0, double ramp, float sigma, uint32_t seed)
{
  uint32_t bst = seed, nst = seed ^ 0x9e3779b9u;
  double   phase = 0.0, w = f0 * 2.0 * M_PI;
  size_t   k = 0;
  for (size_t s = 0; s < nsym; s++)
    {
      int g             = (int)(dp_xs32 (&bst) % (uint32_t)m);
      labels[s]         = g;
      float _Complex pt = dp_mpsk_constellation (g, m);
      for (size_t i = 0; i < tsamps; i++, k++)
        {
          float _Complex c = cexpf ((float)phase * I);
          rx[k]            = pt * c;
          if (sigma > 0.0f)
            {
              /* Sequenced: CMPLXF's two arguments are
                 indeterminately sequenced too. gcc and clang happen to
                 agree here (real takes the first draw); pinned anyway,
                 because "they agree today" is not a guarantee. */
              float n_re = sigma * (float)dp_gauss (&nst);
              float n_im = sigma * (float)dp_gauss (&nst);
              rx[k] += CMPLXF (n_re, n_im);
            }
          phase += w;
          w += ramp * 2.0 * M_PI;
        }
    }
}

/* Nearest constellation Gray label to a (possibly rotated/scaled) symbol.
 *
 * This was a private O(M) correlation search until the mpsk certification
 * found it: a SECOND copy of the library's decision rule, which meant this
 * test scored the carrier loop against its own slicer rather than against
 * `dp_mpsk_slice` — the one the receiver actually decides with. The two were
 * free to disagree with no gate noticing. It now delegates, and the
 * equivalence it used to assume (nearest in phase == nearest by Euclidean
 * distance on the unit circle) is proven in test_mpsk_core.c §5b instead. */
static int
nearest_label (float _Complex y, int m)
{
  float _Complex ahat;
  return (int)dp_mpsk_slice (y, m, &ahat);
}

/* Run the loop; report tracked freq, lock, and the ambiguity-tolerant
 * symbol-error count over the converged tail (min over the m global
 * phase rotations the loop may have locked onto). */
static void
run (dp_carrier_mpsk_state_t *c, const float _Complex *rx, const int *labels,
     size_t nsym, size_t tsamps, int m, double *out_freq, double *out_lock,
     int *out_symerr)
{
  float _Complex *sym = malloc (nsym * sizeof (*sym));
  size_t          k = dp_carrier_mpsk_steps (c, rx, nsym * tsamps, sym, nsym);
  *out_freq         = dp_carrier_mpsk_get_norm_freq (c);
  *out_lock         = dp_carrier_mpsk_get_lock_metric (c);
  size_t tail0      = k / 2;
  int    best       = (int)(k - tail0) + 1;
  for (int r = 0; r < m; r++)
    {
      float _Complex rot
          = cexpf (-2.0f * (float)M_PI * (float)r / (float)m * I);
      int err = 0;
      for (size_t s = tail0; s < k; s++)
        if (nearest_label (sym[s] * rot, m) != labels[s])
          err++;
      if (err < best)
        best = err;
    }
  *out_symerr = best;
  free (sym);
}

int
main (void)
{

  /* ---------------------------------------------------------------- *
   * 1. Lifecycle, gain math, init==create parity, m validation       *
   * ---------------------------------------------------------------- */
  {
    dp_carrier_mpsk_state_t *c
        = dp_carrier_mpsk_create (0.05, 0.707, 0.01, 16, 0.0, 4);
    DP_CHECK (c != NULL);
    if (!c)
      return 1;
    DP_CHECK (c->lf.kp > 0.0 && c->lf.ki > 0.0);
    DP_CHECK (fabs (dp_carrier_mpsk_get_norm_freq (c) - 0.01) < 1e-12);
    DP_CHECK (dp_carrier_mpsk_get_m (c) == 4);

    dp_carrier_mpsk_state_t v;
    dp_carrier_mpsk_init (&v, 0.05, 0.707, 0.01, 16, 0.0, 4);
    DP_CHECK (v.lf.kp == c->lf.kp && v.lf.ki == c->lf.ki);
    DP_CHECK (v.nco.phase_inc == c->nco.phase_inc);
    dp_carrier_mpsk_destroy (c);

    /* only M in {2,4,8} is a valid constellation order */
    /* The ACCEPTING cases hand back a state, so the test that proves
       they are accepted also has to release it; only the rejecting
       ones below have nothing to free. */
    dp_carrier_mpsk_state_t *ok;
    ok = dp_carrier_mpsk_create (0.05, 0.707, 0.0, 16, 0.0, 2);
    DP_CHECK (ok != NULL);
    dp_carrier_mpsk_destroy (ok);
    ok = dp_carrier_mpsk_create (0.05, 0.707, 0.0, 16, 0.0, 8);
    DP_CHECK (ok != NULL);
    dp_carrier_mpsk_destroy (ok);
    DP_CHECK (dp_carrier_mpsk_create (0.05, 0.707, 0.0, 16, 0.0, 3) == NULL);
    DP_CHECK (dp_carrier_mpsk_create (0.05, 0.707, 0.0, 16, 0.0, 16) == NULL);
  }

  /* ---------------------------------------------------------------- *
   * 2a. Pull-in — BPSK & QPSK lock a grid of residuals (pure PLL)   *
   * ---------------------------------------------------------------- */
  {
    const size_t    tsamps = 16, nsym = 4000;
    float _Complex *rx     = malloc (nsym * tsamps * sizeof (*rx));
    int            *labels = malloc (nsym * sizeof (*labels));
    int             ms[]   = { 2, 4 };
    double          f0s[]  = { 0.0, 0.001, -0.0012 };
    for (int mi = 0; mi < 2; mi++)
      for (int t = 0; t < 3; t++)
        {
          int m = ms[mi];
          make_signal (rx, labels, nsym, tsamps, m, f0s[t], 0.0, 0.0f, 13u);
          dp_carrier_mpsk_state_t *c
              = dp_carrier_mpsk_create (0.05, 0.707, 0.0, tsamps, 0.0, m);
          double f, lk;
          int    se;
          run (c, rx, labels, nsym, tsamps, m, &f, &lk, &se);
          DP_CHECK (fabs (f - f0s[t]) < 3e-4);
          DP_CHECK (lk > 0.9);
          DP_CHECK (se == 0);
          dp_carrier_mpsk_destroy (c);
        }
    free (rx);
    free (labels);
  }

  /* ---------------------------------------------------------------- *
   * 2b. Pull-in — 8PSK locks with the FLL assist (narrow phase       *
   * discriminator needs the wide frequency discriminator to acquire) *
   * ---------------------------------------------------------------- */
  {
    const size_t    tsamps = 16, nsym = 6000;
    float _Complex *rx     = malloc (nsym * tsamps * sizeof (*rx));
    int            *labels = malloc (nsym * sizeof (*labels));
    make_signal (rx, labels, nsym, tsamps, 8, 0.0015, 0.0, 0.0f, 71u);
    dp_carrier_mpsk_state_t *c
        = dp_carrier_mpsk_create (0.05, 0.707, 0.0, tsamps, 0.01, 8);
    double f, lk;
    int    se;
    run (c, rx, labels, nsym, tsamps, 8, &f, &lk, &se);
    DP_CHECK (fabs (f - 0.0015) < 5e-4);
    DP_CHECK (lk > 0.9);
    DP_CHECK (se == 0);
    dp_carrier_mpsk_destroy (c);
    free (rx);
    free (labels);
  }

  /* ---------------------------------------------------------------- *
   * 3. M-fold ambiguity — QPSK output correct up to a rotation       *
   * (run() scores ambiguity-tolerant; assert zero on a fresh seed)   *
   * ---------------------------------------------------------------- */
  {
    const size_t    tsamps = 16, nsym = 3000;
    float _Complex *rx     = malloc (nsym * tsamps * sizeof (*rx));
    int            *labels = malloc (nsym * sizeof (*labels));
    make_signal (rx, labels, nsym, tsamps, 4, 0.002, 0.0, 0.0f, 909u);
    dp_carrier_mpsk_state_t *c
        = dp_carrier_mpsk_create (0.05, 0.707, 0.0, tsamps, 0.0, 4);
    double f, lk;
    int    se;
    run (c, rx, labels, nsym, tsamps, 4, &f, &lk, &se);
    DP_CHECK (se == 0); /* min over the 4 rotations is exact */
    DP_CHECK (lk > 0.9);
    dp_carrier_mpsk_destroy (c);
    free (rx);
    free (labels);
  }

  /* ---------------------------------------------------------------- *
   * 4. Noise robustness — QPSK locks under AWGN (high per-symbol SNR *
   * after the tsamps-fold coherent integration)                      *
   * ---------------------------------------------------------------- */
  {
    const size_t    tsamps = 16, nsym = 5000;
    float _Complex *rx     = malloc (nsym * tsamps * sizeof (*rx));
    int            *labels = malloc (nsym * sizeof (*labels));
    make_signal (rx, labels, nsym, tsamps, 4, 0.0015, 0.0, 0.6f, 2024u);
    dp_carrier_mpsk_state_t *c
        = dp_carrier_mpsk_create (0.03, 0.707, 0.0, tsamps, 0.0, 4);
    double f, lk;
    int    se;
    run (c, rx, labels, nsym, tsamps, 4, &f, &lk, &se);
    DP_CHECK (fabs (f - 0.0015) < 5e-4);
    DP_CHECK (lk > 0.7);
    DP_CHECK (se == 0);
    dp_carrier_mpsk_destroy (c);
    free (rx);
    free (labels);
  }

  /* ---------------------------------------------------------------- *
   * 5. FLL assist widens pull-in beyond the bare PLL (QPSK)          *
   * ---------------------------------------------------------------- */
  {
    const size_t    tsamps = 16, nsym = 6000;
    float _Complex *rx     = malloc (nsym * tsamps * sizeof (*rx));
    int            *labels = malloc (nsym * sizeof (*labels));
    double          f0     = 0.006;
    make_signal (rx, labels, nsym, tsamps, 4, f0, 0.0, 0.0f, 31u);
    double f, lk;
    int    se;

    dp_carrier_mpsk_state_t *pll
        = dp_carrier_mpsk_create (0.01, 0.707, 0.0, tsamps, 0.0, 4);
    run (pll, rx, labels, nsym, tsamps, 4, &f, &lk, &se);
    int pll_locked = (fabs (f - f0) < 5e-4) && (lk > 0.9);
    DP_CHECK (!pll_locked); /* the bare narrow PLL does NOT acquire it */
    dp_carrier_mpsk_destroy (pll);

    dp_carrier_mpsk_state_t *fll
        = dp_carrier_mpsk_create (0.01, 0.707, 0.0, tsamps, 0.03, 4);
    run (fll, rx, labels, nsym, tsamps, 4, &f, &lk, &se);
    DP_CHECK (fabs (f - f0) < 5e-4);
    DP_CHECK (lk > 0.9);
    DP_CHECK (se == 0);
    dp_carrier_mpsk_destroy (fll);
    free (rx);
    free (labels);
  }

  /* ---------------------------------------------------------------- *
   * 6. Reset reproducibility — run #2 == run #1 after reset          *
   * ---------------------------------------------------------------- */
  {
    const size_t    tsamps = 16, nsym = 1500;
    float _Complex *rx     = malloc (nsym * tsamps * sizeof (*rx));
    int            *labels = malloc (nsym * sizeof (*labels));
    make_signal (rx, labels, nsym, tsamps, 8, 0.001, 0.0, 0.0f, 55u);
    dp_carrier_mpsk_state_t *c
        = dp_carrier_mpsk_create (0.05, 0.707, 0.0, tsamps, 0.01, 8);
    double f1, lk1;
    int    se1;
    run (c, rx, labels, nsym, tsamps, 8, &f1, &lk1, &se1);
    dp_carrier_mpsk_reset (c);
    double f2, lk2;
    int    se2;
    run (c, rx, labels, nsym, tsamps, 8, &f2, &lk2, &se2);
    DP_CHECK (f1 == f2 && lk1 == lk2 && se1 == se2);
    dp_carrier_mpsk_destroy (c);
    free (rx);
    free (labels);
  }

  /* serializable state — whole-struct snapshot resumes the loop bit-for-bit.
   */
  {
    enum
    {
      L   = 600,
      CUT = 251,
      CAP = 600
    };
    float _Complex *rx   = malloc (L * sizeof (float _Complex));
    float _Complex *outA = malloc (CAP * sizeof (float _Complex));
    float _Complex *outB = malloc (CAP * sizeof (float _Complex));
    for (size_t i = 0; i < L; i++)
      rx[i] = cosf (0.02f * (float)i) + I * sinf (0.02f * (float)i);

    dp_carrier_mpsk_state_t *a
        = dp_carrier_mpsk_create (0.01, 0.707, 0.0, 4, 0.0, 4);
    size_t nA = dp_carrier_mpsk_steps (a, rx, L, outA, CAP);
    dp_carrier_mpsk_destroy (a);

    dp_carrier_mpsk_state_t *r1
        = dp_carrier_mpsk_create (0.01, 0.707, 0.0, 4, 0.0, 4);
    size_t nB   = dp_carrier_mpsk_steps (r1, rx, CUT, outB, CAP);
    size_t sb   = dp_carrier_mpsk_state_bytes (r1);
    void  *blob = malloc (sb);
    dp_carrier_mpsk_get_state (r1, blob);
    dp_carrier_mpsk_destroy (r1);

    dp_carrier_mpsk_state_t *r2
        = dp_carrier_mpsk_create (0.01, 0.707, 0.0, 4, 0.0, 4);
    DP_CHECK (dp_carrier_mpsk_set_state (r2, blob) == DP_OK);
    ((char *)blob)[0] ^= (char)0xFF;
    DP_CHECK (dp_carrier_mpsk_set_state (r2, blob) == DP_ERR_INVALID);
    ((char *)blob)[0] ^= (char)0xFF;
    nB += dp_carrier_mpsk_steps (r2, rx + CUT, L - CUT, outB + nB, CAP - nB);
    dp_carrier_mpsk_destroy (r2);
    free (blob);

    DP_CHECK (nA == nB);
    for (size_t i = 0; i < nA && i < nB; i++)
      DP_CHECK (crealf (outA[i]) == crealf (outB[i])
                && cimagf (outA[i]) == cimagf (outB[i]));
    free (rx);
    free (outA);
    free (outB);
  }

  /* The embedded loop filter's gains are the ones its bn, zeta and t give
     (#2641, #2142): a forged NaN or absurd gain is refused, the object
     untouched, as LoopFilter's own restore refuses it. */
  {
    dp_carrier_mpsk_state_t *c
        = dp_carrier_mpsk_create (0.01, 0.707, 0.01, 16, 0.0, 4);
    DP_CHECK (c != NULL);
    const size_t kp_off = sizeof (dp_state_hdr_t)
                          + offsetof (dp_carrier_mpsk_state_t, lf)
                          + offsetof (dp_loop_filter_state_t, kp);
    const double nan_g  = NAN;
    const double big_g  = 1e6;
    DP_STATE_FORGE_TEST (dp_carrier_mpsk, c, DP_CARRIER_MPSK_STATE_MAGIC,
                         DP_CARRIER_MPSK_STATE_VERSION, kp_off, &nan_g,
                         sizeof nan_g);
    DP_STATE_FORGE_TEST (dp_carrier_mpsk, c, DP_CARRIER_MPSK_STATE_MAGIC,
                         DP_CARRIER_MPSK_STATE_VERSION, kp_off, &big_g,
                         sizeof big_g);

    /* What create() and the setters refuse, a blob may not carry (#2022):
       an order other than 2/4/8, a zero-sample symbol, retained bn/zeta
       that are not the loop's, an FLL assist set_bn_fll() refuses, and a
       derived FLL gain that is not 4 * bn_fll. Each forge changes one
       field. Nothing embeds a carrier_mpsk, so the all-zero state is
       refused too. */
    const size_t H      = sizeof (dp_state_hdr_t);
    const int    m3     = 3;
    const size_t zero_t = 0;
    const double bn2 = 0.02, z2 = 0.5, kf = 1.0;
    DP_STATE_FORGE_TEST (dp_carrier_mpsk, c, DP_CARRIER_MPSK_STATE_MAGIC,
                         DP_CARRIER_MPSK_STATE_VERSION,
                         H + offsetof (dp_carrier_mpsk_state_t, m), &m3,
                         sizeof m3);
    DP_STATE_FORGE_TEST (dp_carrier_mpsk, c, DP_CARRIER_MPSK_STATE_MAGIC,
                         DP_CARRIER_MPSK_STATE_VERSION,
                         H + offsetof (dp_carrier_mpsk_state_t, tsamps),
                         &zero_t, sizeof zero_t);
    DP_STATE_FORGE_TEST (dp_carrier_mpsk, c, DP_CARRIER_MPSK_STATE_MAGIC,
                         DP_CARRIER_MPSK_STATE_VERSION,
                         H + offsetof (dp_carrier_mpsk_state_t, bn), &bn2,
                         sizeof bn2);
    DP_STATE_FORGE_TEST (dp_carrier_mpsk, c, DP_CARRIER_MPSK_STATE_MAGIC,
                         DP_CARRIER_MPSK_STATE_VERSION,
                         H + offsetof (dp_carrier_mpsk_state_t, zeta), &z2,
                         sizeof z2);
    /* A NaN assist would also break k_fll == 4 * bn_fll, so the forge
       keeps the pair consistent ({-0.5, -2.0}, adjacent in the struct):
       only set_bn_fll's own rule refuses a negative bandwidth. */
    const double fll_pair[2] = { -0.5, -2.0 };
    DP_STATE_FORGE_TEST (dp_carrier_mpsk, c, DP_CARRIER_MPSK_STATE_MAGIC,
                         DP_CARRIER_MPSK_STATE_VERSION,
                         H + offsetof (dp_carrier_mpsk_state_t, bn_fll),
                         fll_pair, sizeof fll_pair);
    DP_STATE_FORGE_TEST (dp_carrier_mpsk, c, DP_CARRIER_MPSK_STATE_MAGIC,
                         DP_CARRIER_MPSK_STATE_VERSION,
                         H + offsetof (dp_carrier_mpsk_state_t, k_fll), &kf,
                         sizeof kf);
    dp_carrier_mpsk_destroy (c);
  }

  /* A bad loop parameter is refused at create and by every setter, and a
     refused retune changes nothing -- bn, zeta and the gains -- so the
     getter never reports a bandwidth the loop is not running. A finite bn
     of 1e200 overflows the gains to NaN, which the predicate now refuses
     (doppler#2112). */
  {
    DP_CHECK (dp_carrier_mpsk_create (NAN, 0.707, 0.01, 16, 0.0, 4) == NULL);
    DP_CHECK (dp_carrier_mpsk_create (1e200, 0.707, 0.01, 16, 0.0, 4) == NULL);
    dp_carrier_mpsk_state_t *c
        = dp_carrier_mpsk_create (0.05, 0.707, 0.01, 16, 0.0, 4);
    DP_CHECK (c != NULL);
    if (c)
      {
        /* The whole object, not its loop filter: a refusal changes no byte. */
        const size_t   cb     = dp_carrier_mpsk_state_bytes (c);
        unsigned char *before = malloc (cb), *after = malloc (cb);
        dp_carrier_mpsk_get_state (c, before);
        const double bn = c->bn, zeta = c->zeta;
        DP_CHECK (dp_carrier_mpsk_configure (c, NAN, 0.707) == DP_ERR_INVALID);
        DP_CHECK (dp_carrier_mpsk_configure (c, 0.05, INFINITY)
                  == DP_ERR_INVALID);
        DP_CHECK (dp_carrier_mpsk_configure (c, 1e200, 0.707)
                  == DP_ERR_INVALID);
        /* Twice: a refusal must not compound (CarrierNda rescaled its
           unchanged gains by 1/2pi on each). */
        DP_CHECK (dp_carrier_mpsk_set_bn (c, NAN) == DP_ERR_INVALID);
        DP_CHECK (dp_carrier_mpsk_set_bn (c, NAN) == DP_ERR_INVALID);
        dp_carrier_mpsk_get_state (c, after);
        DP_CHECK (memcmp (after, before, cb) == 0);
        free (before);
        free (after);
        DP_CHECK (c->bn == bn && c->zeta == zeta);
        /* The control: a good retune is taken. */
        DP_CHECK (dp_carrier_mpsk_configure (c, 0.02, 1.0) == DP_OK
                  && c->bn == 0.02 && c->zeta == 1.0);
        dp_carrier_mpsk_destroy (c);
      }
  }

  /* #2645: a zero-sample symbol is refused; init() used to run it as 1. */
  DP_CHECK (dp_carrier_mpsk_create (0.05, 0.707, 0.0, 0, 0.0, 4) == NULL);

  /* #2646: bn_fll outside dp_loop_filter_fll_bn_ok() is refused, at
     create and live; the getter keeps the value the loop is running. */
  DP_CHECK (dp_carrier_mpsk_create (0.05, 0.707, 0.0, 64, -0.01, 4) == NULL);
  DP_CHECK (dp_carrier_mpsk_create (0.05, 0.707, 0.0, 64, NAN, 4) == NULL);
  DP_CHECK (dp_carrier_mpsk_create (0.05, 0.707, 0.0, 64, INFINITY, 4)
            == NULL);
  {
    dp_carrier_mpsk_state_t *f
        = dp_carrier_mpsk_create (0.05, 0.707, 0.0, 64, 0.01, 4);
    DP_REQUIRE (f != NULL);
    DP_CHECK (dp_carrier_mpsk_set_bn_fll (f, -0.5) == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_mpsk_set_bn_fll (f, NAN) == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_mpsk_set_bn_fll (f, INFINITY) == DP_ERR_INVALID);
    DP_CHECK (dp_carrier_mpsk_get_bn_fll (f) == 0.01 && f->k_fll == 0.04);
    DP_CHECK (dp_carrier_mpsk_set_bn_fll (f, 0.0) == DP_OK);
    DP_CHECK (dp_carrier_mpsk_get_bn_fll (f) == 0.0 && f->k_fll == 0.0);
    dp_carrier_mpsk_destroy (f);
  }

  DP_TEST_END ("test_carrier_mpsk_core");
}
