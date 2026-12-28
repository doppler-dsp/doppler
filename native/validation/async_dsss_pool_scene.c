/**
 * @file async_dsss_pool_scene.c
 * @brief Twelve satellite passes over one pool of ten receivers at the
 *        415.1-B-1 point: what each receiver holds, against the truth
 *        (docs/design/pool-constellation-scene.md).
 *
 * THE SCENE. Every emitter flies the same pass, one of the table's
 * (dp_s415_pass_table(), async-dsss-receiver.md §1.8): the widest range
 * sweep its carrier has, 850 km at 2.2 GHz and 1,050 km at 2.8. All send
 * one code. An emitter's level is its slant range's, Es/N0 4 dB at the
 * 10-degree mask unless `--esn0` says otherwise, so one transmitter power for
 * every altitude is not covered. Its Doppler is what an ephemeris `dt` early
 * or late leaves, f(t) - f(t - dt), dt drawn over the range that keeps it
 * within DP_CCSDS_415_SPAN_HZ. The first ten rise a tenth of a pass apart,
 * each PS_GAP_S or less late. The 11th rises soon after the 1st sets, about
 * when the pool frees its slot (PS_HOLD_S), and the 12th later after the 2nd
 * (ps_schedule()). Never more than ten are up.
 *
 * TWO ASSUMPTIONS. The sources share one frame clock, so their code-only
 * gaps line up: an emitter that rises joins the frame where it then is,
 * less the path delay at its rise (ps_frame_sym()). The scene header sets a
 * frame's start once and its channel carries the residual Doppler alone, so
 * the delay does not follow the range over a pass. Every pass rises at the
 * same range, so the gaps line up to a symbol here, where on the link they
 * would differ by up to 16 symbols at 2.2 GHz and 18 at 2.8. The code phase
 * is NOT shared: it is drawn for each emitter, since a common start would
 * put all twelve on one phase.
 *
 * THE RENDER. Each emitter is a dp_air_test.h scene of its own, without
 * noise, and the noise is one more; the parts are rendered on any number of
 * threads and summed in one fixed order, so the stream is the same bytes at
 * every thread count (--check). A part exists only from the block its
 * emitter rises in to the block it sets in.
 *
 * THE SCORER (ps_step()) reads the truth and the receivers' public status at
 * the end of each group of code periods, the pool's own control step, and
 * holds no rule of the pool's. A receiver holds an emitter when it tracks
 * within DP_CORRELATOR_SAME_PHASE_CHIPS of its code phase; between two that
 * near, the closer carrier decides and the time is counted `shared`. What
 * the receiver SENDS OUT is checked apart from that, against every
 * emitter's own bits (ps_verdict()).
 *
 * A WINDOW OF THE CONSTELLATION (`--window`) puts real satellites in the
 * passes' place: those of constellation.h that are up in it, with their own
 * ranges, levels, timing errors and code phases, at whatever number is up.
 * There the gaps line up at each one's rise, by its own range. The report adds
 * what each was without `locked` for (ps_why_name).
 *
 * Nothing the pool does is asserted: the run is a report. --check holds the
 * instrument only: the render, the schedule and the scorer's controls.
 *
 * Output, CSV blocks: geometry, emitters, tenures (a receiver from its seed
 * to its release), reuse (the slot each set leaves, and the rise after it)
 * and crossings (two emitters within a chip).
 *
 * Usage:  validate_async_dsss_pool_scene [--check] [--carrier 2.2|2.8]
 *             [--seed N] [--threads N] [--from S] [--to S]
 *   --from / --to  a window of the scene, s: a cold pool, the emitters
 *                  already up on the air from its first sample.
 *   --window S [--length S] [--lat DEG] [--age 0|1] [--draw N]
 *             [--orbits FILE] [--timing FILE]
 *                  the constellation from S on, as
 *                  validate_async_dsss_pool_constellation --tracks --from S
 *                  has it.
 */
#include "constellation.h"
#include "doppler/async_dsss_pool/async_dsss_pool_core.h"
#include "doppler/correlator/correlator_core.h"
#include "doppler/dp_parallel.h"
#include "dp_air_test.h"
#include "dp_ber_test.h"
#include "dp_dsss_test.h"
#include "dp_s415_test.h"
#include "dp_test.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/** Both tables, from the build (native/validation/CMakeLists.txt). */
#ifndef CC_DATA_DIR
#error "CC_DATA_DIR is the directory of the two tables"
#endif

/** Emitters, the most up at once, and the pool's receivers. */
#define PS_K 12
/** The most a window of the constellation has. */
#define PS_MAX 48
#define PS_UP 10
#define PS_RX 10
/** The first ten rises' drawn delay, s. */
#define PS_GAP_S 3.0
/** The 11th's rise after the 1st's set, and the 12th's after the 2nd's, s:
 *  the first may find the slot still held, the second never does. */
#define PS_SOON_LO 0.0
#define PS_SOON_HI 1.5
#define PS_LATE_LO 2.5
#define PS_LATE_HI 3.0
/** How long the pool keeps a receiver whose flags are down, s, and its
 *  refine: fade_hold_s and refine as Ccsds415Pool ships them
 *  (objects/async_dsss_pool.toml). */
#define PS_HOLD_S DP_CCSDS_415_FADE_HOLD_S
#define PS_REFINE true
/** Es/N0 at the mask, dB, unless `--esn0` gives another: the design floor. */
#define PS_MASK_ESN0_DB 4.0
/** Groups rendered at once. */
#define PS_GROUPS 8u
/** A track's knot spacing, s. */
#define PS_KNOT_S 1.0
/** Symbols a verdict reads, one frame, and the latencies it tries, from the
 *  symbol on the air at the window's end back. */
#define PS_WIN ((long)DP_CCSDS_415_FRAME_SYM)
#define PS_LAGS 250L
/** The verdict's line: the output is an emitter's when at most this share of
 *  the window is wrong, after a flip of the whole window's sign. The floor's
 *  own error rate is 0.012, and another emitter's data differs in half of
 *  the 725 data symbols. */
#define PS_ERR 0.1
/** A crossing is followed from here in, chips: a release can come before the
 *  truth is within one, the receivers' own phases being estimates. */
#define PS_NEAR 2.0
#define PS_SAME ((double)DP_CORRELATOR_SAME_PHASE_CHIPS)

/** This validator's drawn fields, after dp_s415_test.h's. */
enum
{
  PS_DRAW_GAP = DP_S415_DRAW_START_SYM + 1,
  PS_DRAW_DT,
  PS_DRAW_CODE
};

/* ── The schedule ───────────────────────────────────────────────────────── */

typedef struct
{
  double   rise, set; /* scene time, s */
  double   dt;        /* the ephemeris error, s */
  uint32_t seed;
  double   code0;    /* its code phase against the frame clock at its rise,
                        chips */
  double    rise_km; /* its range there */
  cn_pass_t orbit;   /* a window's own satellite */
  int       id;
} ps_pass_t;

typedef struct
{
  double        fc, alt_km, el_deg, dur_s, mask_km, dt_max;
  double        esn0_db; /* every emitter's Es/N0 at the mask */
  dp_pass_geo_t g;
  int           k;      /* emitters */
  int           orbits; /* they are the constellation's, not one pass */
  ps_pass_t     e[PS_MAX];
  double        end_s;
} ps_scene_t;

/* The residual Doppler of emitter `i`, Hz, `t` s after its rise. */
static double
ps_f (const ps_scene_t *s, int i, double t)
{
  if (s->orbits)
    return cn_f (&s->e[i].orbit, s->fc, s->e[i].rise + t);
  const double p = t - s->g.tmax;
  return dp_pass_f_at (&s->g, s->fc, p)
         - dp_pass_f_at (&s->g, s->fc, p - s->e[i].dt);
}

/* The chips its code has gained on the frame clock since its rise: the
   residual Doppler's integral, the range the steering left out, at the chip
   rate. */
static double
ps_gain (const ps_scene_t *s, int i, double t)
{
  const cn_pass_t *o = &s->e[i].orbit;
  if (s->orbits)
    return cn_chips (o, s->fc, o->rise + t) - cn_chips (o, s->fc, o->rise);
  const double p = t - s->g.tmax, p0 = -s->g.tmax, dt = s->e[i].dt;
  const double km
      = (dp_pass_range_at (&s->g, p) - dp_pass_range_at (&s->g, p - dt))
        - (dp_pass_range_at (&s->g, p0) - dp_pass_range_at (&s->g, p0 - dt));
  return -km / DP_PASS_C_KMS * dp_ccsds_415_chip_rate (s->fc);
}

/* Its level over the mask's, dB, `t` s after its rise. */
static double
ps_lvl (const ps_scene_t *s, int i, double t)
{
  if (s->orbits)
    return cn_level (&s->e[i].orbit, s->mask_km, s->e[i].rise + t);
  return 20.0 * log10 (s->mask_km / dp_pass_range_at (&s->g, t - s->g.tmax));
}

/* The largest |residual| of a pass at error `dt`, Hz. */
static double
ps_f_peak (ps_scene_t *s, double dt)
{
  double pk  = 0.0;
  s->e[0].dt = dt;
  for (double t = 0.0; t <= s->dur_s; t += 0.5)
    pk = fmax (pk, fabs (ps_f (s, 0, t)));
  return pk;
}

/* The scene at carrier 0 or 1: the pass, then who rises when. The rise times
   are set here and nowhere else. */
