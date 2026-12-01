/**
 * @file mpsk_shadow_runs.c
 * @brief Development tool, not a gate: shadow mode against three builds.
 *
 * Does the log-only timing estimator (dp_mpsk_receiver_shadow_attach())
 * leave MpskReceiver alone, and is its log complete?
 *
 *   gen  DIR              write every input once, with its hash
 *   run  DIR OUT MODE     run the receiver on those files
 *
 * MODE is `orig` (compiled against origin/main, where there is no shadow),
 * `off` (this branch, no shadow attached) or `on:N` (a shadow of N-symbol
 * blocks). `run` refuses a file whose bytes do not hash to the manifest's
 * line, writes to OUT/<case>.rec only what the receiver did (so three modes
 * compare with `cmp`), and refuses a case that did not reach the events it
 * plans. The shadow's mode also writes the whole log (<case>.log, the raw
 * records) and a table of it WITHOUT quality, tau, rate or eye
 * (<case>.csv): those are not to be looked at yet.
 *
 * Two environment variables make the failure cases: SHADOW_NO_EVENT=1 moves
 * the planned reset past the end of the input, and an input file with one
 * byte changed is refused by its hash.
 *
 * Build (A is origin/main's tree, B this branch's):
 *
 *   gcc -O2 -ffp-contract=off -DSHADOW_HAS=0 -I$A/native/inc
 *       -I$A/build/native/inc -I$B/native/tests mpsk_shadow_runs.c
 *       $A/build/libdoppler.a -lm -lpthread -o runs_orig
 *   the same with -DSHADOW_HAS=1 and $B throughout for runs_branch
 */
#include "doppler/dp_complex.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/mpsk_receiver/mpsk_receiver_core.h"
#include "dp_indep_test.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef SHADOW_HAS
#define SHADOW_HAS 1
#endif

#define NSYM 3000u
#define AMP 0.25
#define NINT 3
#define NEVER ((size_t)-1)

/* Seed prefixes: this tool's own, checked at gen against each other and
   against every set already in use. Case i takes SIGN + i and NOISE + i. */
#define SEED_SIGN 0x6d6c696d70000000ull
#define SEED_NOISE 0x51a0b2c3d0000000ull

typedef struct
{
  const char *name;
  int         real;
  double      sps;
  double      tau;      /* symbols                                        */
  double      esn0_db;  /* NAN: no noise                                  */
  double      amp;      /* times AMP                                      */
  double      foff;     /* carrier off the receiver's start, cycles/sample
                           at the input                                   */
  double clock;         /* symbol-spacing scale                           */
  size_t cons[NINT][2]; /* symbol intervals of constant data         */
  size_t flip_every;    /* >0: data flips only this often            */
  size_t sig_on;        /* first symbol with signal                       */
  size_t sig_off;       /* first symbol without again; 0 = never          */
  int    silence;       /* 1: no signal at all (noise only)               */
  int    nan;           /* 1: one NaN sample mid-record                   */
} scase_t;

