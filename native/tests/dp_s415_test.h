/**
 * @file dp_s415_test.h
 * @brief The harness's side of the CCSDS 415.1-B-1 specification point:
 *        the pass model R_env is derived from, the five lock flags, the
 *        scoring window, and an emitter on the air there.
 *
 * The point itself is the library's, doppler/ccsds/ccsds_415.h: its
 * numbers, its chip rate and C/N0, and (through the Ccsds415Receiver and
 * Ccsds415Pool views) the receiver and pool built there. This header adds
 * what a harness needs and a user does not:
 *
 *   - the LEO pass model R_env comes from (DP_CCSDS_415_R_ENV_HZ_S is held
 *     equal to dp_s415_r_env() by test_async_dsss_receiver_core.c);
 *   - dp_s415_lock_flags(), the five flags of the receiver's status record
 *     in one order;
 *   - DP_S415_SCORE_S, the error rate's scored stretch;
 *   - dp_s415_emitter(), the scene of dp_air_test.h, which owns the front
 *     end's model, and where in a symbol its signal starts;
 *   - dp_s415_rx() and dp_s415_pool(), short spellings of the views.
 *
 * Every number is a row of docs/design/async-dsss-receiver.md §1's table,
 * which names its source; nothing here is chosen.
 */
#ifndef DP_S415_TEST_H
#define DP_S415_TEST_H

#include "doppler/async_dsss_pool/async_dsss_pool_core.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/ccsds/ccsds_415.h"
#include "doppler/ccsds/ccsds_415_frame.h"
#include "doppler/syncword/syncword_core.h"
#include "doppler/wfm/wfm_frame.h"
/* The composer's stateless ranged draw: one splitmix64 hash of (seed, field
   id, index), shared with wfm_compose so a draw here is reproducible the
   same way a composed scene is. Reached by path, since it is internal to
   native/src/wfm and every includer of this header has native/tests on its
   path. */
#include "../src/wfm/wfm_draw.h"
#include "dp_air_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/** The raw pass's peak Doppler rate, Hz/s: it selects the passes in scope
 *  of the pass model below, and is not a rate the receiver meets (that is
 *  R_env, DP_CCSDS_415_R_ENV_HZ_S). */
#define DP_S415_RATE_HZ_S 400.0
/** The error rate's scored stretch after the window opens, s
 *  (docs/design/async-dsss-receiver.md, "The error-rate window"). */
#define DP_S415_SCORE_S 5.0

/** The receiver's five lock flags, in one order for every harness that
 *  reads them: the symbol, code, pre-despread carrier, demodulator carrier
 *  and demodulator sync flags. */
enum
{
  DP_S415_FLAG_SYM,
  DP_S415_FLAG_CODE,
  DP_S415_FLAG_CAR,
  DP_S415_FLAG_DEMOD,
  DP_S415_FLAG_SYNC,
  DP_S415_N_FLAGS
};

/** Read the five flags of @p rx's status record into @p f, all down unless
 *  it is tracking (the flags of a receiver that is searching or refining
 *  are not its link's). The public record only: a downstream program reads
 *  the same five through dp_async_dsss_receiver_status(). */
static inline void
dp_s415_lock_flags (const dp_async_dsss_receiver_state_t *rx,
                    unsigned char                         f[DP_S415_N_FLAGS])
{
  const dp_async_dsss_receiver_status_t st
      = dp_async_dsss_receiver_status (rx);
  const int tr          = st.state == DP_ASYNC_DSSS_RX_TRACKING;
  f[DP_S415_FLAG_SYM]   = (unsigned char)(tr && st.symbol_locked);
  f[DP_S415_FLAG_CODE]  = (unsigned char)(tr && st.code_locked);
  f[DP_S415_FLAG_CAR]   = (unsigned char)(tr && st.carrier_locked);
  f[DP_S415_FLAG_DEMOD] = (unsigned char)(tr && st.demod_carrier_locked);
  f[DP_S415_FLAG_SYNC]  = (unsigned char)(tr && st.sync_locked);
}

/* ── The use case's residual rate, R_env (async-dsss-receiver.md §1.8) ─────
 * The one home of the pass model the residual's rate comes from: the
 * receiver at the specification point is configured with its result,
 * installed as DP_CCSDS_415_R_ENV_HZ_S (ccsds_415.h), which
 * test_async_dsss_receiver_core.c holds equal to dp_s415_r_env(); and the
 * pull-in validator's pass arm draws at it. DP_S415_RATE_HZ_S (400 Hz/s) is
 * the raw pass's peak rate: it selects which passes are in scope, and is not a
 * rate the receiver meets. */
/* The use case's dynamics (docs/design/async-dsss-receiver.md, "The
   dynamics the receiver is specified for"; owner 11-17: LEO, Doppler
   pre-compensated, the residual offset uniform in +/-DP_CCSDS_415_SPAN_HZ, its
   rate a conservative envelope from an ephemeris error model). A LEO pass is a
   circular orbit over a spherical Earth seen from a fixed point above a
   DP_S415_PASS_MASK_DEG elevation mask, Earth rotation ignored (its worst case
   is the factor dp_s415_pass_rotation()); the passes in scope are those whose
   RAW peak rate is the specification's DP_S415_RATE_HZ_S, one a grid
   altitude with its maximum elevation solved. Over them:
     - timing: the along-track error, residual f(t) - f(t - dt) for every
       dt up to the one whose residual reaches DP_CCSDS_415_SPAN_HZ, both
   branches;
     - proportional: the cross-check, residual eps f(t) for every eps up to
       DP_CCSDS_415_SPAN_HZ over the pass's visible peak offset.
   R_env is dp_s415_r_env_of(): the timing envelope's maximum (the ephemeris
   error model, owner 11-17), times the rotation factor, rounded up to the
   whole Hz/s. The proportional model is its cross-check, printed with the pass
   that drives it, and does not set it. */
#define DP_S415_PASS_MASK_DEG 10.0
#define DP_S415_PASS_RE_KM 6371.0
#define DP_S415_PASS_MU 398600.4418
#define DP_S415_PASS_C_KMS 299792.458
#define DP_S415_PASS_OMEGA_E 7.2921e-5
#define DP_S415_PASS_DT 0.02
#define DP_S415_PASS_TRIM 25
#define DP_S415_PASS_BINS                                                     \
  15 /* |offset| bins of DP_CCSDS_415_SPAN_HZ / DP_S415_PASS_BINS Hz */

/* The altitude grid of the use case's passes (async-dsss-receiver.md §1.8):
   350 to 1200 km in 50 km steps, for the envelope and the pass table alike. */
#define DP_S415_ALT_LO 350.0
#define DP_S415_ALT_HI 1200.0
#define DP_S415_ALT_STEP 50.0

/* The geometry of one pass: rs the orbit radius, w the angular rate, g0 the
   Earth-central angle from the peak to the satellite's rise and fall at the
   pass's maximum elevation, gm the same at the mask, tmax the time from the
   peak to the mask, and v the orbital speed. Filled by
   dp_s415_pass_geometry(), the one place these are derived. */
typedef struct
{
  double rs, w, g0, gm, tmax, v;
} dp_s415_pass_geo_t;

