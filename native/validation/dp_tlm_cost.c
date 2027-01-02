/**
 * @file dp_tlm_cost.c
 * @brief What watching an object costs, in input samples a second.
 *
 * Every tracking object that reports, on a block of 65,536 samples, with all
 * its probes attached: unwatched, with every event, and on a cadence. The ring
 * is read after each block and that is in the time. The settings take turns,
 * and each pass starts with the next of them, so that none always runs behind
 * the same one. Every 50 passes the objects are made anew, elsewhere in
 * memory. A cell is how much fewer samples a second the object takes
 * than unwatched: by the median pass, and by the fastest. The control is a
 * second unwatched object. What is not past it is no difference.
 *
 * It uses no call that a release before the block of events lacks, so the
 * same file built against an older tree gives the figures to compare with.
 *
 *   validate_dp_tlm_cost            the table
 *   validate_dp_tlm_cost pool       its rows with "pool" in their name
 *   validate_dp_tlm_cost --check    two passes, and what they must not change:
 *                                   the output of an object that is watched
 */
#include "doppler/async_dsss_pool/async_dsss_pool_core.h"
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/awgn/awgn_core.h"
#include "doppler/ccsds/ccsds_415.h"
#include "doppler/ccsds/ccsds_415_frame.h"
#include "doppler/costas/costas_core.h"
#include "doppler/despreader/despreader_core.h"
#include "doppler/dll/dll_core.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/mpsk_receiver/mpsk_receiver_core.h"
#include "doppler/ratesync/ratesync_core.h"
#include "doppler/symsync/symsync_core.h"
#include "dp_dsss_test.h"
#include "dp_rng_test.h"
#include "dp_s415_test.h"
#include "dp_test.h"
#include "jm_bench.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N 65536u
#define RING (1u << 18)
#define SF 31u
#define CHIP 4u

static float _Complex x[N], out[N], ref[N];
static float        xr[N];
static dp_tlm_rec_t rec[RING];
static uint8_t      code[SF];

/* The objects, each at one geometry: attached, stepped, destroyed. */
#define OBJECT(name, pfx, STATE_T)                                            \
  static int on_##name##_attach (void *o, dp_tlm_t *t, uint32_t decim)        \
  {                                                                           \
    return pfx##_set_telemetry ((STATE_T *)o, t, "o", decim);                 \
  }                                                                           \
  static size_t on_##name##_steps (void *o)                                   \
  {                                                                           \
    return pfx##_steps ((STATE_T *)o, x, N, out, N);                          \
  }                                                                           \
  static void on_##name##_destroy (void *o) { pfx##_destroy ((STATE_T *)o); }

OBJECT (cos, dp_costas, dp_costas_state_t)
static void *
on_cos_make (void)
{
  return dp_costas_create (0.05, 0.707, 0.0, SF * CHIP, 0.0);
}

OBJECT (dl, dp_dll, dp_dll_state_t)
static void *
on_dl_make (void)
{
  return dp_dll_create (code, SF, CHIP, 0.0, 0.005, 0.707, 0.5, 1);
}

OBJECT (desp, dp_despreader, dp_despreader_state_t)
static void *
on_desp_make (void)
{
  return dp_despreader_create (code, SF, CHIP, 0.0, 0.0, 0.05, 0.005, 0.0,
                               0.707, 0.5, 1);
}

OBJECT (sym4, dp_symsync, dp_symsync_state_t)
static void *
on_sym4_make (void)
{
  return dp_symsync_create (4, 0.01, 0.707, DP_FARROW_CUBIC,
                            DP_SYMSYNC_TED_GARDNER);
}

OBJECT (sym8, dp_symsync, dp_symsync_state_t)
static void *
on_sym8_make (void)
{
  return dp_symsync_create (8, 0.01, 0.707, DP_FARROW_CUBIC,
                            DP_SYMSYNC_TED_GARDNER);
}

OBJECT (rate, dp_ratesync, dp_ratesync_state_t)
static void *
on_rate_make (void)
{
  return dp_ratesync_create (4.0, DP_RATESYNC_PULSE_RRC, 0.35, 8, 2, 32, 0.01,
                             0.707, DP_RATESYNC_TED_GARDNER);
}

