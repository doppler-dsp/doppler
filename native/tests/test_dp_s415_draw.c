/*
 * test_dp_s415_draw.c -- the realistic draw at the CCSDS 415.1-B-1 point
 * (dp_s415_draw(), native/tests/dp_s415_test.h, #3359 stage 1): one test
 * per claim the draw decides. What dp_air renders from the emitter the
 * draw fills (the silence before lag_s, a track's carrier and level) is
 * test_dp_air.c's, and is not pinned again here.
 */
#include "dp_dsss_test.h"
#include "dp_s415_test.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* A run long enough to hold the five-flag window and the scored stretch
   after it (async-dsss-receiver.md, "The error-rate window"). */
#define RUN_S 6.0

static uint8_t code[DP_CCSDS_415_SF];

/* The Es/N0 grid of #3359 stage 1, dB. */
static const double grid_esn0[] = { 4.0, 5.0, 6.0, 7.0, 8.0, 10.0 };
#define N_GRID (sizeof grid_esn0 / sizeof *grid_esn0)

/* 1. dp_pass_f_at() is the range law's rate: at every second of a
   pass, at both carriers and the first, middle and last passes of each,
   it equals -fc / c times the central difference of
   dp_pass_range_at(), the law the pass table's ranges and levels come
   from. dp_pass_curve() samples f_at itself, so the curve and the
   draw's residual share this one formula, and this is the test that holds
   the formula to the geometry. Rejects: a wrong constant or sign in f_at
   (the residual test, which reads f_at back, stays green under it). */
static int
test_f_at_is_the_range_rate (void)
{
  dp_s415_pass_row_t rows[64];
  const size_t       n = dp_s415_pass_table (rows, 64);
  DP_REQUIRE (n > 3 && n <= 64);
  for (int k = 0; k < 2; k++)
    {
      size_t at[64], m = 0;
      for (size_t i = 0; i < n; i++)
        if (rows[i].carrier == k)
          at[m++] = i;
      DP_REQUIRE (m >= 3);
      const size_t pick[3] = { at[0], at[m / 2], at[m - 1] };
      for (int j = 0; j < 3; j++)
        {
          const dp_s415_pass_row_t *r = &rows[pick[j]];
          dp_pass_geo_t             g;
          DP_REQUIRE (dp_pass_geometry (r->alt_km, r->el_deg,
                                        DP_S415_PASS_MASK_DEG, 0.0, &g));
          const double h     = 1e-3;
          double       worst = 0.0;
          /* from the earliest prediction a draw evaluates, an age of
             2 tmax before the rise, to the set */
          for (double t = -3.0 * g.tmax; t < g.tmax - 1.0; t += 1.0)
            {
              const double law = -r->fc_hz / DP_PASS_C_KMS
                                 * (dp_pass_range_at (&g, t + h)
                                    - dp_pass_range_at (&g, t - h))
                                 / (2.0 * h);
              worst
                  = fmax (worst, fabs (dp_pass_f_at (&g, r->fc_hz, t) - law));
            }
          /* the central difference's own error at h = 1 ms is under a
             millihertz on a 60 kHz curve; a wrong constant moves f by
             parts in a thousand, tens of hertz */
          DP_CHECK_MSG (worst < 1e-2, "f_at is the range's rate");
        }
    }
  return 0;
}

/* 2. The arrival: the emitter's lag_s is the drawn lead-in, inside
   [DP_S415_DRAW_LEAD_LO, DP_S415_DRAW_LEAD_HI); a fixed lead-in of 0 is
   lag_s 0. Rejects: the draw leaving lag_s at 0, or drawing outside the
   range. */
static int
test_arrival_is_the_drawn_lead_in (void)
{
  for (uint32_t s = 1; s <= 16; s++)
    {
      dp_s415_draw_t d;
      DP_REQUIRE (dp_s415_draw (&d, code, (int)(s & 1u), 4.0, RUN_S, s, NULL)
                  == 0);
      DP_CHECK (d.em.lag_s == d.lead_s);
      DP_CHECK (d.lead_s >= DP_S415_DRAW_LEAD_LO
                && d.lead_s < DP_S415_DRAW_LEAD_HI);
      dp_s415_draw_free (&d);
      dp_s415_draw_fix_t fix = DP_S415_DRAW_FIX_NONE;
      fix.lead_s             = 0.0;
      DP_REQUIRE (dp_s415_draw (&d, code, (int)(s & 1u), 4.0, RUN_S, s, &fix)
                  == 0);
      DP_CHECK (d.em.lag_s == 0.0 && d.lead_s == 0.0);
      dp_s415_draw_free (&d);
    }
  return 0;
}

