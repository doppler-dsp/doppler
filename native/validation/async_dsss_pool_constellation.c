/**
 * @file async_dsss_pool_constellation.c
 * @brief How often two satellites of a real constellation meet in code phase
 *        at one station: a count from the orbits, with no signal
 *        (docs/design/pool-constellation-scene.md).
 *
 * The satellites are the committed table's, all on one code, each up for
 * every pass above 10 degrees. Two of them meet while their code phases are
 * within a chip, the pool's own duplicate distance: there one receiver
 * cannot tell them apart but by carrier. A crossing lasts until they are two
 * chips apart, so a pair that drifts just past one and turns back crosses
 * once, and its length is the time within a chip: the scene's own rule
 * (async_dsss_pool_scene.c). It is slow over CC_SLOW_S. constellation.h has
 * the link.
 *
 * It prints, for each carrier and each prediction error: the passes and how
 * many leave the specification's Doppler span, which are counted apart and
 * in nothing else; how often two meet, how far apart in carrier and level;
 * the slow crossings and their lengths; and the false-lock candidates. A
 * candidate is a meeting CC_NEAR_HZ or less from half the symbol rate apart
 * with the satellite that rose first CC_WEAK_DB or more the weaker. That is
 * the chance of a false lock, not one that happened.
 *
 * The draws of errors and phases share the orbits, so the counts are not
 * independent of each other.
 *
 * Usage:  validate_async_dsss_pool_constellation [--check] [--orbits FILE]
 *             [--timing FILE] [--lat DEG] [--days N] [--draws N] [--seed N]
 *             [--threads N]
 *         validate_async_dsss_pool_constellation --tracks [--up N | --from S]
 *             [--length S] [--carrier 2.2|2.8] [--age 0|1] [--draw N]
 *             [the options above]
 *         validate_async_dsss_pool_constellation --windows [the options above]
 *   --tracks  writes the satellites up in a short window instead: cc_tracks().
 *             Its start is drawn from the seed, evenly over every whole
 *             second of the days with exactly --up satellites up, or with any
 *             number at --up 0, unless --from gives one. With no option it is
 *             five seconds at 2.2 GHz and 35 degrees with ten up at the start,
 *             the first that seed 1 draws.
 *   --windows prints the starts of the scene's ten-minute windows, and the
 *             rule each is picked by is cc_windows()'s.
 */
#include "constellation.h"
#include "doppler/correlator/correlator_core.h"
#include "doppler/dp_parallel.h"
#include "dp_test.h"

/** Both tables, from the build (native/validation/CMakeLists.txt). */
#ifndef CC_DATA_DIR
#error "CC_DATA_DIR is the directory of the two tables"
#endif

/** The grid the code phases are followed on, s. The leftover Doppler changes
 *  by tens of Hz a second at most, so between two points a phase bends by a
 *  hundredth of a chip; a meeting's ends are then solved on the phase. */
#define CC_STEP_S 1.0
#define CC_CHIP ((double)DP_CORRELATOR_SAME_PHASE_CHIPS)
#define CC_FAR 2.0 /* chips: the crossing is over */
#define CC_SLOW_S 5.0
/** What is counted unless the options say otherwise. */
#define CC_DAYS 100.0
#define CC_DRAWS 10u
#define CC_UP_START 10  /* satellites up where --tracks starts */
#define CC_TRACKS_S 5.0 /* and how long it runs */
#define CC_WALK_S 0.04  /* --check's own step */
#define CC_EDGE_DEG 0.2
#define CC_HALF_RATE_HZ (0.5 * DP_CCSDS_415_SYM)
#define CC_NEAR_HZ 15.0
#define CC_WEAK_DB 2.0

/** The prediction errors: two fixed ones, +- s, then the table's two ages. */
static const double cc_fixed[] = { 0.03, 0.1, 0.0, 0.0 };
#define CC_CASES 4

typedef struct
{
  double t0, t1, len; /* first within a chip, last, and the time so, s */
  long   k;           /* the code periods between the two */
  int    back;        /* times it came back within a chip */
  double mid;         /* halfway from t0 to t1 */
  double df, lo, hi;  /* apart in carrier: at mid, least, most, Hz */
  double weaker;      /* the one that rose first under the other, dB */
  double to_set;      /* from mid to the first one's set, s */
  int    past_peak;   /* the first one is past its highest point */
  int    outside;     /* either leaves the span */
} cc_meet_t;

typedef struct
{
  const cn_tables_t *c;
  double             lat, end, fc;
  int                which; /* cc_fixed's */
  uint32_t           seed, draw;
  cn_pass_t         *e; /* in order of rise */
  size_t             n;
  cc_meet_t        **m;
  size_t            *n_m;
} cc_run_t;