OBJECT (rx, dp_mpsk_receiver, dp_mpsk_receiver_state_t)
static void *
on_rx_make (void)
{
  return dp_mpsk_receiver_create (2, 8.0, 0, 0, 0.35, 8, 0.01, 0.0, 0.01, 0.0,
                                  0.0, 0, 0, 1, 0.0);
}

static size_t
on_real_steps (void *o)
{
  return dp_mpsk_receiver_steps_real ((dp_mpsk_receiver_state_t *)o, xr, N,
                                      out, N);
}
static void *
on_real_make (void)
{
  return dp_mpsk_receiver_create_real (2, 16.0, 0, 0, 0.35, 8, 0.01, 0.0, 0.01,
                                       0.0, 0.25, 0, 0, 1, 0.0);
}

/* The receiver at 415.1-B-1, tracking: its Gold code and rates at one end of
 * its band, 10 dB a symbol, taken at 11 MSa/s. What it hears repeats after
 * air_n samples, the whole count of code periods that comes nearest to a whole
 * count of symbols, so any run of it is one signal without a break; the two
 * rates are then within 2e-4 of the standard's, which the loops take up. It is
 * seeded and has settled before it is watched. A pool of four hears four such
 * signals, each with its own data and a quarter of the code behind the one
 * before. */
#define AIR_PERIODS 88u
#define AIR_MAX (3520u * AIR_PERIODS)
static float _Complex air[AIR_MAX + N];
static uint8_t gold[DP_CCSDS_415_SF];
static double  air_fc;
static size_t  air_n, air_signals;

static int
air_make (double fc, size_t signals)
{
  if (air_fc == fc && air_signals == signals)
    return 1;
  const double period
      = DP_CCSDS_415_SF * DP_CCSDS_415_FS / dp_ccsds_415_chip_rate (fc);
  const double per_sym = DP_CCSDS_415_FS / DP_CCSDS_415_SYM_TEST;
  size_t       periods = 0, symbols = 0;
  double       off = 1.0;
  for (size_t k = 60; k <= AIR_PERIODS; k++)
    {
      const double syms = (double)k * period / per_sym;
      const double miss = fabs (syms - round (syms)) / syms;
      if (miss < off)
        {
          off     = miss;
          periods = k;
          symbols = (size_t)lround (syms);
        }
    }
  air_n = (size_t)lround ((double)periods * period);
  if (off > 2e-4 || air_n > AIR_MAX)
    return 0;
  uint32_t rng = 1023u;
  double   bits[128];
  dp_dsss_gold_1023 (gold);
  for (size_t i = 0; i < symbols; i++)
    bits[i] = dp_bit (&rng);
  dp_awgn_state_t *g = dp_awgn_create (
      4164u, dp_awgn_amplitude_for_snr (
                 (float)(dp_ccsds_415_cn0 (10.0, DP_CCSDS_415_SYM_TEST)
                         - 10.0 * log10 (DP_CCSDS_415_FS)),
                 1.0f));
  if (!g || dp_awgn_generate (g, air_n, air, air_n) != air_n)
    return 0;
  dp_awgn_destroy (g);
  for (size_t i = 0; i < air_n; i++)
    {
      const size_t chip = i * periods * DP_CCSDS_415_SF / air_n;
      for (size_t k = 0; k < signals; k++)
        {
          const size_t c
              = (chip + k * (DP_CCSDS_415_SF / signals)) % DP_CCSDS_415_SF;
          const size_t b = (i * symbols / air_n + k * (symbols / signals));
          air[i] += (float)(bits[b % symbols] * (gold[c] ? -1 : 1));
        }
    }
  memcpy (air + air_n, air, N * sizeof *air);
  air_fc      = fc;
  air_signals = signals;
  return 1;
}

typedef struct
{
  dp_async_dsss_receiver_state_t *rx;
  size_t                          at;
} tuned_t;