static int
ps_schedule (ps_scene_t *s, int carrier, uint32_t seed)
{
  dp_s415_pass_row_t rows[64];
  const size_t       n    = dp_s415_pass_table (rows, 64);
  const double       fc   = carrier ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
  int                best = -1;
  DP_REQUIRE (n <= 64);
  for (size_t r = 0; r < n; r++)
    if (rows[r].fc_hz == fc
        && (best < 0
            || rows[r].mask_km / rows[r].peak_km
                   > rows[best].mask_km / rows[best].peak_km))
      best = (int)r;
  DP_REQUIRE (best >= 0);
  memset (s, 0, sizeof *s);
  s->k       = PS_K;
  s->fc      = fc;
  s->esn0_db = PS_MASK_ESN0_DB;
  s->alt_km  = rows[best].alt_km;
  s->el_deg  = rows[best].el_deg;
  s->dur_s   = rows[best].dur_s;
  s->mask_km = rows[best].mask_km;
  DP_REQUIRE (dp_pass_geometry (s->alt_km, s->el_deg, DP_S415_PASS_MASK_DEG,
                                0.0, &s->g));
  /* both signs of dt, so the smaller of the two limits */
  double lo = 0.0, hi = 10.0;
  for (int i = 0; i < 40; i++)
    {
      const double m  = 0.5 * (lo + hi);
      const double pk = fmax (ps_f_peak (s, m), ps_f_peak (s, -m));
      if (pk <= DP_CCSDS_415_SPAN_HZ)
        lo = m;
      else
        hi = m;
    }
  s->dt_max = lo;
  for (int i = 0; i < PS_K; i++)
    {
      ps_pass_t *e = &s->e[i];
      e->seed      = seed * 100u + (uint32_t)i;
      e->dt = dp_wfm_draw_range (e->seed, 0u, 0, 0, 0, PS_DRAW_DT, -s->dt_max,
                                 s->dt_max);
      e->code0 = (size_t)dp_wfm_draw_range (e->seed, 0u, 0, 0, 0, PS_DRAW_CODE,
                                            0.0, (double)DP_CCSDS_415_SF);
      const double u
          = dp_wfm_draw_range (e->seed, 0u, 0, 0, 0, PS_DRAW_GAP, 0.0, 1.0);
      if (i < PS_UP)
        e->rise = i * s->dur_s / PS_UP + u * PS_GAP_S;
      else if (i == PS_UP)
        e->rise = s->e[0].set + PS_SOON_LO + u * (PS_SOON_HI - PS_SOON_LO);
      else
        e->rise = s->e[1].set + PS_LATE_LO + u * (PS_LATE_HI - PS_LATE_LO);
      e->rise_km = s->mask_km;
      e->set     = e->rise + s->dur_s;
      s->end_s   = fmax (s->end_s, e->set);
    }
  /* past the last set, long enough to see its slot freed */
  s->end_s += 3.0 * PS_HOLD_S;
  return 0;
}

/* Where the sources' one frame clock is at receive time `t`, in symbols,
   through emitter i's path delay at its rise. */
static double
ps_frame_sym (const ps_scene_t *s, int i, double t)
{
  return (t - s->e[i].rise_km / DP_PASS_C_KMS) * DP_CCSDS_415_SYM;
}

/* The same within a frame, [0, 1000): under 275 is the code-only gap. */
static double
ps_frame_pos (const ps_scene_t *s, int i, double t)
{
  const double f = DP_CCSDS_415_FRAME_SYM, n = ps_frame_sym (s, i, t);
  return n - f * floor (n / f);
}

/* Emitters up at `t`. */
static int
ps_n_up (const ps_scene_t *s, double t)
{
  int n = 0;
  for (int i = 0; i < s->k; i++)
    n += t >= s->e[i].rise && t < s->e[i].set;
  return n;
}

/* The window [from, to) of the constellation: every satellite up in it, with
   the errors and phases the count draws for them. `s` has its carrier and
   level; the passes are numbered as cn_passes() has them. */
static int
ps_window (ps_scene_t *s, const cn_tables_t *c, double lat_deg, int age,
           uint32_t seed, uint32_t draw, double from, double to, int threads)
{
  const double rc = dp_ccsds_415_chip_rate (s->fc), f = DP_CCSDS_415_FRAME_SYM;
  const double sf = (double)DP_CCSDS_415_SF;
  size_t       n;
  cn_pass_t   *q = cn_passes (c, lat_deg, to, &n, threads);
  s->orbits      = 1;
  s->k           = 0;
  s->mask_km     = cn_ref_km (c);
  s->end_s       = to;
  for (size_t j = 0; j < n; j++)
    {
      if (q[j].set <= from)
        continue;
      DP_REQUIRE_MSG (s->k < PS_MAX, "the window's satellites fit");
      const int  i = s->k++;
      ps_pass_t *e = &s->e[i];
      cn_draw (&q[j], c, s->fc, age, 0.0, seed, draw, j);
      *e = (ps_pass_t){ .rise    = q[j].rise,
                        .set     = q[j].set,
                        .dt      = q[j].dt,
                        .seed    = seed * 100u + (uint32_t)i,
                        .rise_km = cn_range (&q[j], q[j].rise),
                        .orbit   = q[j],
                        .id      = c->orbit[q[j].sat].id };
      /* the count's phase is against a clock of chips from time 0. Here the
         code starts with a symbol, on the chip that has in its frame, so it
         is what is left of that clock's phase there. */
      const double sym = floor (ps_frame_sym (s, i, e->rise)) + 1.0;
      const double at  = sym / DP_CCSDS_415_SYM + e->rise_km / DP_PASS_C_KMS;
      const double c0  = fmod (rc * at, sf) + q[j].chip0
                         - ceil (fmod (sym, f) * rc / DP_CCSDS_415_SYM);
      e->code0         = c0 - sf * floor (c0 / sf);
    }
  free (q);
  return 0;
}

/* ── The render ─────────────────────────────────────────────────────────── */

/* One emitter's own scene, on a clock that starts at sample k0. */
typedef struct
{
  dp_air_t       air;
  dp_air_track_t track;
  double        *knots;
  uint8_t       *bits;
  uint8_t        code[DP_CCSDS_415_SF]; /* the one code, from code0 */
  size_t         code0; /* its emitter's, moved on to the part's start */
  uint64_t       k0;
  int            built, live;
} ps_part_t;

typedef struct
{
  const ps_scene_t *s;
  const uint8_t    *code;
  double            from;
  size_t            block;
  uint64_t          k; /* samples rendered */
  ps_part_t         p[PS_MAX];
  dp_air_t          noise;
  float _Complex   *buf; /* s->k + 1 rows of block, the noise last */
  float _Complex   *x;
  int               bad[PS_MAX + 1];
  dp_pool_t        *workers;
} ps_render_t;

/* The chips to roll emitter i's code by when its part starts at `t0`, on the
   frame clock's symbol `sym`, and not at its rise. Three things move: the
   chips sent since, the chip the synth starts on, which is its place in the
   frame's, and what the leftover Doppler has gained. */
static double
ps_moved (const ps_scene_t *s, int i, double t0, double sym)
{
  const double cps = dp_ccsds_415_chip_rate (s->fc) / DP_CCSDS_415_SYM;
  const double at  = floor (ps_frame_sym (s, i, s->e[i].rise)) + 1.0;
  const double f   = (double)DP_CCSDS_415_FRAME_SYM;
  if (t0 <= s->e[i].rise)
    return 0.0;
  return fmod ((sym - at) * cps + ceil (fmod (at, f) * cps)
                   - ceil (fmod (sym, f) * cps)
                   + ps_gain (s, i, t0 - s->e[i].rise),
               (double)DP_CCSDS_415_SF);
}

/* Build emitter `i`, its clock starting with the block about to be made. */
static int
ps_part_build (ps_render_t *r, int i)
{
  const ps_scene_t *s  = r->s;
  const ps_pass_t  *e  = &s->e[i];
  ps_part_t        *p  = &r->p[i];
  const double      t0 = r->from + (double)r->k / DP_CCSDS_415_FS;
  /* the first whole symbol of the shared clock from its rise, or from here */
  const double sym = floor (ps_frame_sym (s, i, fmax (e->rise, t0))) + 1.0;
  const double lag = sym / DP_CCSDS_415_SYM + e->rise_km / DP_PASS_C_KMS - t0;
  const size_t n   = (size_t)ceil ((e->set - t0) / PS_KNOT_S) + 2;
  const size_t n_sym = (size_t)((e->set - t0) * DP_CCSDS_415_SYM)
                       + (size_t)4 * DP_CCSDS_415_FRAME_SYM;
  p->knots           = dp_xmallocn (3 * n, sizeof *p->knots);
  p->bits            = dp_xmalloc (n_sym);
  for (size_t j = 0; j < n; j++)
    {
      const double t      = (double)j * PS_KNOT_S;
      p->knots[j]         = t;
      p->knots[n + j]     = ps_f (s, i, t0 + t - e->rise);
      p->knots[2 * n + j] = ps_lvl (s, i, t0 + t - e->rise);
    }
  for (size_t j = 0; j < n_sym; j++)
    p->bits[j]
        = dp_wfm_draw_range (e->seed, 0u, 0, 0, j, DP_S415_DRAW_DATA, 0.0, 2.0)
          >= 1.0;
  /* a window opens on the phases the scene has there, to a chip */
  const double phase = e->code0 + ps_moved (s, i, t0, sym);
  const double roll = ceil (phase), sf = (double)DP_CCSDS_415_SF;
  p->code0 = (size_t)(roll - sf * floor (roll / sf));
  for (size_t j = 0; j < DP_CCSDS_415_SF; j++)
    p->code[j] = r->code[(j + p->code0) % DP_CCSDS_415_SF];
  p->track = (dp_air_track_t){ p->knots, p->knots + n, p->knots + 2 * n, n };
  /* the code rolls by whole chips, and the rest of one is a later start */
  dp_air_emitter_t a = dp_s415_emitter (
      p->code, s->fc, 0.0, 0.0, dp_ccsds_415_cn0 (s->esn0_db),
      lag + (roll - phase) / dp_ccsds_415_chip_rate (s->fc), e->seed);
  a.frame_off = (size_t)(sym
                         - DP_CCSDS_415_FRAME_SYM
                               * floor (sym / DP_CCSDS_415_FRAME_SYM));
  a.bits      = p->bits;
  a.n_bits    = n_sym;
  a.off_s     = e->set - t0;
  a.track     = &p->track;
  p->k0       = r->k;
  p->built = p->live = 1;
  /* no noise, so an amplitude of 1: the level against the noise part's
     reference, which is the same C/N0 */
  return dp_air_init (&p->air, &a, 1, DP_CCSDS_415_FS, NAN, 0, r->block);
}

/* The scene header logs its channel's position every block of a track, for a
   truth asked about any past sample. The scorer asks about the last block
   only, so older entries go: 16 bytes each, 8,000 a second. */
static void
ps_part_trim (ps_part_t *p, size_t block)
{
  dp_air_t      *a    = &p->air;
  const uint64_t past = a->n_out > 2 * block ? a->n_out - 2 * block : 0;
  size_t         d    = 0;
  while (d + 2 < a->n_lag[0] && a->lag_at[0][d + 1] < past)
    d++;
  a->n_lag[0] -= d;
  memmove (a->lag_at[0], a->lag_at[0] + d, a->n_lag[0] * sizeof *a->lag_at[0]);
  memmove (a->lag_s[0], a->lag_s[0] + d, a->n_lag[0] * sizeof *a->lag_s[0]);
}