/* Fill g for a pass at altitude h_km with maximum elevation el_deg. Returns 0
   when the pass is out of scope (it never clears the mask: g0 >= gm); g->v is
   set either way. */
static inline int
dp_s415_pass_geometry (double h_km, double el_deg, dp_s415_pass_geo_t *g)
{
  g->rs           = DP_S415_PASS_RE_KM + h_km;
  g->w            = sqrt (DP_S415_PASS_MU / (g->rs * g->rs * g->rs));
  const double e  = el_deg * M_PI / 180.0,
               em = DP_S415_PASS_MASK_DEG * M_PI / 180.0;
  g->g0           = acos (DP_S415_PASS_RE_KM * cos (e) / g->rs) - e;
  g->gm           = acos (DP_S415_PASS_RE_KM * cos (em) / g->rs) - em;
  g->v            = g->rs * g->w;
  if (g->g0 >= g->gm)
    return 0;
  g->tmax = acos (cos (g->gm) / cos (g->g0)) / g->w;
  return 1;
}

/* The pass's samples on the DP_S415_PASS_DT grid, rise to set above the mask
   (before the derivative trim). */
static inline size_t
dp_s415_pass_samples (const dp_s415_pass_geo_t *g)
{
  return (size_t)(2.0 * g->tmax / DP_S415_PASS_DT);
}

/* The slant range at time t from the peak, km: the law dp_s415_pass_curve
   differentiates, the same expression in the same order. The curve is
   bit-identical to the inline form with gcc. With clang 21 under the
   validator's fast-math flags the contraction differs: 3.4M of 3.7M curve
   values move by at most 1.0e-7 absolute (3.2e-6 relative, worst in f''), and
   R_env is unchanged. That is a ULP-scale tolerance, not a defect. */
static inline double
dp_s415_pass_range_at (const dp_s415_pass_geo_t *g, double t)
{
  const double cg = cos (g->g0) * cos (g->w * t);
  return sqrt (DP_S415_PASS_RE_KM * DP_S415_PASS_RE_KM + g->rs * g->rs
               - 2.0 * DP_S415_PASS_RE_KM * g->rs * cg);
}

/* The pass's Doppler at time t from the peak, Hz, at carrier fc: the range
   rate in closed form, the law dp_s415_pass_curve() samples, the same
   expression in the same order so the curve is this, byte for byte
   (test_dp_s415_draw.c holds it). Defined at every t, above the mask or
   not, so a prediction t - tau before the rise needs no sampled curve. */
static inline double
dp_s415_pass_f_at (const dp_s415_pass_geo_t *g, double fc, double t)
{
  const double d = dp_s415_pass_range_at (g, t);
  return -fc / DP_S415_PASS_C_KMS * DP_S415_PASS_RE_KM * g->rs * cos (g->g0)
         * g->w * sin (g->w * t) / d;
}

/* One pass's residual-free curve: f, f' and f'' (Hz, Hz/s, Hz/s^2) on a
   DP_S415_PASS_DT grid above the mask, the range rate in closed form and every
   end point a numerical derivative touches trimmed. Returns the point
   count (0: the pass never clears the mask); *v the orbital speed, km/s. */
static inline size_t
dp_s415_pass_curve (double h_km, double el_deg, double fc, double **f,
                    double **f1, double **f2, double *v)
{
  dp_s415_pass_geo_t g;
  const int          in = dp_s415_pass_geometry (h_km, el_deg, &g);
  *v                    = g.v;
  if (!in)
    return 0;
  const size_t n = dp_s415_pass_samples (&g);
  if (n < 4 * DP_S415_PASS_TRIM)
    return 0;
  const double tmax = g.tmax;
  double      *a = dp_xmallocn (n, sizeof *a), *b = dp_xmallocn (n, sizeof *b),
         *c = dp_xmallocn (n, sizeof *c);
  for (size_t i = 0; i < n; i++)
    a[i] = dp_s415_pass_f_at (&g, fc, -tmax + (double)i * DP_S415_PASS_DT);
  for (size_t i = 1; i + 1 < n; i++)
    b[i] = (a[i + 1] - a[i - 1]) / (2.0 * DP_S415_PASS_DT);
  for (size_t i = 2; i + 2 < n; i++)
    c[i] = (b[i + 1] - b[i - 1]) / (2.0 * DP_S415_PASS_DT);
  const size_t m = n - 2 * DP_S415_PASS_TRIM;
  memmove (a, a + DP_S415_PASS_TRIM, m * sizeof *a);
  memmove (b, b + DP_S415_PASS_TRIM, m * sizeof *b);
  memmove (c, c + DP_S415_PASS_TRIM, m * sizeof *c);
  *f = a, *f1 = b, *f2 = c;
  return m;
}

static inline double
dp_s415_pass_peak_rate (double h_km, double el_deg, double fc)
{
  double      *f, *f1, *f2, v, pk = 0.0;
  const size_t n = dp_s415_pass_curve (h_km, el_deg, fc, &f, &f1, &f2, &v);
  for (size_t i = 0; i < n; i++)
    pk = fmax (pk, fabs (f1[i]));
  if (n)
    free (f), free (f1), free (f2);
  return pk;
}

/* The pass at altitude h whose raw peak rate is DP_S415_RATE_HZ_S: its
   maximum elevation by bisection; NAN when even overhead stays under. */
static inline double
dp_s415_pass_el (double h_km, double fc)
{
  /* In scope only where some pass at h has exactly that peak: not when
     even overhead stays under it, nor when even the lowest pass above the
     mask already exceeds it. */
  double lo = DP_S415_PASS_MASK_DEG + 0.5, hi = 89.9;
  if (dp_s415_pass_peak_rate (h_km, hi, fc) < DP_S415_RATE_HZ_S
      || dp_s415_pass_peak_rate (h_km, lo, fc) > DP_S415_RATE_HZ_S)
    return NAN;
  for (int i = 0; i < 30; i++)
    {
      const double m = 0.5 * (lo + hi);
      if (dp_s415_pass_peak_rate (h_km, m, fc) > DP_S415_RATE_HZ_S)
        hi = m;
      else
        lo = m;
    }
  return lo;
}

typedef struct
{
  double step_km;
  int    n_pass;
  double env[DP_S415_PASS_BINS]; /* timing: largest |rate| by |offset| bin */
  double timing_max, prop_max, v_min, f2_max;
  double res_f2_max;     /* timing: the largest |residual rate'|, Hz/s^2 */
  double raw_ppm_max[2]; /* the raw |offset| / carrier, ppm, per carrier */
  double prop_h_km, prop_el_deg, prop_fc, prop_eps; /* its driving pass */
} dp_s415_pass_env_t;

/* The envelope over every in-scope pass on a step_km altitude grid from
   350 km, at both carriers. */