/* 3. The first symbol: frame_off is the drawn one, inside the first
   period, and the fixed 1,000-symbol window is off (the stimulus is the
   periods themselves). Rejects: frame_off drawn over the point's
   1,000-symbol frame (it then lands past a short first period), the
   window left on. */
static int
test_first_symbol_is_inside_the_first_period (void)
{
  for (uint32_t s = 1; s <= 32; s++)
    {
      dp_s415_draw_t d;
      DP_REQUIRE (dp_s415_draw (&d, code, 0, 4.0, RUN_S, s, NULL) == 0);
      DP_CHECK (d.em.frame_off == d.frame_off);
      DP_CHECK (d.frame_off < d.period_len[0]);
      DP_CHECK (d.em.frame_sym == 0 && d.em.code_only_sym == 0);
      dp_s415_draw_free (&d);
    }
  return 0;
}

/* 4. The stimulus: the periods tile the bits with no gap, and each one
   reads back as a §1.4 period of its drawn length -- the start sequence
   EB90 at its place, the header's length field 5 + octets + 2 - 1, the
   FECF good, its length the library's for its octets -- and the bits cover
   the run's symbols past the first. Rejects: a period with its FECF left
   out or wrong, a length field from another period, a period dropped. */
static int
test_every_period_reads_back (void)
{
  dp_s415_draw_t d;
  DP_REQUIRE (dp_s415_draw (&d, code, 1, 4.0, RUN_S, 7u, NULL) == 0);
  DP_CHECK (d.n_periods >= 2);
  size_t next = 0;
  for (size_t k = 0; k < d.n_periods; k++)
    {
      DP_CHECK (d.period_at[k] == next);
      next += d.period_len[k];
      dp_ccsds_415_frame_t f;
      DP_REQUIRE (dp_ccsds_415_frame_desc (&f, NULL, d.octets[k], NULL) == 0);
      DP_CHECK (d.period_len[k]
                == dp_ccsds_415_period (NULL, NULL, d.octets[k], NULL, 0, NULL,
                                        NULL));
      const uint8_t *p = d.bits + d.period_at[k];
      uint64_t       v = 0;
      DP_CHECK (dp_wfm_frame_desc_field (&f.desc, p, d.period_len[k], "start",
                                         &v, NULL)
                    == 0
                && v == DP_CCSDS_415_START_SEQ);
      DP_CHECK (dp_wfm_frame_desc_field (&f.desc, p, d.period_len[k], "length",
                                         &v, NULL)
                    == 0
                && v == 5 + d.octets[k] + 2 - 1);
      DP_CHECK (dp_wfm_frame_desc_crc_ok (&f.desc, p) == 1);
      DP_CHECK (d.octets[k] >= DP_CCSDS_415_DATA_MIN
                && d.octets[k] <= DP_CCSDS_415_DATA_MAX);
    }
  DP_CHECK (next == d.n_bits);
  DP_CHECK (d.n_bits >= d.frame_off + (size_t)(RUN_S * DP_CCSDS_415_SYM_TEST));
  DP_CHECK (d.em.bits == d.bits && d.em.n_bits == d.n_bits);
  dp_s415_draw_free (&d);
  return 0;
}

/* 5. The residual: every knot is f(t0 + kt) - f(t0 + kt - tau) at the drawn
   start and age, within +/-SPAN; tau is under tau_max; and tau_max is
   tight, an age 1 ms past it leaving the span at some knot of the run.
   Rejects: tau drawn past its limit, tau_max from a coarse grid or a fixed
   age, knots of another start. */
static int
test_track_is_the_residual_within_the_span (void)
{
  for (uint32_t s = 1; s <= 8; s++)
    {
      dp_s415_draw_t d;
      const int      k = (int)(s & 1u);
      DP_REQUIRE (dp_s415_draw (&d, code, k, 4.0, RUN_S, s, NULL) == 0);
      dp_pass_geo_t g;
      DP_REQUIRE (dp_pass_geometry (d.row.alt_km, d.row.el_deg,
                                    DP_S415_PASS_MASK_DEG, 0.0, &g));
      DP_CHECK (d.em.track == &d.track && d.track.t == d.kt
                && d.track.f_hz == d.kf && d.track.n >= 2);
      DP_CHECK (d.tau_s >= 0.0 && d.tau_s <= d.tau_max_s);
      for (size_t i = 0; i < d.track.n; i++)
        {
          const double want
              = dp_pass_f_at (&g, d.fc, d.t0_s + d.kt[i])
                - dp_pass_f_at (&g, d.fc, d.t0_s + d.kt[i] - d.tau_s);
          /* to rounding: the draw and this line may contract the same
             expression into different fused multiply-adds */
          DP_CHECK (fabs (d.kf[i] - want) <= 1e-6);
          DP_CHECK (fabs (d.kf[i]) <= DP_CCSDS_415_SPAN_HZ);
        }
      DP_CHECK (d.kt[d.track.n - 1] >= RUN_S);
      DP_CHECK (dp_pass_res_max (dp_pass_law_geo, &g, d.fc, d.t0_s, d.kt,
                                 d.track.n, d.tau_max_s)
                <= DP_CCSDS_415_SPAN_HZ);
      /* tight, unless the cap bound it: an age past the pass's length */
      if (d.tau_max_s < 2.0 * g.tmax)
        DP_CHECK (dp_pass_res_max (dp_pass_law_geo, &g, d.fc, d.t0_s, d.kt,
                                   d.track.n, d.tau_max_s + 1e-3)
                  > DP_CCSDS_415_SPAN_HZ);
      /* the run ends before the set */
      DP_CHECK (d.t0_s >= -g.tmax && d.t0_s + d.kt[d.track.n - 1] <= g.tmax);
      dp_s415_draw_free (&d);
    }
  return 0;
}