static void
ps_render_one (size_t i, void *ctx)
{
  ps_render_t    *r = ctx;
  float _Complex *y = r->buf + i * r->block;
  if (i == (size_t)r->s->k)
    r->bad[i] = !dp_air_next (&r->noise, y, r->block);
  else if (r->p[i].live)
    {
      r->bad[i] = !dp_air_next (&r->p[i].air, y, r->block)
                  || dp_air_data_ended (&r->p[i].air);
      ps_part_trim (&r->p[i], r->block);
    }
}

#define PS_SLICES 16u
/* A slice of the sum, every sample's terms in one order: the noise, then the
   emitters by number. */
static void
ps_sum_slice (size_t q, void *ctx)
{
  ps_render_t *r = ctx;
  const size_t a = q * r->block / PS_SLICES,
               b = (q + 1) * r->block / PS_SLICES;
  memcpy (r->x + a, r->buf + (size_t)r->s->k * r->block + a,
          (b - a) * sizeof *r->x);
  for (int i = 0; i < r->s->k; i++)
    if (r->p[i].live)
      for (size_t j = a; j < b; j++)
        r->x[j] += r->buf[(size_t)i * r->block + j];
}

static int
ps_render_init (ps_render_t *r, const ps_scene_t *s, const uint8_t *code,
                double from, size_t block, uint32_t seed, int threads)
{
  memset (r, 0, sizeof *r);
  r->s       = s;
  r->code    = code;
  r->from    = from;
  r->block   = block;
  r->buf     = dp_xmallocn (((size_t)s->k + 1) * block, sizeof *r->buf);
  r->x       = dp_xmallocn (block, sizeof *r->x);
  r->workers = dp_pool_create (dp_threads_resolve (threads, (size_t)s->k + 1));
  return dp_air_init (&r->noise, NULL, 0, DP_CCSDS_415_FS,
                      dp_ccsds_415_cn0 (s->esn0_db), seed, block);
}

/* The next block into r->x; 0 on a refusal. */
static int
ps_render_next (ps_render_t *r)
{
  const double t0 = r->from + (double)r->k / DP_CCSDS_415_FS;
  const double t1 = t0 + (double)r->block / DP_CCSDS_415_FS;
  for (int i = 0; i < r->s->k; i++)
    {
      const ps_pass_t *e = &r->s->e[i];
      if (!r->p[i].built && e->rise < t1 && e->set > t0
          && !ps_part_build (r, i))
        return 0;
      if (r->p[i].live && e->set <= t0)
        r->p[i].live = 0;
    }
  dp_pool_run (r->workers, (size_t)r->s->k + 1, ps_render_one, r);
  dp_pool_run (r->workers, PS_SLICES, ps_sum_slice, r);
  r->k += r->block;
  for (int i = 0; i <= r->s->k; i++)
    if (r->bad[i])
      return 0;
  return 1;
}

static void
ps_render_free (ps_render_t *r)
{
  for (int i = 0; i < r->s->k; i++)
    if (r->p[i].built)
      {
        dp_air_free (&r->p[i].air);
        free (r->p[i].knots);
        free (r->p[i].bits);
      }
  dp_air_free (&r->noise);
  dp_pool_destroy (r->workers);
  free (r->buf);
  free (r->x);
}

/* ── The scorer ─────────────────────────────────────────────────────────── */

/* What is on the air at a step, and what a receiver says there. */
typedef struct
{
  int    up;
  double code, car; /* chips, Hz */
} ps_em_obs_t;

typedef struct
{
  int      state, locked;
  uint64_t state_samples;
  double   chip, car;
} ps_rx_obs_t;

typedef struct
{
  double      t, dt; /* the step's end and length, s */
  ps_em_obs_t em[PS_MAX];
  ps_rx_obs_t rx[PS_RX];
  uint64_t    released[3]; /* lost, duplicate, ghost: the pool's counts */
} ps_obs_t;

/* How a tenure ended: PS_END_LOST to _GHOST are ps_obs_t.released's order. */
enum
{
  PS_END_LOST,
  PS_END_DUP,
  PS_END_GHOST,
  PS_END_MIXED,    /* two kinds of release in one step */
  PS_END_DECLINED, /* no release counted: its refine gave the seed up */
  PS_END_OPEN      /* still held at the end of the run */
};
static const char *const ps_end_name[]
    = { "lost", "duplicate", "ghost", "mixed", "declined", "open" };

typedef struct
{
  int    rx, end;
  double t0, t1;     /* s; t1 NAN while open */
  int    first, own; /* emitter first and last held, -1 none */
  int    moves;      /* times `own` went from one emitter to another */
  double held_s, shared_s, void_s, after_set_s, locked_void_s;
  int    win_ok, win_flip, win_none, win_other; /* ps_verdict()'s, locked */
  /* of win_other, those before it had an emitter: whose, and inverted */
  int early[PS_MAX][2];
  int data; /* the last verdict's emitter */
} ps_tenure_t;

/* Why an emitter that is up is without `locked`, the first that holds. */
enum
{
  PS_WHY_SLOT,   /* no receiver on it and none free */
  PS_WHY_OPEN,   /* one was free: first pickup, up before the run's start */
  PS_WHY_BESIDE, /* near another in code phase, or lost it there */
  PS_WHY_RISE,   /* first pickup after its rise */
  PS_WHY_OTHER,
  PS_WHYS
};
static const char *const ps_why_name[]
    = { "slot", "open", "beside", "rise", "other" };

typedef struct
{
  double t_found, t_track, t_lock; /* first receiver on it, NAN never */
  double up_s, held_s, lock_s, unheld_s, no_free_s;
  double dark_s, dark_most_s, dark_at; /* up without `locked`: now, the
                                          longest, and when that began */
  double why_s[PS_WHYS]; /* up without `locked`, by ps_why_name */
  double few_s;          /* its PS_WHY_SLOT time with PS_RX or fewer up */
  int    beside; /* it has been within PS_NEAR of another since `locked` */
  int    win_ok, win_flip;
} ps_em_score_t;

typedef struct
{
  int    em[2];
  double t_near, t_in, t_out, t_far; /* 2 chips, 1, 1, 2; NAN not yet */
  double within_s;
  int    ten[2];      /* the tenure holding each when it opened, -1 */
  int    unlocked[2]; /* its `locked` was down at some step since */
  int    after[2];    /* the emitter it was on at t_far, -1 gone or none */
  int    data[2];     /* the emitter its bits were, first verdict after */
  double t_drop[2];   /* its release inside the crossing, NAN none */
  int    drop_end[2];
  int    good[2];   /* the dropped one's `locked` just before, -1 none */
  int    kept[2];   /* and that of the receiver nearest it in code phase */
  double t_back[2]; /* held with `locked` again after t_out */
} ps_cross_t;

typedef struct
{
  const ps_scene_t *s;
  double            from;                 /* the run's start */
  double            push_s, push_most_s;  /* the pool's time, and a push's */
  double            busy_s[PS_RX + 1][2]; /* by receivers busy: the pool's
                                             time, and the signal's */
  ps_em_score_t em[PS_MAX];
  ps_tenure_t  *ten;
  size_t        n_ten, cap_ten;
  int           cur[PS_RX]; /* open tenure, -1 idle */
  ps_rx_obs_t   last[PS_RX];
  uint64_t      released[3];
  ps_cross_t   *x;
  size_t        n_x, cap_x;
  int           open[PS_MAX][PS_MAX]; /* crossing + 1 while within PS_NEAR */
} ps_score_t;

static void
ps_score_init (ps_score_t *c, const ps_scene_t *s)
{
  memset (c, 0, sizeof *c);
  c->s = s;
  for (int i = 0; i < PS_MAX; i++)
    c->em[i].t_found = c->em[i].t_track = c->em[i].t_lock = NAN;
  for (int r = 0; r < PS_RX; r++)
    {
      c->cur[r]        = -1;
      c->last[r].state = DP_ASYNC_DSSS_RX_IDLE;
    }
}

static void
ps_score_free (ps_score_t *c)
{
  free (c->ten);
  free (c->x);
}

static double
ps_chips (double a, double b)
{
  return remainder (a - b, (double)DP_CCSDS_415_SF);
}

/* The emitter a receiver at `chip`, `car` is on, -1 none; *shared when two
   are within a chip and the carrier decided. */
static int
ps_match (const ps_obs_t *o, int k, double chip, double car, int *shared)
{
  int best = -1, n = 0;
  for (int i = 0; i < k; i++)
    if (o->em[i].up && fabs (ps_chips (chip, o->em[i].code)) < PS_SAME)
      {
        n++;
        if (best < 0
            || fabs (car - o->em[i].car) < fabs (car - o->em[best].car))
          best = i;
      }
  *shared = n > 1;
  return best;
}

static int
ps_busy (int state)
{
  return state == DP_ASYNC_DSSS_RX_REFINING
         || state == DP_ASYNC_DSSS_RX_TRACKING;
}

static void
ps_tenure_end (ps_score_t *c, int r, double t, int end)
{
  ps_tenure_t *q = &c->ten[c->cur[r]];
  q->t1          = t;
  q->end         = end;
  int twin       = -1;
  for (int i = 0; i < PS_RX; i++)
    if (i != r && c->last[i].state == DP_ASYNC_DSSS_RX_TRACKING
        && (twin < 0
            || fabs (ps_chips (c->last[i].chip, c->last[r].chip))
                   < fabs (ps_chips (c->last[twin].chip, c->last[r].chip))))
      twin = i;
  for (size_t j = 0; j < c->n_x; j++)
    for (int z = 0; z < 2; z++)
      if (c->x[j].ten[z] == c->cur[r] && isnan (c->x[j].t_far)
          && isnan (c->x[j].t_drop[z]))
        {
          c->x[j].t_drop[z]   = t;
          c->x[j].drop_end[z] = end;
          c->x[j].good[z]     = c->last[r].locked;
          c->x[j].kept[z]     = twin < 0 ? -1 : c->last[twin].locked;
        }
  c->cur[r] = -1;
}

/* The pairs: open one within PS_NEAR, time it within a chip, close it past
   PS_NEAR or at a set, and wait for each to be held with `locked`. */