static inline void
dp_s415_pass_envelope (double step_km, dp_s415_pass_env_t *pe)
{
  memset (pe, 0, sizeof *pe);
  pe->step_km                = step_km;
  pe->v_min                  = INFINITY;
  static const double fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  for (int k = 0; k < 2; k++)
    for (double h = DP_S415_ALT_LO; h <= DP_S415_ALT_HI + 1e-9; h += step_km)
      {
        const double el = dp_s415_pass_el (h, fcs[k]);
        if (isnan (el))
          continue;
        double      *f, *f1, *f2, v;
        const size_t n = dp_s415_pass_curve (h, el, fcs[k], &f, &f1, &f2, &v);
        if (!n)
          continue;
        pe->n_pass++;
        pe->v_min  = fmin (pe->v_min, v);
        double fpk = 0.0, f1pk = 0.0;
        for (size_t i = 0; i < n; i++)
          {
            fpk        = fmax (fpk, fabs (f[i]));
            f1pk       = fmax (f1pk, fabs (f1[i]));
            pe->f2_max = fmax (pe->f2_max, fabs (f2[i]));
          }
        /* timing: lag j samples, j stepping 0.05 s, until the residual
           first passes the bound */
        for (size_t j = 1; j < n; j += (size_t)(0.05 / DP_S415_PASS_DT))
          {
            double rmax = 0.0;
            for (size_t i = j; i < n; i++)
              rmax = fmax (rmax, fabs (f[i] - f[i - j]));
            if (rmax > DP_CCSDS_415_SPAN_HZ)
              break;
            for (size_t i = j; i < n; i++)
              {
                const double o = fabs (f[i] - f[i - j]);
                int bi = (int)(o / (DP_CCSDS_415_SPAN_HZ / DP_S415_PASS_BINS));
                if (bi >= DP_S415_PASS_BINS)
                  bi = DP_S415_PASS_BINS - 1;
                pe->env[bi] = fmax (pe->env[bi], fabs (f1[i] - f1[i - j]));
                pe->res_f2_max
                    = fmax (pe->res_f2_max, fabs (f2[i] - f2[i - j]));
              }
          }
        pe->raw_ppm_max[k] = fmax (pe->raw_ppm_max[k], fpk / fcs[k] * 1e6);
        /* proportional: the largest residual rate is eps_max f'_max */
        if (DP_CCSDS_415_SPAN_HZ / fpk * f1pk > pe->prop_max)
          {
            pe->prop_max    = DP_CCSDS_415_SPAN_HZ / fpk * f1pk;
            pe->prop_h_km   = h;
            pe->prop_el_deg = el;
            pe->prop_fc     = fcs[k];
            pe->prop_eps    = DP_CCSDS_415_SPAN_HZ / fpk;
          }
        free (f), free (f1), free (f2);
      }
  for (int i = 0; i < DP_S415_PASS_BINS; i++)
    pe->timing_max = fmax (pe->timing_max, pe->env[i]);
}

/* Earth rotation, ignored by the pass model: at most the equatorial
   surface speed against the slowest in-scope orbit. */
static inline double
dp_s415_pass_rotation (double v_min_kms)
{
  return 1.0 + DP_S415_PASS_OMEGA_E * DP_S415_PASS_RE_KM / v_min_kms;
}

/* R_env, the rate a pass draw holds, Hz/s: the timing envelope's maximum
   times the rotation factor, rounded up to the whole Hz/s. */
static inline double
dp_s415_r_env_of (double timing_max, double rotation)
{
  return ceil (timing_max * rotation);
}

/** R_env, Hz/s: dp_s415_r_env_of() over the 50 km envelope, the rate the
 *  receiver at the specification point meets (async-dsss-receiver.md §1.8:
 *  the timing envelope's 10.10 Hz/s in its 1,000-1,100 Hz row, times the
 *  rotation factor 1.063, rounded up: 11). Computed once a translation
 *  unit. */
static inline double
dp_s415_r_env (void)
{
  static double r = 0.0;
  if (r == 0.0)
    {
      dp_s415_pass_env_t pe;
      dp_s415_pass_envelope (50.0, &pe);
      r = dp_s415_r_env_of (pe.timing_max, dp_s415_pass_rotation (pe.v_min));
    }
  return r;
}

/* ── The per-pass table (docs/design/pool-constellation-scene.md §5) ────────
 * One row per in-scope pass: the carrier, its altitude and maximum elevation
 * (dp_s415_pass_el), its full length 2 t_max, its slant range at the peak and
 * at the mask, and the largest |20 log10 (d(t+30)/d(t))| inside it. The range
 * d(t) is the header's own geometry (dp_s415_pass_curve's cos (w t) form, with
 * the same g0 and mask). The pool scene's pass table and its spreads are
 * computed here, once, and printed by pi_design(). */
#define DP_S415_TABLE_WINDOW_S 30.0
#define DP_S415_TABLE_STEP_S 0.5
typedef struct
{
  int    carrier; /* 0: DP_CCSDS_415_FC_LO, 1: DP_CCSDS_415_FC_HI */
  double fc_hz, alt_km, el_deg, dur_s, peak_km, mask_km, worst30_db;
} dp_s415_pass_row_t;

/* Fill rows for every in-scope pass over DP_S415_ALT_LO..DP_S415_ALT_HI km in
   DP_S415_ALT_STEP steps, both carriers: the passes dp_s415_pass_envelope()
   takes, by the same geometry and scope rule. Returns the count (25 on the
   header as it stands); at most `max` rows are written. */
static inline size_t
dp_s415_pass_table (dp_s415_pass_row_t *rows, size_t max)
{
  static const double fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  size_t              n      = 0;
  for (int k = 0; k < 2; k++)
    for (double h = DP_S415_ALT_LO; h <= DP_S415_ALT_HI + 1e-9;
         h += DP_S415_ALT_STEP)
      {
        const double el = dp_s415_pass_el (h, fcs[k]);
        if (isnan (el))
          continue;
        dp_s415_pass_geo_t g;
        if (!dp_s415_pass_geometry (h, el, &g)
            || dp_s415_pass_samples (&g) < 4 * DP_S415_PASS_TRIM)
          continue;
        double worst = 0.0;
        for (double t = -g.tmax; t + DP_S415_TABLE_WINDOW_S <= g.tmax;
             t += DP_S415_TABLE_STEP_S)
          {
            const double d0 = dp_s415_pass_range_at (&g, t);
            const double d1
                = dp_s415_pass_range_at (&g, t + DP_S415_TABLE_WINDOW_S);
            worst = fmax (worst, fabs (20.0 * log10 (d1 / d0)));
          }
        if (n < max)
          rows[n] = (dp_s415_pass_row_t){
            .carrier    = k,
            .fc_hz      = fcs[k],
            .alt_km     = h,
            .el_deg     = el,
            .dur_s      = 2.0 * g.tmax,
            .peak_km    = dp_s415_pass_range_at (&g, 0.0),
            .mask_km    = dp_s415_pass_range_at (&g, g.tmax),
            .worst30_db = worst,
          };
        n++;
      }
  return n;
}

/** What the capture itself costs at carrier @p fc and rate @p fs, dB: the
 *  part of the emitter's power its band leaves out, measured on 2^20 clean
 *  samples of dp_air_test.h's scene. The Es/N0 every harness applies is the
 *  source's, so a receiver that made perfect use of the samples would still
 *  read this loss, and what a measured loss has above it is the
 *  receiver's. */
