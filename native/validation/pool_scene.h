/**
 * @file pool_scene.h
 * @brief Satellites over one pool at the 415.1-B-1 point, and their signal:
 *        a window of the constellation, or passes the caller sets
 *        (docs/design/pool-constellation-scene.md).
 *
 * Two programs use it: the scene's validator (async_dsss_pool_scene.c), which
 * says what the scene assumes, and the pool's benchmark. The render is on any
 * number of threads and the stream is the same bytes at every count, which
 * the validator's --check holds.
 */
#ifndef DP_VALIDATION_POOL_SCENE_H
#define DP_VALIDATION_POOL_SCENE_H

#include "constellation.h"
#include "doppler/dp_parallel.h"
#include "dp_air_test.h"
#include "dp_s415_test.h"
#include "dp_test.h"
#include <stdlib.h>
#include <string.h>

/** The pool's receivers. */
#define PS_RX 10
/** How long the pool keeps a receiver whose flags are down, s, and its
 *  refine: fade_hold_s and refine as Ccsds415Pool ships them
 *  (objects/async_dsss_pool.toml). */
#define PS_HOLD_S DP_CCSDS_415_FADE_HOLD_S
#define PS_REFINE true
/** Es/N0 at the mask, dB, unless the caller gives another: the design
 *  floor. */
#define PS_MASK_ESN0_DB 4.0
/** Groups rendered at once. */
#define PS_GROUPS 8u
/** The most a window of the constellation has. */
#define PS_MAX 48
/** A track's knot spacing, s. */
#define PS_KNOT_S 1.0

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
static inline double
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
static inline double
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
static inline double
ps_lvl (const ps_scene_t *s, int i, double t)
{
  if (s->orbits)
    return cn_level (&s->e[i].orbit, s->mask_km, s->e[i].rise + t);
  return 20.0 * log10 (s->mask_km / dp_pass_range_at (&s->g, t - s->g.tmax));
}

/* Where the sources' one frame clock is at receive time `t`, in symbols,
   through emitter i's path delay at its rise. */
static inline double
ps_frame_sym (const ps_scene_t *s, int i, double t)
{
  return (t - s->e[i].rise_km / DP_PASS_C_KMS) * DP_CCSDS_415_SYM_TEST;
}

/* The same within a frame, [0, 1000): under 275 is the code-only gap. */
static inline double
ps_frame_pos (const ps_scene_t *s, int i, double t)
{
  const double f = DP_CCSDS_415_FRAME_SYM, n = ps_frame_sym (s, i, t);
  return n - f * floor (n / f);
}

/* Emitters up at `t`. */
static inline int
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
static inline int
ps_window_of (ps_scene_t *s, const cn_tables_t *c, const cn_pass_t *q,
              size_t n, int age, uint32_t seed, uint32_t draw, double from,
              double to)
{
  const double rc = dp_ccsds_415_chip_rate (s->fc), f = DP_CCSDS_415_FRAME_SYM;
  const double sf = (double)DP_CCSDS_415_SF;
  s->orbits       = 1;
  s->k            = 0;
  s->mask_km      = cn_ref_km (c);
  s->end_s        = to;
  for (size_t j = 0; j < n && q[j].rise < to; j++)
    {
      if (q[j].set <= from)
        continue;
      DP_REQUIRE_MSG (s->k < PS_MAX, "the window's satellites fit");
      const int  i = s->k++;
      ps_pass_t *e = &s->e[i];
      cn_pass_t  p = q[j];
      cn_draw (&p, c, s->fc, age, 0.0, seed, draw, j);
      *e = (ps_pass_t){ .rise    = p.rise,
                        .set     = p.set,
                        .dt      = p.dt,
                        .seed    = seed * 100u + (uint32_t)i,
                        .rise_km = cn_range (&p, p.rise),
                        .orbit   = p,
                        .id      = c->orbit[p.sat].id };
      /* the count's phase is against a clock of chips from time 0. Here the
         code starts with a symbol, on the chip that has in its frame, so it
         is what is left of that clock's phase there. */
      const double sym = floor (ps_frame_sym (s, i, e->rise)) + 1.0;
      const double at
          = sym / DP_CCSDS_415_SYM_TEST + e->rise_km / DP_PASS_C_KMS;
      const double c0 = fmod (rc * at, sf) + p.chip0
                        - ceil (fmod (sym, f) * rc / DP_CCSDS_415_SYM_TEST);
      e->code0        = c0 - sf * floor (c0 / sf);
    }
  return 0;
}

/* The same, finding the passes over a station at `lat_deg` itself. */
static inline int
ps_window (ps_scene_t *s, const cn_tables_t *c, double lat_deg, int age,
           uint32_t seed, uint32_t draw, double from, double to, int threads)
{
  size_t     n;
  cn_pass_t *q   = cn_passes (c, lat_deg, to, &n, threads);
  const int  bad = ps_window_of (s, c, q, n, age, seed, draw, from, to);
  free (q);
  return bad;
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
static inline double
ps_moved (const ps_scene_t *s, int i, double t0, double sym)
{
  const double cps = dp_ccsds_415_chip_rate (s->fc) / DP_CCSDS_415_SYM_TEST;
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
static inline int
ps_part_build (ps_render_t *r, int i)
{
  const ps_scene_t *s  = r->s;
  const ps_pass_t  *e  = &s->e[i];
  ps_part_t        *p  = &r->p[i];
  const double      t0 = r->from + (double)r->k / DP_CCSDS_415_FS;
  /* the first whole symbol of the shared clock from its rise, or from here */
  const double sym = floor (ps_frame_sym (s, i, fmax (e->rise, t0))) + 1.0;
  const double lag
      = sym / DP_CCSDS_415_SYM_TEST + e->rise_km / DP_PASS_C_KMS - t0;
  const size_t n     = (size_t)ceil ((e->set - t0) / PS_KNOT_S) + 2;
  const size_t n_sym = (size_t)((e->set - t0) * DP_CCSDS_415_SYM_TEST)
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
      p->code, s->fc, 0.0, 0.0,
      dp_ccsds_415_cn0 (s->esn0_db, DP_CCSDS_415_SYM_TEST),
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
static inline void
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

static inline void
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
static inline void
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

static inline int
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
                      dp_ccsds_415_cn0 (s->esn0_db, DP_CCSDS_415_SYM_TEST),
                      seed, block);
}

/* The next block into r->x; 0 on a refusal. */
static inline int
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

static inline void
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

#endif /* DP_VALIDATION_POOL_SCENE_H */