#define E4 4.0
#define NN NAN
static const scase_t CASES[] = {
  /* name            real sps   tau   Es/N0 amp  foff    clock  constant…  */
  { "n4_t00", 0, 8.0, 0.00, E4, 1.0, 0.0, 1.0, { { 0 } }, 0, 0, 0, 0, 0 },
  { "n4_t25", 0, 8.0, 0.25, E4, 1.0, 0.0, 1.0, { { 0 } }, 0, 0, 0, 0, 0 },
  { "n4_t50", 0, 8.0, 0.50, E4, 1.0, 0.0, 1.0, { { 0 } }, 0, 0, 0, 0, 0 },
  { "n4_t75_s865",
    0,
    8.65,
    0.75,
    E4,
    1.0,
    0.0,
    1.0,
    { { 0 } },
    0,
    0,
    0,
    0,
    0 },
  { "clean_t25", 0, 8.0, 0.25, NN, 1.0, 0.0, 1.0, { { 0 } }, 0, 0, 0, 0, 0 },
  { "noise_only", 0, 8.0, 0.00, E4, 1.0, 0.0, 1.0, { { 0 } }, 0, 0, 0, 1, 0 },
  { "mixed_gaps",
    0,
    8.0,
    0.10,
    E4,
    1.0,
    0.0,
    1.0,
    { { 500, 900 }, { 1301, 1365 }, { 2000, 2640 } },
    0,
    0,
    0,
    0,
    0 },
  { "code_only",
    0,
    8.0,
    0.10,
    E4,
    1.0,
    0.0,
    1.0,
    { { 0, NSYM } },
    0,
    0,
    0,
    0,
    0 },
  { "part_noisy",
    0,
    8.0,
    0.30,
    E4,
    1.0,
    0.0,
    1.0,
    { { 0 } },
    0,
    700,
    2100,
    0,
    0 },
  { "part_clean",
    0,
    8.0,
    0.30,
    NN,
    1.0,
    0.0,
    1.0,
    { { 0 } },
    0,
    700,
    2100,
    0,
    0 },
  { "few_trans", 0, 8.0, 0.20, E4, 1.0, 0.0, 1.0, { { 0 } }, 32, 0, 0, 0, 0 },
  { "low_level", 0, 8.0, 0.20, E4, 0.01, 0.0, 1.0, { { 0 } }, 0, 0, 0, 0, 0 },
  { "carrier_off",
    0,
    8.0,
    0.20,
    E4,
    1.0,
    0.002,
    1.0,
    { { 0 } },
    0,
    0,
    0,
    0,
    0 },
  { "clock_err", 0, 8.0, 0.20, E4, 1.0, 0.0, 1.001, { { 0 } }, 0, 0, 0, 0, 0 },
  { "nonfinite", 0, 8.0, 0.20, E4, 1.0, 0.0, 1.0, { { 0 } }, 0, 0, 0, 0, 1 },
  { "r_n4_t00", 1, 16.0, 0.00, E4, 1.0, 0.0, 1.0, { { 0 } }, 0, 0, 0, 0, 0 },
  { "r_n4_t50", 1, 16.0, 0.50, E4, 1.0, 0.0, 1.0, { { 0 } }, 0, 0, 0, 0, 0 },
  { "r_n4_s173", 1, 17.3, 0.75, E4, 1.0, 0.0, 1.0, { { 0 } }, 0, 0, 0, 0, 0 },
  { "r_clean", 1, 16.0, 0.25, NN, 1.0, 0.0, 1.0, { { 0 } }, 0, 0, 0, 0, 0 },
  { "r_noise_only",
    1,
    16.0,
    0.00,
    E4,
    1.0,
    0.0,
    1.0,
    { { 0 } },
    0,
    0,
    0,
    1,
    0 },
  { "r_mixed_gaps",
    1,
    16.0,
    0.10,
    E4,
    1.0,
    0.0,
    1.0,
    { { 500, 900 }, { 1301, 1365 }, { 2000, 2640 } },
    0,
    0,
    0,
    0,
    0 },
  { "r_part_clean",
    1,
    16.0,
    0.30,
    NN,
    1.0,
    0.0,
    1.0,
    { { 0 } },
    0,
    700,
    2100,
    0,
    0 },
  { "r_carrier_clk",
    1,
    16.0,
    0.20,
    E4,
    1.0,
    0.001,
    1.001,
    { { 0 } },
    0,
    0,
    0,
    0,
    0 },
};
#define NCASE (sizeof CASES / sizeof CASES[0])

/* Where the run resets and restores, as fractions of the record: off every
   symbol, halfband and chunk grid. */
static size_t
at_reset (size_t n)
{
  return getenv ("SHADOW_NO_EVENT") ? n + 1 : n * 3 / 10 + 3;
}
static size_t
at_restore (size_t n)
{
  return n * 55 / 100 + 5;
}
static size_t
at_migrate (size_t n)
{
  return n * 8 / 10 + 7;
}