/* 5b. tau_max holds where the monotone premise does not: at a pass's rise
   the prediction t - tau falls below the horizon, where f passes its
   extremum and turns back, so the largest residual over the run can rise,
   fall and rise again with tau (doppler-reviewer on #3420: row 9 reads
   1119 Hz at 100 s, 1005 Hz at 300 s, 1637 Hz at 600 s). At every row's
   rise, every age on [0, tau_max] stays within the span. Rejects: a
   bracket that doubles past the first crossing, a cap returned unchecked. */
static int
test_tau_max_holds_at_every_rise (void)
{
  dp_s415_pass_row_t rows[64];
  const size_t       n = dp_s415_pass_table (rows, 64);
  DP_REQUIRE (n > 0 && n <= 64);
  const size_t nk = (size_t)ceil (RUN_S / DP_PASS_DT) + 1;
  double      *kt = malloc (nk * sizeof *kt);
  DP_REQUIRE (kt);
  for (size_t i = 0; i < nk; i++)
    kt[i] = (double)i * DP_PASS_DT;
  for (size_t r = 0; r < n; r++)
    {
      dp_pass_geo_t g;
      DP_REQUIRE (dp_pass_geometry (rows[r].alt_km, rows[r].el_deg,
                                    DP_S415_PASS_MASK_DEG, 0.0, &g));
      const double t0 = -g.tmax;
      const double tm
          = dp_pass_tau_max (dp_pass_law_geo, &g, rows[r].fc_hz, t0, kt, nk,
                             DP_CCSDS_415_SPAN_HZ, 2.0 * g.tmax);
      double worst = 0.0;
      for (int i = 0; i <= 1000; i++)
        worst = fmax (worst,
                      dp_pass_res_max (dp_pass_law_geo, &g, rows[r].fc_hz, t0,
                                       kt, nk, tm * (double)i / 1000.0));
      DP_CHECK_MSG (worst <= DP_CCSDS_415_SPAN_HZ,
                    "every age up to tau_max stays within the span");
    }
  free (kt);
  return 0;
}

/* 6. The record at arrival: res_hz is the residual at t0 + lead_s, its
   rate the residual's slope there (against the knots' own slope, the
   track the receiver meets), and the code Doppler is res_hz scaled by the
   chip rate over the carrier. Rejects: the residual or its rate recorded
   at t0 instead of at the arrival, the code Doppler at the carrier's
   scale. */
static int
test_arrival_record (void)
{
  for (uint32_t s = 1; s <= 8; s++)
    {
      dp_s415_draw_t d;
      const int      k = (int)(s & 1u);
      DP_REQUIRE (dp_s415_draw (&d, code, k, 4.0, RUN_S, s, NULL) == 0);
      const double t = d.lead_s;
      DP_CHECK (fabs (d.res_hz - dp_air_track_f (&d.track, t)) < 0.05);
      const size_t j     = (size_t)floor (t / DP_PASS_DT);
      const double slope = (d.kf[j + 1] - d.kf[j]) / (d.kt[j + 1] - d.kt[j]);
      DP_CHECK (fabs (d.res_rate_hz_s - slope) < 0.01 + 1e-3 * fabs (slope));
      DP_CHECK (fabs (d.code_doppler_hz
                      - d.res_hz * dp_ccsds_415_chip_rate (d.fc) / d.fc)
                <= 1e-9 * (1.0 + fabs (d.code_doppler_hz)));
      dp_s415_draw_free (&d);
    }
  return 0;
}