static int
on_adr_attach (void *o, dp_tlm_t *t, uint32_t decim)
{
  return dp_async_dsss_receiver_set_telemetry (((tuned_t *)o)->rx, t, "o",
                                               decim);
}
static size_t
on_adr_steps (void *o)
{
  tuned_t     *u = o;
  const size_t n
      = dp_async_dsss_receiver_steps (u->rx, air + u->at, N, out, N);
  u->at = (u->at + N) % air_n;
  return n;
}
static void
on_adr_destroy (void *o)
{
  dp_async_dsss_receiver_destroy (((tuned_t *)o)->rx);
  free (o);
}
static void *
tuned_make (double fc)
{
  if (!air_make (fc, 1))
    return NULL;
  tuned_t *u = calloc (1, sizeof *u);
  if (!u)
    return NULL;
  u->rx = dp_s415_build (gold, fc, 0.0, true, DP_CCSDS_415_FS,
                         DP_CCSDS_415_SYM_TEST, true,
                         dp_ccsds_415_frame_default (), NULL);
  if (!u->rx
      || dp_async_dsss_receiver_seed (
             u->rx, 0.0, 0.0, dp_ccsds_415_cn0 (10.0, DP_CCSDS_415_SYM_TEST))
             != DP_OK)
    return NULL;
  for (int k = 0; k < 90; k++)
    (void)on_adr_steps (u);
  return dp_async_dsss_receiver_get_locked (u->rx) ? u : NULL;
}
static void *
on_lo_make (void)
{
  return tuned_make (DP_CCSDS_415_FC_LO);
}
static void *
on_hi_make (void)
{
  return tuned_make (DP_CCSDS_415_FC_HI);
}

/* As many signals through a pool as it has receivers, which finds them by its
   own search. That is its dearest case: an idle receiver more, or a search
   that runs, is work that telemetry adds nothing to. */
typedef struct
{
  dp_async_dsss_pool_state_t *pool;
  size_t                      at, n;
} pooled_t;

static int
on_pool_attach (void *o, dp_tlm_t *t, uint32_t decim)
{
  return dp_async_dsss_pool_set_telemetry (((pooled_t *)o)->pool, t, "o",
                                           decim);
}
/* A pool works in groups of code periods, so a pass is as many whole ones as a
   block holds: with blocks of N some passes would have one group more. */
static size_t
pool_pass (void)
{
  const double group = DP_ASYNC_DSSS_POOL_PERIODS_PER_JOIN * DP_CCSDS_415_SF
                       * DP_CCSDS_415_FS
                       / dp_ccsds_415_chip_rate (DP_CCSDS_415_FC_HI);
  return (size_t)lround (floor (N / group) * group);
}
static size_t
on_pool_steps (void *o)
{
  pooled_t    *u = o;
  const size_t n = pool_pass ();
  (void)dp_async_dsss_pool_push (u->pool, air + u->at, n);
  u->at    = (u->at + n) % air_n;
  size_t k = 0;
  for (size_t i = 0; i < u->n; i++)
    k += dp_async_dsss_pool_symbols (u->pool, i, out + k, N - k);
  return k;
}
static int
all_locked (const pooled_t *u)
{
  for (size_t i = 0; i < u->n; i++)
    if (!dp_async_dsss_pool_status (u->pool, i).locked)
      return 0;
  return 1;
}
static void
on_pool_destroy (void *o)
{
  dp_async_dsss_pool_destroy (((pooled_t *)o)->pool);
  free (o);
}
static void *
pool_make (size_t receivers, int threads)
{
  if (!air_make (DP_CCSDS_415_FC_HI, receivers))
    return NULL;
  pooled_t *u = calloc (1, sizeof *u);
  if (!u)
    return NULL;
  u->n    = receivers;
  u->pool = dp_s415_build_pool (gold, receivers, DP_CCSDS_415_FC_HI, 0.0, true,
                                DP_CCSDS_415_FS, DP_CCSDS_415_SYM_TEST,
                                threads, dp_ccsds_415_frame_default (), NULL);
  if (!u->pool)
    return NULL;
  /* 6 s of signal at most to find it, then as long as the receiver had. */
  for (int k = 0; k < 1000 && !all_locked (u); k++)
    (void)on_pool_steps (u);
  for (int k = 0; k < 90; k++)
    (void)on_pool_steps (u);
  return all_locked (u) ? u : NULL;
}
static void *
on_pool_1_make (void)
{
  return pool_make (1, 1);
}
static void *
on_pool_4_make (void)
{
  return pool_make (4, 1);
}
static void *
on_pool_4x4_make (void)
{
  return pool_make (4, 4);
}

