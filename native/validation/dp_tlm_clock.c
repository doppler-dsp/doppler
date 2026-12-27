/**
 * @file dp_tlm_clock.c
 * @brief Where telemetry says an event was, against integer arithmetic.
 *
 * A stand-in for an instrumented object: an event every 2750 and a bit input
 * samples, a period no block size divides, known exactly in 1/2^32 of a
 * sample. Each event is reported only once the object has taken HELD more
 * samples, as a symbol is that comes out of filters behind its strobe. The
 * same input is cut into blocks in several ways, numbered from 0 and from
 * above 2^37, with and without samples lost, and every record is compared
 * with where its event was.
 *
 * And a cadence: what each sampler wrote, against the same figure worked out
 * from the records of every event, over a fade.
 *
 * Beside each figure stands the one a block's own index would give, so that
 * the reader sees the measurement can tell the two apart.
 *
 *   validate_dp_tlm_clock            the sweep
 *   validate_dp_tlm_clock --check    the regression subset
 *   ... --emit                       CSV blocks, for the report
 */
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/dp_tlm_capture/dp_tlm_capture_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The event's period, in 1/2^32 of a sample. */
#define PERIOD (((uint64_t)2750 << 32) + 0x9E3779B9u)
/* Two code periods and a bit: what a symbol can lie behind the input. */
#define HELD 6000

static int g_emit;

/* ── the object ─────────────────────────────────────────────────────────── */

typedef struct
{
  dp_tlm_t       *tlm;
  dp_tlm_count_t *count;
  int             en, id, blk; /* the enable, its probe, a block probe */
  uint64_t        own;         /* samples taken                        */
  uint64_t        k;           /* the next event to report             */
} obj_t;

/* The part inside runs at half the object's rate and starts 8 samples in:
   what the object adds as the part's composer. */
static dp_tlm_at_t
part_to_object (const void *owner, dp_tlm_at_t at)
{
  (void)owner;
  const uint64_t f = (uint64_t)at.frac * 2;
  at.n             = at.n * 2 + (int64_t)(f >> 32) + 8;
  at.frac          = (uint32_t)f;
  return at;
}

/* Event k on the object's own count, in 1/2^32 of a sample. Even, so that
   the part can state half of it. */
static uint64_t
place (uint64_t k)
{
  return ((k + 1) * PERIOD) & ~(uint64_t)1;
}

static int
obj_attach (obj_t *o, dp_tlm_t *tlm, uint32_t decim)
{
  memset (o, 0, sizeof *o);
  o->tlm   = tlm;
  o->en    = dp_tlm_enable (tlm, "o.event");
  o->count = dp_tlm_count (tlm, "o", 0);
  DP_REQUIRE (o->count != NULL);
  DP_REQUIRE (dp_tlm_enable_carry (tlm, o->en, part_to_object, NULL) == DP_OK);
  DP_REQUIRE (dp_tlm_enable_carry (tlm, o->en, dp_tlm_count_carry, o->count)
              == DP_OK);
  o->id  = dp_tlm_probe_on (tlm, "o.k", decim, o->en);
  o->blk = dp_tlm_probe (tlm, "o.block", decim);
  DP_REQUIRE (o->id >= 0 && o->blk >= 0);
  dp_tlm_hold (tlm, HELD);
  return 0;
}

static void
obj_steps (obj_t *o, uint64_t n)
{
  (void)dp_tlm_count_take (o->count, n);
  o->own += n;
  for (; (place (o->k) >> 32) + HELD < o->own; o->k++)
    {
      const uint64_t half = (place (o->k) - ((uint64_t)8 << 32)) / 2;
      dp_tlm_latch (o->tlm, o->en,
                    (dp_tlm_at_t){ (int64_t)(half >> 32), (uint32_t)half, 0 });
      dp_tlm_emit (o->tlm, o->id, (double)(o->k & 0xFFFFFF));
      dp_tlm_emit (o->tlm, o->blk, (double)(o->k & 0xFFFFFF));
    }
}

/* ── the cuts ───────────────────────────────────────────────────────────── */

typedef struct
{
  const char *name;
  uint64_t    size; /* 0: whole; 1: random up to 9000 */
  int         random;
} cut_t;

static const cut_t CUTS[] = {
  { "whole", 0, 0 },   { "one sample", 1, 0 }, { "1000", 1000, 0 },
  { "4096", 4096, 0 }, { "random", 9000, 1 },
};
#define NCUTS (sizeof CUTS / sizeof CUTS[0])