static void
ps_step_crossings (ps_score_t *c, const ps_obs_t *o, const int on[PS_RX])
{
  for (int a = 0; a < c->s->k; a++)
    for (int b = a + 1; b < c->s->k; b++)
      {
        const int    both = o->em[a].up && o->em[b].up;
        const double d
            = both ? fabs (ps_chips (o->em[a].code, o->em[b].code)) : INFINITY;
        if (!c->open[a][b] && d < PS_NEAR)
          {
            if (c->n_x == c->cap_x)
              {
                c->cap_x = c->cap_x ? 2 * c->cap_x : 32;
                c->x     = dp_xrealloc (c->x, c->cap_x * sizeof *c->x);
              }
            ps_cross_t *x = &c->x[c->n_x++];
            *x            = (ps_cross_t){ .em     = { a, b },
                                          .t_near = o->t,
                                          .t_in   = NAN,
                                          .t_out  = NAN,
                                          .t_far  = NAN,
                                          .ten    = { -1, -1 },
                                          .after  = { -1, -1 },
                                          .data   = { -1, -1 },
                                          .t_drop = { NAN, NAN },
                                          .good   = { -1, -1 },
                                          .kept   = { -1, -1 },
                                          .t_back = { NAN, NAN } };
            for (int r = 0; r < PS_RX; r++)
              for (int z = 0; z < 2; z++)
                if (c->cur[r] >= 0 && x->ten[z] < 0
                    && c->ten[c->cur[r]].own == x->em[z])
                  x->ten[z] = c->cur[r];
            c->open[a][b] = (int)c->n_x;
          }
        if (!c->open[a][b])
          continue;
        ps_cross_t *x = &c->x[c->open[a][b] - 1];
        if (d < PS_SAME)
          {
            if (isnan (x->t_in))
              x->t_in = o->t;
            x->t_out = NAN;
            x->within_s += o->dt;
          }
        else if (!isnan (x->t_in) && isnan (x->t_out))
          x->t_out = o->t;
        if (d >= PS_NEAR)
          {
            x->t_far = o->t;
            for (int r = 0; r < PS_RX; r++)
              for (int z = 0; z < 2; z++)
                if (c->cur[r] >= 0 && c->cur[r] == x->ten[z])
                  x->after[z] = on[r];
            c->open[a][b] = 0;
          }
      }
  for (size_t j = 0; j < c->n_x; j++)
    {
      ps_cross_t *x = &c->x[j];
      for (int r = 0; r < PS_RX; r++)
        for (int z = 0; z < 2; z++)
          {
            if (c->cur[r] >= 0 && c->cur[r] == x->ten[z] && isnan (x->t_far)
                && !o->rx[r].locked)
              x->unlocked[z] = 1;
            if (!isnan (x->t_out) && isnan (x->t_back[z]) && on[r] == x->em[z]
                && o->rx[r].locked)
              x->t_back[z] = o->t;
          }
    }
}

/* One control step of the pool: the truth and every receiver, at o->t. */
static void
ps_step (ps_score_t *c, const ps_obs_t *o)
{
  int kinds = 0, kind = PS_END_DECLINED;
  for (int q = 0; q < 3; q++)
    if (o->released[q] != c->released[q])
      {
        kinds++;
        kind           = q;
        c->released[q] = o->released[q];
      }
  if (kinds > 1)
    kind = PS_END_MIXED;
  int on[PS_RX], held[PS_MAX] = { 0 }, lock[PS_MAX] = { 0 }, idle = 0;
  int seen[PS_MAX] = { 0 }; /* a receiver refining or tracking on it */
  for (int r = 0; r < PS_RX; r++)
    {
      const ps_rx_obs_t *w = &o->rx[r], *l = &c->last[r];
      on[r] = -1;
      /* A step can release a receiver and seed it again: a new tenure, seen
         as a return to refining or a restarted count. */
      const int again = ps_busy (w->state) && c->cur[r] >= 0
                        && ((l->state == DP_ASYNC_DSSS_RX_TRACKING
                             && w->state == DP_ASYNC_DSSS_RX_REFINING)
                            || (l->state == w->state
                                && w->state_samples < l->state_samples));
      if (c->cur[r] >= 0 && (again || !ps_busy (w->state)))
        ps_tenure_end (c, r, o->t, kind);
      c->last[r] = *w;
      if (!ps_busy (w->state))
        {
          idle++;
          continue;
        }
      if (c->cur[r] < 0)
        {
          if (c->n_ten == c->cap_ten)
            {
              c->cap_ten = c->cap_ten ? 2 * c->cap_ten : 64;
              c->ten     = dp_xrealloc (c->ten, c->cap_ten * sizeof *c->ten);
            }
          c->ten[c->n_ten] = (ps_tenure_t){ .rx    = r,
                                            .end   = PS_END_OPEN,
                                            .t0    = o->t,
                                            .t1    = NAN,
                                            .first = -1,
                                            .own   = -1,
                                            .data  = -1 };
          c->cur[r]        = (int)c->n_ten++;
        }
      ps_tenure_t *q = &c->ten[c->cur[r]];
      int          shared;
      const int    m = ps_match (o, c->s->k, w->chip, w->car, &shared);
      if (m >= 0 && !shared)
        {
          q->moves += q->own >= 0 && q->own != m;
          if (q->own < 0)
            {
              /* its emitter is known: the windows that were m's are its own */
              q->win_ok += q->early[m][0];
              q->win_flip += q->early[m][1];
              q->win_other -= q->early[m][0] + q->early[m][1];
            }
          q->own = m;
          if (q->first < 0)
            q->first = m;
        }
      if (m >= 0)
        {
          seen[m] = 1;
          if (isnan (c->em[m].t_found))
            c->em[m].t_found = o->t;
        }
      if (w->state != DP_ASYNC_DSSS_RX_TRACKING)
        continue;
      on[r] = m;
      if (m >= 0)
        {
          held[m] = 1;
          lock[m] |= w->locked;
          q->held_s += o->dt;
          q->shared_s += shared ? o->dt : 0.0;
        }
      else
        {
          /* on nothing real: its own emitter gone, or never one */
          if (q->own >= 0 && !o->em[q->own].up)
            q->after_set_s += o->dt;
          else
            q->void_s += o->dt;
          q->locked_void_s += w->locked ? o->dt : 0.0;
        }
    }
  int n_up = 0;
  for (int i = 0; i < c->s->k; i++)
    n_up += o->em[i].up;
  for (int i = 0; i < c->s->k; i++)
    if (o->em[i].up)
      {
        ps_em_score_t *e = &c->em[i];
        e->up_s += o->dt;
        e->held_s += held[i] ? o->dt : 0.0;
        e->lock_s += lock[i] ? o->dt : 0.0;
        e->unheld_s += held[i] ? 0.0 : o->dt;
        e->no_free_s += !seen[i] && !idle ? o->dt : 0.0;
        e->dark_s = lock[i] ? 0.0 : e->dark_s + o->dt;
        if (e->dark_s > e->dark_most_s)
          {
            e->dark_most_s = e->dark_s;
            e->dark_at     = o->t - e->dark_s;
          }
        e->beside = lock[i] ? 0 : e->beside;
        for (int j = 0; j < c->s->k; j++)
          e->beside
              |= j != i && o->em[j].up
                 && fabs (ps_chips (o->em[i].code, o->em[j].code)) < PS_NEAR;
        if (!lock[i])
          {
            const int why = !seen[i] && !idle ? PS_WHY_SLOT
                            : !isnan (e->t_lock)
                                ? (e->beside ? PS_WHY_BESIDE : PS_WHY_OTHER)
                            : c->s->e[i].rise < c->from ? PS_WHY_OPEN
                            : e->beside                 ? PS_WHY_BESIDE
                                                        : PS_WHY_RISE;
            e->why_s[why] += o->dt;
            e->few_s += why == PS_WHY_SLOT && n_up <= PS_RX ? o->dt : 0.0;
          }
        if (held[i] && isnan (e->t_track))
          e->t_track = o->t;
        if (lock[i] && isnan (e->t_lock))
          e->t_lock = o->t;
      }
  ps_step_crossings (c, o, on);
}

/* Whose bits a receiver sent, from a window of its symbols. */
typedef struct
{
  int em, flip; /* -1 nobody's; the whole window inverted */
} ps_verdict_t;

/* The share of `y` that differs from the bits `truth`, PS_WIN + PS_LAGS of
   them ending at the symbol on the air, or 1 where they do not align. The
   latency is detected on a marker and not chosen for the fewest errors
   (dp_ber_align_at()); its phase says whether the window is inverted. */
static double
ps_errors (const float _Complex *y, const uint8_t *truth, int *flip)
{
  /* both signs of lag are searched, so the truth starts half the span in */
  const uint8_t      *b = truth + PS_LAGS / 2;
  const size_t        n = PS_WIN + PS_LAGS / 2;
  dp_ber_marker_t     mk;
  const dp_ber_sync_t sy = dp_ber_align_at (y, PS_WIN, b, n, PS_LAGS, 0,
                                            PS_LAGS / 2, 1, &mk, NULL);
  if (!sy.ok)
    return 1.0;
  *flip      = cos (sy.phase) < 0.0;
  size_t bad = 0, all = 0;
  for (size_t j = 0; j < n; j++)
    {
      const long k = (long)j - sy.lag;
      if (k < 0 || k >= (long)PS_WIN)
        continue;
      all++;
      bad += (crealf (y[k]) < 0.0f) != (b[j] ^ *flip);
    }
  return all ? (double)bad / (double)all : 1.0;
}

/* The bits an emitter had on the air over the window ending at symbol
   `last`. */
static void
ps_expect (const dp_air_t *a, long last, uint8_t *truth)
{
  for (long j = 0; j < PS_WIN + PS_LAGS; j++)
    truth[j]
        = dp_air_symbol_bit (a, 0, last - (PS_WIN + PS_LAGS - 1) + j) == 1;
}

/* The scorer's note of a verdict on receiver r's window, t0 its start. Until
   the receiver has been alone with an emitter the window is another's;
   ps_step() files it again when it has. One that never is keeps it there. */
static void
ps_note (ps_score_t *c, int r, double t0, int locked, ps_verdict_t v)
{
  if (c->cur[r] < 0)
    return;
  ps_tenure_t *q = &c->ten[c->cur[r]];
  q->data        = v.em;
  if (locked)
    {
      if (v.em < 0)
        q->win_none++;
      else if (v.em != q->own)
        {
          q->win_other++;
          if (q->own < 0)
            q->early[v.em][v.flip != 0]++;
        }
      else if (v.flip)
        q->win_flip++;
      else
        q->win_ok++;
      if (v.em >= 0)
        {
          c->em[v.em].win_ok += !v.flip;
          c->em[v.em].win_flip += v.flip;
        }
    }
  for (size_t j = 0; j < c->n_x; j++)
    for (int z = 0; z < 2; z++)
      if (c->x[j].ten[z] == c->cur[r] && c->x[j].data[z] < 0
          && c->x[j].t_far <= t0)
        c->x[j].data[z] = v.em;
}

