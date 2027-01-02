/**
 * @file test_mpsk_receiver_core.c
 * @brief Unit tests for the pulse-shaped M-PSK receiver.
 *
 * Tests:
 *   1. Lifecycle / argument validation / getters / reset reproducibility
 *   1b. Zero means derive: the five derived parameters and their readbacks
 *   2. Locks + recovers symbols under a carrier offset (I&D), every M -> SER 0
 *   3. RRC matched filter locks + recovers
 *   4. The estimate the NDA steer builds survives a lock edge, both ways
 *   ...
 *   15-21. The same object through its REAL-input constructor
 *   22. Telemetry reaches the real front end's AGC
 *   23. The LO runs at HALF the input rate (the ramp, and the readback)
 *
 * **One object, two faces, one test home.** Sections 1-14 drive the complex
 * front end and 15-23 the real one, because they are the same receiver behind
 * a different matched front end (docs/design/mpsk.md §12). That is not
 * an organisational choice: the shared header mpsk_rx_loops.h has no test
 * file of its own, so while the two faces were two types its claims were
 * pinned only where one of the two tests happened to reach them -- and the
 * two did not overlap. Section 23 is the claim that reached neither.
 *
 * The receiver is a matched DDC plus two loops now, so nothing here pins an
 * exact output: the matched filter is a polyphase bank rather than a dense FIR
 * and the interpolator is a bank arm rather than a Farrow. What IS pinned is
 * every property that must survive the rebuild -- symbol error rate, lock,
 * handover, reset reproducibility and the state round-trip.
 *
 * Amplitude is deliberately 0.5, not 1.0. A cascade that plans a CIC bounds
 * its input to +-1.0 and clips silently past it, costing ~25 dB of EVM that no
 * lock metric reveals; a unit-amplitude constellation plus noise sits right on
 * that edge. See dp_mpsk_receiver_get_clipped().
 */
#include "doppler/dp_complex.h"
#include "doppler/mpsk_receiver/mpsk_receiver_core.h"
#include "doppler/mpsk_receiver/mpsk_receiver_private.h"
#include "dp_ber_test.h"
#include "dp_chunk_inv.h"
#include "dp_rng_test.h"
#include "dp_state_test.h"
#include "dp_sym_test.h"
#include "dp_test.h"
#include "dp_tlm_place_test.h"
#include "dp_tx_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NSYM 6000
#define SPS 8.0
#define NSAMP ((size_t)(NSYM * (size_t)SPS))
/* Headroom under the CIC's +-1.0 input bound (see the file header). */
#define TX_AMP 0.5f
/* Terminal outputs per symbol: the old `n`, now the cascade's own. */
#define M_OUT 4

/* The REAL face's geometry (sections 15-23). `sps` must clear 2*m_out
 * STRICTLY there -- the cascade behind the R2C halfband runs at twice the
 * overall rate -- so 16 rather than the complex face's 8. RFC is the design
 * centre: the halfband's +fs/4 shift makes fs/4 the symmetric,
 * best-rejection point of that front end. */
#define RSPS 16.0
#define RM_OUT 4u
#define RNSAMP ((size_t)(NSYM * (size_t)RSPS))
#define RFC 0.25

/* Constellation phase offset matching the mpsk convention (pi/4 for QPSK). */
static double
phi0_for (int m)
{
  return (m == 4) ? (M_PI / 4.0) : 0.0;
}

/* Build a rectangular-pulse (I&D-matched) M-PSK signal at SPS samples/symbol
 * with carrier offset `foff` (cycles/sample) and AWGN at `snr_db` (per-sample
 * Es/N0); fill tx[] (n=NSYM*SPS) and the per-symbol indices idx[]. Light noise
 * is realistic and breaks the measure-zero unstable-equilibrium the M-th-power
 * loop would otherwise sit at for a perfectly noiseless, zero-offset signal.
 */
static void
make_mpsk (float _Complex *tx, int *idx, int m, double foff, double snr_db,
           uint32_t seed)
{
  uint32_t st   = seed;
  double   phi0 = phi0_for (m);
  double   sigma
      = TX_AMP * sqrt (0.5 / pow (10.0, snr_db / 10.0)); /* per quad. */
  for (size_t k = 0; k < NSYM; k++)
    {
      int ki           = (int)(dp_xs32 (&st) & 0xFFFFu) % m;
      idx[k]           = ki;
      double th        = 2.0 * M_PI * (double)ki / (double)m + phi0;
      float _Complex s = TX_AMP * ((float)cos (th) + (float)sin (th) * I);
      for (size_t j = 0; j < (size_t)SPS; j++)
        {
          size_t n         = k * (size_t)SPS + j;
          double ph        = 2.0 * M_PI * foff * (double)n;
          float _Complex c = (float)cos (ph) + (float)sin (ph) * I;
          /* Sequenced: indeterminately-sequenced calls in one
             expression, and gcc and clang pick opposite orders. gcc's is
             pinned. */
          double wi        = sigma * dp_gauss (&st);
          double wr        = sigma * dp_gauss (&st);
          float _Complex w = (float)wr + (float)wi * I;
          tx[n]            = s * c + w;
        }
    }
}

/* As make_mpsk(), but at an ARBITRARY `sps` -- including an irrational one.
 * Separate from make_mpsk() rather than a parameter on it because the symbol
 * boundary stops landing on the sample grid: the symbol index is
 * `floor(n / sps)`, so transitions fall BETWEEN samples and no resampling is
 * involved on the stimulus side. That is the whole point of the claim it
 * exists to test -- a generator that rounded sps to an integer would test
 * nothing. Writes `nsym * sps` samples (floor), and returns that count. */
static size_t
make_mpsk_sps (float _Complex *tx, int *idx, int m, double sps, size_t nsym,
               double foff, double snr_db, uint32_t seed)
{
  uint32_t st    = seed;
  double   phi0  = phi0_for (m);
  double   sigma = TX_AMP * sqrt (0.5 / pow (10.0, snr_db / 10.0));
  size_t   n     = (size_t)((double)nsym * sps);
  for (size_t k = 0; k < nsym; k++)
    idx[k] = (int)(dp_xs32 (&st) & 0xFFFFu) % m;
  for (size_t i = 0; i < n; i++)
    {
      size_t k = (size_t)((double)i / sps);
      if (k >= nsym)
        k = nsym - 1;
      double th        = 2.0 * M_PI * (double)idx[k] / (double)m + phi0;
      float _Complex s = TX_AMP * ((float)cos (th) + (float)sin (th) * I);
      double ph        = 2.0 * M_PI * foff * (double)i;
      float _Complex c = (float)cos (ph) + (float)sin (ph) * I;
      double wi        = sigma * dp_gauss (&st);
      double wr        = sigma * dp_gauss (&st);
      tx[i]            = s * c + ((float)wr + (float)wi * I);
    }
  return n;
}

/* Symbol error rate from @p settle to the end of the record. The lag and the
 * M-fold rotation are DETECTED, by dp_ber_sync() on a marker of the sent
 * symbols at the front of the window, and the marker's own symbols are not
 * scored. 1.0, with the reason printed, where nothing was measured: a record
 * too short, a refusal, or under 200 symbols left to score. */
/* @p settle is the symbol at which the measurement may start --
 * dp_test_settle_syms() of the two loop bandwidths in use, NOT a fraction of
 * the record. A fraction is what this used to be (`nout / 3`), and at the
 * bandwidths section 2 runs (bn_timing 0.01, bn_carrier 0.005 -> a 3000-symbol
 * budget) `nout / 3` = 2000 began 1000 symbols INSIDE the joint acquisition
 * transient, scoring unsettled symbols against a steady-state threshold. */
static double
tail_ser (const float _Complex *out, size_t nout, const int *idx, int m,
          size_t settle)
{
  /* +-60, not +-40: the real face's R2C halfband adds group delay of its own,
     and one function serving both faces is the point of the fold. */
  enum
  {
    SPAN = 60
  };
  const dp_ber_marker_t mk = { NULL, DP_BER_SYNC_SYMS, settle + SPAN, 0, 0 };
  if (mk.t0 + mk.n + SPAN > nout)
    {
      printf ("    tail_ser: %zu symbols hold no settled window\n", nout);
      return 1.0;
    }
  uint8_t *truth = (uint8_t *)malloc (NSYM);
  if (!truth)
    return 1.0;
  for (size_t i = 0; i < NSYM; i++)
    truth[i] = (uint8_t)idx[i];
  double              ser = 1.0;
  const dp_ber_sync_t sy
      = dp_ber_sync (out, nout, truth, NSYM, &mk, m, SPAN, DP_BER_SYNC_PFA);
  if (!sy.ok)
    printf ("    tail_ser: no alignment, %.1f dB of margin\n", sy.margin_db);
  else
    {
      dp_ber_t b;
      dp_ber_init (&b, m, ULONG_MAX);
      dp_ber_score (&b, out, settle, nout, truth, NSYM, &mk, &sy);
      if (b.symbols >= 200)
        ser = (double)b.errors / (double)b.symbols;
      else
        printf ("    tail_ser: only %lu symbols to score\n", b.symbols);
      dp_ber_free (&b);
    }
  free (truth);
  return ser;
}

/* Every construction in this file varies the same eight things and leaves the
 * rest at their documented defaults; spelling out fifteen positional arguments
 * each time buried which ones actually differ. */
static dp_mpsk_receiver_state_t *
RX (int m, double sps, size_t m_out, int pulse, double bn_carrier,
    double lock_thresh, double init_norm_freq)
{
  /* The shipped defaults: the front-end AGC on, at the default ratio. */
  return dp_mpsk_receiver_create (
      m, sps, m_out, pulse, 0.35, 8, bn_carrier, 0.707, 0.01, lock_thresh,
      init_norm_freq, 0, DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO);
}

/* Build a REAL rectangular-pulse M-PSK IF at `fc` cycles/sample with AWGN.
 * The passband signal is Re{s(t) e^{j2pi fc n}} -- taking the real part is the
 * whole difference from make_mpsk()'s stimulus, and it is what an ADC
 * downstream of an analogue mixer actually delivers.
 *
 * `sps` is a PARAMETER, not the RSPS macro: section 19 builds at a different
 * oversampling than the rest, and a hardcoded macro here silently hands the
 * receiver a signal at the wrong symbol rate (a 1.6x clock error, which
 * measures as ~-10 dB EVM and reads exactly like a front-end fault). Writes
 * `nsym * sps` samples -- the caller sizes the buffer. */
static void
make_mpsk_real (float *tx, int *idx, int m, double sps, size_t nsym, double fc,
                double snr_db, uint32_t seed, double phi0)
{
  uint32_t st    = seed;
  double   sigma = TX_AMP * sqrt (0.5 / pow (10.0, snr_db / 10.0));
  size_t   isps  = (size_t)sps;
  for (size_t k = 0; k < nsym; k++)
    {
      int ki    = (int)(dp_xs32 (&st) & 0xFFFFu) % m;
      idx[k]    = ki;
      double th = 2.0 * M_PI * (double)ki / (double)m + phi0;
      double sr = TX_AMP * cos (th);
      double si = TX_AMP * sin (th);
      for (size_t j = 0; j < isps; j++)
        {
          size_t n  = k * isps + j;
          double ph = 2.0 * M_PI * fc * (double)n;
          /* Re{(sr + j si) e^{j ph}} = sr cos(ph) - si sin(ph) */
          tx[n] = (float)(sr * cos (ph) - si * sin (ph)
                          + sigma * dp_gauss (&st));
        }
    }
}

/* RX()'s real-input twin: the same eight knobs through the other
 * constructor, so a section that runs on both faces differs in one letter. */
static dp_mpsk_receiver_state_t *
RXR (int m, double sps, size_t m_out, int pulse, double bn_carrier,
     double lock_thresh, double init_norm_freq)
{
  return dp_mpsk_receiver_create_real (
      m, sps, m_out, pulse, 0.35, 8, bn_carrier, 0.707, 0.01, lock_thresh,
      init_norm_freq, 0, DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO);
}

/* The timing detector a receiver is built with (dp__mpsk_receiver_create_ted,
 * the async receiver's path; the public creates build Gardner).
 *
 * - Refusals: a detector that is neither, and DTTL at m = 8, whose per-rail
 *   sign is not the 8PSK decision. Gardner at m = 8 still builds: the
 *   refusal is DTTL's, not the order's.
 * - DTTL at m = 2 and m = 4 builds and demodulates: m = 4 at 20 dB settles
 *   to a symbol error rate under 1 %, as Gardner does on the same capture.
 * - The detector is a reject key in the timing loop's sub-blob: a Gardner
 *   blob into a DTTL receiver is refused, and the reverse, and a blob from
 *   the same detector is accepted. A blob from before the bump is refused by
 *   its envelope's version, not read.
 *
 * - DTTL at m = 2 is the in-phase one, at m = 4 the one on both rails, and
 *   a blob saved under the other is refused.
 *
 * Sabotage: drop the m = 8 check -> the first block red; refuse m = 4 too ->
 * the second block red; stop checking the packed detector -> the third
 * block red. */
static int
_test_ted_choice (const float _Complex *tx, int *idx)
{
#define TED_RX(m, ted)                                                        \
  dp__mpsk_receiver_create_ted (                                              \
      (m), SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01, 0.707, 0.01,    \
      0.0, 0.0, 0, DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO, (ted))
  DP_CHECK (TED_RX (2, 7) == NULL);
  DP_CHECK (TED_RX (8, DP_RATESYNC_TED_DTTL) == NULL);
  dp_mpsk_receiver_state_t *g8 = TED_RX (8, DP_RATESYNC_TED_GARDNER);
  DP_CHECK (g8 != NULL);
  dp_mpsk_receiver_destroy (g8);

  float _Complex *out = malloc (NSYM * sizeof *out);
  DP_REQUIRE (out != NULL);
  make_mpsk ((float _Complex *)tx, idx, 4, 0.0, 20.0, 4242u);
  for (int t = 0; t < 2; t++)
    {
      const int ted = t ? DP_RATESYNC_TED_DTTL : DP_RATESYNC_TED_GARDNER;
      dp_mpsk_receiver_state_t *rx = TED_RX (4, ted);
      DP_REQUIRE (rx != NULL);
      size_t n = dp_mpsk_receiver_steps (rx, tx, NSAMP, out, NSYM);
      DP_CHECK (tail_ser (out, n, idx, 4, 2000) < 0.01);
      dp_mpsk_receiver_destroy (rx);
    }
  free (out);

  dp_mpsk_receiver_state_t *g  = TED_RX (2, DP_RATESYNC_TED_GARDNER);
  dp_mpsk_receiver_state_t *d  = TED_RX (2, DP_RATESYNC_TED_DTTL);
  dp_mpsk_receiver_state_t *d2 = TED_RX (2, DP_RATESYNC_TED_DTTL);
  DP_REQUIRE (g != NULL && d != NULL && d2 != NULL);
  /* BPSK gets the DTTL on its own rail, QPSK the one on both (#3598). */
  dp_mpsk_receiver_state_t *q4 = TED_RX (4, DP_RATESYNC_TED_DTTL);
  DP_REQUIRE (q4 != NULL);
  DP_CHECK (d->l.timing.ted == DP_RATESYNC_TED_DTTL_INPHASE);
  DP_CHECK (q4->l.timing.ted == DP_RATESYNC_TED_DTTL);
  dp_mpsk_receiver_destroy (q4);
  const size_t nb = dp_mpsk_receiver_state_bytes (g);
  DP_CHECK (nb == dp_mpsk_receiver_state_bytes (d));
  uint8_t *bg = malloc (nb), *bd = malloc (nb);
  DP_REQUIRE (bg != NULL && bd != NULL);
  dp_mpsk_receiver_get_state (g, bg);
  dp_mpsk_receiver_get_state (d, bd);
  DP_CHECK (dp_mpsk_receiver_set_state (d, bg) == DP_ERR_INVALID);
  DP_CHECK (dp_mpsk_receiver_set_state (g, bd) == DP_ERR_INVALID);
  DP_CHECK (dp_mpsk_receiver_set_state (d2, bd) == DP_OK);
  /* The detector a BPSK receiver had before #3598: refused, not resumed. */
  d2->l.timing.ted = DP_RATESYNC_TED_DTTL;
  dp_mpsk_receiver_get_state (d2, bg);
  DP_CHECK (dp_mpsk_receiver_set_state (d, bg) == DP_ERR_INVALID);
  dp_mpsk_receiver_get_state (g, bg);
  dp_state_hdr_t h;
  memcpy (&h, bg, sizeof h);
  DP_CHECK (h.version == DP_MPSK_RECEIVER_STATE_VERSION);
  h.version = (uint16_t)(DP_MPSK_RECEIVER_STATE_VERSION - 1u);
  memcpy (bg, &h, sizeof h);
  DP_CHECK (dp_mpsk_receiver_set_state (g, bg) == DP_ERR_INVALID);
  free (bg);
  free (bd);
  dp_mpsk_receiver_destroy (g);
  dp_mpsk_receiver_destroy (d);
  dp_mpsk_receiver_destroy (d2);
#undef TED_RX
  return 0;
}

/* BPSK's timing lock looks at transitions only: over a stretch with none it
 * holds its answer and its statistic, and it falls when the signal goes, on
 * the noise's own sign changes. Control: the lock that looks at every symbol
 * (DP_RATESYNC_TED_DTTL's, here forced) falls inside the same stretch, on the
 * same samples. */
static int
_test_sync_lock_holds_without_transitions (void)
{
  enum
  {
    SPS_  = 8,
    LEAD  = 3000,
    FLAT  = 2000,
    NOISE = 6000
  };
  for (int every = 0; every < 2; every++)
    {
      dp_mpsk_receiver_state_t *rx = dp__mpsk_receiver_create_ted (
          2, SPS_, 0, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01, 0.707, 0.005, 0.5,
          0.0, 0, DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO,
          DP_RATESYNC_TED_DTTL);
      DP_REQUIRE (rx != NULL);
      DP_CHECK (rx->l.timing.avgs == DP_RATESYNC_LOCK_TRANS_AVGS);
      DP_CHECK (rx->l.timing.lock.up_thresh == DP_RATESYNC_LOCK_TRANS_THRESH);
      if (every)
        {
          rx->l.timing.ted = DP_RATESYNC_TED_DTTL;
          dp_ratesync_loop_configure_lock_raw (&rx->l.timing, 133, 0.311,
                                               0.311, 2, 6);
        }
      uint32_t st   = 77u;
      int      fell = 0;
      double   stat = 0.0;
      for (int k = 0; k < LEAD + FLAT + NOISE; k++)
        {
          const int   flat = k >= LEAD && k < LEAD + FLAT;
          const float a    = k >= LEAD + FLAT             ? 0.0f
                             : flat || dp_uni (&st) < 0.5 ? 1.0f
                                                          : -1.0f;
          float _Complex x[SPS_], y[4];
          for (int i = 0; i < SPS_; i++)
            {
              const float ni = 0.5f * (float)dp_gauss (&st);
              const float nq = 0.5f * (float)dp_gauss (&st);
              x[i]           = a + ni + nq * I;
            }
          (void)dp_mpsk_receiver_steps (rx, x, SPS_, y, 4);
          const int up = dp_mpsk_receiver_get_sync_locked (rx);
          if (k == LEAD - 1)
            DP_REQUIRE_MSG (up, "the data brought the timing lock up");
          if (k == LEAD + 40) /* past the filters' delay */
            stat = rx->l.timing.lock_stat;
          if (flat)
            fell |= !up;
          if (k == LEAD + FLAT - 1 && !every)
            DP_CHECK_MSG (rx->l.timing.lock_stat == stat,
                          "no transition, no look: the statistic holds");
        }
      if (every)
        DP_CHECK_MSG (fell, "control: looking at every symbol, it falls");
      else
        {
          DP_CHECK_MSG (!fell, "it holds over a stretch without transitions");
          DP_CHECK_MSG (!dp_mpsk_receiver_get_sync_locked (rx),
                        "and falls when the signal is gone");
        }
      dp_mpsk_receiver_destroy (rx);
    }
  return 0;
}

DP_TLM_PLACE_OPS (dp_mpsk_receiver, dp_mpsk_receiver_state_t)

/* The real face, on the real part of the same input. */
static void
place_steps_real (void *o, const float _Complex *x, size_t n)
{
  float          *r   = malloc ((n + 1) * sizeof *r);
  float _Complex *out = malloc ((n + 1) * sizeof *out);
  for (size_t i = 0; r && i < n; i++)
    r[i] = crealf (x[i]);
  if (r && out)
    (void)dp_mpsk_receiver_steps_real (o, r, n, out, n);
  free (out);
  free (r);
}

/* And bits(), which has a loop of its own. */
static void
place_bits (void *o, const float _Complex *x, size_t n)
{
  uint8_t *b = malloc (2 * n + 1);
  if (b)
    (void)dp_mpsk_receiver_bits (o, x, n, b, 2 * n);
  free (b);
}

/* A symbol's records are on the input whose push brought it out, on all three
 * faces: with a decimation ahead of the terminal stage, and without. */