static inline double
dp_s415_capture_loss_db (const uint8_t *code, double fc, double fs)
{
  enum
  {
    N      = 1 << 20,
    SETTLE = 4096
  };
  dp_air_emitter_t e = { 0 };
  e.code             = code;
  e.code_len         = DP_CCSDS_415_SF;
  e.chip_rate        = dp_ccsds_415_chip_rate (fc);
  e.sym_rate         = DP_CCSDS_415_SYM;
  e.carrier_hz       = fc;
  e.cn0_dbhz         = 50.0;
  e.seed             = 3u;
  dp_air_t        air;
  float _Complex *x = malloc (N * sizeof *x);
  DP_REQUIRE (x && dp_air_init (&air, &e, 1, fs, NAN, 0u, N));
  DP_REQUIRE (dp_air_next (&air, x, N));
  double p = 0.0;
  for (size_t i = SETTLE; i < N; i++)
    p += (double)(crealf (x[i]) * crealf (x[i])
                  + cimagf (x[i]) * cimagf (x[i]));
  dp_air_free (&air);
  free (x);
  return -10.0 * log10 (p / (double)(N - SETTLE));
}

/** The receiver at the point and carrier @p fc: the Ccsds415Receiver view
 *  (dp_async_dsss_receiver_create_ccsds415()), designed for the floor
 *  whatever level the scene runs at. @p refine is the argument the callers
 *  vary. */
static inline dp_async_dsss_receiver_state_t *
dp_s415_rx_release (const uint8_t *code, double fc, bool refine,
                    double lost_s);

static inline dp_async_dsss_receiver_state_t *
dp_s415_rx (const uint8_t *code, double fc, bool refine)
{
  return dp_s415_rx_release (code, fc, refine, 0.0);
}

/** As dp_s415_rx(), with the release armed: both flags down for longer
 *  than @p lost_s enters lost (0: never, dp_s415_rx()'s). */
static inline dp_async_dsss_receiver_state_t *
dp_s415_rx_release (const uint8_t *code, double fc, bool refine, double lost_s)
{
  return dp_async_dsss_receiver_create_ccsds415 (
      code, DP_CCSDS_415_SF, fc, lost_s, refine, DP_CCSDS_415_FS, NULL);
}

/** As dp_s415_rx(), for a capture at @p fs samples a second. */
static inline dp_async_dsss_receiver_state_t *
dp_s415_rx_at (const uint8_t *code, double fc, bool refine, double fs)
{
  return dp_async_dsss_receiver_create_ccsds415 (code, DP_CCSDS_415_SF, fc,
                                                 0.0, refine, fs, NULL);
}

/** As dp_s415_pool(), with the refine stage on or off (@p refine). */
static inline dp_async_dsss_pool_state_t *
dp_s415_pool_refine (const uint8_t *code, double fc, size_t n, double lost_s,
                     int threads, bool refine)
{
  return dp_async_dsss_pool_create_ccsds415 (code, DP_CCSDS_415_SF, n, fc,
                                             lost_s, threads, refine,
                                             DP_CCSDS_415_FS, NULL);
}

/** A pool of @p n receivers at the point, as dp_s415_rx() builds each (at
 *  the floor's C/N0), with its release rule (@p lost_s) and @p threads. */
static inline dp_async_dsss_pool_state_t *
dp_s415_pool (const uint8_t *code, double fc, size_t n, double lost_s,
              int threads)
{
  return dp_s415_pool_refine (code, fc, n, lost_s, threads, true);
}

/** What is drawn, each its own field id into dp_wfm_draw_range(): the parts
 *  of dp_s415_draw() up to DP_S415_DRAW_N_PARTS, then the start of a plain
 *  dp_s415_emitter(), which is no part of that draw (its lead-in is). */
enum
{
  DP_S415_DRAW_NOISE,     /* the scene's noise seed                  */
  DP_S415_DRAW_DATA,      /* each data bit                           */
  DP_S415_DRAW_LENGTHS,   /* each period's data octets               */
  DP_S415_DRAW_PASS,      /* the pass, a row at the carrier          */
  DP_S415_DRAW_T,         /* its pass time at stream sample 0        */
  DP_S415_DRAW_TAU,       /* the prediction age                      */
  DP_S415_DRAW_LEAD,      /* the lead-in                             */
  DP_S415_DRAW_FIRST_SYM, /* the first symbol in the first period    */
  DP_S415_DRAW_N_PARTS,
  DP_S415_DRAW_START = DP_S415_DRAW_N_PARTS, /* dp_s415_start_s()     */
  DP_S415_DRAW_START_SYM                     /* dp_s415_start_sym()   */
};

/* ── Where a signal starts (doppler#4047) ────────────────────────────────────
 * A caller's signal arrives anywhere in a symbol. Every harness here used to
 * open it on a symbol edge at receive sample 0, so the receiver's fixed dwells
 * always met the data transitions at the same places, and a good hit refused
 * for a transition inside the refine's first code period was never seen
 * (doppler#4044). So the start is drawn, here and nowhere else.
 *
 * Two draws move two different things, and a harness wants both:
 *
 *   - the start (this one, under a symbol of silence) moves where in a symbol
 *     a given receive sample lies;
 *   - the symbol it starts at (dp_s415_start_sym(), the emitter's
 *     `frame_off`) moves where in a code period the symbol edges fall. That
 *     place is ceil (n x chips a symbol) mod 1,023 for symbol number n: the
 *     start in s cannot change it.
 *
 * At 2.8 GHz a symbol is close to 4/3 of a code period, so any 1,000 symbols
 * in a row, one frame, miss two or three twentieths of the code period, and a
 * later hit only moves the gap. 1,200 in a row miss none, so the symbol is
 * drawn over two frames. The twentieths are then all met and not equally
 * often. test_dp_s415_draw.c holds both draws to every twentieth.
 *
 * The scene rounds the start to a whole sample of its generator: 1/spc chip,
 * a quarter at DP_AIR_SPC. */

/** The start is drawn from the emitter's seed: dp_s415_start_s(). */
#define DP_S415_START_DRAWN (-1e6)
/** The signal starts on a symbol edge at receive sample 0. A caller that
 *  passes this says why. */
#define DP_S415_START_ON_EDGE (-2e6)

/** The start drawn for @p seed, s: uniform on [0, one symbol). A scene that
 *  holds emitters at set spacings draws one and adds its lags to it. */
static inline double
dp_s415_start_s (uint32_t seed)
{
  return dp_wfm_draw_range (seed, 0u, 0, 0u, 0u, DP_S415_DRAW_START, 0.0,
                            1.0 / DP_CCSDS_415_SYM);
}

/** The symbol the signal starts at, drawn for @p seed: 0 to 1,999, two frames,
 *  for the emitter's `frame_off`. A payload the caller gives, and the truth it
 *  scores against, count from symbol 0, so both need two frames of room past
 *  the run. */
static inline size_t
dp_s415_start_sym (uint32_t seed)
{
  return (size_t)dp_wfm_draw_range (seed, 0u, 0, 0u, 0u,
                                    DP_S415_DRAW_START_SYM, 0.0,
                                    2.0 * DP_CCSDS_415_FRAME_SYM);
}