/* ── The run ────────────────────────────────────────────────────────────── */

typedef struct
{
  float _Complex y[DP_CCSDS_415_FRAME_SYM];
  long   n;
  int    ten, locked;
  double t0;
} ps_win_t;

static int
ps_run (ps_score_t *c, const ps_scene_t *s, const uint8_t *code, double from,
        double to, uint32_t seed, int threads)
{
  dp_async_dsss_pool_state_t *p = dp_s415_pool_refine (
      code, s->fc, PS_RX, PS_HOLD_S, threads, PS_REFINE);
  DP_REQUIRE (p != NULL);
  const size_t g = p->group;
  ps_render_t  r;
  DP_REQUIRE (ps_render_init (&r, s, code, from, PS_GROUPS * g,
                              seed * 100u + 99u, threads));
  static ps_win_t win[PS_RX];
  static uint8_t  want[PS_WIN + PS_LAGS];
  float _Complex sym[256];
  memset (win, 0, sizeof win);
  c->from    = from;
  uint64_t k = 0;
  while (from + (double)(k + PS_GROUPS * g) / DP_CCSDS_415_FS <= to)
    {
      DP_REQUIRE_MSG (ps_render_next (&r), "the scene renders");
      for (size_t q = 0; q < PS_GROUPS; q++)
        {
          struct timespec a, b;
          int             busy = 0;
          clock_gettime (CLOCK_MONOTONIC, &a);
          (void)dp_async_dsss_pool_push (p, r.x + q * g, g);
          clock_gettime (CLOCK_MONOTONIC, &b);
          const double took = (double)(b.tv_sec - a.tv_sec)
                              + 1e-9 * (double)(b.tv_nsec - a.tv_nsec);
          DP_REQUIRE (p->carry_len == 0);
          k += g;
          ps_obs_t o = { .t        = from + (double)k / DP_CCSDS_415_FS,
                         .dt       = (double)g / DP_CCSDS_415_FS,
                         .released = { p->released_lost, p->released_duplicate,
                                       p->released_ghost } };
          long     at[PS_MAX];
          for (int i = 0; i < s->k; i++)
            if (r.p[i].live && o.t < s->e[i].set)
              {
                const dp_air_truth_t w
                    = dp_air_truth (&r.p[i].air, 0, k - r.p[i].k0);
                o.em[i] = (ps_em_obs_t){ w.symbol >= 0,
                                         w.code_chips + (double)r.p[i].code0,
                                         w.car_hz };
                at[i]   = w.symbol;
              }
          for (int j = 0; j < PS_RX; j++)
            {
              const dp_async_dsss_receiver_status_t w
                  = dp_async_dsss_pool_status (p, (size_t)j);
              o.rx[j] = (ps_rx_obs_t){ w.state, w.locked, w.state_samples,
                                       w.chip_phase, w.doppler_hz };
              busy += ps_busy (w.state);
            }
          c->push_s += took;
          c->push_most_s = fmax (c->push_most_s, took);
          c->busy_s[busy][0] += took;
          c->busy_s[busy][1] += o.dt;
          ps_step (c, &o);
          for (int j = 0; j < PS_RX; j++)
            {
              ps_win_t *w = &win[j];
              if (c->cur[j] < 0 || w->ten != c->cur[j])
                w->n = 0;
              if (c->cur[j] < 0)
                continue;
              const size_t n
                  = dp_async_dsss_pool_symbols (p, (size_t)j, sym, 256);
              DP_REQUIRE (n < 256);
              for (size_t z = 0; z < n && w->n < PS_WIN; z++)
                {
                  if (!w->n)
                    *w = (ps_win_t){ .ten    = c->cur[j],
                                     .locked = 1,
                                     .t0     = o.t - o.dt };
                  w->y[w->n++] = sym[z];
                }
              w->locked &= o.rx[j].locked;
              if (w->n < PS_WIN)
                continue;
              /* the one its code phase says first, then everybody: under
                 PS_ERR no window is two emitters', so the first is it */
              ps_verdict_t v   = { -1, 0 };
              const int    own = c->ten[c->cur[j]].own;
              for (int z = -1; z < s->k && v.em < 0; z++)
                {
                  const int i    = z < 0 ? own : z;
                  int       flip = 0;
                  if (i < 0 || (z >= 0 && i == own) || !o.em[i].up)
                    continue;
                  ps_expect (&r.p[i].air, at[i], want);
                  if (ps_errors (w->y, want, &flip) < PS_ERR)
                    v = (ps_verdict_t){ i, flip };
                }
              ps_note (c, j, w->t0, w->locked, v);
              w->n = 0;
            }
        }
    }
  ps_render_free (&r);
  dp_async_dsss_pool_destroy (p);
  return 0;
}

/* ── The report ─────────────────────────────────────────────────────────── */

/* A window's totals. Satellites whose residual leaves the specification's span
   are on the air and in none but the bit windows. */
typedef struct
{
  int    n, out; /* satellites, and those left out */
  double all_s, up_s, lock_s, why_s[PS_WHYS], few_s;
  int    win_ok, win_flip, win_other, win_none;
} ps_total_t;

static ps_total_t
ps_total (const ps_score_t *c)
{
  ps_total_t z = { 0 };
  for (int i = 0; i < c->s->k; i++)
    {
      const ps_em_score_t *e = &c->em[i];
      z.all_s += e->up_s;
      if (c->s->e[i].orbit.outside)
        {
          z.out++;
          continue;
        }
      z.n++;
      z.up_s += e->up_s;
      z.lock_s += e->lock_s;
      z.few_s += e->few_s;
      for (int w = 0; w < PS_WHYS; w++)
        z.why_s[w] += e->why_s[w];
    }
  for (size_t j = 0; j < c->n_ten; j++)
    {
      z.win_ok += c->ten[j].win_ok;
      z.win_flip += c->ten[j].win_flip;
      z.win_other += c->ten[j].win_other;
      z.win_none += c->ten[j].win_none;
    }
  return z;
}

/* The two shares, which belong together: of the time a satellite is not
   waiting for a receiver, how much it is held with `locked`; and how much of
   the time it is waiting. One that is never picked up while a receiver is free
   is in the first, whether it rose or was up at the start. */
static double
ps_locked_pct (const ps_total_t *z)
{
  return 100.0 * z->lock_s / (z->up_s - z->why_s[PS_WHY_SLOT]);
}

static double
ps_waiting_pct (const ps_total_t *z)
{
  return 100.0 * z->why_s[PS_WHY_SLOT] / z->up_s;
}

static void
ps_report_window (const ps_score_t *c, double from, double to)
{
  const ps_scene_t *s      = c->s;
  const ps_total_t  z      = ps_total (c);
  double            signal = 0.0;
  for (int b = 0; b <= PS_RX; b++)
    signal += c->busy_s[b][1];
  printf ("# window\nfc_ghz,mask_esn0_db,ref_km,from_s,to_s,satellites,"
          "outside,mean_up,locked_pct_of_time_with_a_receiver,"
          "waiting_for_one_pct,beside_pct,rise_pct,other_pct,open_pct,"
          "waiting_s,waiting_with_ten_or_fewer_up_s,win_ok,win_flip,"
          "win_other,win_nobody\n");
  printf ("%.1f,%.2f,%.1f,%.1f,%.1f,%d,%d,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.3f,"
          "%.2f,%.2f,%d,%d,%d,%d\n",
          s->fc / 1e9, s->esn0_db, s->mask_km, from, to, z.n, z.out,
          z.all_s / signal, ps_locked_pct (&z), ps_waiting_pct (&z),
          100.0 * z.why_s[PS_WHY_BESIDE] / z.up_s,
          100.0 * z.why_s[PS_WHY_RISE] / z.up_s,
          100.0 * z.why_s[PS_WHY_OTHER] / z.up_s,
          100.0 * z.why_s[PS_WHY_OPEN] / z.up_s, z.why_s[PS_WHY_SLOT], z.few_s,
          z.win_ok, z.win_flip, z.win_other, z.win_none);
  printf ("# satellites\nem,norad_id,outside,up_s,locked_s");
  for (int w = 0; w < PS_WHYS; w++)
    printf (",%s_s", ps_why_name[w]);
  printf ("\n");
  for (int i = 0; i < s->k; i++)
    {
      printf ("%d,%d,%d,%.2f,%.2f", i + 1, s->e[i].id, s->e[i].orbit.outside,
              c->em[i].up_s, c->em[i].lock_s);
      for (int w = 0; w < PS_WHYS; w++)
        printf (",%.3f", c->em[i].why_s[w]);
      printf ("\n");
    }
  printf ("# the pool's speed on this machine\nbusy,signal_s,"
          "times_real_time\n");
  for (int b = 0; b <= PS_RX; b++)
    if (c->busy_s[b][1] > 0.0)
      printf ("%d,%.1f,%.1f\n", b, c->busy_s[b][1],
              c->busy_s[b][1] / c->busy_s[b][0]);
  printf ("all,%.1f,%.1f\n", signal, signal / c->push_s);
}