static int
placed_on_the_input (double sps, size_t m, size_t n)
{
  float _Complex *x = malloc (n * sizeof *x);
  DP_REQUIRE (x != NULL);
  uint32_t st = 4164u;
  for (size_t i = 0; i < n; i++)
    x[i] = (float)((((size_t)((double)i / sps) * 2654435761u) >> 9) & 1u ? 1
                                                                         : -1)
           + 0.05f * (float)dp_gauss (&st);
  /* steps, bits, the real steps; that one halves its rate, m is past it at 8
   */
  for (int face = 0; face < (sps > 2.0 * (double)m ? 3 : 2); face++)
    {
      dp_mpsk_receiver_state_t *rx = (face == 2 ? dp_mpsk_receiver_create_real
                                                : dp_mpsk_receiver_create) (
          2, sps, m, 0, 0.35, 8, 0.0, 0.707, 0.01, 0.5, face == 2 ? 0.05 : 0.0,
          0, 1024, 0, 0.0);
      DP_REQUIRE (rx != NULL);
      dp_tlm_place_ops_t ops = dp_mpsk_receiver_place;
      ops.steps = face == 2 ? place_steps_real : face ? place_bits : ops.steps;
      const char *why = dp_tlm_place_broken (&ops, rx, x, n);
      DP_CHECK_MSG (why == NULL, why ? why : "");
      dp_mpsk_receiver_destroy (rx);
    }

  free (x);
  return 0;
}

static int
_test_telemetry_is_placed_on_the_input (void)
{
  static const struct
  {
    double sps;
    size_t m, n;
  } geo[] = { { 85.2548, 4, 40000 }, { 8.2548, 8, 8000 } };
  for (size_t g = 0; g < sizeof geo / sizeof geo[0]; g++)
    DP_CHECK (placed_on_the_input (geo[g].sps, geo[g].m, geo[g].n) == 0);
  /* The AGC's two are on the block, as the header says. */
  const double    sps = 85.2548;
  const size_t    m = 4, n = 40000;
  float _Complex *x = calloc (n, sizeof *x);
  DP_REQUIRE (x != NULL);
  for (size_t i = 0; i < n; i++)
    x[i] = 1.0f;
  dp_mpsk_receiver_state_t *rx = dp_mpsk_receiver_create (
      2, sps, m, 0, 0.35, 8, 0.0, 0.707, 0.01, 0.5, 0.0, 0, 1024, 1, 0.0);
  dp_tlm_t *t = dp_tlm_create (1 << 14);
  DP_REQUIRE (rx && t);
  DP_CHECK (dp_mpsk_receiver_set_telemetry (rx, t, "rx", 1) == DP_OK);
  dp_tlm_every_event (t);
  dp_tlm_set_now (t, 700);
  dp_mpsk_receiver_place.steps (rx, x, n);
  static dp_tlm_rec_t r[1 << 14];
  const size_t        k    = dp_tlm_read (t, 0, r, 1 << 14);
  const uint16_t      gain = (uint16_t)dp_tlm_probe_id (t, "rx.agc.gain_db");
  size_t              seen = 0;
  for (size_t i = 0; i < k; i++)
    if (r[i].probe == gain)
      {
        seen++;
        DP_CHECK (r[i].n == 700);
      }
  DP_CHECK (seen > 0);
  dp_tlm_destroy (t);
  dp_mpsk_receiver_destroy (rx);
  free (x);
  return 0;
}

/* dp__mpsk_receiver_steps_at() is dp_mpsk_receiver_steps() that also says
 * where each symbol sits: over one noisy BPSK stream in uneven pieces, the
 * symbols, the telemetry's records and the state blob are byte-identical, and
 * the places it gives are a symbol apart. Sabotage: the place taken off the
 * timing loop's accumulator, or a sample skipped where places are asked for
 * -> red. */
static int
_test_strobes_change_nothing (void)
{
  enum
  {
    N    = 40000,
    RING = 1 << 18
  };
  const double              sps = 8.2548;
  float _Complex           *x   = malloc (N * sizeof *x);
  dp_mpsk_receiver_state_t *rx[2];
  dp_tlm_t                 *t[2];
  float _Complex           *y[2];
  dp_tlm_rec_t             *rec[2];
  double                   *at   = malloc (N * sizeof *at);
  uint64_t                  seed = 7u;
  size_t                    n[2] = { 0 }, k[2];
  DP_REQUIRE (x && at);
  float  d    = 1.0f;
  double left = 0.0;
  for (size_t i = 0; i < N; i++)
    {
      if ((left -= 1.0) < 0.0)
        {
          d = dp_uni64 (&seed) < 0.5 ? -1.0f : 1.0f;
          left += sps;
        }
      const float ni = (float)(dp_uni64 (&seed) - 0.5);
      const float nq = (float)(dp_uni64 (&seed) - 0.5);
      x[i]           = d + ni + I * nq;
    }
  for (int i = 0; i < 2; i++)
    {
      rx[i] = dp_mpsk_receiver_create (2, sps, 8, 0, 0.35, 8, 0.0, 0.707, 0.01,
                                       0.5, 0.0, 0, 1024, 0, 0.0);
      t[i]  = dp_tlm_create (RING);
      y[i]  = malloc (N * sizeof *y[i]);
      rec[i] = malloc (RING * sizeof *rec[i]);
      DP_REQUIRE (rx[i] && t[i] && y[i] && rec[i]);
      DP_REQUIRE (dp_mpsk_receiver_set_telemetry (rx[i], t[i], "rx", 1)
                  == DP_OK);
      dp_tlm_every_event (t[i]);
      for (size_t p = 0, len = 1; p < N; p += len, len = 1 + (7 * p) % 611)
        {
          len = len < N - p ? len : N - p;
          dp_tlm_set_now (t[i], p);
          size_t got;
          if (i)
            {
              got = dp__mpsk_receiver_steps_at (rx[i], x + p, len, y[i] + n[i],
                                                at + n[i], N - n[i]);
              for (size_t q = 0; q < got; q++)
                at[n[i] + q] += (double)p;
            }
          else
            got = dp_mpsk_receiver_steps (rx[i], x + p, len, y[i] + n[i],
                                          N - n[i]);
          n[i] += got;
        }
      k[i] = dp_tlm_read (t[i], 0, rec[i], RING);
      DP_CHECK (dp_tlm_dropped (t[i]) == 0);
    }
  DP_REQUIRE (n[0] > 1000 && n[0] == n[1] && k[0] > n[0] && k[0] == k[1]);
  DP_CHECK (memcmp (y[0], y[1], n[0] * sizeof *y[0]) == 0);
  DP_CHECK (memcmp (rec[0], rec[1], k[0] * sizeof *rec[0]) == 0);
  const size_t nb   = dp_mpsk_receiver_state_bytes (rx[0]);
  void        *b[2] = { malloc (nb), malloc (nb) };
  DP_REQUIRE (b[0] && b[1] && dp_mpsk_receiver_state_bytes (rx[1]) == nb);
  dp_mpsk_receiver_get_state (rx[0], b[0]);
  dp_mpsk_receiver_get_state (rx[1], b[1]);
  DP_CHECK (memcmp (b[0], b[1], nb) == 0);
  size_t apart = 0;
  for (size_t q = 1; q < n[1]; q++)
    apart += fabs (at[q] - at[q - 1] - sps) < 0.5 * sps;
  DP_CHECK (apart == n[1] - 1);
  for (int i = 0; i < 2; i++)
    {
      free (b[i]);
      free (y[i]);
      free (rec[i]);
      dp_tlm_destroy (t[i]);
      dp_mpsk_receiver_destroy (rx[i]);
    }
  free (at);
  free (x);
  return 0;
}

/* Both faces, symbols and bits: a stream cut into calls gives what one call
 * gives, one sample at a time included. Each bits() call gets the room its
 * own size call asks for and no more, which is what the binding allocates.
 * The real face's size call answered for the input length, and the sample
 * that completes a symbol then had room for one bit of its two or three
 * (doppler#4272).
 *
 * Sabotage: dp_mpsk_receiver_bits_real_max_out() answering x_len -> the real
 * face's bits red at m = 4 and 8. */
typedef struct
{
  int real, m, bits;
} ci_arg_t;

typedef struct
{
  ci_arg_t                  cfg;
  dp_mpsk_receiver_state_t *rx;
} ci_obj_t;

static void *
ci_create (void *arg)
{
  ci_obj_t *o = malloc (sizeof *o);
  if (!o)
    return NULL;
  o->cfg = *(const ci_arg_t *)arg;
  o->rx  = o->cfg.real
               ? RXR (o->cfg.m, 4.1, 2, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.0, 0.2)
               : RX (o->cfg.m, 2.0, 2, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.0, 0.0);
  if (!o->rx)
    {
      free (o);
      return NULL;
    }
  return o;
}

static void
ci_destroy (void *obj)
{
  ci_obj_t *o = obj;
  dp_mpsk_receiver_destroy (o->rx);
  free (o);
}

static size_t
ci_process (void *obj, const void *in, size_t n, void *out, size_t out_cap)
{
  const ci_obj_t *o = obj;
  if (!o->cfg.bits)
    return o->cfg.real
               ? dp_mpsk_receiver_steps_real (o->rx, in, n, out, out_cap)
               : dp_mpsk_receiver_steps (o->rx, in, n, out, out_cap);
  const size_t need = o->cfg.real
                          ? dp_mpsk_receiver_bits_real_max_out (o->rx, n)
                          : dp_mpsk_receiver_bits_max_out (o->rx, n);
  if (need > out_cap)
    return out_cap + 1; /* more than the harness holds: a failure there */
  return o->cfg.real ? dp_mpsk_receiver_bits_real (o->rx, in, n, out, need)
                     : dp_mpsk_receiver_bits (o->rx, in, n, out, need);
}

static int
_test_calls_of_any_length (void)
{
  enum
  {
    N = 6000
  };
  static const size_t few[] = { 2, 3, 5, 0 };
  /* The complex face reads the pairs, the real one the first N floats. */
  float *x = malloc (2 * N * sizeof *x);
  DP_REQUIRE (x != NULL);
  uint32_t rng = 4272u;
  for (size_t i = 0; i < 2 * N; i++)
    x[i] = (float)(dp_uni (&rng) - 0.5);
  for (int real = 0; real < 2; real++)
    for (int m = 2; m <= 8; m *= 2)
      for (int bits = 0; bits < 2; bits++)
        {
          ci_arg_t     arg  = { real, m, bits };
          dp_ci_spec_t spec = {
            .name        = real ? "mpsk_receiver, real input"
                                : "mpsk_receiver, complex input",
            .create      = ci_create,
            .destroy     = ci_destroy,
            .process     = ci_process,
            .arg         = &arg,
            .in_size     = real ? sizeof (float) : sizeof (float _Complex),
            .out_size    = bits ? 1 : sizeof (float _Complex),
            .out_cap     = 3 * N,
            .extra_sizes = few,
          };
          DP_CHECK (dp_chunk_invariance (&spec, x, N) == 0);
        }
  free (x);
  return 0;
}

/* One call, calls of uneven length and one input a call: the same symbols, the
 * same telemetry and the same state (#4302). A long call runs its front end by
 * blocks up to each strobe, where both loops steer, so the stream crosses what
 * steers or observes: pull-in, a gap the locks drop in, a retune, a restored
 * state, a stretch without telemetry and a reset. Nothing is allocated after
 * create (doppler#2504): the cascade keeps the buffers create sized.
 *
 * Sabotage: the front end asked for one output more than the strobe, a control
 * kept from the block before, or the cascade not sized at create -> red. */
enum
{
  CUT_N    = 24000,
  CUT_PART = CUT_N / 6,
  CUT_RING = 1 << 19
};

typedef struct
{
  float _Complex *y;
  dp_tlm_rec_t   *rec;
  unsigned char  *state; /* at the end of each part */
  size_t          n_y, n_rec, state_bytes;
} cut_out_t;

static dp_mpsk_receiver_state_t *
cut_create (int real, int m, double sps, int pulse)
{
  return (real ? dp_mpsk_receiver_create_real : dp_mpsk_receiver_create) (
      m, sps, 0, pulse, 0.35, 8, 0.01, 0.0, 0.01, 0.0, real ? 0.2 : 0.003, 0,
      0, 1, 0.0);
}

/* @p piece inputs a call, or uneven calls where it is 0. */
static int
cut_run (dp_mpsk_receiver_state_t *r, int real, const float *x, size_t piece,
         cut_out_t *o)
{
  const dp_RateConverter_state_t *rc  = real ? r->fe.r->rc : r->fe.c->rc;
  const void *const               buf = rc->bufs[0];
  dp_tlm_t                       *t   = dp_tlm_create (CUT_RING);
  uint32_t                        rng = 9u;
  size_t                          at  = 0;
  DP_REQUIRE (t != NULL);
  DP_CHECK (buf != NULL);
  DP_CHECK (dp_mpsk_receiver_set_telemetry (r, t, "rx", 1) == DP_OK);
  dp_tlm_every_event (t);
  o->n_y         = 0;
  o->state_bytes = dp_mpsk_receiver_state_bytes (r);
  o->state       = calloc (CUT_N / CUT_PART, o->state_bytes);
  DP_REQUIRE (o->state != NULL);
  for (int part = 0; part < CUT_N / CUT_PART; part++)
    {
      unsigned char *const state = o->state + (size_t)part * o->state_bytes;
      const size_t         end   = at + CUT_PART;
      while (at < end)
        {
          size_t n = piece ? piece : 1 + (size_t)(dp_uni (&rng) * 90);
          n        = n < end - at ? n : end - at;
          dp_tlm_set_now (t, at);
          o->n_y += real ? dp_mpsk_receiver_steps_real (
                               r, x + at, n, o->y + o->n_y, CUT_N - o->n_y)
                         : dp_mpsk_receiver_steps (
                               r, (const float _Complex *)x + at, n,
                               o->y + o->n_y, CUT_N - o->n_y);
          at += n;
        }
      dp_mpsk_receiver_get_state (r, state);
      if (part == 0)
        dp_mpsk_receiver_set_norm_freq (r, real ? 0.2001 : 0.0031);
      if (part == 1)
        {
          dp_mpsk_receiver_reset (r);
          DP_CHECK (dp_mpsk_receiver_set_state (r, state) == DP_OK);
        }
      if (part == 2)
        DP_CHECK (dp_mpsk_receiver_set_telemetry (r, NULL, "rx", 1) == DP_OK);
      if (part == 3)
        {
          dp_mpsk_receiver_reset (r);
          DP_CHECK (dp_mpsk_receiver_set_telemetry (r, t, "rx", 1) == DP_OK);
          dp_tlm_every_event (t);
        }
    }
  DP_CHECK (rc->bufs[0] == buf);
  DP_CHECK (dp_tlm_dropped (t) == 0);
  /* The AGC places its records on the call, not on the input (see
     _test_telemetry_is_placed_on_the_input()), so the calls would show. */
  const size_t all = dp_tlm_read (t, 0, o->rec, CUT_RING);
  o->n_rec         = 0;
  for (size_t i = 0; i < all; i++)
    if (!strstr (dp_tlm_probe_name (t, o->rec[i].probe), ".agc."))
      o->rec[o->n_rec++] = o->rec[i];
  dp_tlm_destroy (t);
  return 0;
}

static int
_test_blocks_end_where_the_loops_steer (void)
{
  static const double sps[]   = { 4.1, 8.0, 16.0, 33.3, 100.5 };
  static const size_t piece[] = { 1, 0, CUT_N };
  float              *x       = malloc (2 * CUT_N * sizeof *x);
  cut_out_t           o[3];
  DP_REQUIRE (x != NULL);
  for (int c = 0; c < 3; c++)
    {
      o[c].y   = malloc (CUT_N * sizeof *o[c].y);
      o[c].rec = malloc (CUT_RING * sizeof *o[c].rec);
      DP_REQUIRE (o[c].y && o[c].rec);
    }
  for (int real = 0; real < 2; real++)
    for (size_t p = 0; p < sizeof sps / sizeof *sps; p++)
      {
        const int    m   = 2 << (p % 3);
        const double f   = (real ? 0.2 : 0.003) + 0.0004 / sps[p];
        uint32_t     rng = 4302u;
        double       ph = 0.0, left = 0.0;
        for (size_t i = 0; i < CUT_N; i++)
          {
            if ((left -= 1.0) < 0.0)
              {
                ph = 2.0 * M_PI * floor (dp_uni (&rng) * m) / m;
                left += sps[p] * 1.0003;
              }
            const double a   = ph + 2.0 * M_PI * f * (double)i;
            const double amp = i / (CUT_N / 8) == 4 ? 0.0 : 1.0;
            const double nr  = 0.4 * (dp_uni (&rng) - 0.5);
            const double ni  = 0.4 * (dp_uni (&rng) - 0.5);
            if (real)
              x[i] = (float)(amp * cos (a) + nr);
            else
              {
                x[2 * i]     = (float)(amp * cos (a) + nr);
                x[2 * i + 1] = (float)(amp * sin (a) + ni);
              }
          }
        for (int c = 0; c < 3; c++)
          {
            dp_mpsk_receiver_state_t *r = cut_create (
                real, m, sps[p],
                p % 2 ? DP_MPSK_RX_PULSE_RRC : DP_MPSK_RX_PULSE_IANDD);
            DP_REQUIRE (r != NULL);
            DP_REQUIRE (cut_run (r, real, x, piece[c], &o[c]) == 0);
            dp_mpsk_receiver_destroy (r);
          }
        DP_CHECK (o[0].n_y > CUT_N / sps[p] / 2 && o[0].n_rec > o[0].n_y);
        for (int c = 1; c < 3; c++)
          {
            char what[80];
            snprintf (what, sizeof what, "%s input, %g samples a symbol, %s",
                      real ? "real" : "complex", sps[p],
                      c == 1 ? "uneven calls" : "long calls");
            DP_CHECK_MSG (
                o[c].n_y == o[0].n_y
                    && memcmp (o[c].y, o[0].y, o[0].n_y * sizeof *o[0].y) == 0,
                what);
            DP_CHECK_MSG (o[c].n_rec == o[0].n_rec
                              && memcmp (o[c].rec, o[0].rec,
                                         o[0].n_rec * sizeof *o[0].rec)
                                     == 0,
                          what);
            DP_CHECK_MSG (memcmp (o[c].state, o[0].state,
                                  CUT_N / CUT_PART * o[0].state_bytes)
                              == 0,
                          what);
          }
        for (int c = 0; c < 3; c++)
          free (o[c].state);
      }
  for (int c = 0; c < 3; c++)
    {
      free (o[c].y);
      free (o[c].rec);
    }
  free (x);
  return 0;
}