/* 7. The level: flat at the stated Es/N0, the emitter's C/N0
   dp_ccsds_415_cn0() of it at both carriers and every grid point, every
   level knot 0. Rejects: a C/N0 off by a dB, a level knot left at the
   pass's slope. */
static int
test_level_is_the_stated_esn0 (void)
{
  for (int k = 0; k < 2; k++)
    for (size_t e = 0; e < N_GRID; e++)
      {
        dp_s415_draw_t d;
        DP_REQUIRE (dp_s415_draw (&d, code, k, grid_esn0[e], RUN_S, 11u, NULL)
                    == 0);
        DP_CHECK (d.em.cn0_dbhz
                  == dp_ccsds_415_cn0 (grid_esn0[e], DP_CCSDS_415_SYM_TEST));
        for (size_t i = 0; i < d.track.n; i++)
          DP_CHECK (d.kl[i] == 0.0);
        dp_s415_draw_free (&d);
      }
  return 0;
}

/* Each part's own draw, read off a draw: the values only that part's
   stream decides. */
typedef struct
{
  uint32_t noise;
  size_t   pass;
  double   u_t, u_tau, lead;
  size_t   frame_off;
} parts_t;

static parts_t
parts_of (const dp_s415_draw_t *d)
{
  /* every drawn pass is in scope (the draw refuses one that is not), so
     the geometry is whole; zeroed so an out-of-scope row reads as no span */
  dp_pass_geo_t g = { 0 };
  if (!dp_pass_geometry (d->row.alt_km, d->row.el_deg, DP_S415_PASS_MASK_DEG,
                         0.0, &g))
    return (parts_t){ 0 };
  const double span = 2.0 * g.tmax - d->kt[d->track.n - 1];
  return (parts_t){
    .noise     = d->noise_seed,
    .pass      = d->pass,
    .u_t       = (d->t0_s + g.tmax) / span,
    .u_tau     = d->tau_max_s > 0.0 ? d->tau_s / d->tau_max_s : 0.0,
    .lead      = d->lead_s,
    .frame_off = d->frame_off,
  };
}

/* The data stream a draw sent: every period's data field, in order. */
static size_t
data_stream (const dp_s415_draw_t *d, uint8_t *out, size_t max)
{
  size_t n = 0;
  for (size_t k = 0; k < d->n_periods; k++)
    {
      size_t off = 0;
      dp_ccsds_415_period (NULL, NULL, d->octets[k], NULL, 0, &off, NULL);
      for (size_t j = 0; j < 8 * d->octets[k] && n < max; j++)
        out[n++] = d->bits[d->period_at[k] + off + j];
    }
  return n;
}

/* 8. Independence: with one part's seed changed (dp_s415_draw_seeded()),
   that part's draw moves and every other part's is the same. A part a
   second part is drawn over is compared through what that part alone
   decides: the start and the age as their uniforms over the range the
   pass sets, the octets and the data over the common prefix. Rejects: two
   parts keyed by one id, a part drawn from another part's stream. */
static int
test_each_part_is_its_own_stream (void)
{
  const uint32_t S = 0x3359u;
  uint32_t       base_s[DP_S415_DRAW_N_PARTS];
  for (int i = 0; i < DP_S415_DRAW_N_PARTS; i++)
    base_s[i] = S;
  dp_s415_draw_t base;
  DP_REQUIRE (dp_s415_draw_seeded (&base, code, 0, 4.0, RUN_S, base_s, NULL)
              == 0);
  const parts_t b  = parts_of (&base);
  uint8_t      *bd = malloc (1u << 16), *pd = malloc (1u << 16);
  DP_REQUIRE (bd && pd);
  const size_t nbd = data_stream (&base, bd, 1u << 16);

  for (int p = 0; p < DP_S415_DRAW_N_PARTS; p++)
    {
      int moved = 0;
      for (uint32_t bump = 1; bump <= 8 && !moved; bump++)
        {
          uint32_t s[DP_S415_DRAW_N_PARTS];
          memcpy (s, base_s, sizeof s);
          s[p] = S + bump;
          dp_s415_draw_t d;
          DP_REQUIRE (dp_s415_draw_seeded (&d, code, 0, 4.0, RUN_S, s, NULL)
                      == 0);
          const parts_t a   = parts_of (&d);
          const size_t  npd = data_stream (&d, pd, 1u << 16);
          const size_t  nd  = npd < nbd ? npd : nbd;
          size_t        no
              = d.n_periods < base.n_periods ? d.n_periods : base.n_periods;
          const int same_noise = a.noise == b.noise;
          const int same_pass  = a.pass == b.pass;
          /* a uniform read back over a range another part sets comes
             back to rounding, not to the bit */
          const int same_t    = fabs (a.u_t - b.u_t) < 1e-12;
          const int same_tau  = fabs (a.u_tau - b.u_tau) < 1e-12;
          const int same_lead = a.lead == b.lead;
          const int same_data = memcmp (pd, bd, nd) == 0;
          int       same_len  = 1;
          for (size_t k = 0; k < no; k++)
            if (d.octets[k] != base.octets[k])
              same_len = 0;
          const int same[DP_S415_DRAW_N_PARTS] = {
            [DP_S415_DRAW_NOISE]   = same_noise,
            [DP_S415_DRAW_DATA]    = same_data,
            [DP_S415_DRAW_LENGTHS] = same_len,
            [DP_S415_DRAW_PASS]    = same_pass,
            [DP_S415_DRAW_T]       = same_t,
            [DP_S415_DRAW_TAU]     = same_tau,
            [DP_S415_DRAW_LEAD]    = same_lead,
            /* frame_off is drawn over the first period, so it is
               LENGTHS's too: compared where the first period is the
               same */
            [DP_S415_DRAW_FIRST_SYM] = (d.period_len[0] == base.period_len[0])
                                           ? a.frame_off == b.frame_off
                                           : 1,
          };
          for (int q = 0; q < DP_S415_DRAW_N_PARTS; q++)
            if (q != p)
              DP_CHECK_MSG (same[q], "a part moved with another's seed");
          moved = !same[p];
          dp_s415_draw_free (&d);
        }
      DP_CHECK_MSG (moved, "a part's own seed moves it");
    }
  free (pd);
  free (bd);
  dp_s415_draw_free (&base);
  return 0;
}