/** The silence @p lag_s asks for, s: DP_S415_START_DRAWN is the seed's start,
 *  DP_S415_START_ON_EDGE is 0, a lag above 0 is itself. Anything else is NAN,
 *  which dp_air_init() refuses: a bare 0 (an edge start must be named), a NAN,
 *  and a sum with a named value in it, which is negative and equals neither
 *  (they are far below any lag, and a double there still resolves 1 ns). */
static inline double
dp_s415_lag_s (double lag_s, uint32_t seed)
{
  if (lag_s == DP_S415_START_DRAWN)
    return dp_s415_start_s (seed);
  if (lag_s == DP_S415_START_ON_EDGE)
    return 0.0;
  return lag_s > 0.0 ? lag_s : NAN;
}

/** An emitter on the air at the point: carrier @p fc, offset @p f0 Hz at
 *  receive time 0, ramping @p rate Hz/s, at @p cn0, its frames as the point
 *  sets them, its data PRBS @p seed. @p lag_s is where it starts:
 *  DP_S415_START_DRAWN, DP_S415_START_ON_EDGE, or the silence before its
 *  first chip, s, above 0 (dp_s415_lag_s()).
 *  The fields the point does not set (frame_off, bits, spc) stay 0: the
 *  frame starts at its first symbol, the data is the PRBS, and the scene
 *  renders at DP_AIR_SPC. */
static inline dp_air_emitter_t
dp_s415_emitter (const uint8_t *code, double fc, double f0, double rate,
                 double cn0, double lag_s, uint32_t seed)
{
  dp_air_emitter_t e = { 0 };
  e.code             = code;
  e.code_len         = DP_CCSDS_415_SF;
  e.chip_rate        = dp_ccsds_415_chip_rate (fc);
  e.sym_rate         = DP_CCSDS_415_SYM;
  e.carrier_hz       = fc;
  e.f0_hz            = f0;
  e.rate_hz_s        = rate;
  e.cn0_dbhz         = cn0;
  e.code_only_sym    = DP_CCSDS_415_CODE_ONLY_SYM;
  e.frame_sym        = DP_CCSDS_415_FRAME_SYM;
  e.lag_s            = dp_s415_lag_s (lag_s, seed);
  e.seed             = seed;
  return e;
}

/** The test's own expectation of dp_ccsds_415_rx()'s table, typed here
 *  once: the point's numbers from ccsds_415.h, and for the rest the
 *  receiver binding's defaults (objects/async_dsss_receiver.toml), which
 *  the table claims to equal. A wrong value written inside the table
 *  itself fails here, where a view-equals-table check cannot see it. */
static inline void
dp_s415_table_is_expected (const dp_ccsds_415_rx_t *a, double fc,
                           double lost_s, bool refine, double fs)
{
#define S415_EXPECT(f, v) DP_CHECK_MSG (a->f == (v), "table " #f " == " #v)
  S415_EXPECT (chip_rate, dp_ccsds_415_chip_rate (fc));
  S415_EXPECT (symbol_rate, 3000.0);
  S415_EXPECT (sample_rate, fs);
  S415_EXPECT (m, 2);
  S415_EXPECT (cn0_dbhz, dp_ccsds_415_cn0 (4.0));
  S415_EXPECT (pfa, 1e-3);
  S415_EXPECT (pd, 0.9);
  S415_EXPECT (doppler_uncertainty, 1500.0);
  S415_EXPECT (segments, 4u);
  S415_EXPECT (sps, 8u);
  S415_EXPECT (differential, 0);
  S415_EXPECT (refine_max_error_db, 0.5);
  S415_EXPECT (refine_samples_per_symbol, 4u);
  S415_EXPECT (refine_design_margin_db, 14.0);
  S415_EXPECT (refine_n_fft, 64u);
  S415_EXPECT (refine_zero_pad, 8u);
  S415_EXPECT (refine_sequential, false);
  S415_EXPECT (refine_max_n_blocks, 100000u);
  S415_EXPECT (carrier_freq_hz, fc);
  S415_EXPECT (lost_confirm_s, lost_s);
  S415_EXPECT (reacquire, false);
  S415_EXPECT (code_only_s, 275.0 / 3000.0);
  S415_EXPECT (doppler_rate, 11.0);
  S415_EXPECT (refine, refine);
#undef S415_EXPECT
}

/** Every argument dp_async_dsss_receiver_create() took, read back from the
 *  built receiver @p v, equals the table @p a: the 22 it stores, the
 *  sample rate through spc, and doppler_uncertainty through its search. A
 *  state blob cannot show this: pd, differential, the refine margin and
 *  sequential flag, lost_confirm_s, reacquire and doppler_rate are config
 *  no blob carries. The receiver view's test and the pool view's (over
 *  each receiver and the search) both call it. */
static inline void
dp_s415_rx_is_the_table (const dp_async_dsss_receiver_state_t *v,
                         const dp_ccsds_415_rx_t              *a)
{
#define S415_SAME(f) DP_CHECK_MSG (v->f == a->f, #f " is the table's")
  S415_SAME (chip_rate);
  S415_SAME (symbol_rate);
  S415_SAME (m);
  S415_SAME (cn0_dbhz);
  S415_SAME (pfa);
  S415_SAME (pd);
  S415_SAME (segments);
  S415_SAME (sps);
  S415_SAME (differential);
  S415_SAME (refine_max_error_db);
  S415_SAME (refine_samples_per_symbol);
  S415_SAME (refine_design_margin_db);
  S415_SAME (refine_n_fft);
  S415_SAME (refine_zero_pad);
  S415_SAME (refine_sequential);
  S415_SAME (refine_max_n_blocks);
  S415_SAME (carrier_freq_hz);
  S415_SAME (lost_confirm_s);
  S415_SAME (reacquire);
  S415_SAME (code_only_s);
  S415_SAME (doppler_rate);
  S415_SAME (refine);
#undef S415_SAME
  DP_CHECK_MSG (v->spc == a->sample_rate / a->chip_rate,
                "sample_rate is the table's");
  DP_CHECK_MSG (
      v->acq && v->acq->search->doppler_uncertainty == a->doppler_uncertainty,
      "doppler_uncertainty is the table's");
}

/* ── One realistic draw (#3359 stage 1) ──────────────────────────────────────
 * The one definition of "a realistic scene at the specification point" every
 * receiver harness draws from: the §1.4 stimulus, a §1.8 pass's residual, an
 * arrival after noise, at a stated Es/N0 and carrier. It fills
 * dp_s415_emitter() and renders nothing: dp_air renders it.
 *
 *   stimulus  whole §1.4 periods, each dp_ccsds_415_period() with a frame of
 *             1 to 1,017 octets drawn per period and its data drawn bit by
 *             bit, sent as the emitter's `bits` with the fixed window off
 *             (frame_sym = code_only_sym = 0): a period's length varies with
 *             its frame, and the gap's zero bits render as the code alone,
 *             the samples the code-only window renders (test_dp_s415_draw.c
 *             holds the two equal). The first symbol is drawn uniform over
 *             the first period (`frame_off`).
 *   arrival   noise alone first, the lead-in drawn uniform on
 *             [DP_S415_DRAW_LEAD_LO, DP_S415_DRAW_LEAD_HI] s (`lag_s`).
 *   carrier   a pass of dp_s415_pass_table() at the carrier, its pass time
 *             at stream sample 0 drawn uniform so the run ends before the
 *             set, and the prediction age tau drawn uniform on [0, tau_max]:
 *             the residual f(t) - f(t - tau) of a prediction tau old, the
 *             construction dp_s415_pass_envelope() bounds. tau_max is the
 *             largest age whose residual stays within +/-DP_CCSDS_415_SPAN_HZ
 *             at every knot of the run: the span's first crossing, by
 *             steps no crossing can hide in (dp_s415_draw_tau_max()), so
 *             no draw is ever rejected. The residual is the emitter's
 *             track, knots every DP_S415_PASS_DT.
 *   level     flat at the stated Es/N0: cn0_dbhz = dp_ccsds_415_cn0(),
 *             every level knot 0 (the owner, 2026-11-28; the pass's slope
 *             is stage 3's).
 *
 * Every part is its own stateless stream, dp_wfm_draw_range() keyed by the
 * part's id (DP_S415_DRAW_*) and an index within it, so a change to one part's
 * seed leaves every other part byte for byte (dp_s415_draw_seeded()). */