static uint64_t
fnv (uint64_t h, const void *p, size_t n)
{
  const unsigned char *b = p;
  for (size_t i = 0; i < n; i++)
    h = (h ^ b[i]) * 1099511628211ull;
  return h;
}
#define FNV0 14695981039346656037ull

static void
die (const char *what, const char *which)
{
  fprintf (stderr, "REFUSED %s: %s\n", which, what);
  exit (1);
}

static size_t
elem (const scase_t *c)
{
  return c->real ? sizeof (float) : sizeof (float _Complex);
}

static double
carrier (const scase_t *c)
{
  return (c->real ? 0.25 : 0.01);
}

/* ── gen ───────────────────────────────────────────────────────────────────
 */

static void
check_seeds (void)
{
  static uint64_t seed[2 * NCASE + 5 * 2000];
  size_t          n = 0;
  for (size_t i = 0; i < NCASE; i++)
    {
      seed[n++] = SEED_SIGN + i;
      seed[n++] = SEED_NOISE + i;
    }
  /* ours against each other */
  if (!dp_indep_seeds_ok (seed, n))
    die ("two of this tool's seeds collide", "seeds");
  /* and against every set already used: the other harnesses' */
  const size_t ours = n;
  for (uint64_t i = 0; i < 2000; i++)
    {
      seed[n++] = 1001u + 31u * i;
      seed[n++] = 5001u + 31u * i;
      seed[n++] = 0x5eed0001ull + i;
      seed[n++] = 0x7A11ull + i;
      seed[n++] = 0x7E57ull + i;
    }
  for (size_t i = 0; i < ours; i++)
    for (size_t j = ours; j < n; j++)
      if (dp_indep_seeds_collide (seed[i], seed[j]))
        die ("a seed collides with a used one", "seeds");
}

static void
gen (const char *dir)
{
  check_seeds ();
  char path[512];
  snprintf (path, sizeof path, "%s/MANIFEST", dir);
  FILE *man = fopen (path, "w");
  if (!man)
    die ("cannot write", path);
  for (size_t k = 0; k < NCASE; k++)
    {
      const scase_t *c   = &CASES[k];
      dp_tx_cfg_t    cfg = dp_tx_defaults ();
      cfg.sps            = c->sps;
      cfg.tau            = c->tau;
      cfg.rate           = c->clock;
      cfg.amp            = AMP * c->amp;
      cfg.fc             = carrier (c) + c->foff;
      cfg.nsym           = NSYM;
      int8_t *sy         = malloc (NSYM);
      if (!sy || dp_indep_symbols (sy, NSYM, SEED_SIGN + k) != 0)
        die ("symbols", c->name);
      if (c->flip_every)
        for (size_t s = 0; s < NSYM; s++)
          sy[s] = (s / c->flip_every) & 1u ? -1 : 1;
      for (int v = 0; v < NINT; v++)
        for (size_t s = c->cons[v][0]; s < c->cons[v][1] && s < NSYM; s++)
          sy[s] = 1;
      size_t          n = 0;
      float _Complex *x = dp_tx_shape (&cfg, sy, &n);
      if (!x)
        die ("shape", c->name);
      /* the signal's own start and stop, at symbol centers */
      const size_t on = c->sig_on ? (size_t)dp_tx_center (&cfg, c->sig_on) : 0;
      const size_t off
          = c->sig_off ? (size_t)dp_tx_center (&cfg, c->sig_off) : n;
      for (size_t i = 0; i < n; i++)
        if (i < on || i >= off || c->silence)
          x[i] = 0.0f;
      if (!isnan (c->esn0_db))
        {
          /* unit-energy pulse: Es = amp^2 sps in input samples. The level
             of a low-level case scales the noise with the signal. */
          const double sigma
              = AMP * c->amp * sqrt (c->sps / pow (10.0, c->esn0_db / 10.0));
          if (dp_indep_noise (x, n, sigma, SEED_NOISE + k) != 0)
            die ("noise", c->name);
        }
      if (c->nan)
        x[n / 2] = NAN;
      void *out = x;
      if (c->real)
        {
          float *r = out;
          for (size_t i = 0; i < n; i++)
            r[i] = crealf (x[i]);
        }
      snprintf (path, sizeof path, "%s/%s.in", dir, c->name);
      FILE *f = fopen (path, "wb");
      if (!f || fwrite (out, elem (c), n, f) != n || fclose (f))
        die ("cannot write", path);
      /* the truth: where symbol 0 is centered, the spacing, what was sent */
      const double map[2] = { dp_tx_center (&cfg, 0), c->sps * c->clock };
      snprintf (path, sizeof path, "%s/%s.truth", dir, c->name);
      f = fopen (path, "wb");
      if (!f || fwrite (map, sizeof map, 1, f) != 1
          || fwrite (sy, 1, NSYM, f) != NSYM || fclose (f))
        die ("cannot write", path);
      fprintf (man, "%s %zu %016llx truth %016llx seeds %llx %llx\n", c->name,
               n, (unsigned long long)fnv (FNV0, out, n * elem (c)),
               (unsigned long long)fnv (fnv (FNV0, map, sizeof map), sy, NSYM),
               (unsigned long long)(SEED_SIGN + k),
               (unsigned long long)(SEED_NOISE + k));
      free (sy);
      free (x);
    }
  fclose (man);
}