static void
ps_report (const ps_score_t *c, double from, double to)
{
  const ps_scene_t *s = c->s;
  if (s->orbits)
    ps_report_window (c, from, to);
  else
    {
      printf ("# geometry\nfc_ghz,alt_km,max_el_deg,mask_deg,pass_s,peak_km,"
              "mask_km,mask_esn0_db,peak_esn0_db,dt_max_s,from_s,to_s\n");
      printf ("%.1f,%.0f,%.1f,%.0f,%.1f,%.0f,%.0f,%.2f,%.2f,%.2f,%.1f,%.1f\n",
              s->fc / 1e9, s->alt_km, s->el_deg, DP_S415_PASS_MASK_DEG,
              s->dur_s, dp_pass_range_at (&s->g, 0.0), s->mask_km, s->esn0_db,
              s->esn0_db + ps_lvl (s, 0, s->g.tmax), s->dt_max, from, to);
    }
  /* found: a receiver first refining or tracking on it; the three times are
     from the rise, or from the window's start when it was up already, and
     rise_frame_sym is the shared frame's symbol then */
  printf ("# emitters\nem,rise_s,set_s,dt_s,rise_frame_sym,rise_in_gap,"
          "found_s,track_s,locked_s,up_s,"
          "held,held_locked,longest_unlocked_s,unlocked_from_s,unheld_s,"
          "no_free_s,win_ok,win_flip\n");
  for (int i = 0; i < s->k; i++)
    {
      const ps_em_score_t *e = &c->em[i];
      if (e->up_s <= 0.0)
        continue;
      const double t0 = fmax (s->e[i].rise, from);
      const double at = ps_frame_pos (s, i, t0);
      printf ("%d,%.3f,%.3f,%.3f,%.1f,%d,%.3f,%.3f,%.3f,%.2f,%.4f,%.4f,%.3f,%."
              "3f,%.3f,%."
              "3f,%d,"
              "%d\n",
              i + 1, s->e[i].rise, s->e[i].set, s->e[i].dt, at,
              at < DP_CCSDS_415_CODE_ONLY_SYM, e->t_found - t0,
              e->t_track - t0, e->t_lock - t0, e->up_s, e->held_s / e->up_s,
              e->lock_s / e->up_s, e->dark_most_s, e->dark_at, e->unheld_s,
              e->no_free_s, e->win_ok, e->win_flip);
    }
  printf ("# tenures\nrx,t0_s,t1_s,end,first_em,last_em,moves,held_s,"
          "shared_s,nothing_s,after_set_s,locked_on_nothing_s,win_ok,"
          "win_flip,win_other,win_nobody\n");
  for (size_t j = 0; j < c->n_ten; j++)
    {
      const ps_tenure_t *q = &c->ten[j];
      printf ("%d,%.3f,%.3f,%s,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d,%d,"
              "%d\n",
              q->rx, q->t0, q->t1, ps_end_name[q->end],
              q->first < 0 ? 0 : q->first + 1, q->own < 0 ? 0 : q->own + 1,
              q->moves, q->held_s, q->shared_s, q->void_s, q->after_set_s,
              q->locked_void_s, q->win_ok, q->win_flip, q->win_other,
              q->win_none);
    }
  /* the slot each set leaves, and the next emitter to rise after it: every
     time from the set */
  if (!s->orbits)
    printf ("# reuse\nem,rx,set_s,freed_after_s,end,next_em,next_rise_s,"
            "next_found_s,next_locked_s\n");
  for (int i = 0; i < PS_K && !s->orbits; i++)
    for (size_t j = 0; j < c->n_ten; j++)
      {
        const ps_tenure_t *q  = &c->ten[j];
        const double       t1 = s->e[i].set;
        if (q->own != i || t1 < from || t1 > to || q->t1 < t1)
          continue;
        const int    n = i + PS_UP < PS_K ? i + PS_UP : -1;
        const double a = n < 0 ? NAN : s->e[n].rise - t1;
        printf ("%d,%d,%.3f,%.3f,%s,%d,%.3f,%.3f,%.3f\n", i + 1, q->rx, t1,
                q->t1 - t1, ps_end_name[q->end], n + 1, a,
                n < 0 ? NAN : c->em[n].t_found - t1,
                n < 0 ? NAN : c->em[n].t_lock - t1);
      }
  /* a side is its emitter: who held it, whether that receiver was dropped,
     when the emitter was held with `locked` after the two were a chip apart,
     where that receiver went, by code phase and by its bits, and whether
     `locked` fell on the way */
  printf ("# crossings\nem_a,em_b,near_s,in_s,out_s,within_s");
  for (int z = 0; z < 2; z++)
    printf (",rx_%c,drop_%c,drop_%c_s,drop_%c_locked,kept_%c_locked,"
            "back_%c_s,after_%c,data_%c,unlocked_%c",
            'a' + z, 'a' + z, 'a' + z, 'a' + z, 'a' + z, 'a' + z, 'a' + z,
            'a' + z, 'a' + z);
  printf ("\n");
  for (size_t j = 0; j < c->n_x; j++)
    {
      const ps_cross_t *x = &c->x[j];
      printf ("%d,%d,%.3f,%.3f,%.3f,%.3f", x->em[0] + 1, x->em[1] + 1,
              x->t_near, x->t_in, x->t_out, x->within_s);
      for (int z = 0; z < 2; z++)
        printf (",%d,%s,%.3f,%d,%d,%.3f,%d,%d,%d",
                x->ten[z] < 0 ? -1 : c->ten[x->ten[z]].rx,
                isnan (x->t_drop[z]) ? "kept" : ps_end_name[x->drop_end[z]],
                x->t_drop[z], x->good[z], x->kept[z], x->t_back[z] - x->t_out,
                x->after[z] + 1, x->data[z] + 1, x->unlocked[z]);
      printf ("\n");
    }
}

/* ── --check: the instrument ────────────────────────────────────────────── */

/* The scene keeps its own promises, over seeds and both carriers. */
static int
ps_check_schedule (void)
{
  for (int f = 0; f < 2; f++)
    for (uint32_t seed = 1; seed <= 5; seed++)
      {
        ps_scene_t s;
        DP_REQUIRE (ps_schedule (&s, f, seed) == 0);
        int    most = 0;
        double pk   = 0.0;
        for (int i = 0; i < PS_K; i++)
          {
            const int n = ps_n_up (&s, s.e[i].rise);
            most        = n > most ? n : most;
            for (double t = 0.0; t <= s.dur_s; t += 1.0)
              pk = fmax (pk, fabs (ps_f (&s, i, t)));
          }
        /* the closed form of the code's gain is the track's own integral */
        double cyc = 0.0;
        for (double t = 0.0; t < 400.0; t += 0.1)
          cyc += 0.1 * ps_f (&s, 3, t + 0.05);
        DP_CHECK_NEAR (ps_gain (&s, 3, 400.0),
                       cyc * dp_ccsds_415_chip_rate (s.fc) / s.fc, 0.01);
        DP_CHECK_MSG (most == PS_UP, "ten up at the most, and ten reached");
        DP_CHECK_MSG (pk <= DP_CCSDS_415_SPAN_HZ + 1.0,
                      "the residual Doppler stays in the span");
        const double a = s.e[10].rise - s.e[0].set;
        const double b = s.e[11].rise - s.e[1].set;
        DP_CHECK_MSG (a >= PS_SOON_LO && a < PS_SOON_HI && b > PS_HOLD_S
                          && b >= PS_LATE_LO && b < PS_LATE_HI,
                      "one rise soon after a set, one past its slot's hold");
      }
  return 0;
}

/* A window cut out of a scene has the scene's own code phases. */
static int
ps_check_window (const uint8_t *code)
{
  ps_scene_t s;
  DP_REQUIRE (ps_schedule (&s, 0, 1) == 0);
  for (int i = 1; i < s.k; i++)
    s.e[i].rise = s.e[i].set = 1e9;
  s.e[0].rise = 1.0, s.e[0].set = 1e3;
  const size_t block = 1u << 17, late = 150, last = 155;
  const double from = 0.99, dt = (double)block / DP_CCSDS_415_FS;
  ps_render_t  a, b;
  DP_REQUIRE (ps_render_init (&a, &s, code, from, block, 5, 0));
  DP_REQUIRE (
      ps_render_init (&b, &s, code, from + (double)late * dt, block, 5, 0));
  for (size_t j = 0; j < last; j++)
    DP_REQUIRE (ps_render_next (&a));
  for (size_t j = late; j < last; j++)
    DP_REQUIRE (ps_render_next (&b));
  const dp_air_truth_t u = dp_air_truth (&a.p[0].air, 0, a.k - a.p[0].k0);
  const dp_air_truth_t v = dp_air_truth (&b.p[0].air, 0, b.k - b.p[0].k0);
  DP_CHECK_MSG (fabs (ps_chips (u.code_chips + (double)a.p[0].code0,
                                v.code_chips + (double)b.p[0].code0))
                    < 1.0,
                "a window opens on the scene's code phases");
  ps_render_free (&a);
  ps_render_free (&b);
  return 0;
}

/* A window of the constellation has the count's own code phases, carriers and
   levels between any two of its satellites. */
static int
ps_check_orbits (const uint8_t *code, const char *orbits, const char *timing)
{
  cn_tables_t  c;
  ps_scene_t   s;
  ps_render_t  r;
  const double from  = 40000.0;
  double       chips = 0.0, hz = 0.0, db = 0.0;
  int          n = 0;
  DP_REQUIRE_MSG (cn_load (&c, orbits, timing), "both tables read");
  DP_REQUIRE (ps_schedule (&s, 1, 1) == 0);
  DP_REQUIRE (ps_window (&s, &c, 35.0, 0, 1, 0, from, from + 1.0, 0) == 0);
  DP_REQUIRE (ps_render_init (&r, &s, code, from, 1u << 17, 5, 0));
  for (int b = 0; b < 6; b++)
    DP_REQUIRE (ps_render_next (&r));
  const double   t = from + (double)r.k / DP_CCSDS_415_FS;
  dp_air_truth_t w[PS_MAX];
  for (int i = 0; i < s.k; i++)
    if (r.p[i].live)
      w[i] = dp_air_truth (&r.p[i].air, 0, r.k - r.p[i].k0);
  for (int i = 0; i < s.k; i++)
    for (int j = 0; j < i; j++)
      if (r.p[i].live && r.p[j].live && w[i].symbol >= 0 && w[j].symbol >= 0)
        {
          const cn_pass_t *a = &s.e[i].orbit, *q = &s.e[j].orbit;
          chips = fmax (
              chips,
              fabs (ps_chips (w[i].code_chips + (double)r.p[i].code0
                                  - w[j].code_chips - (double)r.p[j].code0,
                              cn_chips (a, s.fc, t) - cn_chips (q, s.fc, t))));
          hz = fmax (hz, fabs (w[i].car_hz - w[j].car_hz - cn_f (a, s.fc, t)
                               + cn_f (q, s.fc, t)));
          db = fmax (db, fabs (w[i].level_db - w[j].level_db
                               - cn_level (a, 1.0, t) + cn_level (q, 1.0, t)));
          n++;
        }
  printf ("  %d pairs of the constellation: %.3f chips, %.3f Hz and %.4f dB "
          "from the count at most\n",
          n, chips, hz, db);
  /* a start is on the synth's sample, a quarter of a chip apart, and the
     truth's carrier has the slope of its channel's position log in it */
  DP_CHECK_MSG (n > 3 && chips <= 0.26 && hz < 1.0 && db < 0.01,
                "a window's satellites are where the count has them");
  ps_render_free (&r);
  cn_free (&c);
  return 0;
}

/* The stream over a rise and a set: the same bytes on 1, 3 and 8 threads,
   and the header's own scene of the same emitters. */