/* Run `total` samples through one cut; the caller frees *recs. */
static int
run (const cut_t *c, uint64_t total, uint64_t base, uint32_t decim,
     dp_tlm_rec_t **recs, size_t *n, uint64_t *dropped)
{
  dp_tlm_t *tlm = dp_tlm_create (1);
  obj_t     o;
  uint32_t  rng = 4164u;
  DP_REQUIRE (tlm != NULL);
  DP_REQUIRE (obj_attach (&o, tlm, decim) == 0);
  dp_tlm_capture_t *cap = dp_tlm_capture_open (
      tlm, c->size ? (size_t)c->size : (size_t)total, NULL, NULL);
  DP_REQUIRE (cap != NULL);
  for (uint64_t at = 0; at < total;)
    {
      uint64_t len = c->size ? c->size : total;
      if (c->random)
        len = 1 + dp_xs32 (&rng) % c->size;
      if (len > total - at)
        len = total - at;
      dp_tlm_set_now (tlm, base + at);
      obj_steps (&o, len);
      at += len;
    }
  DP_CHECK (dp_tlm_capture_close (cap) == DP_OK);
  *dropped = dp_tlm_capture_dropped (cap);
  *n       = dp_tlm_capture_count (cap);
  *recs    = (dp_tlm_rec_t *)malloc ((*n + 1) * sizeof **recs);
  DP_REQUIRE (*recs != NULL);
  DP_CHECK (dp_tlm_capture_read (cap, 0, *recs, *n) == *n);
  dp_tlm_capture_destroy (cap);
  dp_tlm_destroy (tlm);
  return 0;
}

/* How many samples a record is from the one that holds `base` + `q32`/2^32. */
static double
off_by (const dp_tlm_rec_t *r, uint64_t base, uint64_t q32)
{
  return (double)(int64_t)(r->n - base - (q32 >> 32));
}

/* Every record of `probe`, against its event's place. */
static double
worst_off (const dp_tlm_rec_t *r, size_t n, int probe, uint64_t base,
           uint32_t decim, size_t *seen)
{
  double w = 0.0;
  *seen    = 0;
  for (size_t i = 0; i < n; i++)
    if (r[i].probe == probe)
      {
        const double d = off_by (&r[i], base, place (*seen * decim));
        w              = d > w ? d : -d > w ? -d : w;
        ++*seen;
      }
  return w;
}

static int
placing (uint64_t total)
{
  const uint64_t bases[] = { 0, ((uint64_t)1 << 37) + 12345u };
  if (g_emit)
    printf ("# placing\ncut,base,decim,events,worst,block_worst,differ,"
            "block_differ,dropped\n");
  for (size_t b = 0; b < 2; b++)
    for (uint32_t decim = 1; decim <= 8; decim += 7)
      {
        size_t        n0;
        uint64_t      drop;
        dp_tlm_rec_t *r0;
        DP_REQUIRE (run (&CUTS[0], total, bases[b], decim, &r0, &n0, &drop)
                    == 0);
        for (size_t c = 0; c < NCUTS; c++)
          {
            size_t        n, seen, seen_b;
            dp_tlm_rec_t *r;
            DP_REQUIRE (run (&CUTS[c], total, bases[b], decim, &r, &n, &drop)
                        == 0);
            const double w = worst_off (r, n, 0, bases[b], decim, &seen);
            const double k = worst_off (r, n, 1, bases[b], decim, &seen_b);
            /* Byte for byte against the whole run, each probe apart. */
            size_t differ = n != n0, blk = 0;
            for (size_t i = 0; i < n && i < n0; i++)
              if (memcmp (&r[i], &r0[i], sizeof *r) != 0)
                {
                  differ += r[i].probe == 0;
                  blk += r[i].probe == 1;
                }
            if (g_emit)
              printf ("%s,%llu,%u,%zu,%.6g,%.6g,%zu,%zu,%llu\n", CUTS[c].name,
                      (unsigned long long)bases[b], decim, seen, w, k, differ,
                      blk, (unsigned long long)drop);
            else
              printf ("placing  %-10s from 2^%-2d decim %u: %6zu events, "
                      "worst %g, by the block %.4g, differ %zu\n",
                      CUTS[c].name, b ? 37 : 0, decim, seen, w, k, differ);
            DP_CHECK_MSG (seen > 100, "events were reported");
            DP_CHECK_MSG (w == 0.0, "on the sample that holds the event");
            DP_CHECK_MSG (k > 100.0, "the block's index is seen to be worse");
            DP_CHECK_MSG (differ == 0 && drop == 0, "the cut leaves no trace");
            DP_CHECK_MSG (c == 0 || blk > 0, "and that comparison can tell");
            free (r);
          }
        free (r0);
      }
  return 0;
}