/* 9. The grid: every (carrier, Es/N0 in {4, 5, 6, 7, 8, 10} dB) builds a
   draw, and each has its arrival-at-0 twin, the row stage 2's record
   compares with the validators it replaces: lag_s 0, and every other part
   the drawn sibling's. Rejects: a grid point the draw refuses, a twin that
   moves anything but the arrival. */
static int
test_the_grid_and_its_arrival_at_0_twins (void)
{
  for (int k = 0; k < 2; k++)
    for (size_t e = 0; e < N_GRID; e++)
      {
        dp_s415_draw_t d, z;
        const uint32_t seed = 100u + (uint32_t)(k * 10) + (uint32_t)e;
        DP_REQUIRE (dp_s415_draw (&d, code, k, grid_esn0[e], RUN_S, seed, NULL)
                    == 0);
        dp_s415_draw_fix_t fix = DP_S415_DRAW_FIX_NONE;
        fix.lead_s             = 0.0;
        DP_REQUIRE (dp_s415_draw (&z, code, k, grid_esn0[e], RUN_S, seed, &fix)
                    == 0);
        DP_CHECK (z.em.lag_s == 0.0 && d.em.lag_s > 0.0);
        DP_CHECK (z.t0_s == d.t0_s && z.tau_s == d.tau_s && z.pass == d.pass
                  && z.frame_off == d.frame_off && z.noise_seed == d.noise_seed
                  && z.n_bits == d.n_bits
                  && memcmp (z.bits, d.bits, d.n_bits) == 0
                  && memcmp (z.kf, d.kf, d.track.n * sizeof *d.kf) == 0);
        DP_CHECK (z.em.cn0_dbhz == d.em.cn0_dbhz);
        dp_s415_draw_free (&z);
        dp_s415_draw_free (&d);
      }
  return 0;
}

/* 10. Zero bits are the code alone. The draw sends the gap as zero data
   bits with the window off; the point's emitter sends it as the
   code-only window. Over the gap's 275 symbols the two render the same
   samples, noise off, at the point's sample rate. (The window's chips
   carry the code with a zero data bit, test_wfm_synth_core.c's "the
   window carries the pure code"; this holds the rendered samples equal,
   through the converter and the channel the draw's emitter goes
   through.) Rejects: a zero data bit rendered as -1, a window that
   modulates. */