static int
cc_less (const void *a, const void *b)
{
  const double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

/* Every pass over the station up to r->end, and room for their crossings. */
static void
cc_passes (cc_run_t *r, int threads)
{
  r->e   = cn_passes (r->c, r->lat, r->end, &r->n, threads);
  r->m   = dp_xcalloc (r->n, sizeof *r->m);
  r->n_m = dp_xcalloc (r->n, sizeof *r->n_m);
}

static void
cc_free (cc_run_t *r)
{
  free (r->e);
  free (r->m);
  free (r->n_m);
}

static void
cc_draw_one (size_t i, void *ctx)
{
  cc_run_t *r = (cc_run_t *)ctx;
  cn_draw (&r->e[i], r->c, r->fc, r->which - 2, cc_fixed[r->which], r->seed,
           r->draw, i);
}

/* The two code phases' difference at t, chips, not folded. */
static double
cc_apart (const cc_run_t *r, const cn_pass_t *a, const cn_pass_t *b, double t)
{
  return cn_chips (a, r->fc, t) - cn_chips (b, r->fc, t);
}

/* Where that difference passes `v` between t0 and t1. */
static double
cc_solve (const cc_run_t *r, const cn_pass_t *a, const cn_pass_t *b, double t0,
          double t1, double v)
{
  const int up = cc_apart (r, a, b, t1) > v;
  for (int k = 0; k < 40; k++)
    {
      const double t = 0.5 * (t0 + t1);
      if ((cc_apart (r, a, b, t) > v) == up)
        t1 = t;
      else
        t0 = t;
    }
  return 0.5 * (t0 + t1);
}

/* Pass i, the first to rise, and another were within a chip from t0 to t1,
   k code periods apart: `again` when they were not CC_FAR apart since the
   last time, which is then the same crossing. */
static void
cc_note (cc_run_t *r, size_t i, int again, long k, double t0, double t1,
         size_t *cap)
{
  cc_meet_t *l = r->n_m[i] ? &r->m[i][r->n_m[i] - 1] : NULL;
  if (again && l->k == k)
    {
      l->t1 = t1;
      l->len += t1 - t0;
      l->back++;
      return;
    }
  if (r->n_m[i] == *cap)
    {
      *cap    = *cap ? 2 * *cap : 4;
      r->m[i] = dp_xrealloc (r->m[i], *cap * sizeof *l);
    }
  r->m[i][r->n_m[i]++]
      = (cc_meet_t){ .t0 = t0, .t1 = t1, .len = t1 - t0, .k = k };
}

/* The rest of what a crossing of pass i with `b` is reported by. */
static void
cc_fill (const cc_run_t *r, size_t i, const cn_pass_t *b, cc_meet_t *m)
{
  const cn_pass_t *a = &r->e[i];
  m->mid             = 0.5 * (m->t0 + m->t1);
  m->lo              = INFINITY;
  for (int k = 0; k <= 8; k++)
    {
      const double t = m->t0 + (m->t1 - m->t0) * k / 8.0;
      const double d = fabs (cn_f (a, r->fc, t) - cn_f (b, r->fc, t));
      m->lo          = fmin (m->lo, d);
      m->hi          = fmax (m->hi, d);
      if (k == 4)
        m->df = d;
    }
  m->weaker    = cn_level (b, 1.0, m->mid) - cn_level (a, 1.0, m->mid);
  m->to_set    = a->set - m->mid;
  m->past_peak = m->mid > a->t0 + a->p.peak_s;
  m->outside   = a->outside || b->outside;
}

/* Pass i against every pass that rises while it is up. */
static void
cc_meet_one (size_t i, void *ctx)
{
  cc_run_t        *r   = (cc_run_t *)ctx;
  const cn_pass_t *a   = &r->e[i];
  const double     sf  = (double)DP_CCSDS_415_SF;
  size_t           cap = 0;
  r->m[i]              = NULL;
  r->n_m[i]            = 0;
  for (size_t j = i + 1; j < r->n && r->e[j].rise < a->set; j++)
    {
      const cn_pass_t *b     = &r->e[j];
      const size_t     first = r->n_m[i];
      const double     end   = fmin (a->set, b->set);
      double           t0 = b->rise, d0 = cc_apart (r, a, b, t0);
      double           open  = fabs (remainder (d0, sf)) < CC_CHIP ? t0 : NAN;
      long             k     = lround (d0 / sf);
      int              again = 0;
      while (t0 < end)
        {
          const double t1 = fmin (t0 + CC_STEP_S, end);
          const double d1 = cc_apart (r, a, b, t1);
          const double lo = fmin (d0, d1), hi = fmax (d0, d1);
          const long   k0 = (long)ceil ((lo - CC_CHIP) / sf);
          const long   k1 = (long)floor ((hi + CC_CHIP) / sf);
          const int    up = d1 >= d0;
          /* the code periods whose chip this step touches, in its order */
          for (long z = 0; z <= k1 - k0; z++)
            {
              k                 = up ? k0 + z : k1 - z;
              const double at   = (double)k * sf;
              const double in   = up ? at - CC_CHIP : at + CC_CHIP;
              const double out  = up ? at + CC_CHIP : at - CC_CHIP;
              const int    left = up ? d1 >= out : d1 <= out;
              /* the end of a step that began past this chip's far side */
              if (isnan (open) && (up ? d0 >= out : d0 <= out))
                continue;
              if (isnan (open))
                open = (up ? d0 >= in : d0 <= in)
                           ? t0
                           : cc_solve (r, a, b, t0, t1, in);
              if (left)
                {
                  cc_note (r, i, again, k, open,
                           cc_solve (r, a, b, t0, t1, out), &cap);
                  open  = NAN;
                  again = 1;
                }
            }
          if (fabs (remainder (d1, sf)) >= CC_FAR)
            again = 0;
          t0 = t1;
          d0 = d1;
        }
      if (!isnan (open))
        cc_note (r, i, again, k, open, end, &cap);
      for (size_t q = first; q < r->n_m[i]; q++)
        cc_fill (r, i, b, &r->m[i][q]);
    }
}

/* ── What is printed ────────────────────────────────────────────────────── */

typedef struct
{
  double *v;
  size_t  n, cap;
} cc_list_t;

static void
cc_push (cc_list_t *l, double v)
{
  if (l->n == l->cap)
    {
      l->cap = l->cap ? 2 * l->cap : 1024;
      l->v   = dp_xrealloc (l->v, l->cap * sizeof v);
    }
  l->v[l->n++] = v;
}

/* Quantile q of a sorted list, NAN of an empty one. */
static double
cc_q (const cc_list_t *l, double q)
{
  return l->n ? l->v[(size_t)(q * (double)(l->n - 1) + 0.5)] : NAN;
}

enum
{
  CC_DF,     /* apart in carrier, Hz */
  CC_DB,     /* apart in level */
  CC_LEN,    /* a slow crossing's time within a chip, s */
  CC_TO_SET, /* a candidate's meeting to the first one's set, s */
  CC_LISTS
};

typedef struct
{
  size_t    passes, outside, meets, meets_outside, back, past_peak;
  double    span_hz; /* the largest |apart in carrier| of a meeting */
  cc_list_t l[CC_LISTS];
} cc_sum_t;

/* One draw of errors and phases, added to the sum. */
static void
cc_add (cc_run_t *r, cc_sum_t *s, int threads)
{
  dp_parallel_for (r->n, cc_draw_one, r, threads);
  dp_parallel_for (r->n, cc_meet_one, r, threads);
  for (size_t i = 0; i < r->n; i++)
    {
      s->passes += r->e[i].rise >= 0.0;
      s->outside += r->e[i].rise >= 0.0 && r->e[i].outside;
      for (size_t j = 0; j < r->n_m[i]; j++)
        {
          const cc_meet_t *m = &r->m[i][j];
          if (m->mid < 0.0 || m->mid >= r->end)
            continue;
          s->back += (size_t)m->back;
          if (m->outside)
            {
              s->meets_outside++;
              continue;
            }
          s->meets++;
          s->span_hz = fmax (s->span_hz, m->hi);
          cc_push (&s->l[CC_DF], m->df);
          cc_push (&s->l[CC_DB], fabs (m->weaker));
          if (m->len > CC_SLOW_S)
            cc_push (&s->l[CC_LEN], m->len);
          if (m->hi >= CC_HALF_RATE_HZ - CC_NEAR_HZ
              && m->lo <= CC_HALF_RATE_HZ + CC_NEAR_HZ
              && m->weaker >= CC_WEAK_DB)
            {
              cc_push (&s->l[CC_TO_SET], m->to_set);
              s->past_peak += (size_t)m->past_peak;
            }
        }
      free (r->m[i]);
    }
  for (int k = 0; k < CC_LISTS; k++)
    if (s->l[k].n)
      qsort (s->l[k].v, s->l[k].n, sizeof *s->l[k].v, cc_less);
}

static void
cc_sum_free (cc_sum_t *s)
{
  for (int k = 0; k < CC_LISTS; k++)
    free (s->l[k].v);
}

#define CC_UP 64
/* The time with 0, 1, 2, ... up over [0, end), s. */
static void
cc_up (const cc_run_t *r, double up[CC_UP])
{
  double *on = dp_xmallocn (r->n, sizeof *on);
  double *of = dp_xmallocn (r->n, sizeof *of);
  for (size_t i = 0; i < r->n; i++)
    {
      on[i] = fmax (0.0, r->e[i].rise);
      of[i] = fmin (r->end, r->e[i].set);
    }
  qsort (on, r->n, sizeof *on, cc_less);
  qsort (of, r->n, sizeof *of, cc_less);
  memset (up, 0, CC_UP * sizeof *up);
  double t = 0.0;
  size_t a = 0, b = 0;
  while (b < r->n)
    {
      const int    rise = a < r->n && on[a] < of[b];
      const double next = rise ? on[a] : of[b];
      const size_t n    = a - b;
      up[n < CC_UP ? n : CC_UP - 1] += next - t;
      t = next;
      a += (size_t)rise;
      b += (size_t)!rise;
    }
  up[0] += r->end - t;
  free (on);
  free (of);
}

static double
cc_mean_up (const double up[CC_UP])
{
  double m = 0.0, all = 0.0;
  for (int k = 0; k < CC_UP; k++)
    {
      m += k * up[k];
      all += up[k];
    }
  return m / all;
}

static void
cc_print_up (const cc_run_t *r)
{
  double up[CC_UP], ten = 0.0, more = 0.0;
  int    most = 0;
  cc_up (r, up);
  for (int k = 0; k < CC_UP; k++)
    {
      most = up[k] > 0.0 ? k : most;
      ten += k >= 10 ? up[k] : 0.0;
      more += k > 10 ? up[k] : 0.0;
    }
  printf ("# in view\nlat_deg,satellites,days,mean_up,most_up,ten_or_more_pct,"
          "over_ten_pct\n%.0f,%d,%.0f,%.2f,%d,%.2f,%.2f\n",
          r->lat, r->c->n, r->end / CN_DAY_S, cc_mean_up (up), most,
          100.0 * ten / r->end, 100.0 * more / r->end);
  printf ("# share of time by number up\nup,pct\n");
  for (int k = 0; k <= most; k++)
    printf ("%d,%.3f\n", k, 100.0 * up[k] / r->end);
}

static void
cc_print_row (const cc_run_t *r, const cc_sum_t *s)
{
  const double     n  = (double)s->passes;
  const cc_list_t *df = &s->l[CC_DF], *db = &s->l[CC_DB];
  const cc_list_t *len = &s->l[CC_LEN], *set = &s->l[CC_TO_SET];
  char             name[32];
  if (r->which < 2)
    snprintf (name, sizeof name, "%.2f s", cc_fixed[r->which]);
  else
    snprintf (name, sizeof name, "%.2f d old", r->c->age_d[r->which - 2]);
  printf ("%.1f,%.0f,%s,%zu,%zu,%.4f,%.1f,%.1f,%.1f,%.1f,%.4f,%.1f,%.1f,%.1f,"
          "%zu,%.0f,%.0f,%.0f,%.0f,%zu\n",
          r->fc / 1e9, r->lat, name, s->passes, s->outside,
          (double)s->meets / n, cc_q (df, 0.5), cc_q (df, 0.95),
          cc_q (db, 0.5), cc_q (db, 0.95), (double)len->n / n, cc_q (len, 0.5),
          cc_q (len, 0.95), cc_q (len, 1.0), set->n,
          set->n ? n / (double)set->n : NAN, cc_q (set, 0.5), cc_q (set, 0.95),
          cc_q (set, 1.0), s->past_peak);
  fflush (stdout);
}

static void
cc_count (cc_run_t *r, uint32_t draws, int threads)
{
  cc_passes (r, threads);
  cc_print_up (r);
  printf (
      "# crossings\nfc_ghz,lat_deg,prediction,passes,outside,"
      "per_pass,apart_hz_median,apart_hz_95,apart_db_median,apart_db_95,"
      "slow_per_pass,slow_median_s,slow_95_s,slow_most_s,false_lock_chances,"
      "one_in_passes,to_set_median_s,to_set_95_s,to_set_most_s,past_peak\n");
  for (int f = 0; f < 2; f++)
    for (r->which = 0; r->which < CC_CASES; r->which++)
      {
        cc_sum_t s = { 0 };
        r->fc      = f ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
        for (r->draw = 0; r->draw < draws; r->draw++)
          cc_add (r, &s, threads);
        cc_print_row (r, &s);
        cc_sum_free (&s);
      }
  cc_free (r);
}

/* ── One window's tracks ────────────────────────────────────────────────── */

/* A start for cc_tracks(): seed's first draw of the whole seconds of the days
   that have exactly `want` satellites up, each as likely, and nothing else
   about them asked. Prints the rule. NAN when there is none. */
static double
cc_start_up (cc_run_t *r, double days, int want, int threads)
{
  const size_t n = (size_t)(days * CN_DAY_S);
  size_t       m;
  cn_pass_t   *e  = cn_passes (r->c, r->lat, (double)n, &m, threads);
  int         *up = dp_xcalloc (n + 1, sizeof *up); /* the steps, then sums */
  size_t       k = 0, at = 0;
  for (size_t i = 0; i < m; i++)
    {
      const double a = fmax (0.0, ceil (e[i].rise));
      const double b = floor (e[i].set) + 1.0;
      if (a < (double)n)
        up[(size_t)a]++;
      if (a < (double)n && b < (double)n)
        up[(size_t)b]--;
    }
  for (size_t j = 1; j < n; j++)
    up[j] += up[j - 1];
  for (size_t j = 0; j < n; j++)
    k += up[j] == want;
  /* cn_start()'s draw, over those seconds alone */
  size_t left = (size_t)cn_start (r->seed, (double)k / CN_DAY_S);
  while (k && (up[at] != want || left--))
    at++;
  printf ("# start: drawn at random by seed %u from every second of %.0f days "
          "with exactly %d up,\n# which is %.2f%% of them\n",
          r->seed, days, want, 100.0 * (double)k / (double)n);
  free (up);
  free (e);
  return k ? (double)at : NAN;
}

/* The satellites of [from, from + len] and, at every whole second each is up,
   both ends too, where it is, what the steering leaves of its Doppler, its
   level and its code phase. A reader joins the knots with straight lines; the
   last block says how far that is off at most, from halfway between every
   two. */
static int
cc_tracks (cc_run_t *r, const char *orbits, double days, int want, double from,
           double len, int threads)
{
  char  line[512];
  FILE *f = fopen (orbits, "r"); /* its source and date, as they stand */
  while (f && fgets (line, sizeof line, f) && line[0] == '#')
    fputs (line, stdout);
  if (f)
    fclose (f);
  const int drawn = isnan (from) && want > 0;
  if (isnan (from))
    from = drawn ? cc_start_up (r, days, want, threads)
                 : cn_start (r->seed, days);
  const double to = from + len, ref = cn_ref_km (r->c);
  double       off[4] = { 0.0 };
  size_t       up = 0, last = 0, first = 0;
  DP_REQUIRE_MSG (from == floor (from) && len == floor (len),
                  "a window starts and ends on a whole second");
  r->end = to;
  cc_passes (r, threads);
  dp_parallel_for (r->n, cc_draw_one, r, threads);
  printf ("# window\nfc_ghz,lat_deg,from_s,to_s,age_d,seed,draw,ref_km\n"
          "%.1f,%.0f,%.0f,%.0f,%.2f,%u,%u,%.1f\n",
          r->fc / 1e9, r->lat, from, to, r->c->age_d[r->which - 2], r->seed,
          r->draw, ref);
  printf ("# satellites\nsat,norad_id,rise_s,set_s,timing_error_s,"
          "code_at_rise_chips,outside\n");
  for (size_t i = 0; i < r->n; i++)
    if (r->e[i].set > from)
      printf ("%zu,%d,%.3f,%.3f,%.5f,%.4f,%d\n", i,
              r->c->orbit[r->e[i].sat].id, r->e[i].rise, r->e[i].set,
              -r->e[i].dt, r->e[i].chip0, r->e[i].outside);
  printf ("# knots\nt_s,sat,az_deg,el_deg,residual_hz,residual_hz_s,level_db,"
          "code_chips\n");
  for (double t = from; t <= to; t++)
    for (size_t i = 0; i < r->n; i++)
      {
        const cn_pass_t *e = &r->e[i];
        double           az, el, f[3];
        if (t < e->rise || t > e->set)
          continue;
        last += t == to;
        first += t == from;
        cn_look (e, t, &az, &el);
        for (int k = 0; k < 3; k++)
          f[k] = cn_f (e, r->fc, t + 0.5 * k);
        printf ("%.0f,%zu,%.4f,%.4f,%.4f,%.4f,%.4f,%.5f\n", t, i, az, el, f[0],
                cn_f (e, r->fc, t + 0.5) - cn_f (e, r->fc, t - 0.5),
                cn_level (e, ref, t), cn_chips (e, r->fc, t));
        if (t + 1.0 > fmin (to, e->set))
          continue;
        const double c[3]
            = { cn_chips (e, r->fc, t), cn_chips (e, r->fc, t + 0.5),
                cn_chips (e, r->fc, t + 1.0) };
        const double per = dp_ccsds_415_chip_rate (r->fc) / r->fc;
        off[0]           = fmax (off[0], fabs (0.5 * (f[0] + f[2]) - f[1]));
        off[1]           = fmax (off[1], fabs (0.5 * (c[0] + c[2]) - c[1]));
        /* the phase from the straight-line Doppler, over that second */
        off[2]
            = fmax (off[2], fabs (0.5 * (f[0] + f[2]) * per - (c[2] - c[0])));
        off[3] = fmax (
            off[3],
            fabs (0.5 * (cn_level (e, ref, t) + cn_level (e, ref, t + 1.0))
                  - cn_level (e, ref, t + 0.5)));
      }
  printf ("# straight lines between knots are off by at most\nresidual_hz,"
          "code_chips,code_from_residual_chips_per_s,level_db\n"
          "%.2g,%.2g,%.2g,%.2g\n",
          off[0], off[1], off[2], off[3]);
  for (size_t i = 0; i < r->n; i++)
    up += r->e[i].rise <= to && r->e[i].set >= to;
  DP_CHECK_MSG (!drawn || first == (size_t)want,
                "as many are up at the start as were asked for");
  DP_CHECK_MSG (up == last, "a satellite still up has its last knot at to_s");
  cc_free (r);
  return 0;
}

/* ── The scene's windows ────────────────────────────────────────────────── */

typedef struct
{
  double t0, len;
} cc_slow_t;

static int
cc_by_len (const void *a, const void *b)
{
  return cc_less (&((const cc_slow_t *)a)->len, &((const cc_slow_t *)b)->len);
}

/* Print a window's row: its name, its start and the value it was taken for. */
static void
cc_print_window (const cc_run_t *r, const char *name, double from, double len,
                 double value)
{
  double up = 0.0;
  for (size_t i = 0; i < r->n; i++)
    up += fmax (0.0,
                fmin (from + len, r->e[i].set) - fmax (from, r->e[i].rise));
  printf ("%s,%.1f,%.0f,%.0f,%.2f,%.2f\n", name, r->fc / 1e9, from, len,
          up / len, value);
}

/* The windows of `len` s that validate_async_dsss_pool_scene is run on, each
   by a rule and none by its result:
     typical  a time drawn from the seed, whatever is up;
     busy     of the windows that start each minute, the one at the 95% point
              of the average number up;
     slow50   with the slow crossing of median length in its middle;
     slow95   and the one at the 95% point.
   The crossings are the first draw's, of satellites inside the span. */
static int
cc_windows (cc_run_t *r, double len, int threads)
{
  const size_t n    = (size_t)((r->end - len) / 60.0);
  const double days = r->end / CN_DAY_S;
  cc_passes (r, threads);
  cc_slow_t *w = dp_xcalloc (n, sizeof *w); /* the start, and the average up */
  for (size_t j = 0; j < n; j++)
    w[j].t0 = 60.0 * (double)j;
  for (size_t i = 0; i < r->n; i++)
    {
      const cn_pass_t *e = &r->e[i];
      const double     a = fmax (0.0, floor ((e->rise - len) / 60.0));
      for (size_t j = (size_t)a; j < n && w[j].t0 < e->set; j++)
        w[j].len += fmax (0.0, fmin (w[j].t0 + len, e->set)
                                   - fmax (w[j].t0, e->rise))
                    / len;
    }
  qsort (w, n, sizeof *w, cc_by_len);
  const cc_slow_t busy = w[(size_t)(0.95 * (double)(n - 1) + 0.5)];
  free (w);
  printf ("# windows\nwindow,fc_ghz,from_s,length_s,mean_up,value\n");
  for (int f = 0; f < 2; f++)
    {
      cc_slow_t *x = NULL;
      size_t     k = 0, cap = 0;
      r->fc = f ? DP_CCSDS_415_FC_HI : DP_CCSDS_415_FC_LO;
      dp_parallel_for (r->n, cc_draw_one, r, threads);
      dp_parallel_for (r->n, cc_meet_one, r, threads);
      for (size_t i = 0; i < r->n; i++)
        {
          for (size_t j = 0; j < r->n_m[i]; j++)
            {
              const cc_meet_t *m = &r->m[i][j];
              if (m->outside || m->len <= CC_SLOW_S || m->mid < 0.5 * len
                  || m->mid > r->end - 0.5 * len)
                continue;
              if (k == cap)
                {
                  cap = cap ? 2 * cap : 1024;
                  x   = dp_xrealloc (x, cap * sizeof *x);
                }
              x[k++] = (cc_slow_t){ m->mid, m->len };
            }
          free (r->m[i]);
        }
      DP_REQUIRE_MSG (k > 0, "there are slow crossings");
      qsort (x, k, sizeof *x, cc_by_len);
      cc_print_window (r, "typical", cn_start (r->seed, days), len, NAN);
      cc_print_window (r, "busy", busy.t0, len, busy.len);
      for (int q = 0; q < 2; q++)
        {
          const cc_slow_t *m
              = &x[(size_t)((q ? 0.95 : 0.5) * (double)(k - 1) + 0.5)];
          cc_print_window (r, q ? "slow95" : "slow50",
                           floor (m->t0 - 0.5 * len), len, m->len);
        }
      free (x);
    }
  cc_free (r);
  return 0;
}

/* ── --check ────────────────────────────────────────────────────────────── */

/* The mean number up without finding a pass: a satellite's argument and its
   node's longitude from the station are both uniform over a long time, so it
   is the longitude the visible cap spans at each latitude, averaged over the
   orbit. */
static double
cc_mean_closed (const cn_tables_t *c, double lat_deg)
{
  const double R = M_PI / 180.0, em = DP_S415_PASS_MASK_DEG * R;
  const int    n   = 2000;
  double       sum = 0.0;
  for (int i = 0; i < c->n; i++)
    {
      const cn_orbit_t *o  = &c->orbit[i];
      const double      rs = DP_PASS_RE_KM + o->alt_km;
      const double      g  = acos (DP_PASS_RE_KM * cos (em) / rs) - em;
      for (int j = 0; j < n; j++)
        {
          const double s
              = sin (o->incl_deg * R) * sin (2.0 * M_PI * (j + 0.5) / n);
          const double x = (cos (g) - s * sin (lat_deg * R))
                           / (sqrt (1.0 - s * s) * cos (lat_deg * R));
          sum += x >= 1.0 ? 0.0 : x <= -1.0 ? 1.0 : acos (x) / M_PI;
        }
    }
  return sum / n;
}

/* Crossings a pass without looking for one: two phases that are random pass a
   given point once a code period, so the crossings are the chips the pairs
   move against each other over the code's length; and a pair overlaps at its
   first moment with the chance of two chips in it. One that comes back within
   a chip passes twice. */
static double
cc_expect (const cc_run_t *r)
{
  const double per_hz = dp_ccsds_415_chip_rate (r->fc) / r->fc;
  double       chips = 0.0, pairs = 0.0, passes = 0.0;
  for (size_t i = 0; i < r->n; i++)
    {
      const cn_pass_t *a = &r->e[i];
      passes += a->rise >= 0.0;
      for (size_t j = i + 1; j < r->n && r->e[j].rise < a->set; j++)
        {
          const cn_pass_t *b = &r->e[j];
          pairs += b->rise >= 0.0;
          for (double t = fmax (0.0, b->rise) + 1.0;
               t < fmin (r->end, fmin (a->set, b->set)); t += 2.0)
            chips += 2.0 * per_hz
                     * fabs (cn_f (a, r->fc, t) - cn_f (b, r->fc, t));
        }
    }
  return (chips + 2.0 * CC_CHIP * pairs) / (double)DP_CCSDS_415_SF / passes;
}

/* Every pass is found, and once: against who is above the mask at instants
   spread over the run. A pass turns at its altitude's own rate and the table
   at the measured one, a second or so apart at a rise or a set, so a satellite
   within CC_EDGE_DEG of the mask, seen from the Earth's center, is left out.
 */
static size_t
cc_missed (const cc_run_t *r)
{
  const double R = M_PI / 180.0, em = DP_S415_PASS_MASK_DEG * R;
  size_t       wrong = 0;
  for (double t = 11.0; t < r->end; t += 977.0)
    {
      int *up = dp_xcalloc ((size_t)r->c->n, sizeof *up);
      for (size_t i = 0; i < r->n; i++)
        up[r->e[i].sat] += t > r->e[i].rise && t < r->e[i].set;
      for (int i = 0; i < r->c->n; i++)
        {
          dp_pass_t p;
          cn_place (&r->c->orbit[i], r->lat, t, &p);
          const double g    = acos (DP_PASS_RE_KM * cos (em) / p.rs) - em;
          const double past = g - acos (dp_pass_cos_g (&p, 0.0, NULL));
          wrong += fabs (past) > CC_EDGE_DEG * R && up[i] != (past > 0.0);
        }
      free (up);
    }
  return wrong;
}

/* The same crossings of pass i by walking the code phases in small steps, with
   the scene's rule written out: adds how many, and their time in a chip. */
static void
cc_walk (const cc_run_t *r, size_t i, size_t *n, double *len)
{
  const cn_pass_t *a = &r->e[i];
  for (size_t j = i + 1; j < r->n && r->e[j].rise < a->set; j++)
    {
      const cn_pass_t *b    = &r->e[j];
      int              open = 0;
      if (a->outside || b->outside)
        continue;
      for (double t = b->rise; t < fmin (a->set, b->set); t += CC_WALK_S)
        {
          const double d = fabs (
              remainder (cc_apart (r, a, b, t), (double)DP_CCSDS_415_SF));
          if (d < CC_CHIP)
            {
              *n += !open;
              *len += CC_WALK_S;
              open = 1;
            }
          else if (d >= CC_FAR)
            open = 0;
        }
    }
}

/* Every tenth pass's crossings, and all of a pass that has one that turned
   back, against the walk. Satellites outside the span are left out: a few are
   minutes off their prediction and cross in less than a step. */
static void
cc_check_walk (cc_run_t *r, int threads)
{
  size_t n = 0, back = 0, w = 0;
  double len = 0.0, walked = 0.0;
  r->draw = 0;
  dp_parallel_for (r->n, cc_draw_one, r, threads);
  dp_parallel_for (r->n, cc_meet_one, r, threads);
  for (size_t i = 0; i < r->n; i++)
    {
      size_t mine = 0;
      for (size_t j = 0; j < r->n_m[i]; j++)
        mine += r->m[i][j].outside ? 0 : (size_t)r->m[i][j].back;
      if (i % 10 == 0 || mine)
        {
          for (size_t j = 0; j < r->n_m[i]; j++)
            if (!r->m[i][j].outside)
              {
                len += r->m[i][j].len;
                n++;
              }
          back += mine;
          cc_walk (r, i, &w, &walked);
        }
      free (r->m[i]);
    }
  printf ("  %zu crossings, %.1f s within a chip, %zu came back; walked: %zu, "
          "%.1f s\n",
          n, len, back, w, walked);
  DP_CHECK_MSG (back > 0, "some pair drifts past a chip and turns back");
  DP_CHECK_MSG (n == w && fabs (len - walked) < CC_WALK_S * (double)n,
                "the crossings a walk finds, one that turns back being one");
}

static int
cc_check (cc_run_t *r, int threads)
{
  double up[CC_UP];
  r->end = 2.0 * CN_DAY_S;
  cc_passes (r, threads);
  cc_up (r, up);
  const double mean = cc_mean_up (up), closed = cc_mean_closed (r->c, r->lat);
  const size_t missed = cc_missed (r);
  printf ("  %zu passes: %.3f up on average, %.3f from the orbits alone; %zu "
          "looks differ\n",
          r->n, mean, closed, missed);
  DP_CHECK_MSG (missed == 0, "every pass is found, and once");
  DP_CHECK_MSG (fabs (mean / closed - 1.0) < 0.03,
                "the mean number up is the orbits'");
  r->fc = DP_CCSDS_415_FC_HI;
  for (r->which = 0; r->which < CC_CASES; r->which += 2)
    {
      cc_sum_t s    = { 0 };
      double   want = 0.0;
      for (r->draw = 0; r->draw < 4; r->draw++)
        {
          cc_add (r, &s, threads);
          want += cc_expect (r) / 4.0;
        }
      if (r->which)
        cc_check_walk (r, threads);
      const double all = (double)(s.meets + s.meets_outside + s.back);
      const double got = all / (double)s.passes;
      printf ("  %s: %.4f passes over a code phase a pass, %.4f expected from "
              "the Doppler; "
              "at most %.0f Hz apart\n",
              r->which ? "public prediction" : "0.03 s", got, want, s.span_hz);
      /* four standard deviations of the count, were they independent */
      DP_CHECK_MSG (fabs (got / want - 1.0) < 4.0 / sqrt (all),
                    "as many meetings as the Doppler moves codes past");
      DP_CHECK_MSG (r->which || s.span_hz < 0.1 * CC_HALF_RATE_HZ,
                    "a good prediction leaves no two half the rate apart");
      DP_CHECK_MSG (!r->which || s.outside > 0,
                    "and a public one takes some passes outside the span");
      cc_sum_free (&s);
    }
  cc_free (r);
  return 0;
}

int
main (int argc, char **argv)
{
  const char *orbits = CC_DATA_DIR "/starlink-orbits.csv";
  const char *timing = CC_DATA_DIR "/starlink-timing.csv";
  int      check = 0, threads = 0, tracks = 0, windows = 0, want = CC_UP_START;
  uint32_t draws = CC_DRAWS;
  double   days = CC_DAYS, from = NAN, len = CC_TRACKS_S;
  cn_tables_t c;
  cc_run_t    r = {
    .c = &c, .lat = 35.0, .seed = 1, .fc = DP_CCSDS_415_FC_LO, .which = 2
  };
  for (int i = 1; i < argc; i++)
    {
      if (strcmp (argv[i], "--check") == 0)
        {
          check = 1;
          continue;
        }
      if (strcmp (argv[i], "--tracks") == 0)
        {
          tracks = 1;
          continue;
        }
      if (strcmp (argv[i], "--windows") == 0)
        {
          windows = 1;
          continue;
        }
      DP_REQUIRE_FMT (i + 1 < argc, "%s takes a value", argv[i]);
      const char *v = argv[++i];
      if (strcmp (argv[i - 1], "--orbits") == 0)
        orbits = v;
      else if (strcmp (argv[i - 1], "--timing") == 0)
        timing = v;
      else if (strcmp (argv[i - 1], "--lat") == 0)
        r.lat = atof (v);
      else if (strcmp (argv[i - 1], "--days") == 0)
        days = atof (v);
      else if (strcmp (argv[i - 1], "--draws") == 0)
        draws = (uint32_t)strtoul (v, NULL, 10);
      else if (strcmp (argv[i - 1], "--seed") == 0)
        r.seed = (uint32_t)strtoul (v, NULL, 10);
      else if (strcmp (argv[i - 1], "--threads") == 0)
        threads = atoi (v);
      else if (strcmp (argv[i - 1], "--from") == 0)
        from = atof (v);
      else if (strcmp (argv[i - 1], "--up") == 0)
        want = atoi (v);
      else if (strcmp (argv[i - 1], "--length") == 0)
        len = atof (v);
      else if (strcmp (argv[i - 1], "--draw") == 0)
        r.draw = (uint32_t)strtoul (v, NULL, 10);
      else if (strcmp (argv[i - 1], "--age") == 0)
        r.which = 2 + (atoi (v) != 0);
      else if (strcmp (argv[i - 1], "--carrier") == 0)
        r.fc = strcmp (v, "2.8") ? DP_CCSDS_415_FC_LO : DP_CCSDS_415_FC_HI;
      else
        DP_REQUIRE_FMT (0, "unknown argument %s", argv[i - 1]);
    }
  DP_REQUIRE_MSG (cn_load (&c, orbits, timing), "both tables read");
  if (check)
    {
      cc_run_t k = r; /* cc_check() moves its carrier, case and draw */
      DP_REQUIRE (cc_check (&k, threads) == 0);
      DP_REQUIRE (cc_tracks (&r, orbits, 2.0, CC_UP_START, NAN, 2.0, threads)
                  == 0);
      cn_free (&c);
      DP_TEST_END ("validate_async_dsss_pool_constellation");
    }
  if (tracks)
    {
      DP_REQUIRE (cc_tracks (&r, orbits, days, want, from, len, threads) == 0);
      cn_free (&c);
      DP_TEST_EMIT_END ("validate_async_dsss_pool_constellation");
    }
  r.end = days * CN_DAY_S;
  if (windows)
    {
      DP_REQUIRE (cc_windows (&r, 600.0, threads) == 0);
      cn_free (&c);
      DP_TEST_EMIT_END ("validate_async_dsss_pool_constellation");
    }
  cc_count (&r, draws, threads);
  cn_free (&c);
  DP_TEST_EMIT_END ("validate_async_dsss_pool_constellation");
}