/* Samples lost every `every` samples: each event keeps the numbering of the
   sample it was on, or is unplaced; it never takes a neighbor's. */
static int
jumps (uint64_t total)
{
  const uint64_t every[] = { 50000, 5000, 500, 50 };
  if (g_emit)
    printf ("# jumps\nevery,events,unplaced,wrong,behind,naive_wrong\n");
  for (size_t j = 0; j < sizeof every / sizeof every[0]; j++)
    {
      const uint64_t gap = 777;
      dp_tlm_t      *tlm = dp_tlm_create (1u << 12);
      obj_t          o;
      size_t         seen = 0, lost = 0, wrong = 0, naive = 0;
      DP_REQUIRE (tlm != NULL);
      DP_REQUIRE (obj_attach (&o, tlm, 1) == 0);
      for (uint64_t b = 0; b * every[j] < total; b++)
        {
          dp_tlm_rec_t r[64];
          size_t       n;
          dp_tlm_set_now (tlm, b * (every[j] + gap));
          obj_steps (&o, every[j]);
          while ((n = dp_tlm_read (tlm, 0, r, 64)) > 0)
            for (size_t i = 0; i < n; i++)
              if (r[i].probe == 0)
                {
                  const uint64_t q  = place (seen++);
                  const uint64_t at = (q >> 32) / every[j] * gap;
                  const double   d  = off_by (&r[i], at, q);
                  /* The numbering of the block it was reported in. */
                  naive += b * gap != at;
                  if (r[i].n == DP_TLM_UNPLACED)
                    lost++;
                  else
                    wrong += d != 0.0;
                }
        }
      /* An event is unplaced when it lies behind more jumps than are kept. */
      const uint64_t behind = HELD / every[j];
      if (g_emit)
        printf ("%llu,%zu,%zu,%zu,%llu,%zu\n", (unsigned long long)every[j],
                seen, lost, wrong, (unsigned long long)behind, naive);
      else
        printf ("jumps    every %5llu: %zu events, %zu unplaced, %zu wrong, "
                "%zu by the block's own\n",
                (unsigned long long)every[j], seen, lost, wrong, naive);
      DP_CHECK_MSG (seen > 100 && wrong == 0, "no event is placed wrong");
      DP_CHECK_MSG (naive > 0, "the block's own numbering would be");
      DP_CHECK_MSG (behind < DP_TLM_COUNT_SPANS ? lost == 0 : lost == seen,
                    "unplaced only behind more jumps than are kept");
      dp_tlm_destroy (tlm);
    }
  return 0;
}

/* Two probes at decim 8, one of them silent now and then: how many of the
   silent one's records are events the other kept too. */
static int
thinning (uint64_t events)
{
  dp_tlm_t *t   = dp_tlm_create (1u << 6);
  uint32_t  rng = 1u;
  DP_REQUIRE (t != NULL);
  const int e      = dp_tlm_enable (t, "o.event");
  const int always = dp_tlm_probe_on (t, "o.a", 8, e);
  const int gaps   = dp_tlm_probe_on (t, "o.b", 8, e);
  const int own    = dp_tlm_probe (t, "o.c", 8);
  size_t    n_gaps = 0, with = 0, n_own = 0, own_with = 0;
  uint64_t  silent = 0;
  for (uint64_t k = 0; k < events; k++)
    {
      dp_tlm_rec_t r[4];
      /* Drawn every time, in a fixed order, used or not. */
      const uint32_t start = dp_xs32 (&rng) % 200;
      const uint32_t len   = 1 + dp_xs32 (&rng) % 100;
      if (silent == 0 && start == 0)
        silent = len;
      dp_tlm_latch (t, e, (dp_tlm_at_t){ (int64_t)k, 0, 0 });
      dp_tlm_emit (t, always, 0.0);
      if (silent)
        silent--;
      else
        {
          dp_tlm_emit (t, gaps, 0.0);
          dp_tlm_emit (t, own, 0.0);
        }
      const size_t n    = dp_tlm_read (t, 0, r, 4);
      int          kept = 0;
      for (size_t i = 0; i < n; i++)
        kept |= r[i].probe == always;
      for (size_t i = 0; i < n; i++)
        {
          n_gaps += r[i].probe == gaps;
          with += r[i].probe == gaps && kept;
          n_own += r[i].probe == own;
          own_with += r[i].probe == own && kept;
        }
    }
  if (g_emit)
    printf ("# thinning\nevents,kept,shared,own_kept,own_shared\n"
            "%llu,%zu,%zu,%zu,%zu\n",
            (unsigned long long)events, n_gaps, with, n_own, own_with);
  else
    printf ("thinning %zu of %zu shared; counting its own reports, %zu of "
            "%zu\n",
            with, n_gaps, own_with, n_own);
  DP_CHECK_MSG (n_gaps > 100 && with == n_gaps, "the same events are kept");
  DP_CHECK_MSG (own_with * 2 < n_own, "a count in the probe would not");
  dp_tlm_destroy (t);
  return 0;
}