/* ── run ───────────────────────────────────────────────────────────────────
 */

/* The input, and nothing but the bytes the manifest names. */
static void *
load (const char *dir, const scase_t *c, size_t *n)
{
  char path[512], line[256], name[64];
  snprintf (path, sizeof path, "%s/MANIFEST", dir);
  FILE *man = fopen (path, "r");
  if (!man)
    die ("no manifest", dir);
  unsigned long long want = 0, truth = 0;
  size_t             len  = 0;
  int                have = 0;
  while (!have && fgets (line, sizeof line, man))
    have = sscanf (line, "%63s %zu %llx truth %llx", name, &len, &want, &truth)
               == 4
           && strcmp (name, c->name) == 0;
  fclose (man);
  if (!have)
    die ("not in the manifest", c->name);
  snprintf (path, sizeof path, "%s/%s.in", dir, c->name);
  FILE *f = fopen (path, "rb");
  void *x = malloc (len * elem (c));
  if (!f || !x || fread (x, elem (c), len, f) != len || fgetc (f) != EOF)
    die ("input does not have the manifest's length", c->name);
  fclose (f);
  if (fnv (FNV0, x, len * elem (c)) != want)
    die ("input bytes do not hash to the manifest's: not comparing", c->name);
  static char t[2 * sizeof (double) + NSYM + 1];
  snprintf (path, sizeof path, "%s/%s.truth", dir, c->name);
  f = fopen (path, "rb");
  if (!f || fread (t, 1, sizeof t, f) != sizeof t - 1 || fclose (f)
      || fnv (FNV0, t, sizeof t - 1) != truth)
    die ("truth bytes do not hash to the manifest's: not comparing", c->name);
  *n = len;
  return x;
}

static dp_mpsk_receiver_state_t *
make_rx (const scase_t *c)
{
  return c->real ? dp_mpsk_receiver_create_real (
                       2, c->sps, 4, MPSK_RX_PULSE_RRC, 0.35, 8, 0.01, 0.707,
                       0.01, 0.0, carrier (c), 0, MPSK_RX_NUM_PHASES, 1,
                       MPSK_RX_AGC_BW_RATIO)
                 : dp_mpsk_receiver_create (2, c->sps, 4, MPSK_RX_PULSE_RRC,
                                            0.35, 8, 0.01, 0.707, 0.01, 0.0,
                                            carrier (c), 0, MPSK_RX_NUM_PHASES,
                                            1, MPSK_RX_AGC_BW_RATIO);
}