static int
test_zero_bits_render_as_the_code_only_window (void)
{
  const double fc   = DP_CCSDS_415_FC_LO;
  const double cn0  = dp_ccsds_415_cn0 (4.0, DP_CCSDS_415_SYM_TEST);
  uint8_t     *bits = calloc (2000, 1);
  DP_REQUIRE (bits);
  for (size_t i = DP_CCSDS_415_CODE_ONLY_SYM; i < 2000; i++)
    bits[i] = (uint8_t)(i & 1u);
  /* on the edge: two renders of one scene, compared byte for byte */
  dp_air_emitter_t win
      = dp_s415_emitter (code, fc, 0.0, 0.0, cn0, DP_S415_START_ON_EDGE, 1u);
  win.bits              = bits + DP_CCSDS_415_CODE_ONLY_SYM;
  win.n_bits            = 2000 - DP_CCSDS_415_CODE_ONLY_SYM;
  dp_air_emitter_t zero = win;
  zero.frame_sym        = 0;
  zero.code_only_sym    = 0;
  zero.bits             = bits;
  zero.n_bits           = 2000;

  /* the gap's samples, short of its last symbol, where the band filter's
     tail first reaches the first data symbol */
  const size_t n = (size_t)floor ((DP_CCSDS_415_CODE_ONLY_SYM - 1.0)
                                  / DP_CCSDS_415_SYM_TEST * DP_CCSDS_415_FS);
  dp_air_t     a, b;
  float _Complex *xa = malloc (n * sizeof *xa), *xb = malloc (n * sizeof *xb);
  DP_REQUIRE (xa && xb);
  DP_REQUIRE (dp_air_init (&a, &win, 1, DP_CCSDS_415_FS, NAN, 0u, n));
  DP_REQUIRE (dp_air_init (&b, &zero, 1, DP_CCSDS_415_FS, NAN, 0u, n));
  DP_REQUIRE (dp_air_next (&a, xa, n) != 0);
  DP_REQUIRE (dp_air_next (&b, xb, n) != 0);
  DP_CHECK_MSG (memcmp (xa, xb, n * sizeof *xa) == 0,
                "zero bits render as the code-only window");
  dp_air_free (&a);
  dp_air_free (&b);
  free (xb);
  free (xa);
  free (bits);
  return 0;
}

/* What a set of starts covers, read off dp_air's truth on built scenes: how
   many twentieths of a symbol the sample a fixed time after the start lies in,
   how many of the code's 1,023 chips the next symbol edge falls in, and how
   many starts have a symbol edge in the middle half of a code period's length
   opened at that sample. */
#define PARTS 20
#define N_STARTS 400u
typedef struct
{
  unsigned sym;  /* a bit a twentieth of the symbol          */
  unsigned edge; /* a bit a twentieth of the code period     */
  size_t   mid;  /* starts with an edge in mid first period  */
} cover_t;

static int
cover_of (double fc, double lag_s, size_t frames, cover_t *c)
{
  /* past the longest start, a symbol, and the front end's delay */
  const uint64_t at
      = (uint64_t)(2.0 / DP_CCSDS_415_SYM_TEST * DP_CCSDS_415_FS);
  memset (c, 0, sizeof *c);
  for (uint32_t s = 1; s <= N_STARTS; s++)
    {
      dp_air_emitter_t e
          = dp_s415_emitter (code, fc, 0.0, 0.0, 60.0, lag_s, s);
      e.frame_off = !frames ? 0
                            : dp_s415_start_sym (s)
                                  % (frames * DP_CCSDS_415_FRAME_SYM);
      dp_air_t a;
      DP_REQUIRE (dp_air_init (&a, &e, 1, DP_CCSDS_415_FS, NAN, 0u, 4096));
      const dp_air_truth_t t   = dp_air_truth (&a, 0, at);
      const double         cps = a.syn[0]->chips_per_symbol;
      DP_REQUIRE (!isnan (t.code_chips));
      const double in_sym = t.tx_chips - ceil ((double)t.symbol * cps);
      c->sym |= 1u << (int)fmin (PARTS * in_sym / cps, PARTS - 1);
      /* the next edge, a whole chip, by its place in the code */
      const double next = ceil ((double)(t.symbol + 1) * cps);
      const double at_c = fmod (next, (double)DP_CCSDS_415_SF);
      c->edge |= 1u << (int)(PARTS * at_c / DP_CCSDS_415_SF);
      /* a period the receiver opens at `at`, on its own clock */
      const double into = (next - t.tx_chips) / DP_CCSDS_415_SF;
      c->mid += into > 0.25 && into < 0.75;
      dp_air_free (&a);
    }
  return 0;
}

static int
bits_set (unsigned m)
{
  int n = 0;
  for (; m; m &= m - 1u)
    n++;
  return n;
}

/* 12. The start of a plain emitter (dp_s415_start_s() and dp_s415_start_sym(),
   doppler#4047): over N_STARTS seeds a sample a fixed time in lies in every
   twentieth of a symbol, the edges fall in every twentieth of a code period,
   and some starts put an edge in the middle half of a code period, where it
   cancels that period's sum (doppler#4044). Rejects: the start fixed on the
   edge, which leaves one place in the symbol; the symbol fixed, which leaves
   the edges the first symbols'; and at 2.8 GHz the symbol drawn over one
   frame, which misses some twentieths. All three are run here. */