static int
ps_check_render (const uint8_t *code)
{
  ps_scene_t s;
  DP_REQUIRE (ps_schedule (&s, 1, 1) == 0);
  s.esn0_db = PS_MASK_ESN0_DB + 10.0; /* not the default: it must arrive */
  /* two emitters up, one of them setting, and one rising, in 0.08 s */
  const double from = 100.0;
  for (int i = 0; i < PS_K; i++)
    s.e[i].rise = s.e[i].set = 1e9;
  s.e[0].rise = from - 300.0, s.e[0].set = from + 1e3;
  s.e[1].rise = from - s.dur_s + 0.05, s.e[1].set = from + 0.05;
  s.e[2].rise = from + 0.03, s.e[2].set = from + 1e3;
  const size_t     block = 1u << 17, n = 7;
  float _Complex  *ref        = dp_xmallocn (n * block, sizeof *ref);
  static const int threads[3] = { 1, 3, 8 };
  for (int q = 0; q < 3; q++)
    {
      ps_render_t r;
      DP_REQUIRE (ps_render_init (&r, &s, code, from, block, 5, threads[q]));
      int same = 1;
      for (size_t b = 0; b < n; b++)
        {
          DP_REQUIRE (ps_render_next (&r));
          if (q == 0)
            memcpy (ref + b * block, r.x, block * sizeof *ref);
          else
            same &= memcmp (ref + b * block, r.x, block * sizeof *ref) == 0;
        }
      DP_CHECK_MSG (same, "the stream is the same bytes at any thread count");
      /* at one sample, the frames of all three, one set out in the middle */
      const long f0 = dp_air_truth (&r.p[0].air, 0, r.k - r.p[0].k0).symbol;
      const long f2 = dp_air_truth (&r.p[2].air, 0, r.k - r.p[2].k0).symbol;
      const long df = labs (f0 - f2) % DP_CCSDS_415_FRAME_SYM;
      DP_CHECK_MSG (r.p[2].built && (df <= 1 || df >= 999),
                    "every emitter is at one place in its frame");
      DP_CHECK_MSG (r.p[0].air.n_lag[0] < 400,
                    "the channel's position log stays short");
      if (q == 0)
        {
          /* one dp_air scene of the first two, the parts that start with the
             stream; compared up to the third's rise */
          dp_air_emitter_t em[2] = { r.p[0].air.em[0], r.p[1].air.em[0] };
          dp_air_t         air;
          DP_REQUIRE (dp_air_init (&air, em, 2, DP_CCSDS_415_FS,
                                   dp_ccsds_415_cn0 (s.esn0_db), 5, block));
          float _Complex *x  = dp_xmallocn (block, sizeof *x);
          double          mx = 0.0;
          DP_CHECK_NEAR (em[0].cn0_dbhz,
                         dp_ccsds_415_cn0 (PS_MASK_ESN0_DB + 10.0), 1e-9);
          size_t cmp = (size_t)(0.029 * DP_CCSDS_415_FS);
          for (size_t b = 0; b * block < cmp; b++)
            {
              DP_REQUIRE (dp_air_next (&air, x, block));
              for (size_t j = 0; j < block && b * block + j < cmp; j++)
                mx = fmax (mx, cabsf (x[j] - ref[b * block + j]));
            }
          /* the noise is about 17 a rail, so its float step is 2e-6 */
          DP_CHECK_MSG (mx < 2e-5, "the parts sum to the header's one scene");
          free (x);
          dp_air_free (&air);
        }
      ps_render_free (&r);
    }
  free (ref);
  return 0;
}

/* The scorer on the real thing: the first emitter alone, a minute into its
   pass, on the pool. That it is held, and its bits come back upright, says the
   truth's code phase, carrier, symbol count and sign are the receiver's own.
 */
static int
ps_check_alone (const uint8_t *code)
{
  ps_scene_t s;
  ps_score_t c;
  DP_REQUIRE (ps_schedule (&s, 0, 1) == 0);
  ps_score_init (&c, &s);
  DP_REQUIRE (ps_run (&c, &s, code, 60.0, 63.0, 1, 0) == 0);
  DP_CHECK_MSG (c.em[0].lock_s > 0.5 && c.em[0].win_ok > 0
                    && c.em[0].win_flip == 0
                    && c.ten[0].win_none + c.ten[0].win_other == 0,
                "a lone emitter is held, and its own bits come back upright");
  ps_score_free (&c);
  return 0;
}

/* A made-up step for the controls: emitters 0 and 1 up, 500 chips apart and
   200 Hz, every receiver idle. */
static ps_obs_t
ps_made (double t)
{
  ps_obs_t o = { .t = t, .dt = 0.1 };
  o.em[0]    = (ps_em_obs_t){ 1, 100.0, 300.0 };
  o.em[1]    = (ps_em_obs_t){ 1, 600.0, 100.0 };
  for (int r = 0; r < PS_RX; r++)
    o.rx[r].state = DP_ASYNC_DSSS_RX_IDLE;
  return o;
}

static void
ps_put (ps_obs_t *o, int r, double chip, double car, int locked)
{
  o->rx[r] = (ps_rx_obs_t){ DP_ASYNC_DSSS_RX_TRACKING, locked,
                            (uint64_t)llround (o->t * 1e6), chip, car };
}