/** The lead-in's range, s: from the search running on noise first, over
 *  about 11 of its coherent-dwell periods (45.8 ms at 2.2 GHz, 45.0 ms at
 *  2.8 GHz; async-dsss-receiver.md §2.3), the owner's decision of
 *  2026-11-28 on #3359. */
#define DP_S415_DRAW_LEAD_LO 0.05
#define DP_S415_DRAW_LEAD_HI 0.55

/** What a caller fixes instead of drawing: NAN (or SIZE_MAX) is drawn. The
 *  arrival-at-0 control sets lead_s = 0; a pinned regression row fixes the
 *  three. */
typedef struct
{
  double lead_s;
  size_t frame_off;
  double tau_s;
} dp_s415_draw_fix_t;

/** Nothing fixed: every part drawn. */
#define DP_S415_DRAW_FIX_NONE { NAN, SIZE_MAX, NAN }

/** One draw: its inputs, what it drew (recorded for the record's strata),
 *  the stimulus and the track it owns, and the emitter that points at them.
 *  Free with dp_s415_draw_free(). The emitter points into this struct, so
 *  use it in place. */
typedef struct
{
  /* the inputs */
  int      carrier; /* 0: DP_CCSDS_415_FC_LO, 1: DP_CCSDS_415_FC_HI */
  double   fc, esn0_db, dur_s;
  uint32_t seed;
  /* what was drawn */
  double             lead_s;
  size_t             frame_off;
  size_t             pass; /* its index among the carrier's rows */
  dp_s415_pass_row_t row;
  double             t0_s; /* pass time at stream sample 0, s from the peak */
  double             tau_s, tau_max_s;
  double   res_hz, res_rate_hz_s; /* the residual and its rate at arrival */
  double   code_doppler_hz;       /* res_hz x chip_rate / fc: the code's */
  uint32_t noise_seed;            /* for dp_air_init()                   */
  /* the stimulus: whole periods, and where each sits */
  uint8_t *bits;
  size_t   n_bits, n_periods;
  size_t  *period_at, *period_len, *octets;
  /* the residual track over [0, dur_s] */
  double        *kt, *kf, *kl;
  dp_air_track_t track;
  /* the emitter on the air, pointing at bits and track */
  dp_air_emitter_t em;
} dp_s415_draw_t;

/** Free what a draw owns; a zeroed draw frees nothing. */
static inline void
dp_s415_draw_free (dp_s415_draw_t *d)
{
  free (d->bits);
  free (d->period_at);
  free (d->period_len);
  free (d->octets);
  free (d->kt);
  free (d->kf);
  free (d->kl);
  memset (d, 0, sizeof *d);
}

/* One uniform draw of part `p` at index `i`, on [lo, hi). */
static inline double
dp_s415_draw_u (const uint32_t seed[DP_S415_DRAW_N_PARTS], unsigned p,
                size_t i, double lo, double hi)
{
  return dp_wfm_draw_range (seed[p], 0u, i, 0u, 0u, p, lo, hi);
}

/* The largest residual over the run's knots for a prediction tau old. */
static inline double
dp_s415_draw_res_max (const dp_s415_pass_geo_t *g, double fc, double t0,
                      const double *kt, size_t n, double tau)
{
  double m = 0.0;
  for (size_t i = 0; i < n; i++)
    m = fmax (m, fabs (dp_s415_pass_f_at (g, fc, t0 + kt[i])
                       - dp_s415_pass_f_at (g, fc, t0 + kt[i] - tau)));
  return m;
}

/* tau_max: the largest age whose residual stays within the span at every
   knot of the run, as the span's first crossing. Not by bisection on a
   premise of monotonicity: near a pass's rise t - tau falls below the
   horizon, where f passes its extremum and turns back, so the largest
   residual rises, falls and rises again with tau, and a doubling bracket
   steps over the first crossing (doppler-reviewer on #3420).

   By steps no crossing can hide in: the largest residual R(tau) moves at
   most L |dtau| (L, the largest |f'| over the arguments t - tau the run
   reaches), so from a tau where R is under the span, every age up to
   tau + (SPAN - R) / L is under it too. Stepping so, tau converges on the
   first crossing from below and every age it passes is verified; it stops
   when a step falls under DP_S415_DRAW_TAU_EPS_S, or at the cap 2 tmax (an
   age longer than the pass), which is then verified as well. */
#define DP_S415_DRAW_TAU_EPS_S 1e-6

/* L for a start t0 and a run of run_s: the largest |f'| over the arguments
   t0 + kt - tau, tau in [0, cap], on the DP_S415_PASS_DT grid, plus
   DP_S415_PASS_DT times the largest |f''| there, which bounds what f'
   reaches between grid points. Both by central differences of f_at. */
static inline double
dp_s415_draw_lipschitz (const dp_s415_pass_geo_t *g, double fc, double t0,
                        double run_s, double cap)
{
  const double dt = DP_S415_PASS_DT;
  const size_t n  = (size_t)ceil ((cap + run_s) / dt) + 3;
  double       f1 = 0.0, f2 = 0.0;
  for (size_t i = 0; i < n; i++)
    {
      const double t = t0 - cap - dt + (double)i * dt;
      const double a = dp_s415_pass_f_at (g, fc, t - dt),
                   b = dp_s415_pass_f_at (g, fc, t),
                   c = dp_s415_pass_f_at (g, fc, t + dt);
      f1             = fmax (f1, fabs (c - a) / (2.0 * dt));
      f2             = fmax (f2, fabs (c - 2.0 * b + a) / (dt * dt));
    }
  return f1 + dt * f2;
}

static inline double
dp_s415_draw_tau_max (const dp_s415_pass_geo_t *g, double fc, double t0,
                      const double *kt, size_t n)
{
  const double cap = 2.0 * g->tmax;
  const double L   = dp_s415_draw_lipschitz (g, fc, t0, kt[n - 1], cap);
  double       tau = 0.0;
  for (;;)
    {
      const double r = dp_s415_draw_res_max (g, fc, t0, kt, n, tau);
      const double h = (DP_CCSDS_415_SPAN_HZ - r) / L;
      if (h < DP_S415_DRAW_TAU_EPS_S)
        return tau;
      if (tau + h >= cap)
        return cap;
      tau += h;
    }
}