/* ── a cadence ──────────────────────────────────────────────────────────── */

enum
{
  STEP  = 10000,
  KINDS = 4 /* last, min, max, mean */
};
static const char *const KIND[KINDS] = { "last", "min", "max", "mean" };

/* The records of one probe, in order; the caller frees them. */
static dp_tlm_rec_t *
pick (const dp_tlm_rec_t *r, size_t n, int probe, size_t *m)
{
  dp_tlm_rec_t *out = (dp_tlm_rec_t *)malloc ((n + 1) * sizeof *out);
  *m                = 0;
  for (size_t i = 0; out && i < n; i++)
    if (r[i].probe == probe)
      out[(*m)++] = r[i];
  return out;
}

/* Windows whose record is not what the raw events say, a missing or a made-up
   one included. Of the windows the input reached, *empty held no event. */
static size_t
windows (const dp_tlm_rec_t *raw, size_t n, const dp_tlm_rec_t *got, size_t m,
         int kind, uint64_t end, size_t *seen, size_t *empty)
{
  size_t   wrong = 0, i = 0;
  uint64_t prev = 0;
  *seen = *empty = 0;
  while (i < n)
    {
      const uint64_t due = (raw[i].n + STEP - 1) / STEP * STEP;
      if (due >= end)
        break; /* no such sample was taken */
      double lo = HUGE_VAL, hi = -HUGE_VAL, sum = 0.0, last = 0.0;
      size_t k = 0;
      for (; i < n && raw[i].n <= due; i++, k++)
        {
          last = raw[i].value;
          lo   = last < lo ? last : lo;
          hi   = last > hi ? last : hi;
          sum += last;
        }
      const float want = (float)(kind == 0   ? last
                                 : kind == 1 ? lo
                                 : kind == 2 ? hi
                                             : sum / (double)k);
      wrong += *seen >= m || got[*seen].n != due || got[*seen].value != want;
      if (*seen)
        *empty += (size_t)((due - prev) / STEP) - 1;
      prev = due;
      ++*seen;
    }
  return wrong + (*seen != m);
}

