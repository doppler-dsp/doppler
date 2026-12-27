#include "doppler/carrier_acq/carrier_acq_core.h"
#include "doppler/dp_complex.h"
#include "dp_rng_test.h"
#include "dp_state_test.h"
#include "dp_test.h"
#include "dp_tlm_place_test.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* BPSK NRZ data (+-1, held sps samples/symbol) * a complex tone at
 * tone_hz, sampled at sample_rate_hz -- deterministic given seed. */
static float _Complex *
_make_signal (size_t n_symbols, size_t sps, double sample_rate_hz,
              double tone_hz, uint32_t seed, size_t *out_len)
{
  size_t          n  = n_symbols * sps;
  float _Complex *x  = malloc (n * sizeof (float _Complex));
  uint32_t        st = seed;
  for (size_t sym = 0; sym < n_symbols; sym++)
    {
      float bit = (dp_xs32 (&st) & 1u) ? 1.0f : -1.0f;
      for (size_t j = 0; j < sps; j++)
        {
          size_t i     = sym * sps + j;
          double phase = 2.0 * M_PI * tone_hz * (double)i / sample_rate_hz;
          x[i]         = bit * (cosf ((float)phase) + I * sinf ((float)phase));
        }
    }
  *out_len = n;
  return x;
}

static float _Complex *
_make_noise (size_t n, uint32_t seed)
{
  float _Complex *noise = malloc (n * sizeof (float _Complex));
  uint32_t        st    = seed;
  for (size_t i = 0; i < n; i++)
    {
      float a  = ((float)(dp_xs32 (&st) % 2001u) - 1000.0f) / 100000.0f;
      float b  = ((float)(dp_xs32 (&st) % 2001u) - 1000.0f) / 100000.0f;
      noise[i] = a + I * b;
    }
  return noise;
}

static const double SAMPLE_RATE_HZ = 8000.0;
static const double SYMBOL_RATE_HZ = 1000.0;
static const double TONE_HZ        = 123.0;
#define SPS 8
#define N_SYMBOLS 4000
#define MAX_N_BLOCKS 100000

/* The telemetry pairs each decision with the statistic it thresholds,
 * per tested block: five records a block in sequential mode, ".ready" 0
 * while ".stat" stays at or under ".thr", and 1 on the first block where
 * it is above -- the block the estimator decides on -- whose ".hz" is the
 * decision's residual_hz and ".n" its n_blocks. A threshold or statistic
 * published from anywhere but the decision breaks the pairing. The level
 * (0.4 against unit-power noise, pfa 1e-6) decides after 46 blocks; the
 * estimate itself is noise-limited there and is not what this pins. */
#define AMP 0.4f
static int
_test_telemetry_pairs_decision_with_statistic (void)
{
  size_t          n;
  float _Complex *x
      = _make_signal (N_SYMBOLS, SPS, SAMPLE_RATE_HZ, TONE_HZ, 777u, &n);
  uint32_t st = 99u;
  for (size_t i = 0; i < n; i++) /* weak enough to take several blocks */
    x[i] = AMP * x[i] + (float _Complex)dp_cgauss (&st);
  dp_carrier_acq_state_t *ca = dp_carrier_acq_create (
      SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
      0, 1e-6, 0.9, 2.0, /*sequential=*/true, MAX_N_BLOCKS);
  dp_tlm_t *t = dp_tlm_create (1u << 16);
  DP_REQUIRE (ca != NULL && t != NULL);
  DP_REQUIRE (dp_carrier_acq_set_telemetry (ca, t, "ca", 1) == DP_OK);
  DP_CHECK (dp_carrier_acq_set_telemetry (ca, t, "ca", 0) == DP_ERR_INVALID);
  dp_carrier_acq_steps (ca, x, n);
  DP_REQUIRE (ca->ready);
  DP_REQUIRE (ca->n_blocks > 2); /* the pairing is seen over several */

  const int id_stat  = dp_tlm_probe_id (t, "ca.stat");
  const int id_thr   = dp_tlm_probe_id (t, "ca.thr");
  const int id_hz    = dp_tlm_probe_id (t, "ca.hz");
  const int id_n     = dp_tlm_probe_id (t, "ca.n");
  const int id_ready = dp_tlm_probe_id (t, "ca.ready");
  DP_REQUIRE (id_stat >= 0 && id_thr >= 0 && id_hz >= 0 && id_n >= 0
              && id_ready >= 0);
  const size_t  cap = dp_tlm_read_max_out (t);
  dp_tlm_rec_t *r   = malloc ((cap ? cap : 1) * sizeof *r);
  DP_REQUIRE (r != NULL);
  const size_t got = dp_tlm_read (t, 0, r, cap);
  DP_CHECK (got == 5 * ca->n_blocks); /* every block tested */
  size_t blocks = 0, decided_at = 0;
  for (size_t i = 0; i + 5 <= got; i += 5)
    {
      DP_REQUIRE (r[i].probe == id_stat && r[i + 1].probe == id_thr
                  && r[i + 2].probe == id_hz && r[i + 3].probe == id_n
                  && r[i + 4].probe == id_ready);
      blocks++;
      DP_CHECK ((size_t)r[i + 3].value == blocks);
      const int above = r[i].value > r[i + 1].value;
      DP_CHECK ((int)r[i + 4].value == above);
      if (above && !decided_at)
        {
          decided_at = blocks;
          DP_CHECK (fabs (r[i + 2].value - ca->residual_hz) < 1e-3);
        }
    }
  DP_CHECK (decided_at == ca->n_blocks);
  printf ("  telemetry: %zu tested blocks, decided at %zu, %.1f Hz\n", blocks,
          decided_at, ca->residual_hz);
  free (r);
  free (x);
  dp_carrier_acq_destroy (ca);
  dp_tlm_destroy (t);
  return 0;
}