/* Append one period of `octets` data octets, its data drawn from bit
   `*bit` of the data stream on. 0, or -1. */
static inline int
dp_s415_draw_period (dp_s415_draw_t *d,
                     const uint32_t seed[DP_S415_DRAW_N_PARTS], size_t octets,
                     size_t *bit)
{
  uint8_t      data[8 * DP_CCSDS_415_DATA_MAX];
  const size_t nd = 8 * octets;
  for (size_t j = 0; j < nd; j++)
    data[j] = (uint8_t)(dp_s415_draw_u (seed, DP_S415_DRAW_DATA, (*bit)++, 0.0,
                                        2.0)
                        >= 1.0);
  const size_t len
      = dp_ccsds_415_period (NULL, NULL, octets, NULL, 0, NULL, NULL);
  if (!len)
    return -1;
  const size_t k = d->n_periods;
  uint8_t     *b = realloc (d->bits, d->n_bits + len);
  size_t      *a = realloc (d->period_at, (k + 1) * sizeof *a);
  if (b)
    d->bits = b;
  if (a)
    d->period_at = a;
  size_t *l = realloc (d->period_len, (k + 1) * sizeof *l);
  if (l)
    d->period_len = l;
  size_t *o = realloc (d->octets, (k + 1) * sizeof *o);
  if (o)
    d->octets = o;
  if (!b || !a || !l || !o
      || dp_ccsds_415_period (NULL, data, octets, d->bits + d->n_bits, len,
                              NULL, NULL)
             != len)
    return -1;
  d->period_at[k]  = d->n_bits;
  d->period_len[k] = len;
  d->octets[k]     = octets;
  d->n_bits += len;
  d->n_periods = k + 1;
  return 0;
}

/** dp_s415_draw() with one seed per part: @p seed[DP_S415_DRAW_*] keys that
 *  part alone. dp_s415_draw() passes the one seed to every part; a test
 *  changes one entry to show only its part moves. */
static inline int
dp_s415_draw_seeded (dp_s415_draw_t *d, const uint8_t *code, int carrier,
                     double esn0_db, double dur_s,
                     const uint32_t            seed[DP_S415_DRAW_N_PARTS],
                     const dp_s415_draw_fix_t *fix)
{
  static const dp_s415_draw_fix_t none = DP_S415_DRAW_FIX_NONE;
  if (!fix)
    fix = &none;
  memset (d, 0, sizeof *d);
  d->carrier = carrier;
  d->fc      = carrier ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
  d->esn0_db = esn0_db;
  d->dur_s   = dur_s;
  d->seed    = seed[0];
  if (dur_s <= 0.0 || (carrier != 0 && carrier != 1))
    return -1;

  /* the pass: a row at the carrier, uniform. The table is computed once a
     translation unit (each row bisects its elevation over whole curves) */
  static dp_s415_pass_row_t rows[64];
  static size_t             n_rows = 0;
  if (!n_rows)
    n_rows = dp_s415_pass_table (rows, 64);
  size_t at[64], n_at = 0;
  for (size_t i = 0; i < n_rows && i < 64; i++)
    if (rows[i].carrier == carrier)
      at[n_at++] = i;
  if (!n_at)
    return -1;
  size_t p = (size_t)floor (
      dp_s415_draw_u (seed, DP_S415_DRAW_PASS, 0, 0.0, (double)n_at));
  if (p >= n_at)
    p = n_at - 1;
  d->pass = p;
  d->row  = rows[at[p]];
  dp_s415_pass_geo_t g;
  if (!dp_s415_pass_geometry (d->row.alt_km, d->row.el_deg, &g)
      || 2.0 * g.tmax <= dur_s)
    return -1;

  /* the run's knots, and its start in the pass: uniform, ending by the set */
  const size_t nk = (size_t)ceil (dur_s / DP_S415_PASS_DT) + 1;
  d->kt           = malloc (nk * sizeof *d->kt);
  d->kf           = malloc (nk * sizeof *d->kf);
  d->kl           = calloc (nk, sizeof *d->kl);
  if (!d->kt || !d->kf || !d->kl)
    return -1;
  for (size_t i = 0; i < nk; i++)
    d->kt[i] = (double)i * DP_S415_PASS_DT;
  d->t0_s = dp_s415_draw_u (seed, DP_S415_DRAW_T, 0, -g.tmax,
                            g.tmax - d->kt[nk - 1]);

  /* the age, under the limit computed for this start */
  d->tau_max_s = dp_s415_draw_tau_max (&g, d->fc, d->t0_s, d->kt, nk);
  d->tau_s = isnan (fix->tau_s) ? dp_s415_draw_u (seed, DP_S415_DRAW_TAU, 0,
                                                  0.0, d->tau_max_s)
                                : fix->tau_s;
  for (size_t i = 0; i < nk; i++)
    d->kf[i] = dp_s415_pass_f_at (&g, d->fc, d->t0_s + d->kt[i])
               - dp_s415_pass_f_at (&g, d->fc, d->t0_s + d->kt[i] - d->tau_s);
  d->track = (dp_air_track_t){ d->kt, d->kf, d->kl, nk };

  /* the arrival */
  d->lead_s = isnan (fix->lead_s)
                  ? dp_s415_draw_u (seed, DP_S415_DRAW_LEAD, 0,
                                    DP_S415_DRAW_LEAD_LO, DP_S415_DRAW_LEAD_HI)
                  : fix->lead_s;
  {
    /* the residual and its rate at the arrival, recorded for the strata:
       the rate by a central difference of the residual law over one knot */
    const double t = d->t0_s + d->lead_s, h = 0.5 * DP_S415_PASS_DT;
#define S415_RES(x)                                                           \
  (dp_s415_pass_f_at (&g, d->fc, (x))                                         \
   - dp_s415_pass_f_at (&g, d->fc, (x) - d->tau_s))
    d->res_hz        = S415_RES (t);
    d->res_rate_hz_s = (S415_RES (t + h) - S415_RES (t - h)) / (2.0 * h);
#undef S415_RES
    d->code_doppler_hz = d->res_hz * dp_ccsds_415_chip_rate (d->fc) / d->fc;
  }

  /* the stimulus: the first period, the first symbol over it, then whole
     periods past the run's symbols with one period to spare */
  size_t bit = 0;
  if (dp_s415_draw_period (
          d, seed,
          1
              + (size_t)floor (dp_s415_draw_u (seed, DP_S415_DRAW_LENGTHS, 0,
                                               0.0, DP_CCSDS_415_DATA_MAX)),
          &bit)
      != 0)
    return -1;
  d->frame_off
      = fix->frame_off != SIZE_MAX
            ? fix->frame_off
            : (size_t)floor (dp_s415_draw_u (seed, DP_S415_DRAW_FIRST_SYM, 0,
                                             0.0, (double)d->period_len[0]));
  if (d->frame_off >= d->period_len[0])
    return -1;
  const size_t need
      = d->frame_off + (size_t)ceil (dur_s * DP_CCSDS_415_SYM) + 1;
  for (size_t k = 1; d->n_bits < need || d->n_periods < 2; k++)
    {
      size_t o
          = 1
            + (size_t)floor (dp_s415_draw_u (seed, DP_S415_DRAW_LENGTHS, k,
                                             0.0, DP_CCSDS_415_DATA_MAX));
      if (o > DP_CCSDS_415_DATA_MAX)
        o = DP_CCSDS_415_DATA_MAX;
      if (dp_s415_draw_period (d, seed, o, &bit) != 0)
        return -1;
    }
  {
    /* one period to spare past the run */
    size_t o = 1
               + (size_t)floor (dp_s415_draw_u (seed, DP_S415_DRAW_LENGTHS,
                                                d->n_periods, 0.0,
                                                DP_CCSDS_415_DATA_MAX));
    if (o > DP_CCSDS_415_DATA_MAX)
      o = DP_CCSDS_415_DATA_MAX;
    if (dp_s415_draw_period (d, seed, o, &bit) != 0)
      return -1;
  }

  d->noise_seed = (uint32_t)floor (
      dp_s415_draw_u (seed, DP_S415_DRAW_NOISE, 0, 0.0, 4294967296.0));

  /* the emitter: the point's, then filled. A lead-in fixed at 0 is the
     arrival-at-0 control, an edge start on purpose */
  d->em
      = dp_s415_emitter (code, d->fc, 0.0, 0.0, dp_ccsds_415_cn0 (esn0_db),
                         d->lead_s == 0.0 ? DP_S415_START_ON_EDGE : d->lead_s,
                         seed[DP_S415_DRAW_DATA]);
  d->em.code_only_sym = 0;
  d->em.frame_sym     = 0;
  d->em.frame_off     = d->frame_off;
  d->em.bits          = d->bits;
  d->em.n_bits        = d->n_bits;
  d->em.track         = &d->track;
  return 0;
}