/* Two events, one of them silent in a fade, on one cadence. */
static int
cadence (uint64_t total)
{
  static const char *const EVENT[2] = { "epoch", "symbol" };
  const uint64_t           base     = ((uint64_t)1 << 37) + 12345u;
  if (g_emit)
    printf ("# cadence\ncut,event,sampler,windows,empty,wrong,off_grid,"
            "dropped\n");
  for (size_t c = 0; c < NCUTS; c++)
    {
      dp_tlm_t *t   = dp_tlm_create (1);
      uint32_t  rng = 4164u;
      int       en[2], id[2], raw[2];
      DP_REQUIRE (t != NULL);
      for (int e = 0; e < 2; e++)
        {
          char name[DP_TLM_NAME_MAX];
          en[e] = dp_tlm_enable (t, EVENT[e]);
          snprintf (name, sizeof name, "on.%s", EVENT[e]);
          id[e] = dp_tlm_probe_on (t, name, 1, en[e]);
          snprintf (name, sizeof name, "raw.%s", EVENT[e]);
          raw[e] = dp_tlm_probe_on (t, name, 1, en[e]);
          DP_REQUIRE (id[e] >= 0 && raw[e] >= 0);
        }
      DP_REQUIRE (dp_tlm_set_cadence (t, "on", STEP, "last,min,max,mean")
                  == DP_OK);
      dp_tlm_count_t *count = dp_tlm_count (t, "on", 0);
      DP_REQUIRE (count != NULL);
      const cut_t      *cut = &CUTS[c];
      dp_tlm_capture_t *cap = dp_tlm_capture_open (
          t, cut->size ? (size_t)cut->size : (size_t)total, NULL, NULL);
      DP_REQUIRE (cap != NULL);
      /* The events are drawn from their number, not from the block's. */
      uint64_t next[2] = { 0, 0 };
      for (uint64_t at = 0; at < total;)
        {
          uint64_t len = cut->size ? cut->size : total;
          if (cut->random)
            len = 1 + dp_xs32 (&rng) % cut->size;
          if (len > total - at)
            len = total - at;
          dp_tlm_set_now (t, base + at);
          (void)dp_tlm_count_take (count, len);
          for (int e = 0; e < 2; e++)
            for (; next[e] < at + len; next[e] += e ? 3701 : 2750)
              {
                const uint64_t n = next[e];
                if (e && n > total / 4 && n < total / 2)
                  continue; /* the fade: many cadences, many blocks */
                const double v
                    = (double)(uint32_t)(n * 2654435761u) / 1e9 - 2.0;
                dp_tlm_latch (t, en[e],
                              (dp_tlm_at_t){ (int64_t)(base + n), 0, 0 });
                dp_tlm_emit (t, id[e], v);
                dp_tlm_emit (t, raw[e], v);
              }
          at += len;
        }
      DP_CHECK (dp_tlm_capture_close (cap) == DP_OK);
      const uint64_t drop = dp_tlm_capture_dropped (cap);
      for (int e = 0; e < 2; e++)
        for (int kind = 0; kind < KINDS; kind++)
          {
            char name[DP_TLM_NAME_MAX];
            snprintf (name, sizeof name, kind ? "on.%s.%s" : "on.%s", EVENT[e],
                      KIND[kind]);
            size_t        n, m, seen, empty, off = 0;
            dp_tlm_rec_t *ev  = pick (dp_tlm_capture_records (cap),
                                      dp_tlm_capture_count (cap), raw[e], &n);
            dp_tlm_rec_t *got = pick (dp_tlm_capture_records (cap),
                                      dp_tlm_capture_count (cap),
                                      dp_tlm_probe_id (t, name), &m);
            DP_REQUIRE (ev != NULL && got != NULL);
            const size_t wrong
                = windows (ev, n, got, m, kind, base + total, &seen, &empty);
            for (size_t i = 0; i < n; i++)
              off += ev[i].n % STEP != 0;
            if (g_emit)
              printf ("%s,%s,%s,%zu,%zu,%zu,%zu,%llu\n", cut->name, EVENT[e],
                      KIND[kind], seen, empty, wrong, off,
                      (unsigned long long)drop);
            else
              printf ("cadence  %-10s %-6s %-4s: %zu windows, %zu empty, "
                      "%zu wrong\n",
                      cut->name, EVENT[e], KIND[kind], seen, empty, wrong);
            DP_CHECK_MSG (seen > 100 && wrong == 0 && drop == 0,
                          "each window is what its events say");
            DP_CHECK_MSG (e ? empty > 10 : empty == 0,
                          "only the fade leaves windows empty");
            DP_CHECK_MSG (off > n / 2, "the events themselves are off it");
            free (ev);
            free (got);
          }
      dp_tlm_capture_destroy (cap);
      dp_tlm_destroy (t);
    }
  return 0;
}

int
main (int argc, char **argv)
{
  int check = 0;
  for (int i = 1; i < argc; i++)
    {
      check |= strcmp (argv[i], "--check") == 0;
      g_emit |= strcmp (argv[i], "--emit") == 0;
    }
  /* 2.5 million samples hold over 900 events, 113 of them at decim 8. */
  const uint64_t total = check ? 2500000u : 200000000u;
  DP_REQUIRE (placing (total) == 0);
  DP_REQUIRE (jumps (total) == 0);
  DP_REQUIRE (thinning (check ? 20000u : 5000000u) == 0);
  DP_REQUIRE (cadence (total) == 0);
  if (g_emit)
    return dp_test_fails_ ? 1 : 0;
  DP_TEST_END ("validate_dp_tlm_clock");
}
