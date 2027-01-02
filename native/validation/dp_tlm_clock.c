/**
 * @file dp_tlm_clock.c
 * @brief Where telemetry says an event was, against integer arithmetic.
 *
 * A stand-in for an instrumented object: an event every 2753 input samples, a
 * period that divides none of the blocks. The same input is cut into blocks
 * in several ways, numbered from 0 and from above 2^37, with and without
 * samples lost, and every record is compared with the sample its event was
 * observed on.
 *
 * And a symbol made of partial sums: what a counter of slips reads from each
 * partial's own sample, and from the end of its code period.
 *
 * And a cadence: what each sampler wrote, against the same figure worked out
 * from the records of every event, over a fade. On "next" the object asks
 * first and has no value for an event nobody wants.
 *
 * Beside each figure stands the one a block's own index would give, so that
 * the reader sees the measurement can tell the two apart.
 *
 *   validate_dp_tlm_clock            the sweep
 *   validate_dp_tlm_clock --check    the regression subset
 *   ... --emit                       CSV blocks, for the report
 */
#include "doppler/ccsds/ccsds_415.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/dp_tlm_capture/dp_tlm_capture_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Samples from one event to the next. */
#define PERIOD 2753

static int g_emit;

/* ── the object ─────────────────────────────────────────────────────────── */

typedef struct
{
  dp_tlm_t      *tlm;
  dp_tlm_event_t ev;
  int            id, blk; /* its probe, and one of the block */
  uint64_t       own;     /* samples taken                   */
  uint64_t       k;       /* the next event to report        */
} obj_t;

/* The sample event k is observed on, on the object's own count. */
static uint64_t
place (uint64_t k)
{
  return (k + 1) * PERIOD;
}

static int
obj_attach (obj_t *o, dp_tlm_t *tlm, uint32_t decim)
{
  memset (o, 0, sizeof *o);
  o->tlm       = tlm;
  const int en = dp_tlm_event_attach (&o->ev, tlm, DP_TLM_OWN, "o", "event");
  o->id        = dp_tlm_probe_on (tlm, "o.k", decim, en);
  o->blk       = dp_tlm_probe (tlm, "o.block", decim);
  DP_REQUIRE (en > 0 && o->id >= 0 && o->blk >= 0);
  return 0;
}

static void
obj_steps (obj_t *o, uint64_t n)
{
  dp_tlm_event_take (o->tlm, &o->ev, n);
  for (; place (o->k) < o->own + n; o->k++)
    {
      const int32_t id = o->id;
      const size_t  at = (size_t)(place (o->k) - o->own);
      const double  v  = (double)(o->k & 0xFFFFFF);
      dp_tlm_events (o->tlm, &o->ev, &id, 1, &at, &v, 1);
      dp_tlm_emit (o->tlm, o->blk, v);
    }
  o->own += n;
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

/* How many samples a record is from the one its event was on. */
static double
off_by (const dp_tlm_rec_t *r, uint64_t base, uint64_t at)
{
  return (double)(int64_t)(r->n - base - at);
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
            DP_CHECK_MSG (w == 0.0, "on the sample that brought the event");
            DP_CHECK_MSG (CUTS[c].size == 1 ? k == 0.0 : k > 100.0,
                          "the block's index is only as fine as its block");
            DP_CHECK_MSG (differ == 0 && drop == 0, "the cut leaves no trace");
            DP_CHECK_MSG (c == 0 || blk > 0, "and that comparison can tell");
            free (r);
          }
        free (r0);
      }
  return 0;
}

/* Samples lost every `every` samples, and the caller's index given only
   there: each event has the numbering of the stretch it was in. Beside it an
   object that is never told, whose count runs on over the gap. */