typedef struct
{
  const char *name;
  unsigned    sps; /* samples a symbol of its input */
  void *(*make) (void);
  int (*attach) (void *, dp_tlm_t *, uint32_t);
  size_t (*steps) (void *);
  void (*destroy) (void *);
  size_t (*pass) (void); /* samples a pass; NULL: N */
} object_t;

#define ROW(name, text, sps)                                                  \
  { text,                                                                     \
    sps,                                                                      \
    on_##name##_make,                                                         \
    on_##name##_attach,                                                       \
    on_##name##_steps,                                                        \
    on_##name##_destroy,                                                      \
    NULL }

static const object_t objects[] = {
  ROW (sym4, "SymbolSync, 4 a symbol", 4),
  ROW (sym8, "SymbolSync, 8 a symbol", 8),
  ROW (rate, "RateSync, 4 a symbol", 4),
  ROW (rx, "MpskReceiver, 8 a symbol", 8),
  { "MpskReceiverR, 16 a symbol", 16, on_real_make, on_rx_attach,
    on_real_steps, on_rx_destroy, NULL },
  ROW (cos, "Costas, 124 a symbol", SF *CHIP),
  ROW (dl, "Dll, 124 a period", SF *CHIP),
  ROW (desp, "Despreader, 124 a period", SF *CHIP),
  { "415.1 receiver, 2.2 GHz", SF * CHIP, on_lo_make, on_adr_attach,
    on_adr_steps, on_adr_destroy, NULL },
  { "415.1 receiver, 2.8 GHz", SF * CHIP, on_hi_make, on_adr_attach,
    on_adr_steps, on_adr_destroy, NULL },
  { "415.1 pool of 1, 2.8 GHz", SF * CHIP, on_pool_1_make, on_pool_attach,
    on_pool_steps, on_pool_destroy, pool_pass },
  { "pool of 4, one worker", SF * CHIP, on_pool_4_make, on_pool_attach,
    on_pool_steps, on_pool_destroy, pool_pass },
  { "pool of 4, four workers", SF * CHIP, on_pool_4x4_make, on_pool_attach,
    on_pool_steps, on_pool_destroy, pool_pass },
};

static const struct
{
  const char *name;
  uint32_t    decim;   /* 0: unwatched              */
  uint64_t    cadence; /* 0: thinned by decim alone */
  const char *sampler;
} settings[] = {
  { "unwatched", 0, 0, NULL },           { "control", 0, 0, NULL },
  { "every event", 1, 0, NULL },         { "last, 10,000", 1, 10000, "last" },
  { "last, 1.1 M", 1, 1100000, "last" }, { "next, 10,000", 1, 10000, "next" },
  { "next, 1.1 M", 1, 1100000, "next" },
};
enum
{
  SETTINGS = sizeof settings / sizeof settings[0],
  PASSES   = 1200,
  SET      = 50 /* passes of one set of objects */
};
static double took[SETTINGS][PASSES];

static int
by_time (const void *a, const void *b)
{
  const double d = *(const double *)a - *(const double *)b;
  return (d > 0.0) - (d < 0.0);
}

/* BPSK at `sps`, spread by the code where a period is a symbol. */
static void
make_input (unsigned sps)
{
  uint32_t rng = 4164u;
  double   b   = 1.0;
  for (size_t i = 0; i < N; i++)
    {
      if (i % sps == 0)
        b = dp_bit (&rng);
      const double c = sps == SF * CHIP && code[(i / CHIP) % SF] ? -1.0 : 1.0;
      x[i]           = (float)(b * c);
      xr[i]          = (float)(b * cos (0.5 * M_PI * (double)i));
    }
}

/* One set of objects, a pass of each setting in turn from the one that
 * `first` names on. Where an object lies in memory is worth several percent
 * to some of them, so a set lies elsewhere: behind a hole of a random size.
 * The contexts @p t stay, or each ring's first use would be in the time. */