int
main (void)
{
  float _Complex *tx  = malloc (NSAMP * sizeof (*tx));
  int            *idx = malloc (NSYM * sizeof (int));
  float _Complex *out = malloc (NSYM * sizeof (*out));

  /* 1. Lifecycle / validation / getters / reset reproducibility */
  {
    /* The two whole rules: their levels are the threshold getters' and
       their counts are the header's (8 up, 32 down on the carrier). */
    {
      dp_mpsk_receiver_state_t *r = RX (4, SPS, M_OUT, 0, 0.01, 0.5, 0.0);
      DP_REQUIRE (r != NULL);
      dp_lockdet_rule_t c = dp_mpsk_receiver_get_lock_rule (r);
      DP_CHECK (c.up_thresh == dp_mpsk_receiver_get_lock_thresh (r));
      DP_CHECK (c.down_thresh == dp_mpsk_receiver_get_lock_drop_thresh (r));
      DP_CHECK (c.n_up == 8 && c.n_down == 32);
      dp_lockdet_rule_t t = dp_mpsk_receiver_get_sync_lock_rule (r);
      DP_CHECK (t.up_thresh == dp_mpsk_receiver_get_sync_lock_thresh (r));
      DP_CHECK (t.down_thresh
                == dp_mpsk_receiver_get_sync_lock_drop_thresh (r));
      DP_CHECK (t.n_up >= 1 && t.n_down >= 1);
      dp_mpsk_receiver_destroy (r);
    }
    /* invalid args -> NULL */
    DP_CHECK (RX (3, SPS, M_OUT, 0, 0.01, 0.5, 0.0) == NULL); /* bad m  */
    DP_CHECK (RX (4, SPS, 3, 0, 0.01, 0.5, 0.0) == NULL);     /* m_out odd  */
    DP_CHECK (RX (4, SPS, 16, 0, 0.01, 0.5, 0.0) == NULL);    /* m_out > 8 */
    DP_CHECK (RX (4, 2.0, 4, 0, 0.01, 0.5, 0.0)
              == NULL); /* sps < m_out: the terminal stage would interpolate */
    DP_CHECK (RX (4, 0.0, 4, 0, 0.01, 0.5, 0.0) == NULL);     /* sps == 0  */
    DP_CHECK (RX (4, SPS, M_OUT, 2, 0.01, 0.5, 0.0) == NULL); /* bad pulse */

    dp_mpsk_receiver_state_t *rx
        = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.5, 0.0);
    DP_CHECK (rx != NULL);
    if (!rx)
      return 1;
    DP_CHECK (dp_mpsk_receiver_get_m (rx) == 4);
    DP_CHECK (dp_mpsk_receiver_get_sps (rx) == SPS);
    DP_CHECK (dp_mpsk_receiver_get_m_out (rx) == M_OUT);

    DP_CHECK (dp_mpsk_receiver_get_clipped (rx) == 0); /* nothing pushed yet */

    make_mpsk (tx, idx, 4, 0.0008, 35.0, 99u);
    size_t k1 = dp_mpsk_receiver_steps (rx, tx, NSAMP, out, NSYM);
    double f1 = dp_mpsk_receiver_get_norm_freq (rx);
    dp_mpsk_receiver_reset (rx);

    size_t k2 = dp_mpsk_receiver_steps (rx, tx, NSAMP, out, NSYM);
    DP_CHECK (k1 == k2);
    DP_CHECK (dp_mpsk_receiver_get_norm_freq (rx)
              == f1); /* reset is reproducible */
    dp_mpsk_receiver_destroy (rx);
  }

  /* 1b. Zero means derive, and every derived value is READ BACK.
     design/mpsk.md §8.1. That the object CONSTRUCTS proves nothing on its
     own: zero used to be a rejection, so "it built" is equally satisfied by a
     receiver that quietly kept the zero. The five readbacks are the whole
     mechanism by which a caller can check what was chosen, so the test that
     they exist has to be the test that they are right.

     The expected values are written as literals, not as a second call to
     dp_mpsk_rx_derive_m_out() or a repeat of the DP_MPSK_RX_*_DEFAULT
     arithmetic -- an expectation computed by the code under test agrees with
     it by construction. At sps = 8 with an inclusive bound the rule reaches
     its cap. */
  {
    /* settle_time: the two loops' figures, each from its own bandwidth,
       added. The bandwidths differ so that a getter reading one of them
       twice, or dropping a term, is red; each was sabotaged so. */
    dp_mpsk_receiver_state_t *st = dp_mpsk_receiver_create (
        2, SPS, 4u, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01, 0.707, 0.005, 0.3,
        0.0, 0, DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO);
    DP_CHECK (st != NULL);
    if (st)
      {
        const double t = dp_loop_filter_settle_time (
            0.005, 0.707, DP_LOOP_FILTER_SETTLE_EPS);
        const double c = dp_loop_filter_settle_time (
            0.01, 0.707, DP_LOOP_FILTER_SETTLE_EPS);
        DP_CHECK (dp_mpsk_receiver_get_settle_time (st) == t + c);
        DP_CHECK_NEAR (dp_mpsk_receiver_get_settle_time (st), 778.47, 0.01);
        dp_mpsk_receiver_destroy (st);
        /* A carrier loop that is off adds nothing; a timing loop that is off
           never puts the strobe on the symbol. */
        st = dp_mpsk_receiver_create (
            2, SPS, 4u, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.0, 0.707, 0.005,
            0.3, 0.0, 0, DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO);
        DP_REQUIRE (st != NULL);
        DP_CHECK (dp_mpsk_receiver_get_settle_time (st) == t);
        dp_mpsk_receiver_destroy (st);
        st = dp_mpsk_receiver_create (
            2, SPS, 4u, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01, 0.707, 0.0, 0.3,
            0.0, 0, DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO);
        DP_REQUIRE (st != NULL);
        DP_CHECK (isinf (dp_mpsk_receiver_get_settle_time (st)));
        dp_mpsk_receiver_destroy (st);
      }
  }
  {
    /* The loop filter's own domain, once per loop: the private check this
       replaced took an infinite bandwidth (doppler#2103). */
    DP_CHECK (dp_mpsk_receiver_create (4, SPS, 0u, DP_MPSK_RX_PULSE_IANDD,
                                       0.35, 8, INFINITY, 0.0, 0.01, 0.0, 0.0,
                                       0, 0u, 1, 0.0)
              == NULL);
    DP_CHECK (dp_mpsk_receiver_create (4, SPS, 0u, DP_MPSK_RX_PULSE_IANDD,
                                       0.35, 8, 0.01, 0.0, INFINITY, 0.0, 0.0,
                                       0, 0u, 1, 0.0)
              == NULL);
    dp_mpsk_receiver_state_t *d
        = dp_mpsk_receiver_create (4, SPS, 0u, DP_MPSK_RX_PULSE_IANDD, 0.35, 8,
                                   0.01, 0.0, 0.01, 0.0, 0.0, 0, 0u, 1, 0.0);
    DP_CHECK (d != NULL);
    if (d)
      {
        DP_CHECK (dp_mpsk_receiver_get_m_out (d) == 8u);
        DP_CHECK (dp_near (dp_mpsk_receiver_get_zeta (d), 0.70710678118654752,
                           1e-15));
        DP_CHECK (dp_mpsk_receiver_get_num_phases (d) == 64u);
        DP_CHECK (
            dp_near (dp_mpsk_receiver_get_lock_thresh (d), 0.4999, 1e-15));
        DP_CHECK (
            dp_near (dp_mpsk_receiver_get_bn_agc_ratio (d), 0.05, 1e-15));
        /* The DROP side is the declare side times the hysteresis, asserted
           as that RELATIONSHIP rather than as 0.39992: a literal would still
           pass if the constant moved and the two stopped being a pair. */
        DP_CHECK (dp_near (dp_mpsk_receiver_get_lock_drop_thresh (d),
                           DP_MPSK_RX_LOCK_DOWN
                               * dp_mpsk_receiver_get_lock_thresh (d),
                           1e-15));
        /* The timing loop's pair is NOT the carrier's -- a different
           statistic, sized by symsync's own (rolloff, esno_min, pfa, pd)
           geometry and stepped on a different clock. That they DIFFER is
           why both are exposed, so it is what gets asserted. */
        DP_CHECK (dp_mpsk_receiver_get_sync_lock_thresh (d)
                  != dp_mpsk_receiver_get_lock_thresh (d));
        DP_CHECK (dp_mpsk_receiver_get_sync_lock_thresh (d) > 0.0);
        /* Equal by design: the timing decision carries no LEVEL hysteresis,
           its hysteresis living in the verify counts instead. */
        DP_CHECK (dp_near (dp_mpsk_receiver_get_sync_lock_drop_thresh (d),
                           dp_mpsk_receiver_get_sync_lock_thresh (d), 1e-15));
        dp_mpsk_receiver_destroy (d);
      }
    /* A supplied value still wins -- the derivation is a fallback, not a
       policy that overrides the caller. */
    dp_mpsk_receiver_state_t *p = dp_mpsk_receiver_create (
        4, SPS, 4u, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01, 0.9, 0.01, 0.6, 0.0,
        0, 128u, 1, 0.02);
    DP_CHECK (p != NULL);
    if (p)
      {
        DP_CHECK (dp_mpsk_receiver_get_m_out (p) == 4u);
        DP_CHECK (dp_near (dp_mpsk_receiver_get_zeta (p), 0.9, 1e-15));
        DP_CHECK (dp_mpsk_receiver_get_num_phases (p) == 128u);
        DP_CHECK (dp_near (dp_mpsk_receiver_get_lock_thresh (p), 0.6, 1e-15));
        DP_CHECK (
            dp_near (dp_mpsk_receiver_get_bn_agc_ratio (p), 0.02, 1e-15));
        /* The drop side follows a SUPPLIED declare threshold too, which is
           what makes it a readback of the pair IN USE rather than of the
           derivation: 0.8 x 0.6, not 0.8 x 0.4999. */
        DP_CHECK (dp_near (dp_mpsk_receiver_get_lock_drop_thresh (p),
                           DP_MPSK_RX_LOCK_DOWN * 0.6, 1e-15));
        dp_mpsk_receiver_destroy (p);
      }
  }

  /* 1c. ONE discriminator, and nothing gates it.
     docs/design/mpsk.md §3.3. There used to be a second, decision-directed
     arm behind `acq_to_track`, and a `ContinuousMpskReceiver` whose whole
     purpose was to pin it off; both are gone (doppler#877), so "the receiver
     never hands over" is now a property of the TYPE and there is no
     construction that could falsify it.

     What is still falsifiable, and is what actually matters, is that the one
     discriminator is UNGATED: the NDA steer runs from the first strobe, not
     from the instant some detector declares. That claim has a runtime
     failure mode -- an `if (locked)` in front of the steer -- so it is
     checked the way it could break. The receiver is stepped over a PREFIX
     short enough that the carrier lock detector has not declared, and the
     tracked frequency must ALREADY have moved most of the way to the true
     offset. A gated steer leaves it at zero there and still passes every
     end-of-run assertion below, which is why the prefix is the check and the
     final lock is not. */
  {
    const double              FOFF = 0.0008;
    dp_mpsk_receiver_state_t *c
        = RX (2, SPS, 8, DP_MPSK_RX_PULSE_IANDD, 0.02, 0.5, 0.0);
    DP_CHECK (c != NULL);
    if (c)
      {
        /* The discriminator's clock IS the symbol clock. §2.1 lists three
           defects that follow from a tap faster than Rs; they cannot occur
           at an update rate of exactly 1, and this asserts the rate rather
           than the tap name that used to imply it. */
        DP_CHECK (dp_near (dp_mpsk_rx_updates_per_symbol (&c->l), 1.0, 1e-15));
        DP_CHECK (c->fe.c->rc->agc != NULL); /* the AGC is not optional */
        DP_CHECK (
            dp_near (dp_mpsk_receiver_get_bn_agc_ratio (c), 0.05, 1e-15));

        make_mpsk (tx, idx, 2, FOFF, 30.0, 21u);

        /* Step one symbol at a time and keep the LAST reading taken while the
           indicator still said 0. Taking it at a fixed prefix would only ask
           whether that prefix happened to fall before the declaration; this
           asks the actual question, whichever symbol the declaration lands
           on. */
        const size_t chunk1       = (size_t)SPS;
        double       f_undeclared = 0.0;
        int          saw_declare  = 0;
        for (size_t i = 0; i + chunk1 <= NSAMP; i += chunk1)
          {
            (void)dp_mpsk_receiver_steps (c, tx + i, chunk1, out, NSYM);
            if (dp_mpsk_receiver_get_locked (c))
              {
                saw_declare = 1;
                break;
              }
            f_undeclared = dp_mpsk_receiver_get_norm_freq (c);
          }
        DP_CHECK (saw_declare); /* vacuous if it never declares */
        /* Measured 0.376 of the offset at the last undeclared symbol. The
           bound is 0.25 rather than something tighter because the number
           being defended is DISTANCE FROM ZERO: a steer gated on the
           indicator reads exactly 0.0 here, and that is the only thing this
           compares against. Nothing is asserted about the SIZE of the
           fraction. `car_lock` is a threshold test with hysteresis on the
           M-th-power lock EMA, which measures phase coherence rather than
           frequency error, so the declaration instant carries no
           convergence information and 0.376 is not "early". */
        DP_CHECK (fabs (f_undeclared) > 0.25 * FOFF);
        DP_CHECK (f_undeclared * FOFF > 0.0); /* toward it, not away */

        /* And the whole record locks and demodulates. */
        dp_mpsk_receiver_reset (c);
        make_mpsk (tx, idx, 2, FOFF, 30.0, 21u);
        size_t n = dp_mpsk_receiver_steps (c, tx, NSAMP, out, NSYM);
        DP_CHECK (n > 0);
        DP_CHECK (dp_mpsk_receiver_get_lock (c) > 0.5);
        DP_CHECK (dp_mpsk_receiver_get_locked (c) == 1);
        DP_CHECK (tail_ser (out, n, idx, 2, dp_test_settle_syms (0.02, 0.01))
                  < 0.01);
        dp_mpsk_receiver_destroy (c);
      }
  }

  /* 1d. The validation the header states and nothing checked.
     `num_phases` "a power of two" and `bn_agc_ratio` "must be in (0, 1);
     construction refuses 1 or above rather than warning". Both were prose
     here -- the real twin pins the ratio, this one did not, which is the
     asymmetry a claim inventory is for. Zero is deliberately NOT in this
     list: for both of these it is the derive request (§8.1), which 1b
     covers, and asserting a reject for it would contradict that.

     These pin the CONTRACT, and the two halves are not equally deep --
     established by sabotage rather than assumed:

       - deleting `dp_mpsk_receiver_create`'s `bn_agc_ratio` guard takes both
         ratio lines below RED. That guard is the sole enforcer.
       - deleting its `num_phases` power-of-two guard changes NOTHING: these
         still refuse, because `RateConverter_core.c:830` carries the same
         check and the front end is built before the loops. The receiver's
         copy is fail-fast (it produces the named `create_error_message`
         instead of a bare NULL from a composed core), not the enforcement.

     Worth writing down because a reject test is exactly where a redundant
     guard hides: the assertion is true either way, so nothing distinguishes
     "this guard works" from "something else catches it" without the
     sabotage. */
  {
    /* num_phases: a power of two, >= 2. */
    DP_CHECK (dp_mpsk_receiver_create (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD,
                                       0.35, 8, 0.01, 0.707, 0.01, 0.5, 0.0, 0,
                                       3u, 1, 0.05)
              == NULL); /* 3 is not a power of two */
    DP_CHECK (dp_mpsk_receiver_create (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD,
                                       0.35, 8, 0.01, 0.707, 0.01, 0.5, 0.0, 0,
                                       1u, 1, 0.05)
              == NULL); /* 1 is a power of two but below the floor of 2 */
    /* bn_agc_ratio: strictly inside (0, 1). At 1 the AGC is exactly as fast
       as a loop it feeds; past that it is faster, and two level-correcting
       loops at the same speed integrate against each other. */
    DP_CHECK (dp_mpsk_receiver_create (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD,
                                       0.35, 8, 0.01, 0.707, 0.01, 0.5, 0.0, 0,
                                       64u, 1, 1.0)
              == NULL);
    DP_CHECK (dp_mpsk_receiver_create (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD,
                                       0.35, 8, 0.01, 0.707, 0.01, 0.5, 0.0, 0,
                                       64u, 1, -0.05)
              == NULL);
    /* Non-vacuity: the SAME call with only the offending argument made legal
       must construct, or every line above passes for the wrong reason. */
    dp_mpsk_receiver_state_t *ok = dp_mpsk_receiver_create (
        4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01, 0.707, 0.01, 0.5,
        0.0, 0, 64u, 1, 0.05);
    DP_CHECK (ok != NULL);
    dp_mpsk_receiver_destroy (ok);
  }

  /* 1e. An IRRATIONAL sps is no harder than an integer one.
     The header's headline claim -- "a complete inline modem ... at **any**
     input rate", "17.33389 is equally valid", "because the terminal
     accumulator is a double and the loop only has to steer the strobe" --
     and every test in this file ran at sps = 8.0, so nothing had ever
     exercised a symbol boundary that does not land on the sample grid.
     17.33389 is the header's own example, used deliberately. */
  {
    const double sps_odd = 17.33389;
    const double bn      = 0.01;
    /* Seeded at the bound, not past it: 0.0005 cyc/sample stood here, which
       at this sps is u = 3.5 -- inside the region where acquisition is a coin
       flip, so the irrational-rate claim was riding on the dice. */
    const double foff = dp_test_freq_offset_inside_bw (bn, 4, 1.0) / sps_odd;
    size_t       nsym = (size_t)((double)NSAMP / sps_odd) - 4;
    size_t n = make_mpsk_sps (tx, idx, 4, sps_odd, nsym, foff, 30.0, 77u);
    dp_mpsk_receiver_state_t *rx
        = RX (4, sps_odd, M_OUT, DP_MPSK_RX_PULSE_IANDD, bn, 0.5, 0.0);
    DP_CHECK (rx != NULL);
    if (rx)
      {
        size_t k = dp_mpsk_receiver_steps (rx, tx, n, out, NSYM);
        /* The output count is the integral of the rate, not a rounded sps:
           an implementation that truncated sps to 17 would emit ~2% more
           symbols over this record, which is hundreds. */
        double expect = (double)n / sps_odd;
        DP_CHECK (fabs ((double)k - expect) < 0.02 * expect);
        DP_CHECK (dp_mpsk_receiver_get_sps (rx)
                  == sps_odd); /* stored exactly */
        DP_CHECK (dp_mpsk_receiver_get_lock (rx) > 0.5);
        DP_CHECK (tail_ser (out, k, idx, 4, dp_test_settle_syms (0.01, 0.01))
                  < 0.02);
        dp_mpsk_receiver_destroy (rx);
      }
  }

  /* 1f. The stable FALSE lock at `df = k*F/M`, pinned as behaviour.
     design/mpsk.md §2.1 calls this Mode 1's "one quiet failure" and §3.5
     measures it: F/M is exactly where an M-th power at update rate F aliases
     onto zero, so the loop sits still and reports a HEALTHY statistic on a
     stationary constellation that no self-referenced metric can flag.

     This is a documented defect, not a bug to fix here, so the test pins the
     behaviour rather than asserting it away -- if it ever changes, that is a
     result worth seeing rather than a silent one. The value of pinning it is
     that `lock` alone is proven insufficient: the assertion is that a high
     lock statistic COEXISTS with a completely wrong frequency. */
  {
    /* Strobe tap: F = Rs, so the alias sits at Rs/M = 1/(M*sps) cyc/sample.
       QPSK at sps = 8 -> 0.03125. */
    const double alias = 1.0 / (4.0 * SPS);
    make_mpsk (tx, idx, 4, alias, 40.0, 5u);
    dp_mpsk_receiver_state_t *rx
        = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.5, 0.0);
    DP_CHECK (rx != NULL);
    if (rx)
      {
        (void)dp_mpsk_receiver_steps (rx, tx, NSAMP, out, NSYM);
        double f  = dp_mpsk_receiver_get_norm_freq (rx);
        double lk = dp_mpsk_receiver_get_lock (rx);
        /* It did NOT find the true offset -- it is parked at the alias. */
        DP_CHECK (fabs (f - alias) > 0.5 * alias);
        /* ...while reporting a lock statistic a caller would trust. THIS is
           the finding: the two together are what no self-referenced metric
           can separate. */
        DP_CHECK (lk > 0.5);
        dp_mpsk_receiver_destroy (rx);
      }
  }

  /* 2. Lock + recover under a carrier offset (I&D), every M -> SER 0 */
  {
    int          ms[3] = { 2, 4, 8 };
    const double bn    = 0.005;
    for (int mi = 0; mi < 3; mi++)
      for (int fi = 0; fi < 2; fi++)
        {
          int m = ms[mi];
          /* The offset case is seeded at the bound and the receiver is NOT
             told it -- `init_norm_freq` stays 0 in both cases. It used to be
             `fs[fi]`, i.e. the answer, so the loop started on truth and never
             left its initial state: the "under a carrier offset" half of this
             case measured nothing about the carrier loop at either value.
             The bound carries the `m` because the discriminator is an M-th
             power, so the same cycles/sample literal is a different question
             at each order -- the old 0.001 was u = 3.2 at BPSK and u = 12.8
             at 8PSK, both past the measured collapse. */
          double fs[2]
              = { 0.0, dp_test_freq_offset_inside_bw (bn, m, 1.0) / SPS };
          /* 8PSK hands the carrier over to the decision-directed loop; the
             other orders stay in NDA the whole way. Its decision margin is
             only +-pi/8, so the M-th-power discriminator's own phase jitter
             is the dominant error term -- the same call the BER validation
             (mpsk_receiver_ber.c) and the Python suite both make. */
          dp_mpsk_receiver_state_t *rx
              = RX (m, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, bn, 0.3, 0.0);
          make_mpsk (tx, idx, m, fs[fi], 30.0, 7u + (uint32_t)(mi * 4 + fi));
          size_t k = dp_mpsk_receiver_steps (rx, tx, NSAMP, out, NSYM);
          double ser
              = tail_ser (out, k, idx, m, dp_test_settle_syms (0.01, bn));
          DP_CHECK (ser < 0.01); /* clean recovery       */
          /* The lock EMA's noise-only sd is DP_CARRIER_NDA_LOCK_NORM_SD
             (0.1132) at EVERY m, so a threshold is meaningfully stated in
             sigmas. The shipped default lock_thresh of 0.5 is 4.42 sigma
             (per-look Pfa 5e-6); assert that here rather than the old 0.15,
             which was only 1.3 sigma -- a value a noise-only run reaches
             routinely. */
          DP_CHECK (dp_mpsk_receiver_get_lock (rx) > 0.5);
          dp_mpsk_receiver_destroy (rx);
        }
  }

  /* 3. RRC matched filter locks + recovers (QPSK). A rectangular signal
   * through the RRC matched filter still acquires + recovers (the loop is
   * pulse-robust; the Python suite drives a true RRC-shaped TX). */
  {
    dp_mpsk_receiver_state_t *rx
        = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_RRC, 0.005, 0.5, 0.0);
    DP_CHECK (rx != NULL);
    make_mpsk (tx, idx, 4, 0.0, 30.0, 21u);
    size_t k   = dp_mpsk_receiver_steps (rx, tx, NSAMP, out, NSYM);
    double ser = tail_ser (out, k, idx, 4, dp_test_settle_syms (0.01, 0.005));
    DP_CHECK (ser < 0.02);
    dp_mpsk_receiver_destroy (rx);
  }

  /* 4. The carrier estimate the NDA steer builds is the one the loop keeps.

     Sections 4 and 4b used to live here and both were about the handover:
     `acq_to_track` flipping NDA -> decision-directed and back, and the shared
     loop filter carrying the frequency estimate across each flip. Neither
     claim exists any more (doppler#877) -- there is one discriminator, so
     there is no transition to carry anything across.

     What is left of 4b's question is still worth asking, and is asked here on
     the surviving mechanism: the estimate must be BUILT by the steer and then
     HELD, rather than rebuilt from nothing whenever the lock indicator
     changes its mind. The indicator is stepped on the same statistic the
     steer reads, so a receiver that (wrongly) cleared its filter on a lock
     edge would still reach lock and still demodulate -- it would just pay
     pull-in twice. Nothing in a pass/fail sense distinguishes that, which is
     why the estimate is sampled either side of the lock edge rather than at
     block boundaries. */
  {
    const double bn = 0.01;
    /* Four times the prompt-lock bound (#3224 made it bn/(4m)): the checks
       below are relative to the offset, and at the bound itself the loop's
       own frequency jitter is the offset's size. The corrected loop settles
       from here (u = 1) within 5/bn. */
    const double foff = dp_test_freq_offset_inside_bw (bn, 4, 4.0) / SPS;
    dp_mpsk_receiver_state_t *rx
        = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, bn, 0.65, 0.0);
    make_mpsk (tx, idx, 4, foff, 30.0, 33u);

    const size_t chunk = (size_t)SPS; /* one symbol */
    double       f_pre = 0.0, f_post = 0.0;
    int          declared = 0;
    for (size_t i = 0; i + chunk <= NSAMP; i += chunk)
      {
        int    was    = dp_mpsk_receiver_get_locked (rx);
        double before = dp_mpsk_receiver_get_norm_freq (rx);
        (void)dp_mpsk_receiver_steps (rx, tx + i, chunk, out, NSYM);
        if (!was && dp_mpsk_receiver_get_locked (rx))
          {
            f_pre    = before;
            f_post   = dp_mpsk_receiver_get_norm_freq (rx);
            declared = 1;
            break;
          }
      }
    DP_CHECK (declared); /* vacuous if the indicator never declares */

    /* The estimate is already the offset BEFORE the declaration -- that is
       what the NDA steer is for, and it is why the indicator gates nothing --
       and the declaration does not disturb it. Both halves matter: the first
       says the loop had something worth holding, the second says a lock edge
       did not cost it. */
    DP_CHECK (fabs (f_pre - foff) < 0.25 * foff);
    DP_CHECK (fabs (f_post - f_pre) < 0.05 * foff);

    /* And the same across a DROP. A noise burst collapses the lock EMA
       through the 0.8x drop threshold for 32 straight symbols; the steer runs
       throughout (it is ungated), so the estimate drifts on noise -- bounded,
       and nowhere near the distance back to zero, which is what a cleared
       filter would read. */
    make_mpsk (tx, idx, 4, foff, -10.0, 44u);
    double f_drop_pre = 0.0, f_drop_post = 0.0;
    int    dropped = 0;
    for (size_t i = 0; i + chunk <= NSAMP / 10; i += chunk)
      {
        int    was    = dp_mpsk_receiver_get_locked (rx);
        double before = dp_mpsk_receiver_get_norm_freq (rx);
        (void)dp_mpsk_receiver_steps (rx, tx + i, chunk, out, NSYM);
        if (was && !dp_mpsk_receiver_get_locked (rx))
          {
            f_drop_pre  = before;
            f_drop_post = dp_mpsk_receiver_get_norm_freq (rx);
            dropped     = 1;
            break;
          }
      }
    DP_CHECK (dropped);
    DP_CHECK (fabs (f_drop_post - f_drop_pre) < 0.05 * foff);

    /* It still demodulates the clean record afterwards, from the estimate it
       held rather than from a cold start. */
    dp_mpsk_receiver_set_norm_freq (rx, foff);
    make_mpsk (tx, idx, 4, foff, 30.0, 45u);
    size_t k = dp_mpsk_receiver_steps (rx, tx, NSAMP, out, NSYM);
    DP_CHECK (dp_mpsk_receiver_get_locked (rx) == 1);
    DP_CHECK (tail_ser (out, k, idx, 4, dp_test_settle_syms (0.01, bn))
              < 0.01);

    printf ("    freq_est across the lock edge: fwd %.6f -> %.6f   "
            "rev %.6f -> %.6f\n",
            f_pre, f_post, f_drop_pre, f_drop_post);
    dp_mpsk_receiver_destroy (rx);
  }

  /* sync_locked is the timing loop's own decision (doppler#3350): the
     getter reads the detector on `sync.lock` at every symbol, from 0 on a
     fresh receiver to 1 once timing locks, and back to 0 on reset. The
     carrier's flag declares on a different statistic with different verify
     counts, so the record holds a symbol where the two disagree, and there
     a getter that read the carrier's decision is red. */
  {
    const double bn   = 0.01;
    const double foff = dp_test_freq_offset_inside_bw (bn, 4, 4.0) / SPS;
    dp_mpsk_receiver_state_t *rx
        = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, bn, 0.65, 0.0);
    DP_REQUIRE (rx != NULL);
    make_mpsk (tx, idx, 4, foff, 30.0, 61u);
    DP_CHECK (dp_mpsk_receiver_get_sync_locked (rx) == 0);
    const size_t chunk   = (size_t)SPS; /* one symbol */
    int          seen_up = 0, differs = 0, agrees = 1;
    for (size_t i = 0; i + chunk <= NSAMP; i += chunk)
      {
        (void)dp_mpsk_receiver_steps (rx, tx + i, chunk, out, NSYM);
        const int up = dp_mpsk_receiver_get_sync_locked (rx);
        agrees &= up == rx->l.timing.lock.locked;
        seen_up |= up;
        /* the precondition reads the detectors, not the face */
        differs |= rx->l.timing.lock.locked != rx->l.car_lock.locked;
      }
    DP_CHECK (agrees);
    DP_CHECK (seen_up);
    /* the negative control's precondition: a symbol that tells them apart */
    DP_REQUIRE (differs);
    DP_CHECK (dp_mpsk_receiver_get_sync_locked (rx) == 1);
    dp_mpsk_receiver_reset (rx);
    DP_CHECK (dp_mpsk_receiver_get_sync_locked (rx) == 0);
    dp_mpsk_receiver_destroy (rx);
  }

  (void)_test_ted_choice (tx, idx);
  free (tx);
  free (idx);
  free (out);
  /* serializable state — carrier_nda + symsync + MF children resume.
   * (Moved above the final _fails check: this block used to sit after it,
   * so its own failures could never fail the test.) */
  {
    float _Complex tx[256], out[32];
    for (int i = 0; i < 256; i++)
      tx[i] = (float)(i % 4) - 2.0f + 0.1f * I;
    dp_mpsk_receiver_state_t *a
        = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.5, 0.0);
    dp_mpsk_receiver_state_t *b
        = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.5, 0.0);
    DP_CHECK (a != NULL && b != NULL);
    (void)dp_mpsk_receiver_steps (a, tx, 256, out, 32);
    DP_STATE_ROUNDTRIP_TEST (dp_mpsk_receiver, a, b);
    DP_CHECK (b->l.sym_count == a->l.sym_count);
    /* the timing loop's strobe phase is the child that must resume */
    DP_CHECK (b->l.timing.out_count == a->l.timing.out_count);
    DP_CHECK (b->l.timing.prime_left == a->l.timing.prime_left);
    DP_CHECK (b->l.sym_rot == a->l.sym_rot);
    dp_mpsk_receiver_destroy (a);
    dp_mpsk_receiver_destroy (b);
  }

  /* telemetry attach — the receiver's lock probe + the forwarded carrier
   * (incl. its arm AGC) and symsync probes: nine records per emitted symbol
   * plus the AGC's amortized gain records; detach cascades. */
  {
    float _Complex tx[512], out[80];
    for (int i = 0; i < 512; i++)
      tx[i] = ((i / 8) % 2 ? 1.0f : -1.0f) + 0.0f * I; /* BPSK, sps=8 */
    dp_tlm_t                 *tlm = dp_tlm_create (4096);
    dp_mpsk_receiver_state_t *a
        = RX (2, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.5, 0.0);
    DP_CHECK (tlm != NULL && a != NULL);
    DP_CHECK (dp_mpsk_receiver_set_telemetry (a, tlm, "rx", 1) == DP_OK);
    dp_tlm_every_event (tlm);
    DP_CHECK (dp_tlm_probe_id (tlm, "rx.lock") == a->l.tlm.id_lock);
    DP_CHECK (dp_tlm_probe_id (tlm, "rx.car.e") == a->l.tlm.id_e);
    DP_CHECK (dp_tlm_probe_id (tlm, "rx.car.freq") == a->l.tlm.id_freq);
    DP_CHECK (dp_tlm_probe_id (tlm, "rx.car.locked") == a->l.tlm.id_locked);
    DP_CHECK (dp_tlm_probe_id (tlm, "rx.sync.e") == a->l.timing.tlm.id_e);
    DP_CHECK (dp_tlm_probe_id (tlm, "rx.sync.locked")
              == a->l.timing.tlm.id_locked);
    DP_CHECK (dp_tlm_probe_id (tlm, "rx.sync.mu") == a->l.timing.tlm.id_mu);
    /* The front end's AGC is the third loop, forwarded under "rx.agc". It was
       the only one of the three emitting nothing, which made its settling the
       one thing a caller had to infer -- and by dp_mpsk_rx_agc_bn() it is the
       SLOWEST of the three, so it is what sets the receiver's warmup. */
    int id_agc_gain = dp_tlm_probe_id (tlm, "rx.agc.gain_db");
    int id_agc_lvl  = dp_tlm_probe_id (tlm, "rx.agc.level_db");
    DP_CHECK (id_agc_gain >= 0 && id_agc_lvl >= 0);
    /* 15 with the AGC pair: lock, car(e, freq, nco, locked),
       sync(e, ctrl, rate, lock, locked, mu), agc(gain_db, level_db),
       sym(i, q). `car.nco` is the SUM driving the LO; `car.freq` is the
       integrator alone. Both are published because on a ramp they differ by
       the proportional term, and only the sum is the applied frequency.

       `sym.i`/`sym.q` are the recovered SYMBOL, split because a telemetry
       record carries one float and a complex value cannot be one probe.
       Without them a capture holds every internal and not the output they
       exist to produce -- no constellation, and no error rate recomputable
       from the filed evidence (doppler#846). */
    DP_CHECK (dp_tlm_probe_id (tlm, "rx.car.nco") >= 0);
    DP_CHECK (dp_tlm_probe_id (tlm, "rx.sym.i") >= 0);
    DP_CHECK (dp_tlm_probe_id (tlm, "rx.sym.q") >= 0);
    DP_CHECK (dp_tlm_probe_count (tlm) == 17);

    /* A carrier loop that is off has no frequency to report: 15 probes, the
       two frequencies absent and the phase error and its flag there.
       Sabotage: both registered always -> 15, red. */
    {
      dp_tlm_t                 *t0 = dp_tlm_create (4096);
      dp_mpsk_receiver_state_t *off
          = RX (2, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.0, 0.5, 0.0);
      DP_REQUIRE (t0 != NULL && off != NULL);
      DP_CHECK (dp_mpsk_receiver_set_telemetry (off, t0, "rx", 1) == DP_OK);
      dp_tlm_every_event (t0);
      DP_CHECK (dp_tlm_probe_count (t0) == 15);
      DP_CHECK (dp_tlm_probe_id (t0, "rx.car.freq") < 0);
      DP_CHECK (dp_tlm_probe_id (t0, "rx.car.nco") < 0);
      DP_CHECK (dp_tlm_probe_id (t0, "rx.car.e") >= 0);
      DP_CHECK (dp_tlm_probe_id (t0, "rx.car.locked") >= 0);
      DP_CHECK (dp_mpsk_receiver_steps (off, tx, 512, out, 80) > 0);
      dp_mpsk_receiver_destroy (off);
      dp_tlm_destroy (t0);
    }

    size_t n_sym = dp_mpsk_receiver_steps (a, tx, 512, out, 80);
    DP_CHECK (n_sym > 0);
    dp_tlm_rec_t recs[2048];
    size_t       n_rec = dp_tlm_read (tlm, 2048, recs, 2048);
    /* lock + car(e,freq,nco,locked) + sync(e,ctrl,rate,lock,
     * locked,mu) + sym(i,q): THIRTEEN records per recovered symbol, all
     * flushed at the strobe -- which is also the rule the symbol pair had to
     * respect to be addable at all: every probe here fires once per symbol
     * or less, never per input sample, so the pair lands on the same index
     * as the loop state that produced it. The arm
     * AGC is not attached -- it is an internal normaliser on the
     * discriminator's input, not a receiver diagnostic. The FRONT-END AGC is,
     * and it is deliberately NOT on the symbol grid: it sits pre-terminal in
     * the cascade and emits per gain-update event, so its two probes
     * contribute a count of their own. */
    size_t n_agc = 0;
    for (size_t i = 0; i < n_rec; i++)
      if (recs[i].probe == (uint16_t)id_agc_gain
          || recs[i].probe == (uint16_t)id_agc_lvl)
        n_agc++;
    DP_CHECK (n_agc > 0);          /* the forward actually reaches the AGC */
    DP_CHECK (n_agc % 2 == 0);     /* both probes emit together, always    */
    DP_CHECK (n_agc / 2 != n_sym); /* a cascade grid, not the symbol grid  */
    DP_CHECK (n_rec == 15 * n_sym + n_agc);

    /* `mu` is the timing NCO's phase, so it is a FRACTION: every record must
       land in [0, 1) whatever the loop is doing, and it must actually vary
       (a frozen mu would mean the steering never reached the accumulator). */
    {
      int    n_mu = 0;
      double mn = 2.0, mx = -1.0;
      for (size_t i = 0; i < n_rec; i++)
        if (recs[i].probe == (uint16_t)a->l.timing.tlm.id_mu)
          {
            double v = (double)recs[i].value;
            DP_CHECK (v >= 0.0 && v < 1.0);
            mn = v < mn ? v : mn;
            mx = v > mx ? v : mx;
            n_mu++;
          }
      DP_CHECK (n_mu == (int)n_sym);
      DP_CHECK (mx > mn);
    }

    /* Detach cascades to both embedded loops (and the AGC). */
    DP_CHECK (dp_mpsk_receiver_set_telemetry (a, NULL, "rx", 1) == DP_OK);
    DP_CHECK (a->l.tlm.ctx == NULL && a->l.timing.tlm.ctx == NULL);
    (void)dp_mpsk_receiver_steps (a, tx, 512, out, 80);
    DP_CHECK (dp_tlm_read (tlm, 2048, recs, 2048) == 0);

    /* bits() flushes telemetry too (the guarded in-loop path). */
    DP_CHECK (dp_mpsk_receiver_set_telemetry (a, tlm, "rx2", 1) == DP_OK);
    dp_tlm_every_event (tlm);
    uint8_t bit_out[128];
    size_t  n_bits = dp_mpsk_receiver_bits (a, tx, 512, bit_out, 128);
    DP_CHECK (n_bits > 0);
    DP_CHECK (dp_tlm_read (tlm, 2048, recs, 2048) > 0);

    /* A full probe table fails the attach whole (receiver detached). */
    char pname[DP_TLM_NAME_MAX];
    for (size_t i = 0; dp_tlm_probe_count (tlm) < DP_TLM_MAX_PROBES; i++)
      {
        (void)snprintf (pname, sizeof (pname), "fill%zu", i);
        (void)dp_tlm_probe (tlm, pname, 1);
      }
    dp_mpsk_receiver_state_t *b
        = RX (2, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.5, 0.0);
    DP_CHECK (b != NULL);
    DP_CHECK (dp_mpsk_receiver_set_telemetry (b, tlm, "full", 1)
              == DP_ERR_INVALID);
    DP_CHECK (b->l.tlm.ctx == NULL);

    /* Partial registration failure unwinds: leave ten slots — the
     * timing loop's eight probes fit, the receiver's own seven cannot, and
     * the whole attach fails with everything detached again. */
    dp_tlm_t *tlm2 = dp_tlm_create (256);
    DP_CHECK (tlm2 != NULL);
    for (size_t i = 0;
         dp_tlm_probe_count (tlm2) < (size_t)(DP_TLM_MAX_PROBES - 10); i++)
      {
        (void)snprintf (pname, sizeof (pname), "fill%zu", i);
        (void)dp_tlm_probe (tlm2, pname, 1);
      }
    DP_CHECK (dp_mpsk_receiver_set_telemetry (b, tlm2, "uw", 1)
              == DP_ERR_INVALID);
    DP_CHECK (b->l.tlm.ctx == NULL && b->l.timing.tlm.ctx == NULL);
    dp_tlm_destroy (tlm2);

    /* The unwind one step further out: leave exactly FIFTEEN slots, so both
       loops attach and only the AGC forward cannot. "Fails whole" has to mean
       the loops are rolled back too, or a caller who checked the return value
       would still be quietly emitting fifteen of seventeen probes. */
    dp_tlm_t *tlm3 = dp_tlm_create (256);
    DP_CHECK (tlm3 != NULL);
    for (size_t i = 0;
         dp_tlm_probe_count (tlm3) < (size_t)(DP_TLM_MAX_PROBES - 15); i++)
      {
        (void)snprintf (pname, sizeof (pname), "fill%zu", i);
        (void)dp_tlm_probe (tlm3, pname, 1);
      }
    DP_CHECK (dp_mpsk_receiver_set_telemetry (b, tlm3, "uw2", 1)
              == DP_ERR_INVALID);
    DP_CHECK (b->l.tlm.ctx == NULL && b->l.timing.tlm.ctx == NULL);
    /* And nothing emits: the rollback is real, not just a flag. */
    (void)dp_mpsk_receiver_steps (b, tx, 512, out, 80);
    DP_CHECK (dp_tlm_read (tlm3, 2048, recs, 2048) == 0);
    dp_tlm_destroy (tlm3);

    /* With agc = 0 there is no third loop to attach: fifteen probes, and the
       attach still succeeds -- a caller should not have to know how the
       receiver was constructed to avoid an error. */
    dp_mpsk_receiver_state_t *noagc = dp_mpsk_receiver_create (
        2, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01, 0.707, 0.01, 0.5,
        0.0, 0, DP_MPSK_RX_NUM_PHASES, 0, DP_MPSK_RX_AGC_BW_RATIO);
    dp_tlm_t *tlm4 = dp_tlm_create (4096);
    DP_CHECK (noagc != NULL && tlm4 != NULL);
    if (noagc && tlm4)
      {
        DP_CHECK (dp_mpsk_receiver_set_telemetry (noagc, tlm4, "rx", 1)
                  == DP_OK);
        dp_tlm_every_event (tlm4);
        /* 17 less the AGC pair. */
        DP_CHECK (dp_tlm_probe_count (tlm4) == 15);
        DP_CHECK (dp_tlm_probe_id (tlm4, "rx.agc.gain_db") < 0);
      }
    dp_tlm_destroy (tlm4);
    dp_mpsk_receiver_destroy (noagc);

    dp_mpsk_receiver_destroy (b);
    dp_mpsk_receiver_destroy (a);
    dp_tlm_destroy (tlm);
  }

  /* 9. The one AGC is slower than every loop it feeds, at any configuration.
   *
   * Not a style rule: an AGC divides out the amplitude the discriminators are
   * built around, so one running near a loop's bandwidth corrects excursions
   * that loop is itself producing and the two integrate against each other.
   * The MINIMUM of the two bandwidths is the load-bearing part — a receiver
   * with bn_timing far below bn_carrier is exactly the case a carrier-only
   * ratio gets wrong. */
  {
    const double bns[][2] = {
      { 0.01, 0.01 },  /* the defaults                             */
      { 0.05, 0.001 }, /* timing far slower — the case that bites  */
      /* Sharp: a carrier-only ratio gives 0.01*0.05 = 5e-4, which is FASTER
         than this bn_timing — so the `< both` check below is the thing that
         fires, not merely the exact-value one. */
      { 0.05, 0.0004 },
      { 0.001, 0.05 }, /* carrier far slower                       */
      { 0.02, 0.02 },
    };
    for (size_t i = 0; i < sizeof (bns) / sizeof (bns[0]); i++)
      {
        double                    bn_c = bns[i][0], bn_t = bns[i][1];
        dp_mpsk_receiver_state_t *rx = dp_mpsk_receiver_create (
            4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, bn_c, 0.707, bn_t,
            0.5, 0.0, 0, DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO);
        DP_CHECK (rx != NULL);
        if (!rx)
          continue;
        /* The receiver's ONE AGC, in the front-end cascade; bn is per symbol
           on both sides of the comparison. */
        double bn_agc = rx->fe.c->rc->agc_bn_sym;
        DP_CHECK (bn_agc < bn_c && bn_agc < bn_t);
        /* And it is the ratio, off the slowest — not merely "smaller". */
        double slowest = bn_c < bn_t ? bn_c : bn_t;
        DP_CHECK (fabs (bn_agc - DP_MPSK_RX_AGC_BW_RATIO * slowest)
                  < 1e-15 * slowest + 1e-18);
        dp_mpsk_receiver_destroy (rx);
      }
  }

  /* 9b. A loop that is off is left out of the AGC's bandwidth.
   *
   * The minimum of the two would be 0 with the carrier loop off, and the
   * receiver would then have no AGC at all: the timing loop, still on, reads
   * a level error as a loop-gain error. Both faces, since each builds its
   * own cascade. */
  {
    const double bns[][3] = {
      { 0.0, 0.01, 0.01 },  /* carrier off: timing sets it */
      { 0.02, 0.0, 0.02 },  /* timing off: carrier sets it */
      { 0.02, 0.01, 0.01 }, /* both on: the slower, as ever */
      { 0.0, 0.0, 0.0 },    /* both off: no AGC            */
    };
    for (size_t i = 0; i < sizeof (bns) / sizeof (bns[0]); i++)
      for (int real = 0; real < 2; real++)
        {
          dp_mpsk_receiver_state_t *rx
              = real ? dp_mpsk_receiver_create_real (
                           4, RSPS, RM_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8,
                           bns[i][0], 0.707, bns[i][1], 0.5, RFC, 0,
                           DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO)
                     : dp_mpsk_receiver_create (
                           4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8,
                           bns[i][0], 0.707, bns[i][1], 0.5, 0.0, 0,
                           DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO);
          DP_REQUIRE (rx != NULL);
          const dp_RateConverter_state_t *rc
              = real ? rx->fe.r->rc : rx->fe.c->rc;
          DP_CHECK (rc->agc_bn_sym == DP_MPSK_RX_AGC_BW_RATIO * bns[i][2]);
          DP_CHECK ((rc->agc != NULL) == (bns[i][2] > 0.0));
          dp_mpsk_receiver_destroy (rx);
        }
  }

  /* 9c. With the carrier loop off, everything else still runs: the AGC
   * levels the input, the symbols are recovered, `locked` declares, and the
   * LO stays where it was put. The same record at two levels, 20 dB apart,
   * turned by 45 degrees to the phase an M-th-power loop settles at.
   *
   * Its failing cases are a carrier the caller did NOT remove, where the lock
   * statistic averages to nothing, and QPSK left at 45 degrees, where it
   * reads -1. */
  {
    float _Complex *tx  = malloc (NSAMP * sizeof (*tx));
    float _Complex *out = malloc (NSYM * sizeof (*out));
    int            *idx = malloc (NSYM * sizeof (int));
    DP_REQUIRE (tx && out && idx);
    const double left = 0.01 / SPS; /* a carrier not removed, 1 % of Rs */
    double       gain[2];
    const float _Complex turn = cexpf ((float)(-M_PI / 4.0) * I);
    for (int lvl = 0; lvl < 2; lvl++)
      {
        make_mpsk (tx, idx, 4, 0.0, 30.0, 11u);
        for (size_t i = 0; i < NSAMP; i++)
          tx[i] *= lvl ? 0.1f * turn : turn;
        dp_mpsk_receiver_state_t *rx
            = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.0, 0.5, 0.0);
        DP_REQUIRE (rx != NULL);
        size_t n  = dp_mpsk_receiver_steps (rx, tx, NSAMP, out, NSYM);
        gain[lvl] = dp_mpsk_receiver_get_agc_gain_db (rx);
        DP_CHECK (n > NSYM - 20u);
        DP_CHECK (dp_mpsk_receiver_get_locked (rx) == 1);
        DP_CHECK (dp_mpsk_receiver_get_sync_locked (rx) == 1);
        DP_CHECK (dp_mpsk_receiver_get_norm_freq (rx) == 0.0);
        /* Unit symbols, at either level. */
        double p = 0.0;
        for (size_t k = n - 1000u; k < n; k++)
          p += (double)(crealf (out[k]) * crealf (out[k])
                        + cimagf (out[k]) * cimagf (out[k]));
        DP_CHECK_NEAR (p / 1000.0, 1.0, 0.1);
        DP_CHECK (tail_ser (out, n, idx, 4, 2000u) == 0.0);
        dp_mpsk_receiver_destroy (rx);
      }
    DP_CHECK_NEAR (gain[1] - gain[0], 20.0, 0.1);

    /* A write moves the LO, and it stays there: the same offset on the
       signal is then removed, and one left in the signal is not. */
    make_mpsk (tx, idx, 4, left, 30.0, 11u);
    for (size_t i = 0; i < NSAMP; i++)
      tx[i] *= turn;
    for (int told = 0; told < 2; told++)
      {
        dp_mpsk_receiver_state_t *rx
            = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.0, 0.5, 0.0);
        DP_REQUIRE (rx != NULL);
        if (told)
          dp_mpsk_receiver_set_norm_freq (rx, left);
        const double f0 = dp_mpsk_receiver_get_norm_freq (rx);
        (void)dp_mpsk_receiver_steps (rx, tx, NSAMP, out, NSYM);
        DP_CHECK (dp_mpsk_receiver_get_norm_freq (rx) == f0);
        DP_CHECK (dp_mpsk_receiver_get_locked (rx) == told);
        dp_mpsk_receiver_destroy (rx);
      }
    {
      make_mpsk (tx, idx, 4, 0.0, 30.0, 11u); /* not turned */
      dp_mpsk_receiver_state_t *rx
          = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.0, 0.5, 0.0);
      DP_REQUIRE (rx != NULL);
      (void)dp_mpsk_receiver_steps (rx, tx, NSAMP, out, NSYM);
      DP_CHECK (dp_mpsk_receiver_get_lock (rx) < -0.9);
      dp_mpsk_receiver_destroy (rx);
    }
    free (tx);
    free (out);
    free (idx);
  }

  /* 9d. With the carrier loop off a real input comes out turned, from where
   * the complex face leaves the same symbols, by the phase the carrier gains
   * over the input halfband's delay, counted from the fs/4 its shift takes
   * out: -2 pi D (f - 0.25). D is asked of the halfband. The symbols are
   * known, so nothing is folded.
   *
   * Half the carriers are off the multiples of 0.05, where delays 20 samples
   * apart differ by whole turns and cannot be told apart. The failing cases,
   * on the same records: a delay two samples off, and the complex face's
   * rule, no turn at all. */
  {
    static const struct
    {
      double        sps;
      size_t        m_out;
      dp_tx_pulse_t pulse;
    } at[]                   = { { 16.0, 4, DP_TX_NRZ },
                                 { 9.7, 4, DP_TX_NRZ },
                                 { 24.0, 8, DP_TX_NRZ },
                                 { 16.0, 4, DP_TX_RRC } };
    static const double fs[] = { 0.1, 0.12, 0.13, 0.2, 0.25, 0.27, 0.37, 0.4 };
    enum
    {
      N_SYM = 3000,
      LAGS  = 40
    };
    float          *x     = malloc ((size_t)((N_SYM + 40) * 24) * sizeof (*x));
    float _Complex *out   = malloc ((N_SYM + 40) * sizeof (*out));
    int            *idx   = malloc (N_SYM * sizeof (int));
    int8_t         *bits  = malloc (N_SYM);
    double          worst = 0.0, wrong = 180.0;
    DP_REQUIRE (x && out && idx && bits);
    for (int m = 2; m <= 4; m += 2)
      for (size_t a = 0; a < sizeof at / sizeof *at; a++)
        for (size_t i = 0; i < sizeof fs / sizeof *fs; i++)
          {
            const bool rrc = at[a].pulse == DP_TX_RRC;
            size_t     n   = (size_t)(N_SYM * at[a].sps) - 1u;
            uint32_t   rng = 77u;
            if (rrc && m == 4)
              continue; /* the shared transmitter is BPSK's */
            if (rrc)
              {
                dp_tx_cfg_t c     = dp_tx_defaults ();
                c.sps             = at[a].sps;
                c.fc              = fs[i];
                c.nsym            = N_SYM;
                float _Complex *t = dp_tx_make (&c, bits, &n);
                DP_REQUIRE (t != NULL && n <= (size_t)((N_SYM + 40) * 24));
                for (size_t k = 0; k < n; k++)
                  x[k] = crealf (t[k]);
                for (int k = 0; k < N_SYM; k++)
                  idx[k] = bits[k] < 0;
                free (t);
              }
            else
              {
                for (int k = 0; k < N_SYM; k++)
                  idx[k] = (int)(dp_xs32 (&rng) % (uint32_t)m);
                for (size_t k = 0; k < n; k++)
                  x[k] = (float)cos (
                      2.0 * M_PI
                      * (fs[i] * (double)k
                         + (double)idx[(size_t)((double)k / at[a].sps)] / m));
              }
            dp_mpsk_receiver_state_t *rx
                = RXR (m, at[a].sps, at[a].m_out,
                       rrc ? DP_MPSK_RX_PULSE_RRC : DP_MPSK_RX_PULSE_IANDD,
                       0.0, 0.5, fs[i]);
            DP_REQUIRE (rx != NULL);
            const double delay
                = dp_hbdecim_r2c_get_group_delay (rx->fe.r->r2c);
            const size_t ny
                = dp_mpsk_receiver_steps_real (rx, x, n, out, N_SYM + 40);
            /* The symbols' own phase, at the delay that fits them best. */
            double complex best = 0.0;
            size_t         used = 0;
            for (int lag = -LAGS; lag <= LAGS; lag++)
              {
                double complex c  = 0.0;
                size_t         nc = 0;
                for (size_t k = 1000; k < ny && (int)k + lag < N_SYM;
                     k++, nc++)
                  c += out[k] * cexp (-I * 2.0 * M_PI * idx[(int)k + lag] / m);
                if (cabs (c) > cabs (best))
                  {
                    best = c;
                    used = nc;
                  }
              }
            DP_CHECK (cabs (best) > 0.8 * (double)used);
            /* QPSK is put on its own grid, 45 degrees on. */
            const double grid = m == 4 ? M_PI / 4.0 : 0.0;
            const double off  = 2.0 * M_PI * (fs[i] - 0.25);
            const double miss = carg (best * cexp (-I * (grid - delay * off)))
                                * 180.0 / M_PI;
            DP_CHECK_NEAR (miss, 0.0, 1.0);
            worst = fmax (worst, fabs (miss));
            if (fabs (fs[i] - 0.25) > 0.01)
              {
                wrong = fmin (
                    wrong,
                    fabs (
                        carg (best * cexp (-I * (grid - (delay - 2.0) * off))))
                        * 180.0 / M_PI);
              }
            if (m == 2 && fs[i] == 0.2)
              {
                DP_CHECK (fabs (carg (best)) * 180.0 / M_PI > 30.0);
                DP_CHECK (dp_mpsk_receiver_get_locked (rx) == 0);
              }
            if (fs[i] == 0.25)
              DP_CHECK (dp_mpsk_receiver_get_locked (rx) == 1);
            dp_mpsk_receiver_destroy (rx);
          }
    printf ("  a real input's turn: worst miss %.2f deg; two samples off, at "
            "least %.1f\n",
            worst, wrong);
    /* Two samples are 14.4 degrees at the nearest carrier to 0.25. */
    DP_CHECK (wrong > 10.0);
    free (x);
    free (out);
    free (idx);
    free (bits);
  }

  /* 10. A blob taken while the front-end AGC is still converging resumes
   * with that convergence intact.
   *
   * The AGC's gain integrator and detector EMA only look different from
   * their settled values while the loop is walking, so a split at n/2 --
   * what every other round-trip here does -- would resume a converged loop
   * and prove very little. This one cuts early, and reaches that state
   * through the whole nesting: receiver -> ddc -> RateConverter -> agc. */
  {
    /* Own buffers: tx/idx/out above are already freed by this point. */
    float _Complex *stx  = malloc (NSAMP * sizeof (*stx));
    int            *sidx = malloc (NSYM * sizeof (int));
    make_mpsk (stx, sidx, 4, 0.0, 30.0, 11u);
    float _Complex           *tx = stx; /* keep the body reading naturally */
    dp_mpsk_receiver_state_t *a
        = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.5, 0.0);
    DP_CHECK (a != NULL);
    if (a)
      {
        /* Enough input for the loop to move off unity, nowhere near
         * enough for it to settle. */
        float _Complex y[512];
        size_t n_pre = (size_t)SPS * 200u;
        (void)dp_mpsk_receiver_steps (a, tx, n_pre, y, 512);
        DP_CHECK (a->fe.c->rc->agc != NULL);
        /* Non-vacuous: the gain is genuinely mid-flight at the split. */
        DP_CHECK (dp_mpsk_receiver_get_agc_gain_db (a) != 0.0);

        size_t   nb   = dp_mpsk_receiver_state_bytes (a);
        uint8_t *blob = malloc (nb);
        dp_mpsk_receiver_get_state (a, blob);

        dp_mpsk_receiver_state_t *b
            = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.5, 0.0);
        DP_CHECK (b != NULL && dp_mpsk_receiver_set_state (b, blob) == DP_OK);

        /* Resume both on the same remainder; every symbol must match bit for
         * bit, which it cannot if the in-flight seed mean was lost. */
        float _Complex ya[512], yb[512];
        size_t na
            = dp_mpsk_receiver_steps (a, tx + n_pre, NSAMP - n_pre, ya, 512);
        size_t nc
            = dp_mpsk_receiver_steps (b, tx + n_pre, NSAMP - n_pre, yb, 512);
        DP_CHECK (na == nc && na > 0);
        int same = 1;
        for (size_t i = 0; i < na && i < nc; i++)
          if (memcmp (&ya[i], &yb[i], sizeof ya[i]) != 0)
            same = 0;
        DP_CHECK (same);

        free (blob);
        dp_mpsk_receiver_destroy (b);
        dp_mpsk_receiver_destroy (a);
      }
    free (stx);
    free (sidx);
  }

  /* 10c. A refused loops blob changes nothing (doppler#2104). The loops
   * wrote their own fields before their children could refuse, and so did
   * the timing loop inside them. A blob from an earlier point, with the
   * timing loop's own loop-filter envelope clobbered -- the last part of the
   * FIRST child, so the refusal comes before any child has restored -- is
   * refused by the SAME loops after they have advanced, and they then give
   * the advanced blob back byte for byte. The premise, that the advance
   * moved the loops' own fields, is asserted. */
  {
    float _Complex *stx  = malloc (NSAMP * sizeof (*stx));
    int            *sidx = malloc (NSYM * sizeof (int));
    make_mpsk (stx, sidx, 4, 0.0, 30.0, 11u);
    dp_mpsk_receiver_state_t *a
        = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.5, 0.0);
    DP_CHECK (stx && sidx && a);
    if (stx && sidx && a)
      {
        dp_mpsk_rx_loops_t *l  = &a->l;
        const size_t        cb = dp_mpsk_rx_loops_state_bytes (l);
        const size_t        tb = dp_ratesync_loop_state_bytes (&l->timing);
        const size_t own = cb - tb - dp_loop_filter_state_bytes (&l->car_lf);
        const size_t tlf
            = own + tb - dp_loop_filter_state_bytes (&l->timing.lf);
        unsigned char *old = malloc (cb), *cur = malloc (cb),
                      *now = malloc (cb);
        float _Complex y[512];
        const size_t half = (size_t)SPS * 200u;
        DP_CHECK (old && cur && now);
        if (old && cur && now)
          {
            (void)dp_mpsk_receiver_steps (a, stx, half, y, 512);
            dp_mpsk_rx_loops_get_state (l, old);
            (void)dp_mpsk_receiver_steps (a, stx + half, half, y, 512);
            dp_mpsk_rx_loops_get_state (l, cur);
            DP_CHECK (memcmp (old + sizeof (dp_state_hdr_t),
                              cur + sizeof (dp_state_hdr_t),
                              own - sizeof (dp_state_hdr_t))
                      != 0);

            old[tlf] ^= 0xFFu; /* the timing loop's loop-filter magic */
            DP_CHECK (dp_mpsk_rx_loops_set_state (l, old) == DP_ERR_INVALID);
            dp_mpsk_rx_loops_get_state (l, now);
            DP_CHECK (memcmp (now, cur, cb) == 0);
          }
        free (old);
        free (cur);
        free (now);
      }
    dp_mpsk_receiver_destroy (a);
    free (stx);
    free (sidx);
  }

  /* The carrier centre travels in the blob (doppler#2642): set_norm_freq()
     moves it, so a retuned receiver restored into a fresh one reports the
     same norm_freq and nco_freq and continues bit-identically. Both faces. */
  for (int real = 0; real < 2; real++)
    {
      enum
      {
        L = 3000
      };
      float _Complex *x  = malloc (L * sizeof *x);
      float          *xr = malloc (L * sizeof *xr);
      for (size_t i = 0; i < L; i++)
        {
          double ph = 2.0 * M_PI * (0.013 * (double)i)
                      + M_PI / 2.0 * (double)((i / 8) % 4);
          x[i]      = (float)cos (ph) + I * (float)sin (ph);
          xr[i]     = (float)cos (2.0 * M_PI * 0.2 * (double)i + ph);
        }
      dp_mpsk_receiver_state_t *a, *b;
      if (real)
        {
          a = dp_mpsk_receiver_create_real (
              4, 16.0, 0u, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01, 0.707, 0.01,
              0.0, 0.2, 0, 0u, 1, 0.0);
          b = dp_mpsk_receiver_create_real (
              4, 16.0, 0u, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01, 0.707, 0.01,
              0.0, 0.2, 0, 0u, 1, 0.0);
        }
      else
        {
          a = dp_mpsk_receiver_create (4, 8.0, 0u, DP_MPSK_RX_PULSE_IANDD,
                                       0.35, 8, 0.01, 0.707, 0.01, 0.0, 0.0, 0,
                                       0u, 1, 0.0);
          b = dp_mpsk_receiver_create (4, 8.0, 0u, DP_MPSK_RX_PULSE_IANDD,
                                       0.35, 8, 0.01, 0.707, 0.01, 0.0, 0.0, 0,
                                       0u, 1, 0.0);
        }
      DP_REQUIRE (a != NULL && b != NULL);
      dp_mpsk_receiver_set_norm_freq (a, real ? 0.21 : 0.012);
      float _Complex *ya = malloc (L * sizeof *ya),
                     *yb = malloc (L * sizeof *yb);
      if (real)
        (void)dp_mpsk_receiver_steps_real (a, xr, L / 2, ya, L);
      else
        (void)dp_mpsk_receiver_steps (a, x, L / 2, ya, L);
      size_t   sb   = dp_mpsk_receiver_state_bytes (a);
      uint8_t *blob = malloc (sb);
      dp_mpsk_receiver_get_state (a, blob);
      DP_CHECK (dp_mpsk_receiver_set_state (b, blob) == DP_OK);
      DP_CHECK (dp_mpsk_receiver_get_norm_freq (b)
                == dp_mpsk_receiver_get_norm_freq (a));
      DP_CHECK (dp_mpsk_receiver_get_nco_freq (b)
                == dp_mpsk_receiver_get_nco_freq (a));
      size_t na
          = real ? dp_mpsk_receiver_steps_real (a, xr + L / 2, L / 2, ya, L)
                 : dp_mpsk_receiver_steps (a, x + L / 2, L / 2, ya, L);
      size_t nb
          = real ? dp_mpsk_receiver_steps_real (b, xr + L / 2, L / 2, yb, L)
                 : dp_mpsk_receiver_steps (b, x + L / 2, L / 2, yb, L);
      DP_CHECK (na == nb && na > 0);
      DP_CHECK (memcmp (ya, yb, na * sizeof *ya) == 0);
      free (blob);
      free (ya);
      free (yb);
      free (x);
      free (xr);
      dp_mpsk_receiver_destroy (a);
      dp_mpsk_receiver_destroy (b);
    }

  /* 11. The receiver is LEVEL-INVARIANT with the AGC on, and demonstrably
   * not without it. This is the whole point of the change, so it is asserted
   * on the thing a user cares about (does it acquire) rather than on a gain.
   *
   * Both halves matter. The `agc=1` half is the claim; the `agc=0` half keeps
   * it honest -- if the receiver were level-invariant anyway (say the
   * discriminator's own |z|^M normalisation were carrying it), the first
   * assertion would pass for a reason that has nothing to do with the AGC,
   * and this gate would be measuring nothing. */
  {
    static const double amps[]  = { 0.25, 1.0, 4.0 };
    double              gain[3] = { 0, 0, 0 };
    size_t              nsym[3] = { 0, 0, 0 };
    for (int use_agc = 1; use_agc >= 0; use_agc--)
      {
        for (size_t a = 0; a < 3; a++)
          {
            float _Complex *sx = malloc (NSAMP * sizeof (*sx));
            int            *si = malloc (NSYM * sizeof (int));
            float _Complex *so = malloc (NSYM * sizeof (*so));
            make_mpsk (sx, si, 4, 0.0, 20.0, 3u);
            for (size_t i = 0; i < NSAMP; i++)
              sx[i] *= (float)amps[a];

            dp_mpsk_receiver_state_t *rx = dp_mpsk_receiver_create (
                4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01, 0.707,
                0.01, 0.5, 0.0, 0, DP_MPSK_RX_NUM_PHASES, use_agc,
                DP_MPSK_RX_AGC_BW_RATIO);
            DP_CHECK (rx != NULL);
            if (rx)
              {
                size_t n = dp_mpsk_receiver_steps (rx, sx, NSAMP, so, NSYM);
                DP_CHECK (n > 0);
                if (use_agc)
                  {
                    gain[a] = dp_mpsk_receiver_get_agc_gain_db (rx);
                    nsym[a] = n;
                    /* SER 0 at every level, not merely "it ran". */
                    DP_CHECK (tail_ser (so, n, si, 4, 400) == 0.0);
                  }
                else
                  {
                    /* agc=0 is the bisect handle: no gain, ever. */
                    DP_CHECK (dp_mpsk_receiver_get_agc_gain_db (rx) == 0.0);
                  }
                dp_mpsk_receiver_destroy (rx);
              }
            free (sx);
            free (si);
            free (so);
          }
      }
    /* Same symbol count at every level -- the receiver did the same work. */
    DP_CHECK (nsym[0] == nsym[1] && nsym[1] == nsym[2]);
    /* And the AGC is what made the levels agree: its gain tracked the input
       across the full 24 dB, which is the non-vacuous half. */
    DP_CHECK (gain[0] - gain[1] > 10.0 && gain[1] - gain[2] > 10.0);

    /* Tighter than "it moved": the gain is the exact RECIPROCAL of the
       level. Each 4x step in amplitude must move it by 20*log10(4), and
       measured it does -- 12.0412 dB and 12.0412 dB against the analytic
       12.0412. That is the difference between a TREND and an absolute
       level estimate, and it is what lets a caller read
       get_agc_gain_db() as "the input is this far from the level the
       cascade was built for" rather than only as "something changed".
       Carried back from the validation report's §2.9, where the same law
       holds to under 0.01 dB across a 32x span; the report is evidence
       and this is what keeps it true. */
    const double step_db = 20.0 * log10 (4.0);
    DP_CHECK (fabs ((gain[0] - gain[1]) - step_db) < 0.01);
    DP_CHECK (fabs ((gain[1] - gain[2]) - step_db) < 0.01);
  }

  /* Sections 12 and 13 own their buffers: the file's shared tx/idx/out are
     freed after section 4, and reaching past that free is a use-after-free
     that segfaults rather than failing an assert. */
  {
    float _Complex *ftx = malloc (NSAMP * sizeof (*ftx));
    int            *fid = malloc (NSYM * sizeof (int));

    /* 12. The verify counts are TIME hysteresis, and the defaults are the
       header's. gh-814: "both directions are verify-counted (8 symbols up /
       32 down)" was documented and tested nowhere, and carrier_nda's own
       certification found the analogous count mattered a great deal (its
       n_up = 8 false-declared 18/60 at one geometry), so an unmeasured count
       here is not a safe assumption.

       This used to drive the counts through `configure_lock` on the
       handover's detector and compare declare instants between two settings.
       Both are gone (doppler#877), so the same claim is checked on the
       detector that survives -- the carrier lock indicator -- and against the
       header's CONSTANT rather than against a second configuration:
       `DP_MPSK_RX_LOCK_N_UP` consecutive above-threshold symbols are required,
       so the declaration must land at least that many symbols after the EMA
       first crosses. A count wired to nothing declares on the first crossing
       and fails by N_UP - 1 symbols.

       Stepped one SYMBOL at a time, because the counter counts symbols: the
       EMA is sampled at the same cadence the detector sees it, so "the first
       crossing" means the same thing to the test and to the code. */
    {
      const double bn = 0.01;
      make_mpsk (ftx, fid, 4, dp_test_freq_offset_inside_bw (bn, 4, 1.0) / SPS,
                 30.0, 72u);
      dp_mpsk_receiver_state_t *rx
          = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, bn, 0.65, 0.0);
      DP_CHECK (rx != NULL);
      const double thr = dp_mpsk_receiver_get_lock_thresh (rx);
      float _Complex y;
      int64_t first_cross = -1, declared = -1;
      int64_t sym = 0;
      for (size_t i = 0; i < NSAMP && declared < 0; i++)
        {
          if (!dp_mpsk_receiver_step_ted (rx, ftx[i], &y,
                                          DP_RATESYNC_TED_GARDNER))
            continue;
          sym++;
          /* A crossing only starts a run if the run is unbroken; reset the
             mark whenever the statistic falls back under. */
          if (dp_mpsk_receiver_get_lock (rx) > thr)
            {
              if (first_cross < 0)
                first_cross = sym;
            }
          else
            first_cross = -1;
          if (dp_mpsk_receiver_get_locked (rx))
            declared = sym;
        }
      DP_CHECK (first_cross > 0); /* the statistic did cross */
      DP_CHECK (declared > 0);    /* and the detector did declare */
      /* The whole claim, as one inequality: the declaration is N_UP symbols
         of unbroken evidence after the run began, never the first sample of
         it. */
      DP_CHECK (declared - first_cross >= (int64_t)DP_MPSK_RX_LOCK_N_UP - 1);
      printf ("    carrier lock: EMA crossed at symbol %lld, declared at "
              "%lld (n_up = %u)\n",
              (long long)first_cross, (long long)declared,
              (unsigned)DP_MPSK_RX_LOCK_N_UP);
      dp_mpsk_receiver_destroy (rx);
    }

    /* 13. `bn_carrier` is normalised to the SYMBOL rate, not the input rate.
       gh-814, and the @warning's own headline: "bn_carrier also changed units:
       it is now normalised to the symbol rate, like bn_timing, rather than to
       the input sample rate -- at the old default sps = 8 the same number is
       now an 8x wider loop." Nothing measured it, so a regression to
       input-rate normalisation would look correct at sps = 8 -- the rate
       every other test in this file uses -- and be wrong everywhere else.

       Measured as SETTLING TIME IN SYMBOLS at one `bn` across a 4x span of
       `sps`, with the carrier offset held constant in SYMBOL-RATE units so
       the loop is asked the same question each time. If `bn` means cycles per
       symbol, the answer does not depend on `sps`; if it means cycles per
       input sample, settling in symbols scales WITH `sps` -- 4x across this
       span, which is what makes the invariance the discriminator rather than
       a coincidence.

       Read off get_norm_freq rather than the lock detector: the statistic has
       its own EMA and verify counts, so it measures the DETECTOR's settling
       as much as the loop's, and it was too noisy across this axis to carry
       the claim (955 symbols at sps = 4 against 51 at 16, in an earlier
       attempt through `lock_time`). */
    {
      const double BN = 0.01;
      /* The offset is held constant in cycles per SYMBOL across the sweep --
         which is what the helper gives, since `bn/(m*sps)` cycles per SAMPLE
         IS `bn/m` per symbol at every rate. It used to be a literal 0.004
         cyc/sym, i.e. u = 1.6 once the M-th power is counted. */
      double settle_sym[3];
      size_t ns = 0;
      for (double sps = 8.0; sps <= 32.0; sps *= 2.0, ns++)
        {
          float _Complex *vtx = malloc (NSAMP * sizeof (*vtx));
          int            *vid = malloc (NSYM * sizeof (int));
          double foff = dp_test_freq_offset_inside_bw (BN, 4, 1.0) / sps;
          size_t nsym = (size_t)((double)NSAMP / sps) - 4;
          size_t n = make_mpsk_sps (vtx, vid, 4, sps, nsym, foff, 30.0, 81u);
          dp_mpsk_receiver_state_t *rx
              = RX (4, sps, M_OUT, DP_MPSK_RX_PULSE_IANDD, BN, 0.5, 0.0);
          DP_CHECK (rx != NULL);
          float _Complex y;
          size_t at = 0;
          for (size_t i = 0; i < n; i++)
            {
              (void)dp_mpsk_receiver_step_ted (rx, vtx[i], &y,
                                               DP_RATESYNC_TED_GARDNER);
              if (fabs (dp_mpsk_receiver_get_norm_freq (rx) - foff)
                  < 0.1 * fabs (foff))
                {
                  at = i + 1;
                  break;
                }
            }
          DP_CHECK (at > 0); /* it settled at all, at every rate */
          settle_sym[ns] = (double)at / sps;
          dp_mpsk_receiver_destroy (rx);
          free (vtx);
          free (vid);
        }
      /* One bn, three rates, one answer in symbols. The bound is generous
         against the 4x an input-rate `bn` would produce: anything under 2x
         cannot be that mistake, and the measured spread is far tighter. */
      double lo = settle_sym[0], hi = settle_sym[0];
      for (size_t i = 1; i < 3; i++)
        {
          lo = (settle_sym[i] < lo) ? settle_sym[i] : lo;
          hi = (settle_sym[i] > hi) ? settle_sym[i] : hi;
        }
      DP_CHECK (lo > 0.0 && hi / lo < 2.0);
      /* And it is a real settling time rather than the first sample: at
         bn = 0.01 a second-order loop needs O(1/bn) symbols, so a test that
         passed at ~1 symbol would be measuring nothing. */
      DP_CHECK (lo > 10.0);
    }

    /* 14. Never pair `m_out = 2` with DP_MPSK_RX_PULSE_IANDD. gh-814.
       The header says "never", explains why -- "the filter degenerates to a
       two-tap sum, the eye barely opens and acquisition itself fails about
       half the time" -- and construction permits it anyway, so the failure
       was a caller's to discover.

       Pinned as the DEGENERACY rather than as the acquisition failure. "Fails
       about half the time" is a statement about a distribution over seeds,
       which a unit test cannot assert without becoming a Monte Carlo; the
       mechanism behind it is a filter that cannot open the eye, and that is
       deterministic and cheap. Measured at 20 dB Es/N0, BPSK, where nothing
       else is marginal.

       The `lock` reading is asserted too, and in the direction that surprises:
       it stays healthy while the eye collapses. That is the third instance in
       this file of the receiver's lock statistic moving last, and it is why
       the header's "never" cannot be left to a caller noticing at runtime. */
    {
      float _Complex *dtx = malloc (NSAMP * sizeof (*dtx));
      int            *did = malloc (NSYM * sizeof (int));
      /* Its own output buffer: the shared `out` is freed after section 4. */
      float _Complex *dou = malloc (NSYM * sizeof (*dou));
      double          excess[2];
      double          lk[2];
      const size_t    mo[2] = { M_OUT * 2, 2 }; /* 8 (derived-equivalent), 2 */
      for (int c = 0; c < 2; c++)
        {
          size_t n
              = make_mpsk_sps (dtx, did, 2, SPS, NSYM - 4, 0.0, 20.0, 91u);
          dp_mpsk_receiver_state_t *rx
              = RX (2, SPS, mo[c], DP_MPSK_RX_PULSE_IANDD, 0.01, 0.5, 0.0);
          DP_CHECK (rx != NULL);
          size_t k = dp_mpsk_receiver_steps (rx, dtx, n, dou, NSYM);
          DP_CHECK (k > 0);
          size_t settle = dp_test_settle_syms (0.01, 0.01);
          excess[c]     = dp_test_evm_db_hard_range (dou, settle, k, 2) + 20.0;
          lk[c]         = dp_mpsk_receiver_get_lock (rx);
          dp_mpsk_receiver_destroy (rx);
        }
      /* m_out = 8 sits close to the matched-filter bound; m_out = 2 is many dB
         off it. The gap is the two-tap sum, and it is not subtle. */
      DP_CHECK (excess[0] < 2.0);
      DP_CHECK (excess[1] > excess[0] + 5.0);
      /* And the lock statistic does NOT report the collapse: it stays above
         the shipped declare threshold at BOTH geometries, so a caller who
         pairs 2 with I&D and watches `lock` sees nothing wrong. */
      DP_CHECK (lk[0] > 0.5 && lk[1] > 0.5);
      free (dtx);
      free (did);
      free (dou);
    }
    free (ftx);
    free (fid);
  }

  /* ================================================================== *
   * The REAL face — dp_mpsk_receiver_create_real()
   *
   * Sections 15-22 exercise the same object through its other constructor.
   * They were `test_mpsk_receiver_r_core.c` until the two receivers became
   * one (docs/design/mpsk.md §12); folding them in is not tidying. The
   * shared header mpsk_rx_loops.h had NO test file of its own, so every
   * claim it makes was pinned only where one of the two receivers' tests
   * happened to reach it -- and the two did not overlap. `set_telemetry` was
   * asserted seven times on the complex side and zero on the real one; "the
   * LO runs at half the input rate" was asserted by NEITHER, which is where
   * the gh-765 `freq_scale` defect lived. Section 22 is that missing claim.
   *
   * **Everything is measured at the design centre `fc = 0.25` unless the
   * section is specifically about placement.** The R2C halfband bakes in a
   * +fs/4 shift, so fs/4 is where the front end is symmetric and its image
   * rejection is best (past -100 dB across roughly 0.06..0.44, but only -7 dB
   * at 0.01). Measuring off-centre and blaming the receiver is a mistake this
   * project has already made and retracted -- section 19 pins the real
   * behaviour so it is not repeated.
   * ================================================================== */
  {
    /* 15. Lifecycle / validation / getters / reset reproducibility. */
    float          *rtx = malloc (RNSAMP * sizeof (*rtx));
    int            *rid = malloc (NSYM * sizeof (int));
    float _Complex *rou = malloc (NSYM * sizeof (*rou));
    DP_CHECK (rtx && rid && rou);
    if (rtx && rid && rou)
      {
        {
          dp_mpsk_receiver_state_t *rx
              = RXR (4, RSPS, RM_OUT, 0, 0.005, 0.5, RFC);
          DP_CHECK (rx != NULL);
          if (rx)
            {
              DP_CHECK (dp_mpsk_receiver_get_m (rx) == 4);
              DP_CHECK (fabs (dp_mpsk_receiver_get_sps (rx) - RSPS) < 1e-12);
              DP_CHECK (dp_mpsk_receiver_get_m_out (rx) == RM_OUT);

              DP_CHECK (dp_mpsk_receiver_get_clipped (rx) == 0);
              dp_mpsk_receiver_destroy (rx);
            }

          /* An invalid order is rejected, not silently accepted. */
          dp_mpsk_receiver_state_t *bad
              = RXR (3, RSPS, RM_OUT, 0, 0.005, 0.5, RFC);
          DP_CHECK (bad == NULL);
          dp_mpsk_receiver_destroy (bad);

          /* lock_time is the acquisition time as a NUMBER, and it has to
             agree with the flag it dates. Cold it is -1; after a record the
             receiver locks on it is a symbol index inside that record; and
             reset() puts it back to -1, because a reset receiver has not
             locked. Checking it against `locked` is the point -- a lock_time
             that disagreed with the detector reporting it would be a second,
             competing answer. */
          make_mpsk_real (rtx, rid, 4, RSPS, NSYM, RFC, 30.0, 11u,
                          phi0_for (4));
          dp_mpsk_receiver_state_t *lt
              = RXR (4, RSPS, RM_OUT, 0, 0.005, 0.5, RFC);
          if (lt)
            {
              DP_CHECK (dp_mpsk_receiver_get_lock_time (lt) == -1);
              DP_CHECK (dp_mpsk_receiver_get_locked (lt) == 0);
              size_t n
                  = dp_mpsk_receiver_steps_real (lt, rtx, RNSAMP, rou, NSYM);
              int64_t at = dp_mpsk_receiver_get_lock_time (lt);
              DP_CHECK (dp_mpsk_receiver_get_locked (lt) == 1);
              DP_CHECK (at >= 0);
              DP_CHECK ((size_t)at < n);
              dp_mpsk_receiver_reset (lt);
              DP_CHECK (dp_mpsk_receiver_get_lock_time (lt) == -1);
              /* And it is the FIRST declaration, not the latest. Re-running
                 the record and comparing is NOT enough -- a stamp rewritten
                 on every locked symbol is equally reproducible, it just lands
                 at the END of the record. What separates them is WHERE it
                 lands: acquisition finishes early, so a first-declaration
                 stamp sits in the opening part of the record and a restamped
                 one sits at the last symbol. (Verified by sabotage: dropping
                 the `lock_time < 0` guard leaves every other assertion here
                 passing.) */
              DP_CHECK ((size_t)at < n / 2);
              (void)dp_mpsk_receiver_steps_real (lt, rtx, RNSAMP, rou, NSYM);
              DP_CHECK (dp_mpsk_receiver_get_lock_time (lt) == at);
              dp_mpsk_receiver_destroy (lt);
            }
        }

        {
          /* reset() returns the receiver to a cold start: the same input
             twice across a reset must give byte-identical symbols. */
          make_mpsk_real (rtx, rid, 4, RSPS, NSYM, RFC, 30.0, 11u,
                          phi0_for (4));
          dp_mpsk_receiver_state_t *a
              = RXR (4, RSPS, RM_OUT, 0, 0.005, 0.5, RFC);
          if (a)
            {
              size_t k1
                  = dp_mpsk_receiver_steps_real (a, rtx, RNSAMP, rou, NSYM);
              double f1            = dp_mpsk_receiver_get_norm_freq (a);
              float _Complex first = rou[k1 / 2];
              dp_mpsk_receiver_reset (a);
              size_t k2
                  = dp_mpsk_receiver_steps_real (a, rtx, RNSAMP, rou, NSYM);
              DP_CHECK (k1 == k2);
              DP_CHECK (rou[k2 / 2] == first);
              DP_CHECK (dp_mpsk_receiver_get_norm_freq (a) == f1);
              dp_mpsk_receiver_destroy (a);
            }
        }

        /* 16. Locks + recovers from a real IF at the design centre, every M.
         */
        {
          int ms[3] = { 2, 4, 8 };
          for (int mi = 0; mi < 3; mi++)
            {
              int m = ms[mi];
              /* Seeded ON the centre, the loop tracking the residual around
                 it. 8PSK hands over to the decision-directed loop for the
                 same reason the complex face does: its decision margin is
                 only +-pi/8, so the M-th-power discriminator's own jitter
                 dominates. */
              dp_mpsk_receiver_state_t *rx
                  = RXR (m, RSPS, RM_OUT, 0, 0.005, 0.3, RFC);
              DP_CHECK (rx != NULL);
              if (!rx)
                continue;
              make_mpsk_real (rtx, rid, m, RSPS, NSYM, RFC, 30.0,
                              7u + (uint32_t)mi, phi0_for (m));
              size_t k
                  = dp_mpsk_receiver_steps_real (rx, rtx, RNSAMP, rou, NSYM);
              size_t settle = dp_test_settle_syms (0.01, 0.005);
              double ser    = tail_ser (rou, k, rid, m, settle);
              DP_CHECK (ser < 0.01);
              /* The lock EMA's noise-only sd is DP_CARRIER_NDA_LOCK_NORM_SD
                 (0.1132) at every m, so state the threshold in sigmas: 0.5 is
                 4.42 sigma, i.e. the shipped default's per-look Pfa of 5e-6.
               */
              DP_CHECK (dp_mpsk_receiver_get_lock (rx) > 0.5);
              /* Truth-free corroboration -- a BER alone can false-pass
                 through its own lag/rotation search (see dp_sym_test.h).

                 TWO assertions, because one of them used to be vacuous. This
                 read `evm < -12.0` for every M until 2026-07-27, and the 8PSK
                 scatter floor is **-12.9 dB**
                 (dp_test_evm_scatter_floor_db) -- so a constellation with no
                 carrier recovery whatsoever satisfied it, and the check had
                 no discriminating power at M = 8 at all.

                   - the absolute gate is the quality bar (measured -18.1 /
                     -17.7 / -18.2 dB at M = 2 / 4 / 8, so ~2 dB of margin);
                   - the floor-relative gate is what makes the absolute one
                     provably non-vacuous, and it is the one that fires first
                     if another M is ever added -- at M = 16 the floor rises
                     to -19.0 dB and a fixed -16.0 would silently go vacuous
                     again.

                 Note how little room there is at M = 8: 5.3 dB between a
                 healthy receiver and pure noise. The self-referenced EVM
                 cannot carry this verdict alone at high M, which is why
                 `ser < 0.01` above is the primary check and this is
                 corroboration. */
              if (k > settle)
                {
                  double evm
                      = dp_test_evm_db_hard_m (rou + settle, k - settle, m);
                  double flr = dp_test_evm_scatter_floor_db (m);
                  printf ("  real M=%d: evm=%6.1f dB (scatter floor %5.1f, "
                          "margin %4.1f dB)\n",
                          m, evm, flr, flr - evm);
                  DP_CHECK (evm < -16.0);
                  DP_CHECK (evm < flr - 3.0);
                }
              DP_CHECK (dp_mpsk_receiver_get_clipped (rx) == 0);
              dp_mpsk_receiver_destroy (rx);
            }
        }

        /* 17. `sps > 2 * m_out` is enforced on the real face.
         *
         * The cascade behind the R2C halfband runs at twice the overall rate,
         * so the terminal stage needs rate = m_out/sps < 0.5. This is the one
         * constraint the real path has that the complex path does not (which
         * needs only sps >= m_out), and a documented-but-unenforced
         * constraint is how a caller gets a silently wrong receiver instead
         * of an error. */
        {
          /* sps == 2 * m_out exactly: rejected (strictly greater required). */
          dp_mpsk_receiver_state_t *eq = RXR (4, 8.0, 4, 0, 0.005, 0.5, 0.0);
          DP_CHECK (eq == NULL);
          dp_mpsk_receiver_destroy (eq);

          /* Below it: rejected. */
          dp_mpsk_receiver_state_t *lo = RXR (4, 6.0, 4, 0, 0.005, 0.5, 0.0);
          DP_CHECK (lo == NULL);
          dp_mpsk_receiver_destroy (lo);

          /* Just above it: accepted. */
          dp_mpsk_receiver_state_t *ok = RXR (4, 8.5, 4, 0, 0.005, 0.5, 0.0);
          DP_CHECK (ok != NULL);
          dp_mpsk_receiver_destroy (ok);

          /* And the SAME geometry the complex face accepts: `sps == m_out`
             is legal there and refused here. Asserting both halves is what
             makes this a difference between the faces rather than a bound
             that happens to be true of both. */
          dp_mpsk_receiver_state_t *cx = RX (4, 8.0, 8, 0, 0.005, 0.5, 0.0);
          DP_CHECK (cx != NULL);
          dp_mpsk_receiver_destroy (cx);
          DP_CHECK (RXR (4, 8.0, 8, 0, 0.005, 0.5, 0.0) == NULL);
        }

        /* 18. The real face acquires an offset and declares lock on it,
         * exactly as the complex face does.
         *
         * This asserted the handover flag on the real face until
         * doppler#877; with one discriminator the observable is the lock
         * INDICATOR, and the pairing with the complex face is the point --
         * one core, so the two faces answer the same question the same way.
         */
        {
          /* lock_thresh 0.65 is 5.74 sigma -- deliberately above the 0.5
             default so the declare is unambiguous, and matching the complex
             face's case so the two measure the same operating point. */
          const double              RBN = 0.01;
          dp_mpsk_receiver_state_t *rx
              = RXR (4, RSPS, RM_OUT, 0, RBN, 0.65, RFC);
          DP_CHECK (rx != NULL);
          if (rx)
            {
              /* RFC + the bound, not RFC + 0.0005: at RSPS = 16 that literal
                 was u = 3.2, so this case was seeded past the point where
                 acquisition is repeatable. */
              make_mpsk_real (
                  rtx, rid, 4, RSPS, NSYM,
                  RFC + dp_test_freq_offset_inside_bw (RBN, 4, 1.0) / RSPS,
                  30.0, 33u, phi0_for (4));
              size_t k
                  = dp_mpsk_receiver_steps_real (rx, rtx, RNSAMP, rou, NSYM);
              DP_CHECK (dp_mpsk_receiver_get_locked (rx) == 1);
              DP_CHECK (dp_mpsk_receiver_get_lock (rx) > 0.65);
              DP_CHECK (dp_mpsk_receiver_get_lock_time (rx) >= 0);
              double ser = tail_ser (rou, k, rid, 4,
                                     dp_test_settle_syms (0.01, 0.01));
              DP_CHECK (ser < 0.01);
              dp_mpsk_receiver_destroy (rx);
            }
        }

        /* 19. The usable band constrains the OCCUPIED band, not the centre.
         *
         * The R2C halfband's image rejection collapses at the band edges, and
         * a rectangular pulse spans fc +- 1/sps to its first null. So a
         * centre that looks comfortably inside the band can still have its
         * skirt reach an edge, where the folded image lands on the wanted
         * signal. THIS is what a "receiver bug at low oversampling" actually
         * is; pinning both halves is what stops it being misdiagnosed
         * again. */
        {
          /* sps = 10 -> the pulse is +-0.1 wide, so an IF at 0.10 puts its
             lower skirt on DC, where rejection is only about -7 dB. */
          const double sps_edge   = 10.0;
          size_t       nsamp_edge = (size_t)(NSYM * (size_t)sps_edge);
          size_t       settle     = dp_test_settle_syms (0.01, 0.005);

          dp_mpsk_receiver_state_t *edge
              = RXR (4, sps_edge, RM_OUT, 0, 0.005, 0.5, 0.10);
          dp_mpsk_receiver_state_t *ctr
              = RXR (4, sps_edge, RM_OUT, 0, 0.005, 0.5, RFC);
          DP_CHECK (edge != NULL && ctr != NULL);
          if (edge && ctr)
            {
              /* Effectively noiseless (50 dB), because this section isolates
                 PLACEMENT: at 30 dB the AWGN swamps the very effect being
                 measured and both cases read the same -10 dB. Enough noise
                 remains to break the measure-zero unstable equilibrium an
                 M-th-power loop would sit at on a perfectly clean,
                 zero-offset input. The Python twin
                 (test_usable_band_is_the_input_constraint) is fully noiseless
                 for the same reason. */
              /* phi0 = 0, NOT the pi/4 QPSK convention, and the choice is
                 load-bearing. The leaked image is the signal's CONJUGATE, so
                 how much it hurts depends on whether each symbol's conjugate
                 is itself or a different symbol. Unrotated QPSK {0, pi/2, pi,
                 3pi/2} pairs two symbols with themselves and the image adds
                 coherently; the pi/4-rotated set maps every symbol onto a
                 DIFFERENT one and the damage largely averages out. Measured
                 at this geometry: -4.4 dB EVM unrotated vs -20.1 dB rotated
                 -- a 16 dB difference from the constellation phase alone.
                 Unrotated is both the worst case and what the Python twin
                 uses, so the two pin the same thing. */
              make_mpsk_real (rtx, rid, 4, sps_edge, NSYM, 0.10, 50.0, 51u,
                              0.0);
              size_t ke = dp_mpsk_receiver_steps_real (edge, rtx, nsamp_edge,
                                                       rou, NSYM);
              double evm_edge
                  = (ke > settle)
                        ? dp_test_evm_db_hard_m (rou + settle, ke - settle, 4)
                        : 0.0;

              make_mpsk_real (rtx, rid, 4, sps_edge, NSYM, RFC, 50.0, 51u,
                              0.0);
              size_t kc = dp_mpsk_receiver_steps_real (ctr, rtx, nsamp_edge,
                                                       rou, NSYM);
              double evm_ctr
                  = (kc > settle)
                        ? dp_test_evm_db_hard_m (rou + settle, kc - settle, 4)
                        : 0.0;

              /* The SAME geometry -- only the placement differs. The centre
                 must be clean and the edge visibly degraded.

                 The MAGNITUDE here is deliberately weak (2 dB), and the
                 reason is NOT the receiver. The leaked image is the signal's
                 own conjugate, so the resulting ISI is a deterministic
                 function of the symbol SEQUENCE, and the penalty varies
                 enormously with it. Measured over 8 seeds at this exact
                 geometry, noiseless, identical receiver:

                     symbol source              min   median    max
                     pn_core MLS, length 64     2.7     11.9   18.5   dB
                     numpy PCG64              -11.1      2.8   18.6   dB
                     this file's xorshift32      --       2.9     --   dB

                 So NO symbol source reliably excites it, and a test asserting
                 a large penalty on one sequence is asserting a property of
                 that sequence. An earlier version of this comment claimed the
                 xorshift source under-excited the impairment by 15 dB
                 relative to PCG64; that compared ONE seed against ONE seed
                 and the PCG64 draw happened to be favourable -- on medians
                 PCG64 is the worse source. Corrected.

                 Likely mechanism, if this is ever tightened: an m-sequence is
                 white to SECOND order but its higher-order joint statistics
                 are constrained by the linear recurrence, and this impairment
                 depends on symbol PAIRS -- so second-order whiteness is not
                 the property that matters, which is why "uniform,
                 decorrelated at lag 1" says nothing here.

                 This section therefore pins the always-true form: the centre
                 is clean, the edge is worse. **The Python twin
                 (test_usable_band_is_the_input_constraint) asserts 10 dB on a
                 single seed and is fragile for exactly this reason** -- it
                 should average over seeds. If the edge ever matches the
                 centre, the halfband's edge behaviour changed and the
                 documented input constraint needs re-measuring, not
                 deleting. */
              DP_CHECK (evm_ctr < -15.0);
              DP_CHECK (evm_edge > evm_ctr + 2.0);
              printf ("  real usable band: EVM %.1f dB at fc=0.10 vs "
                      "%.1f dB at fs/4\n",
                      evm_edge, evm_ctr);
              dp_mpsk_receiver_destroy (edge);
              dp_mpsk_receiver_destroy (ctr);
            }
        }

        /* 20. Serialized state resumes bit-for-bit; a bad envelope rejects;
         * and a blob from the OTHER face is refused by name.
         *
         * The cross-face reject is what one object buys and one type could
         * not: the two faces now share `dp_mpsk_receiver_set_state`, so the
         * only thing standing between a DDC blob and a DDCR's cascade is the
         * envelope magic being keyed on the face. Reinterpreting one as the
         * other would restore a plausible-looking receiver with the wrong
         * front-end memory -- the exact failure dp_state.h's validate exists
         * to make impossible. */
        {
          make_mpsk_real (rtx, rid, 4, RSPS, NSYM, RFC, 30.0, 71u,
                          phi0_for (4));
          size_t half = RNSAMP / 2;

          dp_mpsk_receiver_state_t *ref
              = RXR (4, RSPS, RM_OUT, 0, 0.005, 0.5, RFC);
          dp_mpsk_receiver_state_t *src
              = RXR (4, RSPS, RM_OUT, 0, 0.005, 0.5, RFC);
          dp_mpsk_receiver_state_t *dst
              = RXR (4, RSPS, RM_OUT, 0, 0.005, 0.5, RFC);
          DP_CHECK (ref && src && dst);
          if (ref && src && dst)
            {
              float _Complex *ref_out = malloc (NSYM * sizeof (*ref_out));
              if (ref_out)
                {
                  /* Reference: both halves through one instance. */
                  (void)dp_mpsk_receiver_steps_real (ref, rtx, half, ref_out,
                                                     NSYM);
                  size_t rn = dp_mpsk_receiver_steps_real (
                      ref, rtx + half, RNSAMP - half, ref_out, NSYM);

                  /* Split: first half through `src`, hand its state to `dst`,
                     finish there. The second halves must be identical. */
                  (void)dp_mpsk_receiver_steps_real (src, rtx, half, rou,
                                                     NSYM);
                  size_t nb   = dp_mpsk_receiver_state_bytes (src);
                  void  *blob = malloc (nb);
                  DP_CHECK (nb > 0 && blob != NULL);
                  if (blob)
                    {
                      dp_mpsk_receiver_get_state (src, blob);
                      DP_CHECK (dp_mpsk_receiver_set_state (dst, blob)
                                == DP_OK);
                      size_t dn = dp_mpsk_receiver_steps_real (
                          dst, rtx + half, RNSAMP - half, rou, NSYM);
                      DP_CHECK (dn == rn);
                      int same = (dn == rn);
                      for (size_t i = 0; same && i < dn; i++)
                        if (rou[i] != ref_out[i])
                          same = 0;
                      DP_CHECK (same); /* bit-for-bit resume */

                      /* A COMPLEX receiver must refuse this real blob, and
                         the refusal must be the envelope's -- not a size
                         accident. Built at the same sps/m_out so the two
                         disagree about the face and nothing else. */
                      dp_mpsk_receiver_state_t *cx
                          = RX (4, RSPS, RM_OUT, 0, 0.005, 0.5, RFC);
                      DP_CHECK (cx != NULL);
                      if (cx)
                        {
                          DP_CHECK (dp_mpsk_receiver_set_state (cx, blob)
                                    == DP_ERR_INVALID);
                          /* And the other direction, so neither face is
                             merely lucky about its blob size. */
                          size_t cnb = dp_mpsk_receiver_state_bytes (cx);
                          void  *cbl = malloc (cnb);
                          if (cbl)
                            {
                              dp_mpsk_receiver_get_state (cx, cbl);
                              DP_CHECK (dp_mpsk_receiver_set_state (dst, cbl)
                                        == DP_ERR_INVALID);
                              free (cbl);
                            }
                          dp_mpsk_receiver_destroy (cx);
                        }

                      /* A clobbered envelope must be REJECTED, never
                         reinterpreted. */
                      ((unsigned char *)blob)[0] ^= 0xFFu;
                      DP_CHECK (dp_mpsk_receiver_set_state (dst, blob)
                                == DP_ERR_INVALID);
                      free (blob);
                    }
                  free (ref_out);
                }
              dp_mpsk_receiver_destroy (ref);
              dp_mpsk_receiver_destroy (src);
              dp_mpsk_receiver_destroy (dst);
            }
        }

        /* 21. The real face's front-end AGC: level-invariant, slower than
         * both loops, and the five derived parameters read back.
         *
         * Section 11 carries the reasoning for the complex face. This pins
         * that the wedge actually reached the OTHER front end -- a different
         * cascade, behind the R2C halfband. Nothing in section 11 would fail
         * if `agc` were quietly ignored here. */
        {
          static const double amps[]  = { 0.25, 1.0, 4.0 };
          double              gain[3] = { 0, 0, 0 };
          size_t              nsym[3] = { 0, 0, 0 };
          for (size_t a = 0; a < 3; a++)
            {
              make_mpsk_real (rtx, rid, 4, RSPS, NSYM, RFC, 30.0, 5u,
                              phi0_for (4));
              for (size_t i = 0; i < RNSAMP; i++)
                rtx[i] *= (float)amps[a];

              dp_mpsk_receiver_state_t *rx = RXR (
                  4, RSPS, RM_OUT, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.5, RFC);
              DP_CHECK (rx != NULL);
              if (rx)
                {
                  size_t k = dp_mpsk_receiver_steps_real (rx, rtx, RNSAMP, rou,
                                                          NSYM);
                  DP_CHECK (k > 0);
                  gain[a] = dp_mpsk_receiver_get_agc_gain_db (rx);
                  nsym[a] = k;
                  dp_mpsk_receiver_destroy (rx);
                }

              /* agc=0 is the bisect handle here too: no gain, ever. */
              dp_mpsk_receiver_state_t *off = dp_mpsk_receiver_create_real (
                  4, RSPS, RM_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01,
                  0.707, 0.01, 0.5, RFC, 0, DP_MPSK_RX_NUM_PHASES, 0,
                  DP_MPSK_RX_AGC_BW_RATIO);
              DP_CHECK (off != NULL);
              if (off)
                {
                  (void)dp_mpsk_receiver_steps_real (off, rtx, RNSAMP, rou,
                                                     NSYM);
                  DP_CHECK (dp_mpsk_receiver_get_agc_gain_db (off) == 0.0);
                  dp_mpsk_receiver_destroy (off);
                }
            }
          DP_CHECK (nsym[0] == nsym[1] && nsym[1] == nsym[2]);
          /* Non-vacuous: the gain tracked the input across the full 24 dB. */
          DP_CHECK (gain[0] - gain[1] > 10.0 && gain[1] - gain[2] > 10.0);

          /* The AGC is slower than BOTH loops on this face too, and by the
             declared ratio off the slowest -- the same claim section 9 makes
             through the complex front end's cascade, reached through the
             other one. */
          {
            const double bns[][2] = {
              { 0.01, 0.01 },
              { 0.05, 0.001 },
              { 0.001, 0.05 },
            };
            for (size_t i = 0; i < sizeof (bns) / sizeof (bns[0]); i++)
              {
                double                    bn_c = bns[i][0], bn_t = bns[i][1];
                dp_mpsk_receiver_state_t *rx = dp_mpsk_receiver_create_real (
                    4, RSPS, RM_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, bn_c,
                    0.707, bn_t, 0.5, RFC, 0, DP_MPSK_RX_NUM_PHASES, 1,
                    DP_MPSK_RX_AGC_BW_RATIO);
                DP_CHECK (rx != NULL);
                if (!rx)
                  continue;
                double bn_agc  = rx->fe.r->rc->agc_bn_sym;
                double slowest = bn_c < bn_t ? bn_c : bn_t;
                DP_CHECK (bn_agc < bn_c && bn_agc < bn_t);
                DP_CHECK (fabs (bn_agc - DP_MPSK_RX_AGC_BW_RATIO * slowest)
                          < 1e-15 * slowest + 1e-18);
                dp_mpsk_receiver_destroy (rx);
              }
          }

          /* The ratio is refused at or above 1, where the AGC would be as
             fast as the loop it feeds. */
          DP_CHECK (dp_mpsk_receiver_create_real (
                        4, RSPS, RM_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01,
                        0.707, 0.01, 0.5, RFC, 0, DP_MPSK_RX_NUM_PHASES, 1,
                        1.0)
                    == NULL);
          /* Zero is no longer a rejection: it asks for the derived ratio
             (design/mpsk.md §8.1). The invariant it used to guard is
             unchanged and still checked above at 1.0 -- what moved is only
             the meaning of 0, which previously could not construct anything
             and so had no caller to break. Assert the DERIVED value rather
             than merely that it builds, or this reads as a weaker version of
             the reject it replaced. */
          {
            dp_mpsk_receiver_state_t *d = dp_mpsk_receiver_create_real (
                4, RSPS, RM_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01, 0.707,
                0.01, 0.5, RFC, 0, DP_MPSK_RX_NUM_PHASES, 1, 0.0);
            DP_CHECK (d != NULL);
            DP_CHECK (dp_near (dp_mpsk_receiver_get_bn_agc_ratio (d),
                               DP_MPSK_RX_AGC_RATIO_DEFAULT, 1e-12));
            if (d)
              dp_mpsk_receiver_destroy (d);
          }
          /* Negative is still refused -- a ratio below zero is not a slower
             AGC. */
          DP_CHECK (dp_mpsk_receiver_create_real (
                        4, RSPS, RM_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01,
                        0.707, 0.01, 0.5, RFC, 0, DP_MPSK_RX_NUM_PHASES, 1,
                        -0.05)
                    == NULL);

          /* All five derived at once, read back. The real face's ONE
             difference is the rate the m_out rule sees: this cascade sits
             behind the R2C halfband so the bound is sps/2, STRICTLY (Ddcr
             needs a ratio below 0.5). At sps = 16 that is a bound of 8
             exclusive, which lands on 6 -- not the 8 the complex face
             reaches at sps = 8, and not the 8 that min(8, 2*floor(sps/4))
             used to claim and dp_mpsk_receiver_create_real() rejects.
             Literals, so the expectation does not agree with the rule by
             construction. */
          {
            dp_mpsk_receiver_state_t *d = dp_mpsk_receiver_create_real (
                4, RSPS, 0u, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01, 0.0, 0.01,
                0.0, RFC, 0, 0u, 1, 0.0);
            DP_CHECK (d != NULL);
            if (d)
              {
                DP_CHECK (dp_mpsk_receiver_get_m_out (d) == 6u);
                DP_CHECK (dp_near (dp_mpsk_receiver_get_zeta (d),
                                   0.70710678118654752, 1e-15));
                DP_CHECK (dp_mpsk_receiver_get_num_phases (d) == 64u);
                DP_CHECK (dp_near (dp_mpsk_receiver_get_lock_thresh (d),
                                   0.4999, 1e-15));
                DP_CHECK (dp_near (dp_mpsk_receiver_get_bn_agc_ratio (d), 0.05,
                                   1e-15));
                dp_mpsk_receiver_destroy (d);
              }
          }

          /* The rule REFUSES rather than clamps when the bound cannot carry
             even two outputs per symbol: behind the halfband, sps = 4 leaves
             a strict bound of 2, so there is no even m_out >= 2 below it and
             create() has to return NULL. A clamp here would hand back a
             receiver whose detector has nothing to detect with, which is the
             failure mode deriving exists to remove -- so the refusal is the
             behaviour, not an edge case. */
          DP_CHECK (dp_mpsk_receiver_create_real (
                        4, 4.0, 0u, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, 0.01, 0.0,
                        0.01, 0.0, RFC, 0, 0u, 1, 0.0)
                    == NULL);
        }
      }
    free (rtx);
    free (rid);
    free (rou);
  }

  /* 22. Telemetry reaches the REAL front end's AGC.
   *
   * §2 of docs/design/mpsk.md §12: `set_telemetry` was asserted seven
   * times against the complex front end and ZERO times against the real one,
   * so the forward into `dp_ddcr_set_telemetry()` was carried by nothing. The
   * loops' half is shared code and section 8 covers it; what is unique here
   * is the third attachment, and the assertion that separates them is the
   * AGC pair being on the CASCADE's grid rather than the symbol grid --
   * which is only observable if the forward actually happened. */
  {
    float          *ttx = malloc (RNSAMP * sizeof (*ttx));
    int            *tid = malloc (NSYM * sizeof (int));
    float _Complex *tou = malloc (NSYM * sizeof (*tou));
    dp_tlm_t       *tlm = dp_tlm_create (1 << 16);
    DP_CHECK (ttx && tid && tou && tlm);
    if (ttx && tid && tou && tlm)
      {
        dp_mpsk_receiver_state_t *rx
            = RXR (4, RSPS, RM_OUT, 0, 0.01, 0.5, RFC);
        DP_CHECK (rx != NULL);
        if (rx)
          {
            DP_CHECK (dp_mpsk_receiver_set_telemetry (rx, tlm, "rr", 1)
                      == DP_OK);
            dp_tlm_every_event (tlm);
            /* Fifteen: the receiver's lock, the carrier loop's four, the
               timing loop's six, the front end's AGC pair, and the recovered
               symbol as a real/imag pair. The REAL face publishes the same
               set as the complex one, which is the claim -- one core, and a
               capture from either reconstructs the same constellation. */
            DP_CHECK (dp_tlm_probe_count (tlm) == 17);
            int id_car = dp_tlm_probe_id (tlm, "rr.car.e");
            int id_syn = dp_tlm_probe_id (tlm, "rr.sync.e");
            int id_agc = dp_tlm_probe_id (tlm, "rr.agc.gain_db");
            int id_lvl = dp_tlm_probe_id (tlm, "rr.agc.level_db");
            DP_CHECK (id_car >= 0 && id_syn >= 0 && id_agc >= 0
                      && id_lvl >= 0);

            make_mpsk_real (ttx, tid, 4, RSPS, 1024u, RFC, 30.0, 17u,
                            phi0_for (4));
            size_t n = dp_mpsk_receiver_steps_real (
                rx, ttx, 1024u * (size_t)RSPS, tou, NSYM);
            DP_CHECK (n > 0);

            dp_tlm_rec_t *recs = malloc (65536 * sizeof (*recs));
            DP_CHECK (recs != NULL);
            if (recs)
              {
                size_t n_rec = dp_tlm_read (tlm, 65536, recs, 65536);
                DP_CHECK (dp_tlm_dropped (tlm) == 0);
                size_t n_car = 0, n_syn = 0, n_agc = 0;
                for (size_t i = 0; i < n_rec; i++)
                  {
                    if (recs[i].probe == (uint16_t)id_car)
                      n_car++;
                    else if (recs[i].probe == (uint16_t)id_syn)
                      n_syn++;
                    else if (recs[i].probe == (uint16_t)id_agc
                             || recs[i].probe == (uint16_t)id_lvl)
                      n_agc++;
                  }
                /* The loops are on the symbol grid and agree with each
                   other. */
                DP_CHECK (n_car == n && n_syn == n);
                /* The AGC forward reached dp_ddcr_set_telemetry(), and its
                   pair is on the cascade's own grid -- both probes always
                   together, and NOT one per symbol. A forward that silently
                   did nothing reads n_agc == 0; one wired to the symbol
                   strobe reads n_agc / 2 == n. */
                DP_CHECK (n_agc > 0);
                DP_CHECK (n_agc % 2 == 0);
                DP_CHECK (n_agc / 2 != n);
                free (recs);
              }
            /* Detach reaches everything, including the front end. */
            DP_CHECK (dp_mpsk_receiver_set_telemetry (rx, NULL, "rr", 1)
                      == DP_OK);
            DP_CHECK (rx->l.tlm.ctx == NULL && rx->l.timing.tlm.ctx == NULL);
            dp_mpsk_receiver_destroy (rx);
          }
      }
    dp_tlm_destroy (tlm);
    free (ttx);
    free (tid);
    free (tou);
  }

  /* 23. THE LO RUNS AT HALF THE INPUT RATE.
   *
   * The claim mpsk_rx_loops.h makes that NOTHING in this repository asserted
   * (docs/design/mpsk.md §12.3, last row): the R2C halfband decimates
   * 2:1 before the mix, so `lo_sps = sps/2` and every caller-facing frequency
   * is converted back to the input rate on the way out. It is where the
   * gh-765 `freq_scale` defect lived, and it went through every step test in
   * the tree because **a type-2 loop nulls a frequency STEP to zero
   * steady-state error regardless of gain**. Only a RAMP separates a loop
   * from a mis-scaled one.
   *
   * Two halves, because `lo_sps` enters in two places:
   *
   *   (a) the LOOP GAIN, through `freq_scale = (1/2pi) * upd / lo_sps`.
   *       Measured against the closed form, which is face-independent BY
   *       DESIGN -- `bn_carrier` is normalised to the symbol rate, so both
   *       faces must hold the same lag under the same ramp in cycles per
   *       SYMBOL squared:
   *
   *           theta_ss = 2*pi*r / wn^2,   wn = dp_loop_filter_wn(bn, zeta)
   *
   *       Sabotage target: pass `sps` instead of `0.5 * sps` for `lo_sps` in
   *       mpsk_rx_create_impl(). `freq_scale` then halves, the loop gain
   *       halves with it and the lag DOUBLES -- measured 0.0429 and 0.1424
   *       rad against a law of 0.0212 and 0.0707, i.e. 2.00x at both ramp
   *       rates, while the complex face and the readback below stay green.
   *
   *   (b) the READBACK, through mpsk_rx_lo_to_input(). A residual of `d`
   *       cycles/sample at the intermediate rate is `d/2` at the real input
   *       rate. Sabotage target: return 1.0 there. `norm_freq` then reads
   *       twice the residual -- measured 0.25008 against a true 0.25004, an
   *       error of exactly `df` and five times this tolerance -- while EVERY
   *       other assertion in this file, including (a) above, stays green.
   *       Nothing else moves: the receiver still locks, still demodulates,
   *       still reports a healthy statistic. It just lies about where the
   *       carrier is. */
  {
    const double LO_BN   = 0.005;
    const double LO_SPS  = 32.0; /* > 2*m_out on the real face      */
    const size_t LO_NSYM = 3000u;
    const double wn      = dp_loop_filter_wn (LO_BN, 0.707);

    /* (a) The ramp law, on both faces, against one prediction. */
    static const double ramps[] = { 3e-7, 1e-6 };
    for (size_t ri = 0; ri < sizeof (ramps) / sizeof (ramps[0]); ri++)
      {
        double r    = ramps[ri];             /* cycles/symbol^2      */
        double a    = r / (LO_SPS * LO_SPS); /* cycles/sample^2      */
        double want = 2.0 * M_PI * r / (wn * wn);
        double got[2];
        for (int real = 0; real < 2; real++)
          {
            dp_mpsk_receiver_state_t *rx
                = real
                      ? dp_mpsk_receiver_create_real (
                            2, LO_SPS, RM_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8,
                            LO_BN, 0.707, LO_BN, 0.3, RFC, 0,
                            DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO)
                      : dp_mpsk_receiver_create (
                            2, LO_SPS, RM_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8,
                            LO_BN, 0.707, LO_BN, 0.3, 0.0, 0,
                            DP_MPSK_RX_NUM_PHASES, 1, DP_MPSK_RX_AGC_BW_RATIO);
            DP_CHECK (rx != NULL);
            if (!rx)
              continue;
            uint32_t st   = 12345u;
            size_t   isps = (size_t)LO_SPS;
            double   s1   = 0.0;
            size_t   cnt  = 0;
            for (size_t k = 0; k < LO_NSYM; k++)
              {
                double sr = TX_AMP * ((dp_xs32 (&st) % 2u) ? -1.0 : 1.0);
                for (size_t j = 0; j < isps; j++)
                  {
                    double n = (double)(k * isps + j);
                    /* The ramp, plus the real face's IF centre. Integrating
                       f(n) = fc + a*n gives the instantaneous phase. */
                    double ph = 2.0 * M_PI
                                * ((real ? RFC * n : 0.0) + a * n * n * 0.5);
                    float _Complex y;
                    if (real)
                      (void)dp_mpsk_receiver_step_real_ted (
                          rx, (float)(sr * cos (ph)), &y,
                          DP_RATESYNC_TED_GARDNER);
                    else
                      (void)dp_mpsk_receiver_step_ted (
                          rx,
                          (float)(sr * cos (ph)) + (float)(sr * sin (ph)) * I,
                          &y, DP_RATESYNC_TED_GARDNER);
                  }
                if (k > LO_NSYM / 2)
                  {
                    /* SIGNED, then |mean| -- not mean|e|. Under a ramp the
                       lag is a CONSTANT offset the loop is holding, so the
                       signed mean estimates it and the loop's own jitter
                       averages out; mean|e| adds a positive bias that grows
                       as the lag approaches the jitter, and at r = 3e-7 on
                       this face that bias alone read 44% high. */
                    s1 += dp_mpsk_receiver_get_last_error (rx);
                    cnt++;
                  }
              }
            /* The lag in carrier phase: the discriminator reads the
               M-th power's, slope 2 at every M, and the law is the loop's
               (whose gain is 1 since #3224 divided that slope out). */
            got[real]
                = cnt ? fabs (s1 / (double)cnt) / DP_CARRIER_NDA_DISC_SLOPE
                      : -1.0;
            dp_mpsk_receiver_destroy (rx);
          }
        printf ("  lo_sps ramp r=%.0e: law %.4f rad, complex %.4f, "
                "real %.4f\n",
                ramps[ri], want, got[0], got[1]);
        /* 8% on BOTH faces. Measured 0.5% / 1.4% (complex) and 1.4% / 0.4%
           (real) across the two ramps, so this is ~5x the observed spread and
           an order of magnitude inside the factor of TWO a wrong `lo_sps`
           costs -- tight enough to be a gate, loose enough to survive another
           toolchain's floating point. */
        DP_CHECK (fabs (got[0] - want) <= 0.08 * want);
        DP_CHECK (fabs (got[1] - want) <= 0.08 * want);
      }

    /* (b) The readback converts the intermediate rate back to the input
       rate. A STEP is the right stimulus here -- what is being measured is
       the reported number, not the settling -- and the offset is held well
       inside the seeding bound bn/(M*sps) so the loop pulls it in. */
    {
      const double    df  = 4.0e-5; /* cycles/sample at the REAL input rate */
      float          *ltx = malloc ((size_t)(6000.0 * LO_SPS) * sizeof (*ltx));
      int            *lid = malloc (6000 * sizeof (int));
      float _Complex *lou = malloc (6000 * sizeof (*lou));
      DP_CHECK (ltx && lid && lou);
      if (ltx && lid && lou)
        {
          size_t n = (size_t)(6000.0 * LO_SPS);
          make_mpsk_real (ltx, lid, 2, LO_SPS, 6000u, RFC + df, 30.0, 23u,
                          0.0);
          dp_mpsk_receiver_state_t *rx = dp_mpsk_receiver_create_real (
              2, LO_SPS, RM_OUT, DP_MPSK_RX_PULSE_IANDD, 0.35, 8, LO_BN, 0.707,
              0.01, 0.3, RFC, 0, DP_MPSK_RX_NUM_PHASES, 1,
              DP_MPSK_RX_AGC_BW_RATIO);
          DP_CHECK (rx != NULL);
          if (rx)
            {
              (void)dp_mpsk_receiver_steps_real (rx, ltx, n, lou, 6000);
              double got = dp_mpsk_receiver_get_norm_freq (rx);
              printf ("  lo_sps readback: norm_freq %.8f, true %.8f "
                      "(err %.2f%% of df)\n",
                      got, RFC + df, 100.0 * fabs (got - (RFC + df)) / df);
              DP_CHECK (dp_mpsk_receiver_get_lock (rx) > 0.5);
              /* Within 20% of the offset itself. Dropping the 0.5 makes this
                 read RFC + 2*df -- an error of exactly df, five times this
                 bound. */
              DP_CHECK (fabs (got - (RFC + df)) < 0.2 * df);
              dp_mpsk_receiver_destroy (rx);
            }
        }
      free (ltx);
      free (lid);
      free (lou);
    }
  }

  /* bits_max_out is a real bound (doppler#2643): 8PSK at sps = 2 yields
     about 1.5 bits per input sample, which the old bound (the input length)
     truncated silently. Sized from bits_max_out, bits() returns 3 bits for
     every symbol an identical twin's steps() returns. */
  {
    enum
    {
      L = 4000
    };
    float _Complex *x = malloc (L * sizeof *x);
    for (size_t i = 0; i < L; i++)
      {
        double ph = 2.0 * M_PI * (double)((i / 2 * 5) % 8) / 8.0;
        x[i]      = (float)cos (ph) + I * (float)sin (ph);
      }
    dp_mpsk_receiver_state_t *a
        = dp_mpsk_receiver_create (8, 2.0, 0u, DP_MPSK_RX_PULSE_IANDD, 0.35, 8,
                                   0.01, 0.707, 0.01, 0.0, 0.0, 0, 0u, 1, 0.0);
    dp_mpsk_receiver_state_t *b
        = dp_mpsk_receiver_create (8, 2.0, 0u, DP_MPSK_RX_PULSE_IANDD, 0.35, 8,
                                   0.01, 0.707, 0.01, 0.0, 0.0, 0, 0u, 1, 0.0);
    DP_REQUIRE (a != NULL && b != NULL);
    float _Complex *sym  = malloc (L * sizeof *sym);
    size_t          nsym = dp_mpsk_receiver_steps (a, x, L, sym, L);
    size_t          cap  = dp_mpsk_receiver_bits_max_out (b, L);
    DP_CHECK (cap == 3u * L);
    uint8_t *bits  = malloc (cap);
    size_t   nbits = dp_mpsk_receiver_bits (b, x, L, bits, cap);
    DP_CHECK (nsym > L / 3); /* past the old input-length bound in bits */
    DP_CHECK (nbits == 3u * nsym);
    DP_CHECK (nbits > L);
    free (bits);
    free (sym);
    free (x);
    dp_mpsk_receiver_destroy (a);
    dp_mpsk_receiver_destroy (b);
  }

  /* One strobe per input (doppler#3289): the front end's converter holds
     the steered rate at or under m_out, so one input yields at most m_out
     terminal outputs and two strobes, which need m_out + 1, never share it.
     Forced to exactly m_out the bound is reached; forced to m_out + 0.5 it
     holds; and a free-running receiver on a clean stream never reaches it.
     At m_out 2: the step folds at most four outputs (ys[4]) and the rest
     wait as the converter's debt, so at m_out 4 no call can see the five two
     strobes need; m_out is even, so the overwrite was reachable only at
     m_out 2. The bound there is dp_ratesync_rate_bound(2) = 2.
     Sabotage: the bound removed (the front end left at +INFINITY) -> at
     m_out + 0.5 an input yields m_out + 1 and holds two strobes, red. */
  {
    const size_t MO = 2; /* m_out: where the overwrite is reachable */
    /* its own stimulus: main's tx and idx are freed by here */
    float _Complex *stx  = malloc (NSAMP * sizeof *stx);
    int            *sidx = malloc (NSYM * sizeof *sidx);
    DP_CHECK (stx && sidx);
    make_mpsk (stx, sidx, 2, 0.0, 30.0, 91u);
    const double over[2] = { 0.0, 0.5 };
    for (size_t v = 0; v < 2; v++)
      {
        dp_mpsk_receiver_state_t *rx
            = RX (2, SPS, MO, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.65, 0.0);
        DP_CHECK (rx != NULL);
        if (!rx)
          break;
        const double ctrl = (double)MO + over[v] - rx->l.timing.term_rate;
        size_t       most = 0, shared = 0;
        for (size_t i = 0; i < NSAMP; i++)
          {
            rx->l.timing.ctrl = ctrl; /* forced */
            const size_t o0   = rx->l.timing.out_count;
            float _Complex y;
            (void)dp_mpsk_receiver_step_ted (rx, stx[i], &y,
                                             DP_RATESYNC_TED_GARDNER);
            const size_t o1      = rx->l.timing.out_count;
            size_t       strobes = 0;
            for (size_t k = o0; k < o1; k++)
              strobes += k % MO == 0;
            most = o1 - o0 > most ? o1 - o0 : most;
            shared += strobes > 1;
          }
        DP_CHECK_MSG (
            most == MO && shared == 0,
            "MpskReceiver: the rate bound holds one strobe an input");
        if (most != MO || shared)
          DP_TEST_ERR ("  m_out + %.1f: up to %zu outputs an input, %zu "
                       "inputs held two strobes\n",
                       over[v], most, shared);
        dp_mpsk_receiver_destroy (rx);
      }
    dp_mpsk_receiver_state_t *rx
        = RX (2, SPS, MO, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.65, 0.0);
    DP_CHECK (rx != NULL);
    if (rx)
      {
        double worst = 0.0;
        for (size_t i = 0; i < NSAMP; i++)
          {
            float _Complex y;
            (void)dp_mpsk_receiver_step_ted (rx, stx[i], &y,
                                             DP_RATESYNC_TED_GARDNER);
            const double st = rx->l.timing.term_rate + rx->l.timing.ctrl;
            worst           = st > worst ? st : worst;
          }
        DP_CHECK_MSG (worst < (double)MO,
                      "MpskReceiver: tracking never reaches the rate bound");
        dp_mpsk_receiver_destroy (rx);
      }
    free (stx);
    free (sidx);
  }

  /* 24. The block lock AsyncDsssReceiver sets: refusals change nothing, the
     flag moves only at a block's end after its run of blocks, and the blob
     carries the filling block, its length a reject key. */
  {
    dp_mpsk_receiver_state_t *a
        = RX (2, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.65, 0.0);
    dp_mpsk_receiver_state_t *b
        = RX (2, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.65, 0.0);
    dp_mpsk_receiver_state_t *q
        = RX (4, SPS, M_OUT, DP_MPSK_RX_PULSE_IANDD, 0.01, 0.65, 0.0);
    DP_REQUIRE (a != NULL && b != NULL && q != NULL);
    const double was = dp_mpsk_receiver_get_lock_thresh (a);
    DP_CHECK (dp__mpsk_receiver_set_block_lock (q, 24, 1e-2, 4, 2)
              == DP_ERR_INVALID); /* BPSK only */
    DP_CHECK (dp__mpsk_receiver_set_block_lock (a, 1, 1e-2, 4, 2)
              == DP_ERR_INVALID);
    DP_CHECK (dp__mpsk_receiver_set_block_lock (a, 24, 0.5, 4, 2)
              == DP_ERR_INVALID);
    DP_CHECK (dp__mpsk_receiver_set_block_lock (a, 24, 1e-2, 0, 2)
              == DP_ERR_INVALID);
    DP_CHECK (dp__mpsk_receiver_set_block_lock (a, 24, 1e-2, 4, 0)
              == DP_ERR_INVALID);
    DP_CHECK (a->l.blk_len == 0
              && dp_mpsk_receiver_get_lock_thresh (a) == was);
    DP_REQUIRE (dp__mpsk_receiver_set_block_lock (a, 24, 1e-2, 4, 2) == DP_OK);

    float _Complex *btx = malloc (NSAMP * sizeof *btx);
    int            *bid = malloc (NSYM * sizeof *bid);
    DP_REQUIRE (btx != NULL && bid != NULL);
    make_mpsk (btx, bid, 2, 0.0, 30.0, 91u);
    float _Complex y;
    size_t sym = 0, wrong = 0;
    int    up_at = 0;
    for (size_t i = 0; i < NSAMP && (sym < 200 || sym % 24 != 10); i++)
      if (dp_mpsk_receiver_step_ted (a, btx[i], &y, DP_RATESYNC_TED_GARDNER))
        {
          sym++;
          wrong += a->l.blk_n != sym % 24;
          if (dp_mpsk_receiver_get_locked (a) && !up_at)
            up_at = (int)sym;
        }
    DP_CHECK (wrong == 0);
    DP_CHECK (up_at >= 4 * 24 && up_at % 24 == 0);
    DP_REQUIRE (a->l.blk_n == 10 && a->l.blk_den > 0.0);

    const size_t nb   = dp_mpsk_receiver_state_bytes (a);
    void        *blob = malloc (nb);
    DP_REQUIRE (blob != NULL);
    dp_mpsk_receiver_get_state (a, blob);
    DP_CHECK (dp_mpsk_receiver_set_state (b, blob) == DP_ERR_INVALID);
    DP_REQUIRE (dp__mpsk_receiver_set_block_lock (b, 24, 1e-2, 4, 2) == DP_OK);
    DP_CHECK (dp_mpsk_receiver_set_state (b, blob) == DP_OK);
    DP_CHECK (b->l.blk_n == 10 && b->l.blk_num == a->l.blk_num
              && b->l.blk_den == a->l.blk_den);
    a->l.blk_n = 24; /* a count no block leaves */
    dp_mpsk_receiver_get_state (a, blob);
    DP_CHECK (dp_mpsk_receiver_set_state (b, blob) == DP_ERR_INVALID);
    DP_CHECK (b->l.blk_n == 10);
    dp_mpsk_receiver_reset (b);
    DP_CHECK (b->l.blk_n == 0 && b->l.blk_den == 0.0 && b->l.blk_len == 24);
    free (blob);
    free (btx);
    free (bid);
    dp_mpsk_receiver_destroy (a);
    dp_mpsk_receiver_destroy (b);
    dp_mpsk_receiver_destroy (q);
  }

  DP_REQUIRE (_test_sync_lock_holds_without_transitions () == 0);

  DP_REQUIRE (_test_telemetry_is_placed_on_the_input () == 0);
  DP_REQUIRE (_test_strobes_change_nothing () == 0);
  DP_REQUIRE (_test_calls_of_any_length () == 0);
  DP_REQUIRE (_test_blocks_end_where_the_loops_steer () == 0);

  DP_TEST_END ("test_mpsk_receiver_core");
}