static int
jumps (uint64_t total)
{
  const uint64_t every[] = { 50000, 5000, 500, 50 };
  if (g_emit)
    printf ("# jumps\nevery,events,wrong,untold_wrong\n");
  for (size_t j = 0; j < sizeof every / sizeof every[0]; j++)
    {
      const uint64_t gap   = 777;
      size_t         seen  = 0;
      size_t         bad[] = { 0, 0 };
      for (int told = 0; told < 2; told++)
        {
          dp_tlm_t *tlm = dp_tlm_create (1u << 12);
          obj_t     o;
          DP_REQUIRE (tlm != NULL);
          DP_REQUIRE (obj_attach (&o, tlm, 1) == 0);
          seen = 0;
          for (uint64_t b = 0; b * every[j] < total; b++)
            {
              dp_tlm_rec_t r[64];
              size_t       n;
              if (told)
                dp_tlm_set_now (tlm, b * (every[j] + gap));
              obj_steps (&o, every[j] / 2); /* two blocks a stretch */
              obj_steps (&o, every[j] - every[j] / 2);
              while ((n = dp_tlm_read (tlm, 0, r, 64)) > 0)
                for (size_t i = 0; i < n; i++)
                  if (r[i].probe == o.id)
                    {
                      const uint64_t at = place (seen++);
                      bad[told]
                          += off_by (&r[i], at / every[j] * gap, at) != 0.0;
                    }
            }
          dp_tlm_destroy (tlm);
        }
      if (g_emit)
        printf ("%llu,%zu,%zu,%zu\n", (unsigned long long)every[j], seen,
                bad[1], bad[0]);
      else
        printf ("jumps    every %5llu: %zu events, %zu wrong, %zu where the "
                "object is not told\n",
                (unsigned long long)every[j], seen, bad[1], bad[0]);
      DP_CHECK_MSG (seen > 100 && bad[1] == 0, "no event is placed wrong");
      DP_CHECK_MSG (bad[0] > 0, "an object that is not told would be");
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
      dp_tlm_latch (t, e, k);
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
      dp_tlm_t      *t   = dp_tlm_create (1);
      uint32_t       rng = 4164u;
      int            id[2], raw[2];
      dp_tlm_event_t ev[2];
      DP_REQUIRE (t != NULL);
      for (int e = 0; e < 2; e++)
        {
          char      name[DP_TLM_NAME_MAX];
          const int en
              = dp_tlm_event_attach (&ev[e], t, DP_TLM_OWN, "at", EVENT[e]);
          snprintf (name, sizeof name, "on.%s", EVENT[e]);
          id[e] = dp_tlm_probe_on (t, name, 1, en);
          snprintf (name, sizeof name, "raw.%s", EVENT[e]);
          raw[e] = dp_tlm_probe_on (t, name, 1, en);
          DP_REQUIRE (id[e] >= 0 && raw[e] >= 0);
        }
      DP_REQUIRE (dp_tlm_set_cadence (t, "on", STEP, "last,min,max,mean")
                  == DP_OK);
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
          for (int e = 0; e < 2; e++)
            for (dp_tlm_event_take (t, &ev[e], len); next[e] < at + len;
                 next[e] += e ? 3701 : 2750)
              {
                const uint64_t n = next[e];
                if (e && n > total / 4 && n < total / 2)
                  continue; /* the fade: many cadences, many blocks */
                const double v
                    = (double)(uint32_t)(n * 2654435761u) / 1e9 - 2.0;
                const int32_t on[2]  = { id[e], raw[e] };
                const double  row[2] = { v, v };
                const size_t  i      = (size_t)(n - at);
                dp_tlm_events (t, &ev[e], on, 2, &i, row, 1);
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

/* The two samplers that leave events out, and a state beside them: an object
   that asks dp_tlm_event_due() and passes NaN where nobody wants a value, on
   the same two events. A second context has every event of both. */
static int
asked (uint64_t total)
{
  static const char *const EVENT[2] = { "epoch", "symbol" };
  const uint64_t           base     = ((uint64_t)1 << 37) + 12345u;
  if (g_emit)
    printf ("# asked\ncut,event,events,worked_out,next,next_wrong,state,"
            "state_wrong,dropped\n");
  for (size_t c = 0; c < NCUTS; c++)
    {
      const cut_t *cut  = &CUTS[c];
      const size_t most = cut->size ? (size_t)cut->size : (size_t)total;
      for (int e = 0; e < 2; e++)
        {
          dp_tlm_t         *t[2];
          dp_tlm_event_t    ev[2];
          dp_tlm_capture_t *cap[2];
          int32_t           id[2][2];
          for (int k = 0; k < 2; k++)
            {
              DP_REQUIRE ((t[k] = dp_tlm_create (1)) != NULL);
              const int en = dp_tlm_event_attach (&ev[k], t[k], DP_TLM_OWN,
                                                  "at", EVENT[e]);
              id[k][0]     = dp_tlm_probe_on (t[k], "o.v", 1, en);
              id[k][1]     = k ? dp_tlm_probe_on (t[k], "o.s", 1, en)
                               : dp_tlm_probe_state (t[k], "o.s", en);
              DP_REQUIRE (id[k][0] >= 0 && id[k][1] >= 0);
              if (!k)
                DP_REQUIRE (dp_tlm_set_cadence (t[k], "o", STEP, "next")
                            == DP_OK);
              cap[k] = dp_tlm_capture_open (t[k], most, NULL, NULL);
              DP_REQUIRE (cap[k] != NULL);
            }
          uint32_t rng    = 4164u;
          uint64_t next   = 0;
          size_t   worked = 0;
          for (uint64_t at = 0; at < total;)
            {
              uint64_t len = cut->size ? cut->size : total;
              if (cut->random)
                len = 1 + dp_xs32 (&rng) % cut->size;
              if (len > total - at)
                len = total - at;
              for (int k = 0; k < 2; k++)
                {
                  dp_tlm_set_now (t[k], base + at);
                  dp_tlm_event_take (t[k], &ev[k], len);
                }
              for (; next < at + len; next += e ? 3701 : 2750)
                {
                  const uint64_t n = next;
                  if (e && n > total / 4 && n < total / 2)
                    continue;
                  const double v
                      = (double)(uint32_t)(n * 2654435761u) / 1e9 - 2.0;
                  const int    due = dp_tlm_event_due (t[0], &ev[0], base + n);
                  const double st  = (double)(n / 61000u % 5u);
                  const double row[2][2]
                      = { { due ? v : NAN, st }, { v, st } };
                  const size_t i = (size_t)(n - at);
                  worked += due;
                  for (int k = 0; k < 2; k++)
                    dp_tlm_events (t[k], &ev[k], id[k], 2, &i, row[k], 1);
                }
              at += len;
            }
          size_t        n[2][2], wrong[2] = { 0, 0 };
          dp_tlm_rec_t *r[2][2];
          for (int k = 0; k < 2; k++)
            {
              DP_CHECK (dp_tlm_capture_close (cap[k]) == DP_OK);
              for (int j = 0; j < 2; j++)
                {
                  r[k][j] = pick (dp_tlm_capture_records (cap[k]),
                                  dp_tlm_capture_count (cap[k]), id[k][j],
                                  &n[k][j]);
                  DP_REQUIRE (r[k][j] != NULL);
                }
            }
          /* What each has to hold, from every event. */
          for (int j = 0; j < 2; j++)
            {
              const dp_tlm_rec_t *raw = r[1][j], *got = r[0][j];
              size_t              m = 0;
              for (size_t i = 0; i < n[1][j]; i++)
                {
                  const uint64_t on
                      = j ? raw[i].n : raw[i].n - raw[i].n % STEP;
                  const int want
                      = !i
                        || (j ? raw[i].value != raw[i - 1].value
                              : on != raw[i - 1].n - raw[i - 1].n % STEP);
                  if (!want)
                    continue;
                  wrong[j] += m >= n[0][j] || got[m].n != on
                              || got[m].value != raw[i].value;
                  m++;
                }
              if (j) /* and the close says how long the last state held */
                {
                  wrong[j] += m >= n[0][j] || got[m].n != base + total - 1
                              || got[m].value != raw[n[1][j] - 1].value;
                  m++;
                }
              wrong[j] += m != n[0][j];
            }
          const uint64_t drop = dp_tlm_capture_dropped (cap[0]);
          if (g_emit)
            printf ("%s,%s,%zu,%zu,%zu,%zu,%zu,%zu,%llu\n", cut->name,
                    EVENT[e], n[1][0], worked, n[0][0], wrong[0], n[0][1],
                    wrong[1], (unsigned long long)drop);
          else
            printf ("asked    %-10s %-6s: %zu events, %zu worked out, %zu on "
                    "next, %zu wrong, %zu of the state, %zu wrong\n",
                    cut->name, EVENT[e], n[1][0], worked, n[0][0], wrong[0],
                    n[0][1], wrong[1]);
          DP_CHECK_MSG (n[0][0] > 100 && wrong[0] == 0 && drop == 0,
                        "next is the first event from each multiple on");
          DP_CHECK_MSG (worked == n[0][0], "no other event is worked out");
          DP_CHECK_MSG (n[0][1] > 10 && wrong[1] == 0,
                        "a state has its changes and its end");
          for (int k = 0; k < 2; k++)
            {
              free (r[k][0]);
              free (r[k][1]);
              dp_tlm_capture_destroy (cap[k]);
              dp_tlm_destroy (t[k]);
            }
        }
    }
  return 0;
}

/* ── a symbol made of partial sums ──────────────────────────────────────── */

/* A counter of slips reads a symbol's time, takes off the symbols before it,
   and calls a step of over 0.75 symbol a slip. None slips here, so what it
   counts is false. `w` partials a code period; the symbol comes out with the
   partial that holds its last input, `lead` symbols after its middle. Its
   time is where that partial closed, or where the period did. */
static size_t
false_slips (double rc, int w, double lead, int by_partial, size_t symbols)
{
  const double fs = 11e6, rs = 3000.0, period = 1023.0 / rc;
  const double step = by_partial ? period / w : period;
  double       ref  = 0.0;
  size_t       n    = 0;
  for (size_t k = 0; k < symbols; k++)
    {
      const double out  = ((double)k + 0.5 + lead) / rs;
      const double tick = floor (ceil (out / step) * step * fs);
      const double off  = tick / fs * rs - 0.5 - (double)k;
      if (k && fabs (off - ref) <= 0.75)
        continue;
      n += k != 0;
      ref = round (off);
    }
  return n;
}

/* 415's chip rates at 2.2 and 2.8 GHz, by the pipeline's delay in tenths of a
   symbol. */
static int
partials (size_t symbols)
{
  const double RC[2]
      = { dp_ccsds_415_chip_rate (2.2e9), dp_ccsds_415_chip_rate (2.8e9) };
  size_t own = 0, late = 0;
  for (int r = 0; r < 2; r++)
    for (int d = 0; d < 10; d++)
      {
        own += false_slips (RC[r], 4, d / 10.0, 1, symbols);
        late += false_slips (RC[r], 4, d / 10.0, 0, symbols);
      }
  if (!g_emit)
    printf ("slips counted where there are none: %zu by each partial's own "
            "sample, %zu by its period's end\n",
            own, late);
  DP_CHECK_MSG (own == 0, "a partial's own sample shows no false slip");
  DP_CHECK_MSG (late > 0, "the period's end would");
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
  DP_REQUIRE (asked (total) == 0);
  DP_REQUIRE (partials (60000) == 0);
  if (g_emit)
    return dp_test_fails_ ? 1 : 0;
  DP_TEST_END ("validate_dp_tlm_clock");
}