static void
measure_set (const object_t *ob, dp_tlm_t **t, int first, int passes,
             uint32_t *rng, size_t *records)
{
  void        *o[SETTINGS], *hole[SETTINGS];
  const size_t length = ob->pass ? ob->pass () : N;
  for (int k = 0; k < SETTINGS; k++)
    {
      const int s = (first + k) % SETTINGS;
      hole[s]     = malloc (64 + dp_xs32 (rng) % 8192);
      o[s]        = ob->make ();
      DP_REQUIRE_EXIT (hole[s] && o[s], "%s", ob->name);
      if (settings[s].decim)
        DP_CHECK (ob->attach (o[s], t[s], settings[s].decim) == DP_OK);
      if (settings[s].cadence)
        DP_CHECK (dp_tlm_set_cadence (t[s], "o", settings[s].cadence,
                                      settings[s].sampler)
                  == DP_OK);
    }
  for (int p = 0; p < passes; p++)
    for (int k = 0; k < SETTINGS; k++)
      {
        const int      s   = (first + p + k) % SETTINGS;
        size_t         got = 0;
        const uint64_t t0  = jm_bench_now_ns ();
        dp_tlm_set_now (t[s], (uint64_t)(first + p) * length);
        const size_t n = ob->steps (o[s]);
        if (settings[s].decim)
          got = dp_tlm_read (t[s], 0, rec, RING);
        took[s][first + p] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
        records[s] += got;
        /* Watching changes no bit of the output. */
        if (k == 0)
          memcpy (ref, out, sizeof ref);
        DP_CHECK (n > 0 && memcmp (out, ref, n * sizeof *out) == 0);
      }
  for (int s = 0; s < SETTINGS; s++)
    {
      ob->destroy (o[s]);
      free (hole[s]);
    }
}

static int
measure (const object_t *ob, int passes)
{
  size_t    records[SETTINGS] = { 0 };
  uint32_t  rng               = 4309u;
  dp_tlm_t *t[SETTINGS];
  for (int s = 0; s < SETTINGS; s++)
    DP_REQUIRE ((t[s] = dp_tlm_create (RING)) != NULL);
  make_input (ob->sps);
  for (int p = 0; p < passes; p += SET)
    measure_set (ob, t, p, passes - p < SET ? passes - p : SET, &rng, records);
  printf ("| %-26s |", ob->name);
  for (int s = 0; s < SETTINGS; s++)
    {
      DP_CHECK ((records[s] > 0) == (settings[s].decim != 0));
      DP_CHECK (dp_tlm_dropped (t[s]) == 0);
      dp_tlm_destroy (t[s]);
      qsort (took[s], (size_t)passes, sizeof took[s][0], by_time);
      const double med = took[s][passes / 2], best = took[s][0];
      if (s == 0)
        printf (" %13.1f |", (double)(ob->pass ? ob->pass () : N) / med / 1e6);
      else
        printf (" %5.1f / %5.1f |", 100.0 * (1.0 - took[0][passes / 2] / med),
                100.0 * (1.0 - took[0][0] / best));
    }
  puts ("");
  return 0;
}

int
main (int argc, char **argv)
{
  const int   check = argc > 1 && strcmp (argv[1], "--check") == 0;
  const char *part  = argc > 1 && !check ? argv[1] : "";
  int         rows  = 0;
  uint32_t    rng   = 7u;
  for (size_t i = 0; i < SF; i++)
    code[i] = dp_bit (&rng) > 0.0;
  printf ("Input MSa/s unwatched, then percent fewer by the median / the "
          "fastest pass;\nblocks of %u, every probe, ring read after each "
          "block\n\n| %-26s |",
          N, "object");
  for (int s = 0; s < SETTINGS; s++)
    printf (" %13s |", settings[s].name);
  puts ("");
  for (size_t i = 0; i < sizeof objects / sizeof objects[0]; i++)
    if (strstr (objects[i].name, part))
      {
        DP_REQUIRE (measure (&objects[i], check ? 2 : PASSES) == 0);
        rows++;
      }
  DP_CHECK (rows > 0);
  DP_TEST_END ("validate_dp_tlm_cost");
}