static int
test_the_start_covers_a_symbol (void)
{
  const double fcs[2] = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  for (int k = 0; k < 2; k++)
    {
      cover_t c, edge, sym0, one;
      DP_REQUIRE (cover_of (fcs[k], DP_S415_START_DRAWN, 2, &c) == 0);
      DP_REQUIRE (cover_of (fcs[k], DP_S415_START_ON_EDGE, 2, &edge) == 0);
      DP_REQUIRE (cover_of (fcs[k], DP_S415_START_DRAWN, 0, &sym0) == 0);
      DP_REQUIRE (cover_of (fcs[k], DP_S415_START_DRAWN, 1, &one) == 0);
      printf ("  %.1f GHz drawn: symbol %d, edges %d of %d, mid %zu of %u; on "
              "the edge: symbol %d; symbol 0: edges %d; one frame: edges %d\n",
              fcs[k] / 1e9, bits_set (c.sym), bits_set (c.edge), PARTS, c.mid,
              N_STARTS, bits_set (edge.sym), bits_set (sym0.edge),
              bits_set (one.edge));
      DP_CHECK_MSG (bits_set (c.sym) == PARTS, "every place in a symbol");
      DP_CHECK_MSG (bits_set (c.edge) == PARTS, "every edge place");
      DP_CHECK_MSG (c.mid > 0, "some starts hold an edge in mid period");
      DP_CHECK_MSG (bits_set (edge.sym) == 1, "a fixed start is one place");
      DP_CHECK_MSG (bits_set (sym0.edge) < PARTS, "a fixed symbol misses");
      DP_CHECK_MSG (k == 0 || bits_set (one.edge) < PARTS,
                    "one frame misses edge places at 2.8 GHz");
    }
  return 0;
}

/* 13. A start is named or is a lag: the two names, a lag above 0 as itself,
   and nothing else. A bare 0, a NAN and a lag added to a name all come out
   NAN, and dp_air_init() refuses the scene. Rejects: a name added to and used
   as a lag, an edge start nobody named. */
static int
test_a_start_is_named_or_a_lag (void)
{
  const double sym = 1.0 / DP_CCSDS_415_SYM_TEST;
  for (uint32_t s = 1; s <= 64; s++)
    {
      const double d = dp_s415_lag_s (DP_S415_START_DRAWN, s);
      DP_CHECK (d == dp_s415_start_s (s) && d >= 0.0 && d < sym);
    }
  DP_CHECK (dp_s415_lag_s (DP_S415_START_ON_EDGE, 1u) == 0.0);
  DP_CHECK (dp_s415_lag_s (0.3, 1u) == 0.3);
  const double chip  = 1.0 / dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_HI);
  const double bad[] = { 0.0,
                         -chip,
                         NAN,
                         DP_S415_START_DRAWN + chip,
                         DP_S415_START_DRAWN + 1.0,
                         DP_S415_START_ON_EDGE + chip,
                         DP_S415_START_DRAWN + DP_S415_START_ON_EDGE };
  for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
    {
      dp_air_emitter_t e = dp_s415_emitter (code, DP_CCSDS_415_FC_LO, 0.0, 0.0,
                                            60.0, bad[i], 1u);
      dp_air_t         a;
      DP_CHECK_MSG (isnan (e.lag_s), "not a start");
      DP_CHECK_MSG (!dp_air_init (&a, &e, 1, DP_CCSDS_415_FS, NAN, 0u, 4096),
                    "the scene refuses it");
    }
  return 0;
}

/* 14. A frame is found from its own bits: at its opening's first bit, in
   either polarity, with the length it carries and its check. A failed check
   leaves the place alone, a length no frame has and a stream that ends early
   are said so, and nothing is found in a gap. Rejects: a search with no span,
   which stops in the acquisition sequence; a place chosen by the check. */