/* A give-up is not a detection: a dwell that reaches its cap without
 * crossing the threshold leaves ready False, n_blocks at the cap, and
 * further steps() a no-op -- what the `ready` property says. Noise only,
 * at the fixed dwell of 4 blocks. */
static int
_test_give_up_leaves_ready_false (void)
{
  dp_carrier_acq_state_t *ca = dp_carrier_acq_create (
      SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
      0, 1e-6, 0.9, 2.0, /*sequential=*/false, MAX_N_BLOCKS);
  DP_REQUIRE (ca != NULL);
  ca->dwell_target   = 4;
  const size_t    n  = 64 * ca->psd->k.n;
  float _Complex *x  = malloc (n * sizeof *x);
  uint32_t        st = 4242u;
  DP_REQUIRE (x != NULL);
  for (size_t i = 0; i < n; i++)
    x[i] = dp_cgauss (&st);
  dp_carrier_acq_steps (ca, x, n);
  DP_CHECK (ca->n_blocks == ca->dwell_target);
  DP_CHECK (!ca->ready);
  DP_CHECK (ca->residual_hz == 0.0);
  dp_carrier_acq_steps (ca, x, n); /* a no-op now */
  DP_CHECK (ca->n_blocks == ca->dwell_target && !ca->ready);
  free (x);
  dp_carrier_acq_destroy (ca);
  return 0;
}

static int
dp_carrier_acq_place_attach (void *o, dp_tlm_t *t, const char *p, int en)
{
  return dp_carrier_acq_set_telemetry_on (o, t, p, 1, en);
}

static void
dp_carrier_acq_place_steps (void *o, const float _Complex *x, size_t n)
{
  dp_carrier_acq_steps (o, x, n);
}

DP_TLM_PLACE_OPS_OF (dp_carrier_acq, dp_carrier_acq_state_t)

/* A block's records are on its last sample, tested every block and tested
 * once at the end of the dwell. */
static int
_test_telemetry_is_placed_on_the_input (void)
{
  enum
  {
    N = 9000
  };
  float _Complex *x = malloc (N * sizeof *x);
  DP_REQUIRE (x != NULL);
  uint32_t st = 41u;
  for (size_t i = 0; i < N; i++)
    x[i] = (float _Complex)dp_cgauss (&st);
  for (int sequential = 0; sequential < 2; sequential++)
    {
      dp_carrier_acq_state_t *ca = dp_carrier_acq_create (
          SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f,
          NULL, 0, 1e-6, 0.9, 2.0, sequential, MAX_N_BLOCKS);
      DP_REQUIRE (ca != NULL);
      if (!sequential)
        ca->dwell_target = 5;
      DP_TLM_PLACE_CHECK (dp_carrier_acq, ca, x, N);
      DP_CHECK (ca->n_blocks >= 5 && !ca->ready);
      dp_carrier_acq_destroy (ca);
    }
  free (x);
  return 0;
}