/* What the shadow's log adds to a run: its records, kept across the
   receiver objects of one run. */
typedef struct
{
  size_t   blocks, ends[4], nonfinite, zero_power, bad_account;
  uint64_t dropped;
  FILE    *log, *csv;
} shadow_t;

#if SHADOW_HAS
/* Collect one receiver object's log; its inputs began at record index
   `base` of x. */
static void
harvest (dp_mpsk_receiver_state_t *rx, shadow_t *sh, const char *x,
         size_t size, size_t base, size_t taken)
{
  dp_mpsk_receiver_shadow_stop (rx);
  size_t                        nb = 0;
  const dp_mpsk_shadow_block_t *b  = dp_mpsk_receiver_shadow_blocks (rx, &nb);
  uint64_t                      next = 0;
  for (size_t k = 0; k < nb; k++)
    {
      const dp_mpsk_shadow_block_t *q = &b[k];
      sh->blocks++;
      sh->ends[q->end]++;
      sh->nonfinite += q->nonfinite != 0;
      sh->zero_power += q->n_lo != 0 && q->power_sum == 0.0;
      sh->bad_account += q->first_in != next
                         || q->in_hash
                                != fnv (FNV0, x + (base + q->first_in) * size,
                                        q->n_in * size);
      next = q->first_in + q->n_in;
      fwrite (q, sizeof *q, 1, sh->log);
      fprintf (sh->csv,
               "%llu,%llu,%llu,%llu,%s,%llu,%llu,%llu,%llu,%llu,%llu,"
               "%016llx,%016llx,%.3f,%.9g,%d,%.6g,%.9g,%.9g,%.6g,%d,%d\n",
               (unsigned long long)q->rx_id, (unsigned long long)q->acq_id,
               (unsigned long long)q->attempt_id,
               (unsigned long long)q->block_id, q->scene,
               (unsigned long long)q->first_in, (unsigned long long)q->n_in,
               (unsigned long long)q->first_lo, (unsigned long long)q->n_lo,
               (unsigned long long)q->attempt_lo,
               (unsigned long long)q->nonfinite,
               (unsigned long long)q->in_hash, (unsigned long long)q->lo_hash,
               q->symbols, q->power_sum, q->end, q->agc_gain_db, q->norm_freq,
               q->timing_ctrl, q->lock, q->locked, q->sync_locked);
    }
  if (!dp_mpsk_receiver_shadow_dropped (rx))
    sh->bad_account += next != taken;
  sh->dropped += dp_mpsk_receiver_shadow_dropped (rx);
}
#endif

typedef struct
{
  size_t pushes, symbols, resets, restores, migrations, edges, tlm_records;
} events_t;

/* Edges of the case's own planned changes that the receiver consumed: each
   end of a constant interval, the signal's start and stop, and every data
   flip of a few-transitions case. */
static size_t
edges (const scase_t *c, size_t consumed, int planned)
{
  dp_tx_cfg_t cfg = dp_tx_defaults ();
  cfg.sps         = c->sps;
  cfg.tau         = c->tau;
  cfg.rate        = c->clock;
  size_t sym[2 * NINT + 2 + NSYM / 16], ns = 0;
  for (int v = 0; v < NINT; v++)
    if (c->cons[v][1] && c->cons[v][1] < NSYM)
      {
        sym[ns++] = c->cons[v][0];
        sym[ns++] = c->cons[v][1];
      }
  if (c->sig_on)
    sym[ns++] = c->sig_on;
  if (c->sig_off)
    sym[ns++] = c->sig_off;
  for (size_t s = c->flip_every; c->flip_every && s < NSYM; s += c->flip_every)
    sym[ns++] = s;
  size_t hit = 0;
  for (size_t i = 0; i < ns; i++)
    hit += planned || (size_t)dp_tx_center (&cfg, sym[i]) < consumed;
  return hit;
}