/* The scorer on made-up records, each planted for one answer. */
static int
ps_check_scorer (void)
{
  ps_scene_t s;
  ps_score_t c;
  DP_REQUIRE (ps_schedule (&s, 0, 1) == 0);

  /* receiver 0 on nothing real; receiver 1 on the wrong emitter: asked for
     0's carrier, but on 1's code. The code decides. */
  ps_score_init (&c, &s);
  for (int k = 1; k <= 10; k++)
    {
      ps_obs_t o = ps_made (0.1 * k);
      ps_put (&o, 0, 350.0, 300.0, 1);
      ps_put (&o, 1, 600.3, 300.0, 1);
      ps_step (&c, &o);
    }
  DP_CHECK_MSG (c.ten[0].own == -1 && fabs (c.ten[0].void_s - 1.0) < 1e-9
                    && fabs (c.ten[0].locked_void_s - 1.0) < 1e-9,
                "control: a receiver on nothing real holds nobody");
  DP_CHECK_MSG (c.ten[1].own == 1 && c.em[0].held_s == 0.0
                    && fabs (c.em[1].held_s - 1.0) < 1e-9,
                "control: a receiver on the wrong emitter's code is on it");
  /* its bits are 0's, inverted: another's, and inverted for 0 */
  ps_note (&c, 1, 0.0, 1, (ps_verdict_t){ 0, 1 });
  DP_CHECK_MSG (c.ten[1].win_other == 1 && c.em[0].win_flip == 1,
                "control: bits that are another emitter's are counted so");
  ps_score_free (&c);

  /* on 0 while 1 is within a chip of it, for 0.5 s; then alone with 0, or
     released first. Its windows before that: two of 0's, one of 0's inverted
     and one of 1's. One of 1's after it is another's too. */
  for (int named = 0; named < 2; named++)
    {
      ps_score_init (&c, &s);
      for (int k = 1; k <= 10; k++)
        {
          ps_obs_t o   = ps_made (0.1 * k);
          o.em[1].code = k <= 5 ? 100.4 : 600.0;
          if (k <= 5 || named)
            ps_put (&o, 0, 100.0, 300.0, 1);
          ps_step (&c, &o);
          if (k == 3)
            {
              DP_CHECK_MSG (c.ten[0].own == -1, "control: not named yet");
              ps_note (&c, 0, 0.0, 1, (ps_verdict_t){ 0, 0 });
              ps_note (&c, 0, 0.0, 1, (ps_verdict_t){ 0, 0 });
              ps_note (&c, 0, 0.0, 1, (ps_verdict_t){ 0, 1 });
              ps_note (&c, 0, 0.0, 1, (ps_verdict_t){ 1, 0 });
            }
        }
      if (named)
        ps_note (&c, 0, 0.0, 1, (ps_verdict_t){ 1, 0 });
      const ps_tenure_t *q = &c.ten[0];
      DP_CHECK_MSG (q->own == (named ? 0 : -1) && q->win_ok == (named ? 2 : 0)
                        && q->win_flip == (named ? 1 : 0) && q->win_none == 0,
                    "control: a receiver named late has its earlier windows");
      DP_CHECK_MSG (q->win_other == (named ? 2 : 4),
                    "control: another's stay another's, and none is lost");
      ps_score_free (&c);
    }

  /* a window has more satellites than the twelve passes: the first past those
     and the last there can be are matched, held and locked like any other */
  ps_scene_t many = s;
  many.k          = PS_MAX;
  for (int i = PS_K; i < PS_MAX; i += PS_MAX - 1 - PS_K)
    {
      ps_score_init (&c, &many);
      for (int k = 1; k <= 10; k++)
        {
          ps_obs_t o = ps_made (0.1 * k);
          o.em[i]    = (ps_em_obs_t){ 1, 850.0, -400.0 };
          ps_put (&o, 0, 850.2, -400.0, 1);
          ps_step (&c, &o);
        }
      DP_CHECK_MSG (c.ten[0].own == i && c.ten[0].void_s == 0.0
                        && fabs (c.em[i].held_s - 1.0) < 1e-9
                        && fabs (c.em[i].lock_s - 1.0) < 1e-9
                        && c.em[i].why_s[PS_WHY_SLOT] == 0.0,
                    "control: a satellite past the twelfth is held");
      ps_score_free (&c);
    }

  /* 0 held for 1 s and 1 never picked up, both up from before the start. With
     receivers free that is the pool's miss, and it lowers the share; with none
     free it is waiting, and here with only two up. */
  for (int full = 0; full < 2; full++)
    {
      ps_scene_t early = s;
      early.e[0].rise = early.e[1].rise = -100.0;
      ps_score_init (&c, &early);
      for (int k = 1; k <= 10; k++)
        {
          ps_obs_t o = ps_made (0.1 * k);
          ps_put (&o, 0, 100.0, 300.0, 1);
          for (int r = 1; full && r < PS_RX; r++)
            ps_put (&o, r, 300.0, 0.0, 0);
          ps_step (&c, &o);
        }
      const ps_total_t z = ps_total (&c);
      DP_CHECK_MSG (fabs (z.why_s[full ? PS_WHY_SLOT : PS_WHY_OPEN] - 1.0)
                            < 1e-9
                        && z.why_s[full ? PS_WHY_OPEN : PS_WHY_SLOT] == 0.0
                        && fabs (z.few_s - full) < 1e-9,
                    "control: never picked up is a miss with a receiver free, "
                    "and waiting with none");
      DP_CHECK_MSG (fabs (ps_locked_pct (&z) - (full ? 100.0 : 50.0)) < 1e-6
                        && fabs (ps_waiting_pct (&z) - (full ? 50.0 : 0.0))
                               < 1e-6,
                    "control: a satellite never picked up lowers the share");
      ps_score_free (&c);
    }

  /* held throughout, `locked` down for 0.4 s and then for 0.2 s */
  ps_score_init (&c, &s);
  for (int k = 1; k <= 20; k++)
    {
      ps_obs_t o = ps_made (0.1 * k);
      ps_put (&o, 0, 100.0, 300.0,
              !((k >= 6 && k <= 9) || k == 13 || k == 14));
      ps_step (&c, &o);
    }
  DP_CHECK_MSG (fabs (c.em[0].dark_most_s - 0.4) < 1e-9
                    && fabs (c.em[0].dark_at - 0.5) < 1e-9,
                "control: the longest time without `locked`, and its start");
  ps_score_free (&c);

  /* a departed emitter's slot: held 0.5 s past the set, then released and
     seeded again in one step */
  ps_score_init (&c, &s);
  for (int k = 1; k <= 20; k++)
    {
      ps_obs_t o = ps_made (0.1 * k);
      o.em[0].up = k <= 10;
      if (k <= 15)
        ps_put (&o, 0, 100.0, 300.0, k <= 10);
      else
        {
          o.rx[0]       = (ps_rx_obs_t){ DP_ASYNC_DSSS_RX_REFINING, 0,
                                         (uint64_t)k - 16u, 600.0, 100.0 };
          o.released[0] = 1;
        }
      for (int r = 1; r < PS_RX; r++)
        ps_put (&o, r, 300.0, 0.0, 0);
      ps_step (&c, &o);
    }
  DP_CHECK_MSG (
      fabs (c.ten[0].after_set_s - 0.5) < 1e-9 && c.ten[0].end == PS_END_LOST
          && fabs (c.ten[0].t1 - 1.6) < 1e-9 && c.ten[0].void_s == 0.0,
      "control: a slot kept past its emitter's set is timed");
  DP_CHECK_MSG (c.cur[0] > 0 && c.ten[c.cur[0]].own == 1
                    && fabs (c.em[1].t_found - 1.6) < 1e-9
                    && isnan (c.em[1].t_track),
                "control: a slot seeded again in one step is a new tenure");
  DP_CHECK_MSG (fabs (c.em[1].no_free_s - 1.5) < 1e-9,
                "control: an emitter up with no receiver free is counted, "
                "until one refines on it");
  ps_score_free (&c);

  /* crossings: 0 and 1 pass through each other at 2 chips a second.
     mode 0: receiver 1 is dropped as a duplicate and comes back 1 s after
     they part; mode 1: receiver 0 leaves on 1's code, `locked` up; mode 2:
     both hold on; mode 3: as 0, and receiver 0's `locked` is down. */
  for (int mode = 0; mode < 4; mode++)
    {
      ps_score_init (&c, &s);
      for (int k = 1; k <= 60; k++)
        {
          ps_obs_t     o = ps_made (0.1 * k);
          const double d = 0.2 * k - 6.1; /* 0 at 3.05 s */
          o.em[1].code   = o.em[0].code + d;
          const int past = d > 0.0;
          if (mode == 1 && past)
            ps_put (&o, 0, o.em[1].code, o.em[1].car, 1);
          else
            ps_put (&o, 0, o.em[0].code, o.em[0].car, mode != 3);
          if (mode % 3 || k < 28 || k >= 46)
            ps_put (&o, 1, o.em[1].code, o.em[1].car, 1);
          if (mode == 1 && past)
            ps_put (&o, 1, o.em[0].code, o.em[0].car, k >= 40);
          o.released[1] = mode % 3 == 0 && k >= 28;
          ps_step (&c, &o);
        }
      DP_REQUIRE (c.n_x == 1);
      const ps_cross_t *x = &c.x[0];
      DP_CHECK_MSG (fabs (x->within_s - 1.0) < 1e-9
                        && fabs (x->t_out - 3.6) < 1e-9,
                    "control: a crossing's time within a chip");
      if (mode % 3 == 0)
        DP_CHECK_MSG (x->good[1] == 1 && x->kept[1] == (mode == 0)
                          && x->good[0] == -1 && x->kept[0] == -1,
                      "control: which of the two was `locked` at a drop");
      if (mode == 0)
        DP_CHECK_MSG (isnan (x->t_drop[0]) && fabs (x->t_drop[1] - 2.8) < 1e-9
                          && x->drop_end[1] == PS_END_DUP
                          && x->t_back[0] == x->t_out
                          && fabs (x->t_back[1] - 4.6) < 1e-9,
                      "control: the dropped one, and when it is back");
      else if (mode == 1)
        DP_CHECK_MSG (x->after[0] == 1 && x->after[1] == 0 && !x->unlocked[0]
                          && x->unlocked[1] && isnan (x->t_drop[0]),
                      "control: a receiver that left on the other emitter, "
                      "and whether it said so");
      else if (mode == 2)
        DP_CHECK_MSG (x->after[0] == 0 && x->after[1] == 1
                          && isnan (x->t_drop[0]) && isnan (x->t_drop[1]),
                      "control: a crossing both hold through");
      ps_score_free (&c);
    }

  /* the bits: a window at a latency, inverted, and somebody else's */
  static float _Complex y[PS_WIN];
  static uint8_t want[PS_WIN + PS_LAGS], other[PS_WIN + PS_LAGS];
  for (size_t j = 0; j < PS_WIN + PS_LAGS; j++)
    {
      want[j]  = dp_wfm_draw_range (1, 0, 0, 0, j, 0, -1, 1) < 0.0;
      other[j] = dp_wfm_draw_range (2, 0, 0, 0, j, 0, -1, 1) < 0.0;
    }
  for (long j = 0; j < PS_WIN; j++)
    y[j] = (want[PS_LAGS - 37 + j] ? 1.0f : -1.0f) * (j % 50 ? 1.0f : -1.0f);
  int flip = 0;
  DP_CHECK_NEAR (ps_errors (y, want, &flip), 0.02, 0.002);
  DP_CHECK_MSG (flip, "control: an inverted window is seen as inverted");
  DP_CHECK_MSG (ps_errors (y, other, &flip) > 0.4,
                "control: another emitter's bits do not pass");
  return 0;
}

int
main (int argc, char **argv)
{
  int         check = 0, threads = 0, carrier = 0;
  uint32_t    seed = 1;
  double      from = 0.0, to = INFINITY, esn0_db = PS_MASK_ESN0_DB;
  double      window = NAN, length = 600.0, lat = 35.0;
  int         age    = 0;
  uint32_t    draw   = 0;
  const char *orbits = CC_DATA_DIR "/starlink-orbits.csv";
  const char *timing = CC_DATA_DIR "/starlink-timing.csv";
  for (int i = 1; i < argc; i++)
    {
      if (strcmp (argv[i], "--check") == 0)
        check = 1;
      else if (strcmp (argv[i], "--carrier") == 0 && i + 1 < argc)
        {
          i++;
          DP_REQUIRE (!strcmp (argv[i], "2.2") || !strcmp (argv[i], "2.8"));
          carrier = !strcmp (argv[i], "2.8");
        }
      else if (strcmp (argv[i], "--seed") == 0 && i + 1 < argc)
        seed = (uint32_t)strtoul (argv[++i], NULL, 10);
      else if (strcmp (argv[i], "--esn0") == 0 && i + 1 < argc)
        {
          char *end;
          esn0_db = strtod (argv[++i], &end);
          DP_REQUIRE_MSG (*end == 0 && end != argv[i] && isfinite (esn0_db),
                          "--esn0 takes the Es/N0 at the mask, dB");
        }
      else if (strcmp (argv[i], "--threads") == 0 && i + 1 < argc)
        threads = atoi (argv[++i]);
      else if (strcmp (argv[i], "--from") == 0 && i + 1 < argc)
        from = atof (argv[++i]);
      else if (strcmp (argv[i], "--to") == 0 && i + 1 < argc)
        to = atof (argv[++i]);
      else if (strcmp (argv[i], "--window") == 0 && i + 1 < argc)
        window = atof (argv[++i]);
      else if (strcmp (argv[i], "--length") == 0 && i + 1 < argc)
        length = atof (argv[++i]);
      else if (strcmp (argv[i], "--lat") == 0 && i + 1 < argc)
        lat = atof (argv[++i]);
      else if (strcmp (argv[i], "--age") == 0 && i + 1 < argc)
        age = atoi (argv[++i]) != 0;
      else if (strcmp (argv[i], "--draw") == 0 && i + 1 < argc)
        draw = (uint32_t)strtoul (argv[++i], NULL, 10);
      else if (strcmp (argv[i], "--orbits") == 0 && i + 1 < argc)
        orbits = argv[++i];
      else if (strcmp (argv[i], "--timing") == 0 && i + 1 < argc)
        timing = argv[++i];
      else
        DP_REQUIRE_FMT (0, "unknown argument %s", argv[i]);
    }
  uint8_t code[DP_CCSDS_415_SF];
  dp_dsss_gold_1023 (code);
  if (check)
    {
      DP_REQUIRE (ps_check_schedule () == 0);
      DP_REQUIRE (ps_check_render (code) == 0);
      DP_REQUIRE (ps_check_window (code) == 0);
      DP_REQUIRE (ps_check_orbits (code, orbits, timing) == 0);
      DP_REQUIRE (ps_check_scorer () == 0);
      DP_REQUIRE (ps_check_alone (code) == 0);
      DP_TEST_END ("validate_async_dsss_pool_scene");
    }
  ps_scene_t s;
  DP_REQUIRE (ps_schedule (&s, carrier, seed) == 0);
  s.esn0_db = esn0_db;
  if (!isnan (window))
    {
      cn_tables_t c;
      DP_REQUIRE_MSG (cn_load (&c, orbits, timing), "both tables read");
      from = window;
      to   = window + length;
      DP_REQUIRE (ps_window (&s, &c, lat, age, seed, draw, from, to, threads)
                  == 0);
      cn_free (&c);
    }
  to = fmin (to, s.end_s);
  DP_REQUIRE (from >= 0.0 && from < to);
  ps_score_t c;
  ps_score_init (&c, &s);
  DP_REQUIRE (ps_run (&c, &s, code, from, to, seed, threads) == 0);
  ps_report (&c, from, to);
  ps_score_free (&c);
  DP_TEST_EMIT_END ("validate_async_dsss_pool_scene");
}