int
main (void)
{
  DP_CHECK (_test_give_up_leaves_ready_false () == 0);
  DP_CHECK (_test_telemetry_pairs_decision_with_statistic () == 0);
  DP_CHECK (_test_telemetry_is_placed_on_the_input () == 0);
  /* ── sequential=true: fires early, accurate residual_hz ── */
  {
    size_t          n;
    float _Complex *x
        = _make_signal (N_SYMBOLS, SPS, SAMPLE_RATE_HZ, TONE_HZ, 12345u, &n);
    dp_carrier_acq_state_t *ca = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, /*sequential=*/true, MAX_N_BLOCKS);
    DP_CHECK (ca != NULL);
    if (ca)
      {
        dp_carrier_acq_steps (ca, x, n);
        DP_CHECK (ca->ready);
        if (ca->ready)
          DP_CHECK (fabs (ca->residual_hz - TONE_HZ) < 5.0);
        DP_CHECK (ca->n_blocks <= ca->max_n_blocks);
        dp_carrier_acq_destroy (ca);
      }
    free (x);
  }

  /* ── sequential=false: waits the full fixed dwell, same accuracy ── */
  {
    size_t          n;
    float _Complex *x
        = _make_signal (N_SYMBOLS, SPS, SAMPLE_RATE_HZ, TONE_HZ, 12345u, &n);
    dp_carrier_acq_state_t *ca = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, /*sequential=*/false, MAX_N_BLOCKS);
    DP_CHECK (ca != NULL);
    if (ca)
      {
        dp_carrier_acq_steps (ca, x, n);
        DP_CHECK (ca->ready);
        if (ca->ready)
          {
            DP_CHECK (fabs (ca->residual_hz - TONE_HZ) < 5.0);
            DP_CHECK (ca->n_blocks == ca->dwell_target);
          }
        dp_carrier_acq_destroy (ca);
      }
    free (x);
  }

  /* ── carry-buffer split-call: tiny, non-block-aligned chunks give the
     same result as one big call ── */
  {
    size_t          n;
    float _Complex *x
        = _make_signal (N_SYMBOLS, SPS, SAMPLE_RATE_HZ, TONE_HZ, 12345u, &n);
    dp_carrier_acq_state_t *ca = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, true, MAX_N_BLOCKS);
    DP_CHECK (ca != NULL);
    if (ca)
      {
        const size_t chunk = 3; /* not a multiple of n_fft or sps */
        for (size_t off = 0; off < n && !ca->ready; off += chunk)
          {
            size_t take = (n - off < chunk) ? n - off : chunk;
            dp_carrier_acq_steps (ca, x + off, take);
          }
        DP_CHECK (ca->ready);
        if (ca->ready)
          DP_CHECK (fabs (ca->residual_hz - TONE_HZ) < 5.0);
        dp_carrier_acq_destroy (ca);
      }
    free (x);
  }

  /* ── pure noise, non-sequential mode: never confidently detects, gives
     up at dwell_target (the fixed, design_snr-driven wait point) ── */
  {
    dp_carrier_acq_state_t *ca = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, /*sequential=*/false, MAX_N_BLOCKS);
    DP_CHECK (ca != NULL);
    if (ca)
      {
        size_t nfft_frame
            = (size_t)llround (SAMPLE_RATE_HZ / (SYMBOL_RATE_HZ / 10.0));
        size_t          n     = (ca->dwell_target + 2) * nfft_frame;
        float _Complex *noise = _make_noise (n, 999u);
        dp_carrier_acq_steps (ca, noise, n);
        DP_CHECK (!ca->ready);
        DP_CHECK (ca->n_blocks == ca->dwell_target);
        free (noise);
        dp_carrier_acq_destroy (ca);
      }
  }

  /* ── pure noise, sequential mode: tests EVERY block (not bounded by
     dwell_target, an optimistic design_snr point estimate that can be
     as small as 1) -- gives up only at its OWN, separate max_n_blocks
     cap. A small explicit max_n_blocks keeps this fast. ── */
  {
    const size_t            small_cap = 5;
    dp_carrier_acq_state_t *ca        = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, /*sequential=*/true, small_cap);
    DP_CHECK (ca != NULL);
    if (ca)
      {
        DP_CHECK (ca->max_n_blocks == small_cap);
        size_t nfft_frame
            = (size_t)llround (SAMPLE_RATE_HZ / (SYMBOL_RATE_HZ / 10.0));
        size_t          n     = (small_cap + 2) * nfft_frame;
        float _Complex *noise = _make_noise (n, 999u);
        dp_carrier_acq_steps (ca, noise, n);
        DP_CHECK (!ca->ready);
        DP_CHECK (ca->n_blocks == small_cap);
        free (noise);
        dp_carrier_acq_destroy (ca);
      }
  }

  /* ── template override: a caller-supplied shape is used verbatim,
     runs to completion without crashing ── */
  {
    dp_carrier_acq_state_t *probe = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, true, MAX_N_BLOCKS);
    DP_CHECK (probe != NULL);
    if (probe)
      {
        size_t nfft = probe->nfft;
        dp_carrier_acq_destroy (probe);

        float *tmpl = malloc (nfft * sizeof (float));
        /* A single sharp spike at DC (bin nfft/2, DC-centred) instead of
           the default sinc^2 -- a deliberately DIFFERENT known shape. */
        for (size_t k = 0; k < nfft; k++)
          tmpl[k] = (k == nfft / 2) ? 1.0f : 0.0f;

        size_t          n;
        float _Complex *x = _make_signal (N_SYMBOLS, SPS, SAMPLE_RATE_HZ,
                                          TONE_HZ, 12345u, &n);
        dp_carrier_acq_state_t *ca = dp_carrier_acq_create (
            SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f,
            tmpl, nfft, 1e-3, 0.9, 2.0, true, MAX_N_BLOCKS);
        DP_CHECK (ca != NULL);
        if (ca)
          {
            DP_CHECK (ca->nfft == nfft);
            dp_carrier_acq_steps (ca, x, n);
            DP_CHECK (ca->n_blocks > 0);
            dp_carrier_acq_destroy (ca);
          }
        free (x);
        free (tmpl);
      }
  }

  /* ── the blob is a function of the object (#2076): only carry_len of the
     carry buffer's psd->k.n samples are state, so get_state writes zeros
     after them, whatever an earlier block left in the buffer. A carry of
     n - 1 samples, then two more (one closes the block, one starts a new
     carry), leaves n - 1 real samples (carry_buf[1..n-1]) in the tail to
     leak: proven by sabotage, writing the whole buffer again turns this red.
     The blob is poisoned first, so dropping only the zeroing goes red too,
     not just on a heap that happens to hand back zeros. ── */
  {
    dp_carrier_acq_state_t *ca = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, true, MAX_N_BLOCKS);
    DP_CHECK (ca != NULL);
    if (ca)
      {
        const size_t    n     = ca->psd->k.n;
        float _Complex *noise = _make_noise (n + 1, 2076u);
        dp_carrier_acq_steps (ca, noise, n - 1);
        dp_carrier_acq_steps (ca, noise + (n - 1), 2);
        DP_CHECK (ca->carry_len == 1);
        const size_t   bytes = dp_carrier_acq_state_bytes (ca);
        unsigned char *blob  = malloc (bytes);
        memset (blob, 0xA5, bytes);
        dp_carrier_acq_get_state (ca, blob);
        /* The carry region is the blob's last n samples. */
        const unsigned char *carry
            = blob + bytes - n * sizeof (float _Complex);
        DP_CHECK (memcmp (carry, ca->carry_buf, sizeof (float _Complex)) == 0);
        size_t nonzero = 0;
        for (size_t i = sizeof (float _Complex);
             i < n * sizeof (float _Complex); i++)
          nonzero += carry[i] != 0;
        DP_CHECK (nonzero == 0);
        free (blob);
        free (noise);
        dp_carrier_acq_destroy (ca);
      }
  }

  /* ── invalid args rejected ── */
  DP_CHECK (dp_carrier_acq_create (0.0, 0.0, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f,
                                   NULL, 0, 1e-3, 0.9, 2.0, true, MAX_N_BLOCKS)
            == NULL);
  /* the rectangular window, which PSD takes but carrier_acq never offered,
     is refused, and the three offered windows build (#2185) */
  DP_CHECK (dp_carrier_acq_create (SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4,
                                   DP_PSD_WINDOW_RECT, 0.0f, NULL, 0, 1e-3,
                                   0.9, 2.0, true, MAX_N_BLOCKS)
            == NULL);
  for (int win = DP_PSD_WINDOW_HANN; win <= DP_PSD_WINDOW_BLACKMAN_HARRIS;
       win++)
    {
      dp_carrier_acq_state_t *ok = dp_carrier_acq_create (
          SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, win, 6.0f, NULL, 0, 1e-3,
          0.9, 2.0, true, MAX_N_BLOCKS);
      DP_CHECK (ok != NULL);
      dp_carrier_acq_destroy (ok);
    }

  /* ── a coarse resolution still builds: the block is floored at 3 ──
   * fs/resolution of 2.22, 1 and 0.25 asked for blocks of 2, 1 and 0.  The
   * floor was 2, whose Hann (the default) was then the symmetric [0, 0]:
   * PSD refused that window, so create returned NULL, and
   * AsyncDsssReceiver, which wraps this create in dp_xnn with refine_n_fft
   * as the block, aborted (#1959).  PSD's Hann is periodic now, [0, 1] at
   * 2 (#2053); at the floor of 3 every window has gain, and the averaged
   * spectrum is a real estimate -- finite, above the -200 dB floor. */
  {
    const double res_hz[]
        = { 0.45 * SAMPLE_RATE_HZ, SAMPLE_RATE_HZ, 4.0 * SAMPLE_RATE_HZ };
    size_t          n;
    float _Complex *x
        = _make_signal (64, SPS, SAMPLE_RATE_HZ, TONE_HZ, 777u, &n);
    for (size_t r = 0; r < sizeof res_hz / sizeof res_hz[0]; r++)
      for (int win = DP_PSD_WINDOW_HANN; win <= DP_PSD_WINDOW_BLACKMAN_HARRIS;
           win++)
        {
          dp_carrier_acq_state_t *ca = dp_carrier_acq_create (
              SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, res_hz[r], 4, win, 6.0f, NULL, 0,
              1e-3, 0.9, 2.0, false, 16);
          DP_CHECK (ca != NULL);
          if (!ca)
            continue;
          DP_CHECK (ca->psd->k.n == 3);
          dp_carrier_acq_steps (ca, x, n);
          float        db[16];
          const size_t got = dp_psd_psd_db (ca->psd, db, ca->psd->k.nfft);
          DP_CHECK (got == ca->psd->k.nfft);
          float peak = -1e30f;
          for (size_t i = 0; i < got; i++)
            {
              DP_CHECK (isfinite (db[i]));
              if (db[i] > peak)
                peak = db[i];
            }
          DP_CHECK (peak > -150.0f);
          dp_carrier_acq_destroy (ca);
        }
    free (x);
  }

  /* ── state roundtrip + envelope reject; resumed instance continues
     bit-for-bit identically to the un-interrupted one ── */
  {
    size_t          n;
    float _Complex *x
        = _make_signal (N_SYMBOLS, SPS, SAMPLE_RATE_HZ, TONE_HZ, 777u, &n);
    dp_carrier_acq_state_t *a = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, true, MAX_N_BLOCKS);
    dp_carrier_acq_state_t *b = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, true, MAX_N_BLOCKS);
    DP_CHECK (a != NULL && b != NULL);
    if (a && b)
      {
        size_t half = n / 2 + 3; /* mid-stream, not block-aligned */
        if (half > n)
          half = n;
        dp_carrier_acq_steps (a, x, half);
        DP_STATE_ROUNDTRIP_TEST (dp_carrier_acq, a, b);
        DP_CHECK (b->n_blocks == a->n_blocks);
        DP_CHECK (b->ready == a->ready);

        dp_carrier_acq_steps (a, x + half, n - half);
        dp_carrier_acq_steps (b, x + half, n - half);
        DP_CHECK (a->ready == b->ready);
        DP_CHECK (a->n_blocks == b->n_blocks);
        if (a->ready && b->ready)
          DP_CHECK (fabs (a->residual_hz - b->residual_hz) < 1e-9);
      }
    if (a)
      dp_carrier_acq_destroy (a);
    if (b)
      dp_carrier_acq_destroy (b);
    free (x);
  }

  /* ── state-serialization round trip (mid-dwell split) + envelope reject +
     reset ── the standard's "resume bit-for-bit" contract for a stateful
     object; also exercises dp_carrier_acq_reset(). ── */
  {
    size_t          n;
    float _Complex *x
        = _make_signal (N_SYMBOLS, SPS, SAMPLE_RATE_HZ, TONE_HZ, 999u, &n);
    dp_carrier_acq_state_t *ca = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, /*sequential=*/true, MAX_N_BLOCKS);
    DP_CHECK (ca != NULL);
    if (ca)
      {
        size_t half = n / 2;
        dp_carrier_acq_steps (ca, x, half);

        size_t nb   = dp_carrier_acq_state_bytes (ca);
        void  *blob = malloc (nb);
        dp_carrier_acq_get_state (ca, blob);

        dp_carrier_acq_state_t *cr = dp_carrier_acq_create (
            SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f,
            NULL, 0, 1e-3, 0.9, 2.0, /*sequential=*/true, MAX_N_BLOCKS);
        DP_CHECK (cr != NULL);
        if (cr)
          {
            DP_CHECK (dp_carrier_acq_set_state (cr, blob) == DP_OK);
            dp_carrier_acq_steps (ca, x + half, n - half);
            dp_carrier_acq_steps (cr, x + half, n - half);
            DP_CHECK (ca->ready == cr->ready);
            DP_CHECK (ca->n_blocks == cr->n_blocks);
            if (ca->ready && cr->ready)
              DP_CHECK (fabs (ca->residual_hz - cr->residual_hz) < 1e-9);

            /* a corrupted envelope must be rejected, not reinterpreted */
            ((char *)blob)[0] ^= (char)0xFF;
            DP_CHECK (dp_carrier_acq_set_state (cr, blob) == DP_ERR_INVALID);
            dp_carrier_acq_destroy (cr);
          }
        /* reset() gives a new object's state, bit for bit: ca has tested
           blocks, so the control is the blob before it. Sabotage: the last
           test's threshold left in the detector -> red. */
        dp_carrier_acq_state_t *cn = dp_carrier_acq_create (
            SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f,
            NULL, 0, 1e-3, 0.9, 2.0, /*sequential=*/true, MAX_N_BLOCKS);
        void *fresh = malloc (nb);
        DP_CHECK (cn != NULL && dp_carrier_acq_state_bytes (cn) == nb);
        dp_carrier_acq_get_state (cn, fresh);
        dp_carrier_acq_get_state (ca, blob);
        DP_CHECK (memcmp (blob, fresh, nb) != 0);
        dp_carrier_acq_reset (ca);
        dp_carrier_acq_get_state (ca, blob);
        DP_CHECK (memcmp (blob, fresh, nb) == 0);
        free (fresh);
        free (blob);
        dp_carrier_acq_destroy (cn);
        dp_carrier_acq_destroy (ca);
      }
    free (x);
  }

  /* ── a carry is 0..n-1 samples, so set_state refuses a blob claiming
     carry_len == n: steps never leaves one, and get_state never writes it.
     The field is the extra header's last (nfft, dwell_target, max_n_blocks,
     n_blocks, ready + 7 pad, residual_hz, carry_len), and its offset is
     checked against the live value before the blob is patched. ── */
  {
    dp_carrier_acq_state_t *ca = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, true, MAX_N_BLOCKS);
    dp_carrier_acq_state_t *cr = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, true, MAX_N_BLOCKS);
    DP_CHECK (ca != NULL && cr != NULL);
    if (ca && cr)
      {
        const size_t    n     = ca->psd->k.n;
        float _Complex *noise = _make_noise (n, 2077u);
        dp_carrier_acq_steps (ca, noise, n - 1);
        DP_CHECK (ca->carry_len == n - 1);
        const size_t   bytes = dp_carrier_acq_state_bytes (ca);
        unsigned char *blob  = malloc (bytes);
        dp_carrier_acq_get_state (ca, blob);
        const size_t at = sizeof (dp_state_hdr_t) + 6 * sizeof (uint64_t);
        uint64_t     v;
        memcpy (&v, blob + at, sizeof v);
        DP_CHECK (v == n - 1);
        DP_CHECK (dp_carrier_acq_set_state (cr, blob) == DP_OK);
        v = n;
        memcpy (blob + at, &v, sizeof v);
        DP_CHECK (dp_carrier_acq_set_state (cr, blob) == DP_ERR_INVALID);
        free (blob);
        free (noise);
      }
    dp_carrier_acq_destroy (ca);
    dp_carrier_acq_destroy (cr);
  }

  /* ── a refused detector child changes nothing, the PSD included ──────
     'CAQR' nests the PSD's blob and then the 1-D detector's 'CORL'. A
     restore that wrote the PSD before reading the detector's child left a
     PSD restored behind a refusal; both children are now checked first
     (#2752 step 3.3). The detector's child is forged at its magic, and the
     target, fed other noise, must read back exactly as it was. ── */
  {
    dp_carrier_acq_state_t *ca = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, true, MAX_N_BLOCKS);
    dp_carrier_acq_state_t *cr = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, true, MAX_N_BLOCKS);
    DP_REQUIRE (ca != NULL && cr != NULL);
    const size_t    n  = ca->psd->k.n;
    float _Complex *na = _make_noise (3 * n + 5, 3301u);
    float _Complex *nb = _make_noise (2 * n + 9, 3302u);
    dp_carrier_acq_steps (ca, na, 3 * n + 5);
    dp_carrier_acq_steps (cr, nb, 2 * n + 9);
    const size_t   bytes = dp_carrier_acq_state_bytes (ca);
    unsigned char *blob = malloc (bytes), *pre = malloc (bytes),
                  *post = malloc (bytes);
    DP_REQUIRE (blob && pre && post);
    dp_carrier_acq_get_state (ca, blob);
    dp_carrier_acq_get_state (cr, pre);
    DP_REQUIRE (memcmp (blob, pre, bytes) != 0); /* the two differ */
    /* The extra header is seven 8-byte fields; the PSD's child follows. */
    const size_t det = sizeof (dp_state_hdr_t) + 7 * sizeof (uint64_t)
                       + dp_psd_state_bytes (ca->psd);
    DP_REQUIRE (det + sizeof (dp_state_hdr_t) < bytes);
    blob[det] ^= 0x5A;
    DP_CHECK (dp_carrier_acq_set_state (cr, blob) == DP_ERR_INVALID);
    dp_carrier_acq_get_state (cr, post);
    DP_CHECK (memcmp (pre, post, bytes) == 0);
    blob[det] ^= 0x5A; /* the positive control: unforged, it loads */
    DP_CHECK (dp_carrier_acq_set_state (cr, blob) == DP_OK);
    free (blob);
    free (pre);
    free (post);
    free (na);
    free (nb);
    dp_carrier_acq_destroy (ca);
    dp_carrier_acq_destroy (cr);
  }

  /* ── a version-2 AccTrace blob, nested in its PSD, is refused (#2094) ──
     The trace's mean is a sum in version 3, so a version-2 blob is refused
     through the PSD, and atomically: the PSD is the first thing restored and
     the acquisition's own fields come last, so the refusal leaves it exactly
     as advanced. It is judged before the first block completes (once
     `ready`, steps ignores its input), so the advance is the carry. */
  {
    size_t          n;
    float _Complex *x
        = _make_signal (N_SYMBOLS, SPS, SAMPLE_RATE_HZ, TONE_HZ, 2094u, &n);
    dp_carrier_acq_state_t *ca = dp_carrier_acq_create (
        SAMPLE_RATE_HZ, SYMBOL_RATE_HZ, 0.0, 4, DP_PSD_WINDOW_HANN, 0.0f, NULL,
        0, 1e-3, 0.9, 2.0, /*sequential=*/false, MAX_N_BLOCKS);
    DP_REQUIRE (ca != NULL && x != NULL);
    dp_carrier_acq_steps (ca, x, 5);
    DP_STATE_NESTED_VERSION_TEST (dp_carrier_acq, ca,
                                  dp_carrier_acq_steps (ca, x + 5, 7),
                                  DP_ACC_TRACE_STATE_MAGIC, 2u, 1, 1);
    dp_carrier_acq_destroy (ca);
    free (x);
  }

  DP_TEST_END ("test_carrier_acq_core");
}