/* One pass over the input. Everything hashed into `h` is the receiver's. */
static uint64_t
pass (const scase_t *c, const char *x, size_t n, int shadow_syms,
      size_t capacity, int telemetry, uint64_t rx_id, shadow_t *sh,
      events_t *ev, uint64_t *final_state)
{
  static const size_t       CHUNK[] = { 1, 7, 64, 1000, 3 };
  dp_mpsk_receiver_state_t *rx      = make_rx (c);
  if (!rx)
    die ("create", c->name);
  dp_tlm_t *tlm = telemetry ? dp_tlm_create (1u << 16) : NULL;
  if (telemetry
      && (!tlm || dp_mpsk_receiver_set_telemetry (rx, tlm, "rx", 1) != DP_OK))
    die ("telemetry", c->name);

  size_t base = 0; /* record index where this object's inputs began */
#if SHADOW_HAS
  if (shadow_syms
      && dp_mpsk_receiver_shadow_attach (rx, MPSK_RX_PULSE_RRC, 0.35, 8,
                                         (size_t)shadow_syms, capacity, rx_id)
             != DP_OK)
    die ("shadow attach", c->name);
  if (shadow_syms)
    dp_mpsk_receiver_shadow_scene (rx, c->name);
#else
  (void)shadow_syms;
  (void)capacity;
  (void)sh;
  (void)rx_id;
  (void)base;
#endif
  const size_t sb   = dp_mpsk_receiver_state_bytes (rx);
  void        *blob = malloc (sb);
  static float _Complex y[4096];
  static dp_tlm_rec_t recs[1u << 16];
  uint64_t            h    = FNV0;
  const size_t        size = elem (c);
  (void)size; /* the shadow's harvest alone reads it */
  const size_t reset = at_reset (n), restore = at_restore (n),
               migrate = at_migrate (n);
  size_t       i = 0, k = 0;
  while (i < n)
    {
      if (i == reset)
        {
          dp_mpsk_receiver_reset (rx);
          ev->resets++;
        }
      if (i == restore)
        {
          dp_mpsk_receiver_get_state (rx, blob);
          h = fnv (h, blob, sb);
          if (dp_mpsk_receiver_set_state (rx, blob) != DP_OK)
            die ("restore", c->name);
          ev->restores++;
        }
      if (i == migrate)
        {
          /* into a fresh object, as a hand-off between processes does */
          dp_mpsk_receiver_get_state (rx, blob);
          h = fnv (h, blob, sb);
#if SHADOW_HAS
          if (shadow_syms)
            harvest (rx, sh, x, size, base, i - base);
#endif
          dp_mpsk_receiver_destroy (rx);
          rx = make_rx (c);
          if (!rx
              || (telemetry
                  && dp_mpsk_receiver_set_telemetry (rx, tlm, "rx", 1)
                         != DP_OK)
              || dp_mpsk_receiver_set_state (rx, blob) != DP_OK)
            die ("migrate", c->name);
          base = i;
          rx_id++;
#if SHADOW_HAS
          if (shadow_syms)
            {
              if (dp_mpsk_receiver_shadow_attach (rx, MPSK_RX_PULSE_RRC, 0.35,
                                                  8, (size_t)shadow_syms,
                                                  capacity, rx_id)
                  != DP_OK)
                die ("shadow attach", c->name);
              dp_mpsk_receiver_shadow_scene (rx, c->name);
            }
#endif
          ev->migrations++;
        }
      /* a chunk, cut at the next event so the event falls where planned */
      size_t len = CHUNK[k++ % (sizeof CHUNK / sizeof CHUNK[0])];
      size_t end = i + len < n ? i + len : n;
      if (i < reset && reset < end)
        end = reset;
      if (i < restore && restore < end)
        end = restore;
      if (i < migrate && migrate < end)
        end = migrate;
      const size_t got
          = c->real
                ? dp_mpsk_receiver_steps_real (
                      rx, (const float *)(const void *)x + i, end - i, y, 4096)
                : dp_mpsk_receiver_steps (
                      rx, (const float _Complex *)(const void *)x + i, end - i,
                      y, 4096);
      i = end;
      ev->pushes++;
      ev->symbols += got;
      const double d[3]
          = { dp_mpsk_receiver_get_agc_gain_db (rx),
              dp_mpsk_receiver_get_norm_freq (rx), rx->l.timing.ctrl };
      const int f[2] = { dp_mpsk_receiver_get_locked (rx),
                         dp_mpsk_receiver_get_sync_locked (rx) };
      h              = fnv (h, &got, sizeof got);
      h              = fnv (h, y, got * sizeof *y);
      h              = fnv (h, d, sizeof d);
      h              = fnv (h, f, sizeof f);
      dp_mpsk_receiver_get_state (rx, blob);
      h = fnv (h, blob, sb);
      if (tlm)
        {
          const size_t nr = dp_tlm_read (tlm, 1u << 16, recs, 1u << 16);
          ev->tlm_records += nr;
          h = fnv (h, recs, nr * sizeof *recs);
        }
    }
  ev->edges = edges (c, n, 0);
  dp_mpsk_receiver_get_state (rx, blob);
  *final_state = fnv (FNV0, blob, sb);
#if SHADOW_HAS
  if (shadow_syms)
    harvest (rx, sh, x, size, base, n - base);
#endif
  dp_mpsk_receiver_destroy (rx);
  dp_tlm_destroy (tlm);
  free (blob);
  return h;
}