/** One realistic draw at carrier @p carrier (0: 2.2 GHz, 1: 2.8 GHz) and
 *  @p esn0_db, a run of @p dur_s seconds, every part keyed by @p seed; @p fix
 *  (NULL: nothing) fixes parts instead of drawing them. 0, or -1 (an
 *  allocation, a carrier outside 0..1, a run longer than the pass). */
static inline int
dp_s415_draw (dp_s415_draw_t *d, const uint8_t *code, int carrier,
              double esn0_db, double dur_s, uint32_t seed,
              const dp_s415_draw_fix_t *fix)
{
  uint32_t s[DP_S415_DRAW_N_PARTS];
  for (int i = 0; i < DP_S415_DRAW_N_PARTS; i++)
    s[i] = seed;
  return dp_s415_draw_seeded (d, code, carrier, esn0_db, dur_s, s, fix);
}

/* ── The frame finder ───────────────────────────────────────────────────────
 * What a receiver of the 415.1-B-1 point does with its decisions: find a
 * frame from what the frame itself carries. Nothing here reads the truth.
 */

/** Bits of a frame a receiver knows beforehand, in a row: the acquisition
 *  and start sequences, and the header from its version to its virtual
 *  channel. The length and the sequence number after them are read. */
#define DP_S415_KNOWN_BITS                                                    \
  (DP_CCSDS_415_ACQ_BITS + DP_CCSDS_415_START_BITS + 22u)

/** A frame found in a stream of decisions. */
typedef struct
{
  size_t at;       /**< The decision that is the opening's first bit.     */
  int    inverted; /**< The stream is complemented there.                 */
  size_t octets;   /**< The transfer frame's, as its length field reads;
                        0 when no frame has that length.                  */
  int fecf;        /**< 1 the check passes, 0 it fails or the length fits
                        no frame, -1 the stream ends inside the frame.    */
} dp_s415_frame_hit_t;

/** A searcher for the known bits, as dp_ccsds_415_period() sends them. */
static inline dp_syncword_state_t *
dp_s415_opening (void)
{
  const dp_ccsds_415_frame_cfg_t cfg
      = { .scid = 42u, .vcid = 1u, .seq = 0u, .gap_sym = 1u };
  const uint8_t data[8 * DP_CCSDS_415_DATA_MIN] = { 0 };
  uint8_t       period[512];
  if (!dp_ccsds_415_period (&cfg, data, DP_CCSDS_415_DATA_MIN, period,
                            sizeof period, NULL, NULL))
    return NULL;
  return dp_syncword_create (period + cfg.gap_sym, DP_S415_KNOWN_BITS);
}

/** The first frame in @p bits, or 0 when there is none.
 *
 *  The opening settles the place, over a span of the acquisition sequence,
 *  since that repeats. The length field and the FECF are read there and
 *  nowhere else: a failed check is a frame found and wrong, and never moves
 *  the place.
 *
 *  @param opening     dp_s415_opening()'s.
 *  @param bits        decisions, one a byte.
 *  @param n           how many.
 *  @param max_errors  dp_syncword_max_errors_for() the places searched.
 *  @param hit         receives the frame. */
static inline int
dp_s415_find_frame (dp_syncword_state_t *opening, const uint8_t *bits,
                    size_t n, uint32_t max_errors, dp_s415_frame_hit_t *hit)
{
  enum
  {
    GAP  = 1, /* the description's first field, which the stream lacks */
    HEAD = DP_CCSDS_415_ACQ_BITS + DP_CCSDS_415_START_BITS,
    OVER = DP_CCSDS_415_HEADER_BITS / 8 + 2 /* header and FECF octets */
  };
  const dp_syncword_result_t s = dp_syncword_find_span (
      opening, bits, n, max_errors, DP_CCSDS_415_ACQ_BITS);
  if (!s.found)
    return 0;
  hit->at         = s.offset;
  hit->inverted   = s.inverted;
  hit->octets     = 0u;
  hit->fecf       = -1;
  const size_t at = s.offset + DP_S415_KNOWN_BITS;
  if (at + 10u > n)
    return 1;
  size_t len = 0u;
  for (size_t i = 0; i < 10u; i++)
    len = 2u * len + (size_t)((bits[at + i] ^ s.inverted) & 1);
  hit->fecf = 0;
  if (len + 1u < OVER + DP_CCSDS_415_DATA_MIN
      || len + 1u > OVER + DP_CCSDS_415_DATA_MAX)
    return 1;
  hit->octets        = len + 1u;
  const size_t total = HEAD + 8u * hit->octets;
  if (s.offset + total > n)
    {
      hit->fecf = -1;
      return 1;
    }
  dp_ccsds_415_frame_t           f;
  const dp_ccsds_415_frame_cfg_t cfg
      = { .scid = 42u, .vcid = 1u, .seq = 0u, .gap_sym = GAP };
  uint8_t rx[GAP + HEAD + 8 * (OVER + DP_CCSDS_415_DATA_MAX)] = { 0 };
  if (dp_ccsds_415_frame_desc (&f, &cfg, hit->octets - OVER, NULL) != 0)
    return 1;
  for (size_t i = 0; i < total; i++)
    rx[GAP + i] = (uint8_t)((bits[s.offset + i] ^ s.inverted) & 1);
  hit->fecf = dp_wfm_frame_desc_crc_ok (&f.desc, rx) == 1;
  return 1;
}

#endif /* DP_S415_TEST_H */