static int
test_a_frame_is_found_from_its_own_bits (void)
{
  enum
  {
    OCTETS = 9
  };
  static uint8_t s[2048], t[2048];
  uint8_t        data[8 * OCTETS];
  uint32_t       rng = 3978u;
  for (size_t i = 0; i < sizeof data; i++)
    data[i] = dp_uni (&rng) < 0.5;
  size_t       data_at = 0;
  const size_t n
      = dp_ccsds_415_period (NULL, data, OCTETS, s, sizeof s, &data_at, NULL);
  DP_CHECK (n > 0);
  const size_t         open    = DP_CCSDS_415_CODE_ONLY_SYM;
  dp_syncword_state_t *opening = dp_s415_opening ();
  DP_REQUIRE (opening != NULL);
  const int tol = dp_syncword_max_errors_for (opening, sizeof s, 1e-6);
  DP_REQUIRE (tol > 0);
  dp_s415_frame_hit_t h;
#define FIND(bits, len)                                                       \
  dp_s415_find_frame (opening, bits, len, (uint32_t)tol, &h)
  for (int inv = 0; inv < 2; inv++)
    {
      for (size_t i = 0; i < n; i++)
        t[i] = (uint8_t)(s[i] ^ inv);
      DP_CHECK (FIND (t, n) && h.at == open && h.inverted == inv);
      DP_CHECK (h.octets == OCTETS + 7u && h.fecf == 1);
      t[data_at + 3] ^= 1;
      DP_CHECK (FIND (t, n) && h.at == open && h.fecf == 0);
    }
  /* a wrong first bit in the opening: the repeats two later fit it less */
  memcpy (t, s, n);
  t[open] ^= 1;
  DP_CHECK (FIND (t, n) && h.at == open && h.fecf == 1);
  /* the stream ends inside the frame, and inside its length field */
  DP_CHECK (FIND (s, n - 1) && h.octets == OCTETS + 7u && h.fecf == -1);
  DP_CHECK (FIND (s, open + DP_S415_KNOWN_BITS + 4) && h.octets == 0
            && h.fecf == -1);
  /* a length field of zeros is one octet: shorter than a header */
  memcpy (t, s, n);
  memset (t + open + DP_S415_KNOWN_BITS, 0, 10);
  DP_CHECK (FIND (t, n) && h.at == open && h.octets == 0 && h.fecf == 0);
  DP_CHECK (!FIND (s, open));
#undef FIND
  dp_syncword_destroy (opening);
  return 0;
}

static int
cmp_rate (const void *a, const void *b)
{
  const double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

/* How fast a drawn run moves, against R_env: a draw bounds its prediction's
   age over the run, so its rate can pass what R_env allows a prediction that
   stays in the span from rise to set. The design page (section 1.8) and
   dp_s415_test.h quote what this prints. Seeds 1 to N, the carriers by
   turns; no largest value, which is the seeds' and not the draw's. */
static int
test_how_fast_a_drawn_run_moves (void)
{
  enum
  {
    N = 300
  };
  static double r[N];
  const double  env = dp_s415_r_env ();
  for (int secs = 10; secs <= 60; secs += 50)
    {
      size_t over = 0;
      for (uint32_t s = 1; s <= N; s++)
        {
          dp_s415_draw_t d;
          DP_REQUIRE (dp_s415_draw (&d, code, s & 1u, 4.0, secs, s, NULL)
                      == 0);
          double m = 0.0;
          for (size_t i = 1; i < d.track.n; i++)
            m = fmax (m, fabs (d.kf[i] - d.kf[i - 1]) / DP_PASS_DT);
          r[s - 1] = m;
          over += m > env;
          dp_s415_draw_free (&d);
        }
      qsort (r, N, sizeof *r, cmp_rate);
      printf ("  a drawn run's largest rate, %d draws of %d s, seeds 1 to %d: "
              "median %.1f Hz/s, 90%% %.1f, 99%% %.1f; %.0f%% pass R_env "
              "(%.0f)\n",
              N, secs, N, r[N / 2], r[N * 9 / 10], r[N * 99 / 100],
              100.0 * (double)over / N, env);
      DP_CHECK_MSG (r[N / 2] < env && r[N * 99 / 100] > env,
                    "R_env is past most draws and not all of them");
    }
  return 0;
}

int
main (void)
{
  dp_dsss_gold_1023 (code); /* the point's code family */
  DP_CHECK (test_f_at_is_the_range_rate () == 0);
  DP_CHECK (test_arrival_is_the_drawn_lead_in () == 0);
  DP_CHECK (test_first_symbol_is_inside_the_first_period () == 0);
  DP_CHECK (test_every_period_reads_back () == 0);
  DP_CHECK (test_track_is_the_residual_within_the_span () == 0);
  DP_CHECK (test_tau_max_holds_at_every_rise () == 0);
  DP_CHECK (test_arrival_record () == 0);
  DP_CHECK (test_level_is_the_stated_esn0 () == 0);
  DP_CHECK (test_each_part_is_its_own_stream () == 0);
  DP_CHECK (test_the_grid_and_its_arrival_at_0_twins () == 0);
  DP_CHECK (test_zero_bits_render_as_the_code_only_window () == 0);
  DP_CHECK (test_the_start_covers_a_symbol () == 0);
  DP_CHECK (test_a_start_is_named_or_a_lag () == 0);
  DP_CHECK (test_a_frame_is_found_from_its_own_bits () == 0);
  DP_CHECK (test_how_fast_a_drawn_run_moves () == 0);
  DP_TEST_END ("test_dp_s415_draw");
}