static void
run (const char *dir, const char *out, const char *mode)
{
  int syms = 0;
  if (strncmp (mode, "on:", 3) == 0)
    syms = atoi (mode + 3);
  else if (strcmp (mode, "off") != 0 && strcmp (mode, "orig") != 0)
    die ("mode is orig, off or on:N", mode);
  if ((strcmp (mode, "orig") == 0) != (SHADOW_HAS == 0)
      || (syms && !SHADOW_HAS))
    die ("this binary was not built for that mode", mode);
  const size_t full = getenv ("SHADOW_SMALL_LOG") ? 4 : 4096;
  int          bad  = 0;
  for (size_t k = 0; k < NCASE; k++)
    {
      const scase_t *c = &CASES[k];
      size_t         n = 0;
      char          *x = load (dir, c, &n);
      char           path[512];
      snprintf (path, sizeof path, "%s/%s.rec", out, c->name);
      FILE *rec = fopen (path, "w");
      if (!rec)
        die ("cannot write", path);
      fprintf (rec, "input %zu %016llx\n", n,
               (unsigned long long)fnv (FNV0, x, n * elem (c)));
      shadow_t sh = { 0 };
      if (syms)
        {
          snprintf (path, sizeof path, "%s/%s.log", out, c->name);
          sh.log = fopen (path, "wb");
          snprintf (path, sizeof path, "%s/%s.csv", out, c->name);
          sh.csv = fopen (path, "w");
          if (!sh.log || !sh.csv)
            die ("cannot write", path);
          fputs ("rx,acq,attempt,block,scene,first_in,n_in,first_lo,n_lo,"
                 "attempt_lo,nonfinite,in_hash,lo_hash,symbols,power_sum,end,"
                 "agc_gain_db,norm_freq,timing_ctrl,lock,locked,sync_locked\n",
                 sh.csv);
        }
      for (int telemetry = 0; telemetry < 2; telemetry++)
        {
          events_t ev = { 0 };
          shadow_t one
              = { .log = sh.log, .csv = sh.csv }; /* counts of this pass */
          uint64_t final_state = 0;
          /* one id an object: two a pass, two passes a case */
          const uint64_t h = pass (c, x, n, syms, full, telemetry,
                                   (uint64_t)(4 * k + 2 * telemetry + 1), &one,
                                   &ev, &final_state);
          fprintf (rec,
                   "telemetry %d hash %016llx final-state %016llx "
                   "pushes %zu symbols %zu records "
                   "%zu resets %zu restores %zu migrations %zu edges %zu\n",
                   telemetry, (unsigned long long)h,
                   (unsigned long long)final_state, ev.pushes, ev.symbols,
                   ev.tlm_records, ev.resets, ev.restores, ev.migrations,
                   ev.edges);
          /* did the case reach what it is for? */
          if (ev.resets != 1 || ev.restores != 1 || ev.migrations != 1
              || ev.edges != edges (c, n, 1)
              /* a NaN stops the receiver's symbols; every mode alike */
              || (!c->nan && ev.symbols < NSYM / 2)
              || (telemetry && ev.tlm_records == 0))
            {
              fprintf (
                  stderr,
                  "INVALID %s tlm %d: events want resets 1 restores 1 "
                  "migrations 1 edges %zu symbols>=%u; got %zu %zu %zu %zu "
                  "%zu, telemetry records %zu\n",
                  c->name, telemetry, edges (c, n, 1), c->nan ? 0u : NSYM / 2,
                  ev.resets, ev.restores, ev.migrations, ev.edges, ev.symbols,
                  ev.tlm_records);
              bad = 1;
            }
          if (!syms)
            continue;
          const double lo   = (double)(c->real ? n / 2 : n)
                              / (c->real ? c->sps / 2 : c->sps);
          const size_t want = (size_t)(lo / syms) - 6;
          printf ("%-14s N %3d tlm %d: blocks %3zu full %3zu reset %zu "
                  "restore %zu stop %zu nonfinite %zu zero-power %zu dropped "
                  "%llu accounting-errors %zu edges %zu\n",
                  c->name, syms, telemetry, one.blocks, one.ends[0],
                  one.ends[1], one.ends[2], one.ends[3], one.nonfinite,
                  one.zero_power, (unsigned long long)one.dropped,
                  one.bad_account, ev.edges);
          if (one.bad_account)
            {
              fprintf (stderr,
                       "FAIL %s tlm %d: sample accounting, %zu blocks wrong\n",
                       c->name, telemetry, one.bad_account);
              bad = 1;
            }
          if (one.dropped)
            {
              fprintf (
                  stderr,
                  "INCOMPLETE %s tlm %d: the log filled, %zu blocks kept, "
                  "%llu dropped\n",
                  c->name, telemetry, one.blocks,
                  (unsigned long long)one.dropped);
              bad = 1;
            }
          else if (one.ends[0] < want || one.ends[1] != 1 || one.ends[2] != 1
                   || one.ends[3] != 2 || (c->nan && !one.nonfinite)
                   || (c->sig_on && isnan (c->esn0_db) && !one.zero_power))
            {
              fprintf (
                  stderr,
                  "INVALID %s tlm %d: block events want full>=%zu reset 1 "
                  "restore 1 stop 2; got %zu %zu %zu %zu, nonfinite %zu, "
                  "zero-power %zu\n",
                  c->name, telemetry, want, one.ends[0], one.ends[1],
                  one.ends[2], one.ends[3], one.nonfinite, one.zero_power);
              bad = 1;
            }
        }
      fclose (rec);
      if (sh.log)
        fclose (sh.log);
      if (sh.csv)
        fclose (sh.csv);
      free (x);
    }
  if (bad)
    exit (1);
}

int
main (int argc, char **argv)
{
  if (argc == 3 && strcmp (argv[1], "gen") == 0)
    gen (argv[2]);
  else if (argc == 5 && strcmp (argv[1], "run") == 0)
    run (argv[2], argv[3], argv[4]);
  else
    {
      fprintf (stderr, "usage: %s gen DIR | run DIR OUT orig|off|on:N\n",
               argv[0]);
      return 2;
    }
  return 0;
}
