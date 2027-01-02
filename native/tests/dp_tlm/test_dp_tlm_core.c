/*
 * C-level tests for the telemetry taps (dp_tlm/dp_tlm_core.h).
 *
 * Covers the full contract PR-able without any instrumented object:
 * lifecycle, the probe registry (idempotence, capacity, lookup), the
 * detached no-op, decimation phasing, `now` stamping, ring wraparound and
 * overrun accounting (dropped vs emitted reconcile), the non-blocking
 * drain, the SPSC hand-off across real threads, and the
 * DP_DEFINE_POD_STATE_TLM serialization rule (attachment zeroed in blobs,
 * preserved across restore) exercised on a local mock object.
 */
#include "doppler/agc/agc_core.h"
#include "doppler/dp_state.h"
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/dp_tlm/dp_tlm_private.h"
#include "doppler/dp_tlm_capture/dp_tlm_capture_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"

#include "doppler/dp_thread.h"
#include <stdio.h>

/* ── mock instrumented object for the POD_STATE_TLM rule ────────────────── */

typedef struct
{
  dp_tlm_t *ctx;
  int32_t   id_x;
  int32_t   _pad;
} mock_tlm_t;

typedef struct
{
  double     phase; /* pretend running state */
  uint64_t   count;
  mock_tlm_t tlm; /* live attachment; zeroed in blobs */
} mock_state_t;

#define MOCK_STATE_MAGIC DP_FOURCC ('M', 'O', 'C', 'K')
#define MOCK_STATE_VERSION 1u

DP_DEFINE_POD_STATE_TLM (mock, mock_state_t, MOCK_STATE_MAGIC,
                         MOCK_STATE_VERSION, tlm)

/* ── producer thread for the SPSC smoke test ────────────────────────────── */

typedef struct
{
  dp_tlm_t *t;
  int       id;
  int       n_events;
} producer_arg_t;

DP_THREAD_FN (producer_main, arg)
{
  producer_arg_t *pa = (producer_arg_t *)arg;
  for (int i = 0; i < pa->n_events; i++)
    {
      dp_tlm_set_now (pa->t, (uint64_t)i);
      dp_tlm_emit (pa->t, pa->id, (double)i);
    }
  DP_THREAD_RETURN;
}

/* ── a cadence, run and recomputed ────────────────────────────────────────
 * A code epoch every 2750 samples and a symbol every 3701, the symbols silent
 * in a fade, and an epoch-rate lock flag that drops once. Each value goes to a
 * probe that keeps every event and to one on a cadence. */
enum
{
  CAD_N      = 400000,
  CAD_STEP   = 10000,
  CAD_PROBES = 13, /* 4 samplers of two, 2 of the flag, and 3 raw ones */
  CAD_RECS   = 160
};

typedef struct
{
  size_t       n[CAD_PROBES];
  dp_tlm_rec_t r[CAD_PROBES][CAD_RECS];
} cad_rec_t;

static void
cad_event (dp_tlm_t *t, int e, int id, uint64_t n, double v)
{
  dp_tlm_latch (t, e, n);
  dp_tlm_emit (t, id, v);
}

static int
cad_run (size_t size, cad_rec_t *out)
{
  static const char *const names[CAD_PROBES]
      = { "c.e",     "c.e.min", "c.e.max",  "c.e.mean", "c.s",
          "c.s.min", "c.s.max", "c.s.mean", "f.lock",   "f.lock.min",
          "raw.e",   "raw.s",   "raw.lock" };
  dp_tlm_t *t  = dp_tlm_create (1);
  const int ep = dp_tlm_enable (t, "epoch");
  const int sy = dp_tlm_enable (t, "symbol");
  const int e  = dp_tlm_probe_on (t, "c.e", 1, ep);
  const int s  = dp_tlm_probe_on (t, "c.s", 1, sy);
  const int l  = dp_tlm_probe_on (t, "f.lock", 1, ep);
  const int re = dp_tlm_probe_on (t, "raw.e", 1, ep);
  const int rs = dp_tlm_probe_on (t, "raw.s", 1, sy);
  const int rl = dp_tlm_probe_on (t, "raw.lock", 1, ep);
  DP_REQUIRE (dp_tlm_set_cadence (t, "c", CAD_STEP, "last,min,max,mean")
              == DP_OK);
  DP_REQUIRE (dp_tlm_set_cadence (t, "f", CAD_STEP, "last,min") == DP_OK);
  if (size == 0)
    size = CAD_N;
  dp_tlm_capture_t *cap = dp_tlm_capture_open (t, size, NULL, NULL);
  DP_REQUIRE (cap != NULL);
  for (size_t at = 0; at < CAD_N; at += size)
    {
      dp_tlm_set_now (t, at);
      for (size_t i = at; i < at + size && i < CAD_N; i++)
        {
          const double v = (double)(uint32_t)(i * 2654435761u) / 1e9 - 2.0;
          if (i % 2750 == 0)
            {
              dp_tlm_latch (t, ep, i);
              dp_tlm_emit (t, e, v);
              dp_tlm_emit (t, re, v);
              dp_tlm_emit (t, l, i != 2750 * 41);
              dp_tlm_emit (t, rl, i != 2750 * 41);
            }
          if (i % 3701 == 0 && (i <= 100000 || i > 200000))
            {
              dp_tlm_latch (t, sy, i);
              dp_tlm_emit (t, s, v);
              dp_tlm_emit (t, rs, v);
            }
        }
    }
  DP_REQUIRE (dp_tlm_capture_close (cap) == DP_OK);
  const dp_tlm_rec_t *r = dp_tlm_capture_records (cap);
  memset (out, 0, sizeof *out);
  for (size_t i = 0; i < dp_tlm_capture_count (cap); i++)
    for (int k = 0; k < CAD_PROBES; k++)
      if (strcmp (names[k], t->probes[r[i].probe].name) == 0
          && out->n[k] < CAD_RECS)
        {
          out->r[k][out->n[k]]         = r[i];
          out->r[k][out->n[k]++].probe = (uint16_t)k; /* ids may move */
        }
  dp_tlm_capture_destroy (cap);
  dp_tlm_destroy (t);
  return 0;
}

/* Windows of one probe whose record is not what its raw events say, the
 * missing and the made-up included. `kind` is 0 last, 1 min, 2 max, 3 mean. */
static size_t
cad_wrong_one (const cad_rec_t *c, int probe, int raw, int kind)
{
  size_t wrong = 0, i = 0, next = 0;
  while (i < c->n[raw])
    {
      const uint64_t due
          = (c->r[raw][i].n + CAD_STEP - 1) / CAD_STEP * CAD_STEP;
      if (due >= CAD_N)
        break; /* never reached */
      float  last = 0, lo = INFINITY, hi = -INFINITY;
      double sum = 0;
      size_t k   = 0;
      for (; i < c->n[raw] && c->r[raw][i].n <= due; i++, k++)
        {
          last = c->r[raw][i].value;
          lo   = last < lo ? last : lo;
          hi   = last > hi ? last : hi;
          sum += last;
        }
      const float want = kind == 0   ? last
                         : kind == 1 ? lo
                         : kind == 2 ? hi
                                     : (float)(sum / (double)k);
      wrong += next >= c->n[probe] || c->r[probe][next].n != due
               || c->r[probe][next].value != want;
      next++;
    }
  return wrong + (next != c->n[probe]);
}

static size_t
cad_wrong (const cad_rec_t *c)
{
  size_t w = 0;
  for (int kind = 0; kind < 4; kind++)
    w += cad_wrong_one (c, kind, 10, kind)
         + cad_wrong_one (c, 4 + kind, 11, kind);
  return w + cad_wrong_one (c, 8, 12, 0) + cad_wrong_one (c, 9, 12, 1);
}

/* ── next and change, against every event ─────────────────────────────────
 * An object of 2000 blocks with up to three events each: two values, on next
 * at 1000 and 1500 samples, and a state that changes now and then. In mode 0
 * it reports every event. In mode 1 it asks dp_tlm_event_due() and reports
 * nothing when the answer is no, or only the state if that has changed; in
 * mode 2 it leaves every row and asks dp_tlm_rows_due(). Where the answer is
 * no, the values it hands over are wrong on purpose. The index starts over
 * half way. The reference is the events themselves. Sabotage: due one sample
 * late -> red; the greatest cadence for the common divisor -> red; a quiet
 * row's values read -> red. */
enum
{
  NX_BLOCKS = 2000,
  NX_LEN    = 200,
  NX_RECS   = 4096
};

typedef struct
{
  dp_tlm_rec_t r[3][NX_RECS];
  size_t       n[3];
} nx_recs_t;

static void
nx_want (nx_recs_t *w, int p, uint64_t n, double v)
{
  if (w->n[p] < NX_RECS)
    {
      w->r[p][w->n[p]].n     = n;
      w->r[p][w->n[p]].value = (float)v;
      w->n[p]++;
    }
}

static int
nx_run (int mode, size_t *skipped)
{
  static const uint64_t cad[2] = { 1000, 1500 };
  static nx_recs_t      want, got;
  memset (&want, 0, sizeof want);
  memset (&got, 0, sizeof got);
  dp_tlm_t      *t  = dp_tlm_create (1 << 14);
  dp_tlm_event_t ev = { 0 };
  DP_REQUIRE (t != NULL);
  const int     en = dp_tlm_event_attach (&ev, t, DP_TLM_OWN, "p", "up");
  const int32_t id[3]
      = { dp_tlm_probe_on (t, "p.a", 1, en), dp_tlm_probe_on (t, "p.b", 1, en),
          dp_tlm_probe_state (t, "p.s", en) };
  DP_REQUIRE (dp_tlm_set_cadence (t, "p.a", cad[0], "next") == DP_OK);
  DP_REQUIRE (dp_tlm_set_cadence (t, "p.b", cad[1], "next") == DP_OK);
  uint32_t rng = 4309;
  uint64_t now = 0, prev = 0, row[2] = { 0, 0 };
  int      begun = 0, state = 0, told = -1;
  for (int b = 0; b < NX_BLOCKS; b++)
    {
      if (b == NX_BLOCKS / 2)
        now = 0;
      size_t at[3];
      double v[3][3];
      size_t k = 0;
      int    s[3];
      for (size_t i = 0; i < NX_LEN && k < 3; i++)
        {
          const uint32_t r = dp_xs32 (&rng);
          if ((r >> 16) % 90 != 0)
            continue;
          state ^= (r >> 8) % 8 == 0;
          at[k]   = i;
          s[k]    = state;
          v[k][0] = (double)(r >> 12);
          v[k][1] = -v[k][0];
          v[k][2] = state;
          /* What has to come of it. */
          const uint64_t n = now + i;
          for (int p = 0; p < 2; p++)
            {
              const uint64_t m = n - n % cad[p];
              if (!begun || n < prev || m > row[p])
                nx_want (&want, p, row[p] = m, v[k][p]);
            }
          if (!begun || want.r[2][want.n[2] - 1].value != (float)state)
            nx_want (&want, 2, n, state);
          begun = 1;
          prev  = n;
          k++;
        }
      dp_tlm_set_now (t, now);
      const int due = dp_tlm_event_due (t, &ev, now + NX_LEN - 1);
      dp_tlm_event_take (t, &ev, NX_LEN);
      int moved = 0;
      for (size_t i = 0; i < k; i++)
        {
          moved |= s[i] != told;
          told = s[i];
        }
      const int wanted
          = mode == 0
            || (mode == 1 ? due : k && dp_tlm_rows_due (t, &ev, at[k - 1]));
      for (size_t i = 0; i < k && !wanted; i++)
        v[i][0] = v[i][1] = 1e9;
      *skipped += k && !wanted;
      if (k && (wanted || mode == 2 || moved))
        dp_tlm_events (t, &ev, id, 3, at, v[0], k);
      now += NX_LEN;
    }
  nx_want (&want, 2, now - 1, state); /* where it ended */
  dp_tlm_flush (t);
  dp_tlm_flush (t); /* once */
  DP_CHECK (dp_tlm_dropped (t) == 0);
  dp_tlm_rec_t r;
  while (dp_tlm_read (t, 1, &r, 1) == 1)
    for (int p = 0; p < 3; p++)
      if ((int32_t)r.probe == id[p])
        nx_want (&got, p, r.n, r.value);
  for (int p = 0; p < 3; p++)
    {
      size_t unlike = 0;
      for (size_t i = 0; i < want.n[p] && i < got.n[p]; i++)
        unlike += want.r[p][i].n != got.r[p][i].n
                  || want.r[p][i].value != got.r[p][i].value;
      DP_CHECK_MSG (got.n[p] == want.n[p] && unlike == 0,
                    t->probes[id[p]].name);
      if (got.n[p] != want.n[p] || unlike)
        printf ("  mode %d: %zu records for %zu, %zu unlike\n", mode, got.n[p],
                want.n[p], unlike);
      DP_CHECK (want.n[p] > 100 && want.n[p] < NX_RECS);
    }
  dp_tlm_destroy (t);
  return 0;
}

/* Records that went through a lane are those an object writes straight into
   the ring, whatever room there is: the events of one call stop at the first
   that does not fit, though a smaller one behind it would. Sabotage: the rest
   of a call tried on its own -> red. */
static int
test_a_lane_is_the_ring (void)
{
  enum
  {
    RING = 64,
    ROWS = 6
  };
  int cut = 0;
  for (size_t left = 0; left <= 12; left++)
    {
      dp_tlm_rec_t got[2][RING];
      size_t       n[2];
      uint64_t     lost[2], told[2][2];
      for (int laned = 0; laned < 2; laned++)
        {
          dp_tlm_rec_t       store[RING];
          struct dp_tlm_lane lane = { store, RING, 0, 0, 0 };
          dp_tlm_event_t     ev   = { 0 };
          dp_tlm_t          *t    = dp_tlm_create (RING);
          DP_REQUIRE (t != NULL && t->ring->capacity == RING);
          const int en = dp_tlm_event_attach (&ev, t, DP_TLM_OWN, "p", "up");
          const int32_t id[2] = { dp_tlm_probe_on (t, "p.a", 1, en),
                                  dp_tlm_probe_on (t, "p.b", 3, en) };
          const int32_t other = dp_tlm_probe (t, "q", 1);
          DP_REQUIRE (en > 0 && id[0] >= 0 && id[1] >= 0 && other >= 0);
          while (dp_tlm_avail (t) < RING - left)
            dp_tlm_emit (t, other, 0.0);
          if (laned)
            t->probes[id[0]].lane = t->probes[id[1]].lane = &lane;
          /* Two calls of six events: 2, 1, 1, 2, 1 and 1 records. */
          for (int call = 0; call < 2; call++)
            {
              size_t at[ROWS];
              double row[ROWS][2];
              for (size_t i = 0; i < ROWS; i++)
                {
                  at[i]     = i;
                  row[i][0] = row[i][1] = (double)(10 * call + (int)i);
                }
              dp_tlm_set_now (t, (uint64_t)call * ROWS);
              dp_tlm_event_take (t, &ev, ROWS);
              dp_tlm_events (t, &ev, id, 2, at, row[0], ROWS);
            }
          if (laned)
            dp__tlm_empty (t, &lane);
          DP_CHECK (lane.n == 0 && lane.from == 0);
          lost[laned] = dp_tlm_dropped (t);
          for (int p = 0; p < 2; p++)
            told[laned][p] = t->probes[id[p]].emitted;
          n[laned] = dp_tlm_read (t, RING, got[laned], RING);
          dp_tlm_destroy (t);
        }
      DP_CHECK (n[0] == n[1] && lost[0] == lost[1]
                && memcmp (got[0], got[1], n[0] * sizeof got[0][0]) == 0
                && memcmp (told[0], told[1], sizeof told[0]) == 0);
      cut += n[0] < RING && lost[0] > 0;
    }
  DP_CHECK (cut > 0); /* room was left that a smaller event had fitted in */
  return 0;
}

/* Who is on change, who may move it, and what a late probe has to ask. */
static int
state_rules (void)
{
  dp_tlm_rec_t r[16];
  dp_tlm_t    *t = dp_tlm_create (256);
  DP_REQUIRE (t != NULL);
  const int f     = dp_tlm_probe_state (t, "p.f", 0);
  const int a     = dp_tlm_probe (t, "p.a", 1);
  uint32_t  which = 0;
  DP_CHECK (f >= 0 && dp_tlm_cadence (t, f, &which) == 0
            && which == DP_TLM_CHANGE);
  /* By the prefix it stays on change; alone under one, it is found too. */
  DP_CHECK (dp_tlm_set_cadence (t, "p", 100, "min") == DP_OK);
  DP_CHECK (dp_tlm_cadence (t, f, &which) == 0 && which == DP_TLM_CHANGE);
  DP_CHECK (dp_tlm_probe_id (t, "p.f.min") < 0);
  DP_CHECK (dp_tlm_probe_state (t, "q.f", 0) >= 0);
  DP_CHECK (dp_tlm_set_cadence (t, "q", 100, NULL) == DP_OK);
  /* By its name it goes where it is sent, attached again too, and 0 puts it
     back. Any probe may be put on change, and 0 ends that. */
  DP_CHECK (dp_tlm_set_cadence (t, "p.f", 100, "next") == DP_OK);
  DP_CHECK (dp_tlm_probe_state (t, "p.f", 0) == f);
  DP_CHECK (dp_tlm_cadence (t, f, &which) == 100 && which == DP_TLM_NEXT);
  DP_CHECK (dp_tlm_set_cadence (t, "p.f", 0, NULL) == DP_OK);
  DP_CHECK (dp_tlm_cadence (t, f, &which) == 0 && which == DP_TLM_CHANGE);
  DP_CHECK (dp_tlm_set_cadence (t, "p.a", 1, "change") == DP_OK);
  DP_CHECK (dp_tlm_cadence (t, a, &which) == 0 && which == DP_TLM_CHANGE);
  DP_CHECK (dp_tlm_set_cadence (t, "p.a", 0, NULL) == DP_OK);
  DP_CHECK (dp_tlm_cadence (t, a, &which) == 0 && which == 0);
  /* Each alone: with another it is refused. */
  DP_CHECK (dp_tlm_set_cadence (t, "p.a", 9, "next,min") == DP_ERR_INVALID);
  DP_CHECK (dp_tlm_set_cadence (t, "p.a", 9, "last,next") == DP_ERR_INVALID);
  DP_CHECK (dp_tlm_set_cadence (t, "p.a", 9, "change,max") == DP_ERR_INVALID);
  DP_CHECK (dp_tlm_cadence (t, a, &which) == 0 && which == 0);

  /* A NaN that stays is no change; restate writes what stands once more. */
  const double v[] = { 1, 1, (double)NAN, (double)NAN, 2, 2 };
  for (int k = 0; k < 6; k++)
    {
      dp_tlm_set_now (t, (uint64_t)k * 10);
      if (k == 5)
        dp_tlm_restate (t);
      dp_tlm_emit (t, f, v[k]);
    }
  DP_CHECK (dp_tlm_read (t, 0, r, 16) == 4);
  DP_CHECK (r[0].n == 0 && r[1].n == 20 && isnan (r[1].value) && r[2].n == 40
            && r[3].n == 50 && r[3].value == 2.0f);
  /* Every event, by decim; and so it stays when attached again. */
  DP_CHECK (dp_tlm_set_decim (t, "p.f", 1) == DP_OK);
  DP_CHECK (dp_tlm_probe_state (t, "p.f", 0) == f);
  for (int k = 0; k < 3; k++)
    dp_tlm_emit (t, f, 2.0);
  DP_CHECK (dp_tlm_read (t, 0, r, 16) == 3);
  dp_tlm_restate (NULL);
  dp_tlm_destroy (t);

  /* By emit(), where a probe on next passes most values over without a call:
     against the rule worked out here. The index goes back behind the last
     record, to it, and over values passed over; a new cadence comes in
     between. */
  {
    static const uint64_t at[]
        = { 3,  5,   99,  100, 100, 180, 150, 160, 199, 250, 200, 201, 90,
            91, 120, 130, 131, 140, 145, 500, 501, 530, 0,   1,   99,  100 };
    dp_tlm_t *u = dp_tlm_create (256);
    DP_REQUIRE (u != NULL);
    const int q   = dp_tlm_probe (u, "q", 1);
    uint64_t  due = 0, was = 0, cadence = 100, want[32];
    size_t    n     = 0;
    int       fresh = 1;
    DP_REQUIRE (dp_tlm_set_cadence (u, "q", 100, "next") == DP_OK);
    for (size_t i = 0; i < sizeof at / sizeof *at; i++)
      {
        if (i == 15)
          {
            cadence = 10;
            fresh   = 1;
            DP_REQUIRE (dp_tlm_set_cadence (u, "q", 10, "next") == DP_OK);
          }
        if (fresh || at[i] < was || at[i] >= due + cadence)
          want[n++] = due = at[i] - at[i] % cadence;
        fresh = 0;
        was   = at[i];
        dp_tlm_set_now (u, at[i]);
        dp_tlm_emit (u, q, (double)i);
      }
    dp_tlm_rec_t g[32];
    DP_CHECK (n > 10 && dp_tlm_read (u, 0, g, 32) == n);
    for (size_t i = 0; i < n; i++)
      DP_CHECK (g[i].n == want[i]);
    dp_tlm_destroy (u);
  }

  /* The index goes back to a sample ahead of the last row, over events that
     nobody wanted: a row of its own, as when it goes back behind it. So for
     the probe in the events' rows, and for one that is emitted beside them. */
  {
    dp_tlm_t      *u  = dp_tlm_create (256);
    dp_tlm_event_t ev = { 0 };
    DP_REQUIRE (u != NULL);
    const int     en = dp_tlm_event_attach (&ev, u, DP_TLM_OWN, "p", "up");
    const int32_t a  = dp_tlm_probe_on (u, "p.a", 1, en);
    const int     b  = dp_tlm_probe_on (u, "p.b", 1, en);
    DP_REQUIRE (dp_tlm_set_cadence (u, "p", 1000, "next") == DP_OK);
    const uint64_t n[3] = { 10, 900, 300 };
    for (int k = 0; k < 3; k++)
      {
        const size_t at  = 0;
        const double val = k;
        dp_tlm_set_now (u, n[k]);
        dp_tlm_event_take (u, &ev, 1);
        dp_tlm_events (u, &ev, &a, 1, &at, &val, 1);
        if (k != 1)
          dp_tlm_emit (u, b, val);
      }
    DP_CHECK (dp_tlm_read (u, 0, r, 16) == 4);
    DP_CHECK (r[2].probe == a && r[2].n == 0 && r[2].value == 2.0f);
    DP_CHECK (r[3].probe == b && r[3].n == 0 && r[3].value == 2.0f);
    dp_tlm_destroy (u);
  }

  /* A probe that begins to report after the row its event's others had: it
     has none until the next row, unless the object asks. */
  for (int ask = 0; ask < 2; ask++)
    {
      dp_tlm_t      *u  = dp_tlm_create (256);
      dp_tlm_event_t ev = { 0 };
      DP_REQUIRE (u != NULL);
      const int     en = dp_tlm_event_attach (&ev, u, DP_TLM_OWN, "p", "up");
      const int32_t id[2] = { dp_tlm_probe_on (u, "p.a", 1, en),
                              dp_tlm_probe_on (u, "p.b", 1, en) };
      DP_REQUIRE (dp_tlm_set_cadence (u, "p", 1000, "next") == DP_OK);
      dp_tlm_set_now (u, 0);
      dp_tlm_event_take (u, &ev, 1000);
      const size_t at[3]  = { 10, 300, 600 };
      const double val[2] = { 1, 2 };
      dp_tlm_events (u, &ev, id, 1, &at[0], val, 1);
      DP_CHECK (!dp_tlm_event_due (u, &ev, 999));
      DP_CHECK (dp_tlm_event_due (u, &ev, 1000));
      if (ask)
        dp_tlm_event_ask (u, &ev);
      DP_CHECK (dp_tlm_event_due (u, &ev, 300) == ask);
      dp_tlm_events (u, &ev, id, 2, &at[1], val, 1);
      dp_tlm_events (u, &ev, id, 2, &at[2], val, 1);
      DP_CHECK (dp_tlm_read (u, 0, r, 16) == 1 + (size_t)ask);
      if (ask)
        DP_CHECK (r[1].probe == (uint32_t)id[1] && r[1].n == 0
                  && r[1].value == 2.0f);
      dp_tlm_event_ask (NULL, &ev);
      /* Thinned by decim, or on last: every event is due. */
      DP_CHECK (dp_tlm_set_decim (u, "p.b", 7) == DP_OK);
      dp_tlm_events (u, &ev, id, 2, &at[2], val, 1);
      DP_CHECK (dp_tlm_event_due (u, &ev, 601));
      DP_CHECK (dp_tlm_set_cadence (u, "p.b", 1000, "last") == DP_OK);
      dp_tlm_events (u, &ev, id, 2, &at[2], val, 1);
      DP_CHECK (dp_tlm_event_due (u, &ev, 601));
      dp_tlm_destroy (u);
    }
  return 0;
}

/* A flag changes while the ring is full and nobody reads. The drop is counted,
   and once there is room the reader learns what the flag is: at the next
   event, though nothing is due there, or at a flush, though no event came.
   Otherwise it believes the old value until the flag moves again. By a row of
   an event, whose other probe is on next, and by emit(). Sabotages, each ->
   red: the value noted as written; the next event not asked for; a flush that
   knows only of a later sample. */
static int
full_ring (void)
{
  for (int how = 0; how < 4; how++)
    {
      const int      by_emit = how & 1, by_flush = how & 2;
      dp_tlm_rec_t   r[16];
      dp_tlm_event_t ev = { 0 };
      dp_tlm_t      *t  = dp_tlm_create (8);
      DP_REQUIRE (t != NULL);
      const int     en    = dp_tlm_event_attach (&ev, t, DP_TLM_OWN, "p", "u");
      const int32_t id[2] = { dp_tlm_probe_on (t, "p.v", 1, en),
                              dp_tlm_probe_state (t, "p.f", en) };
      const int     fill  = dp_tlm_probe (t, "fill", 1);
      DP_REQUIRE (en > 0 && dp_tlm_capacity (t) == 8);
      DP_REQUIRE (dp_tlm_set_cadence (t, "p", 1000000, "next") == DP_OK);
      size_t n = 0;
      for (int k = 0; k < 4; k++)
        {
          /* 1, then 0 into a full ring and, still full, once more; then read.
           */
          const double row[2] = { 7.0, k == 0 };
          const size_t at     = 0;
          if (k == 1)
            for (int i = 0; i < 8; i++)
              dp_tlm_emit (t, fill, i);
          if (k == 3)
            {
              n = dp_tlm_read (t, 0, r, 16);
              /* Two fills and the change, which is one however often it is
                 tried. */
              DP_CHECK (n == 8 && dp_tlm_dropped (t) == 3);
              for (size_t i = 0; i < n; i++)
                DP_CHECK (r[i].probe != (uint32_t)id[1] || r[i].value == 1.0f);
              if (by_flush)
                break;
            }
          dp_tlm_set_now (t, 10 * (uint64_t)k);
          dp_tlm_event_take (t, &ev, 1);
          if (k && !by_emit)
            DP_CHECK (dp_tlm_event_due (t, &ev, 10 * (uint64_t)k) == (k > 1));
          dp_tlm_events (t, &ev, id, by_emit ? 1 : 2, &at, row, 1);
          if (by_emit)
            dp_tlm_emit (t, id[1], row[1]);
        }
      if (by_flush)
        dp_tlm_flush (t);
      n = dp_tlm_read (t, 0, r, 16);
      DP_CHECK (n == 1 && r[0].probe == (uint32_t)id[1] && r[0].value == 0.0f
                && r[0].n == (by_flush ? 20 : 30));
      /* Told once: nothing is owed any more. */
      dp_tlm_flush (t);
      DP_CHECK (dp_tlm_read (t, 0, r, 16) == 0);
      dp_tlm_destroy (t);
    }
  return 0;
}

int
main (void)
{
  DP_REQUIRE (test_a_lane_is_the_ring () == 0);

  /* ── create/destroy: invalid sizes rejected, NULL-safe destroy ───── */
  {
    DP_CHECK (dp_tlm_create (0) == NULL);
    {
      /* Any size from 1 up, and it holds exactly that many: the ring rounds
         its mapping, not its capacity. */
      dp_tlm_t *odd = dp_tlm_create (3);
      DP_CHECK (odd != NULL && dp_tlm_capacity (odd) == 3);
      dp_tlm_destroy (odd);
    }
    dp_tlm_destroy (NULL); /* must not crash */

    dp_tlm_t *t = dp_tlm_create (256);
    DP_CHECK (t != NULL);
    /* Sub-page requests round up (buffer.h semantics); capacity is
     * authoritative and stays a power of two. */
    DP_CHECK (dp_tlm_capacity (t) >= 256);
    DP_CHECK ((dp_tlm_capacity (t) & (dp_tlm_capacity (t) - 1)) == 0);
    dp_tlm_destroy (t);
  }

  /* ── registry: register, idempotent re-register, lookup, names ───── */
  {
    dp_tlm_t *t = dp_tlm_create (256);
    int       a = dp_tlm_probe (t, "agc.gain_db", 1);
    int       b = dp_tlm_probe (t, "sync.e", 4);
    DP_CHECK (a == 0 && b == 1);
    DP_CHECK (dp_tlm_probe_count (t) == 2);

    /* Same name: same id, decim updated, no new entry. */
    int a2 = dp_tlm_probe (t, "agc.gain_db", 8);
    DP_CHECK (a2 == a);
    DP_CHECK (dp_tlm_probe_count (t) == 2);
    DP_CHECK (t->probes[a].decim == 8);

    DP_CHECK (dp_tlm_probe_id (t, "sync.e") == b);
    DP_CHECK (dp_tlm_probe_id (t, "nope") == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_probe_name (t, b) != NULL);
    DP_CHECK (dp_tlm_probe_name (t, 99) == NULL);

    /* Invalid registrations. */
    DP_CHECK (dp_tlm_probe (t, NULL, 1) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_probe (t, "x", 0) == DP_ERR_INVALID);
    char long_name[DP_TLM_NAME_MAX + 8];
    for (int i = 0; i < DP_TLM_NAME_MAX + 4; i++)
      long_name[i] = 'a';
    long_name[DP_TLM_NAME_MAX + 4] = '\0';
    DP_CHECK (dp_tlm_probe (t, long_name, 1) == DP_ERR_INVALID);
    dp_tlm_destroy (t);
  }

  /* ── registry: table-full rejected ───────────────────────────────── */
  {
    dp_tlm_t *t = dp_tlm_create (256);
    char      name[DP_TLM_NAME_MAX];
    for (int i = 0; i < DP_TLM_MAX_PROBES; i++)
      {
        (void)snprintf (name, sizeof (name), "p%d", i);
        DP_CHECK (dp_tlm_probe (t, name, 1) == i);
      }
    DP_CHECK (dp_tlm_probe (t, "one_too_many", 1) == DP_ERR_INVALID);
    dp_tlm_destroy (t);
  }

  /* ── detached emit is a no-op (the disabled path) ────────────────── */
  {
    dp_tlm_emit (NULL, 0, 1.0); /* must not crash */
    dp_tlm_set_now (NULL, 42);  /* NULL-safe */
    DP_TLM (NULL, 0, 2.0);      /* macro form */
  }

  /* ── an id outside probes[] is ignored, not indexed ──────────────── */
  {
    /* probes[] is a fixed DP_TLM_MAX_PROBES array, so a negative or
       past-the-end id used to index out of bounds and write through the
       result.  Reachable from any binding that passes the caller's id
       straight through: Telemetry.emit(1000000, 1.0) segfaulted the
       interpreter.  Each of these must be a silent no-op.

       The bound is the ARRAY's, not the registry's: an in-range but
       unregistered id still emits (decim 0 never suppresses), because
       checking n_probes here costs ~16% of the decimated path and the hot
       loop's caller holds an id dp_tlm_probe() gave it.  Rejecting THAT is
       the binding's job, where the id is untrusted. */
    dp_tlm_t *t  = dp_tlm_create (256);
    int       id = dp_tlm_probe (t, "x", 1);

    dp_tlm_emit (t, -1, 2.0);                /* negative */
    dp_tlm_emit (t, -1000000, 3.0);          /* very negative */
    dp_tlm_emit (t, DP_TLM_MAX_PROBES, 4.0); /* one past the array */
    dp_tlm_emit (t, 1000000, 5.0);           /* far past it */

    dp_tlm_rec_t recs[8];
    DP_CHECK (dp_tlm_read (t, 8, recs, 8) == 0);
    DP_CHECK (dp_tlm_stats (t).emitted == 0);

    /* The registered id still works, so the guard is not simply off. */
    dp_tlm_emit (t, id, 6.0);
    DP_CHECK (dp_tlm_read (t, 8, recs, 8) == 1);
    DP_CHECK (recs[0].value == 6.0f);
    dp_tlm_destroy (t);
  }

  /* ── emit + read round-trip, now stamping, value narrowing ───────── */
  {
    dp_tlm_t *t  = dp_tlm_create (256);
    int       id = dp_tlm_probe (t, "x", 1);

    dp_tlm_set_now (t, 1000);
    dp_tlm_emit (t, id, 1.5);
    dp_tlm_set_now (t, 2000);
    dp_tlm_emit (t, id, -3.25);

    dp_tlm_rec_t recs[8];
    DP_CHECK (dp_tlm_read (t, 8, recs, 8) == 2);
    DP_CHECK (recs[0].n == 1000 && recs[0].value == 1.5f);
    DP_CHECK (recs[1].n == 2000 && recs[1].value == -3.25f);
    DP_CHECK (recs[0].probe == (uint16_t)id && recs[0].flags == 0);
    DP_CHECK (dp_tlm_emitted (t, id) == 2);

    /* Drained: next read is empty, non-blocking. */
    DP_CHECK (dp_tlm_read (t, 8, recs, 8) == 0);
    dp_tlm_destroy (t);
  }

  /* ── decimation: first event emits, then every decim-th ──────────── */
  {
    dp_tlm_t *t  = dp_tlm_create (256);
    int       id = dp_tlm_probe (t, "x", 3);
    for (int i = 0; i < 10; i++) /* events 0..9 */
      dp_tlm_emit (t, id, (double)i);

    dp_tlm_rec_t recs[8];
    size_t       n = dp_tlm_read (t, 8, recs, 8);
    DP_CHECK (n == 4); /* events 0, 3, 6, 9 */
    DP_CHECK (recs[0].value == 0.0f && recs[1].value == 3.0f
              && recs[2].value == 6.0f && recs[3].value == 9.0f);
    dp_tlm_destroy (t);
  }

  /* ── partial read + wraparound ordering ──────────────────────────── */
  {
    dp_tlm_t *t   = dp_tlm_create (256);
    size_t    cap = dp_tlm_capacity (t);
    int       id  = dp_tlm_probe (t, "x", 1);

    /* Walk head/tail around the ring in chunks so writes straddle the
     * wrap point; every record must come back in order. */
    dp_tlm_rec_t recs[64];
    uint64_t     next_expected = 0;
    uint64_t     produced      = 0;
    while (produced < (uint64_t)cap * 2 + 17)
      {
        for (int i = 0; i < 48; i++)
          {
            dp_tlm_set_now (t, produced);
            dp_tlm_emit (t, id, (double)(produced & 0xffff));
            produced++;
          }
        size_t n;
        while ((n = dp_tlm_read (t, 31, recs, 31)) > 0) /* odd partial size */
          for (size_t i = 0; i < n; i++)
            {
              DP_CHECK (recs[i].n == next_expected);
              next_expected++;
            }
      }
    DP_CHECK (next_expected == produced);
    DP_CHECK (dp_tlm_dropped (t) == 0);
    dp_tlm_destroy (t);
  }

  /* ── overrun: drops counted, emitted reconciles ──────────────────── */
  {
    dp_tlm_t *t   = dp_tlm_create (256);
    size_t    cap = dp_tlm_capacity (t);
    int       id  = dp_tlm_probe (t, "x", 1);

    size_t total = cap + 100; /* 100 more events than the ring holds */
    for (size_t i = 0; i < total; i++)
      dp_tlm_emit (t, id, (double)i);

    DP_CHECK (dp_tlm_dropped (t) == 100);
    DP_CHECK (dp_tlm_emitted (t, id) == (uint64_t)cap);

    /* The ring holds the FIRST cap records (lossy producer drops new
     * data on overrun, never overwrites old). */
    dp_tlm_rec_t recs[64];
    uint64_t     seen = 0;
    size_t       n;
    while ((n = dp_tlm_read (t, 64, recs, 64)) > 0)
      {
        for (size_t i = 0; i < n; i++)
          DP_CHECK (recs[i].value == (float)seen + (float)i);
        seen += n;
      }
    DP_CHECK (seen == (uint64_t)cap);
    dp_tlm_destroy (t);
  }

  /* ── SPSC smoke: producer thread vs consumer thread ──────────────── */
  {
    dp_tlm_t      *t  = dp_tlm_create (1 << 12);
    int            id = dp_tlm_probe (t, "x", 1);
    producer_arg_t pa = { t, id, 100000 };
    dp_thread_t    th;
    dp_thread_create (&th, producer_main, &pa);

    /* Drain concurrently while the producer runs (this is the actual
     * cross-thread hand-off under test), then join and drain the tail.
     * Every record must arrive in strictly increasing `n` order per the
     * ring's release/acquire contract; drops are allowed and accounted. */
    dp_tlm_rec_t recs[256];
    uint64_t     got     = 0;
    uint64_t     last_n  = 0;
    int          ordered = 1;
#define DRAIN()                                                               \
  do                                                                          \
    {                                                                         \
      size_t _n;                                                              \
      while ((_n = dp_tlm_read (t, 256, recs, 256)) > 0)                      \
        for (size_t _i = 0; _i < _n; _i++)                                    \
          {                                                                   \
            if (got && recs[_i].n <= last_n)                                  \
              ordered = 0;                                                    \
            last_n = recs[_i].n;                                              \
            got++;                                                            \
          }                                                                   \
    }                                                                         \
  while (0)
    for (int spin = 0; spin < 1000000 && got < (uint64_t)pa.n_events; spin++)
      DRAIN ();
    dp_thread_join (th);
    DRAIN (); /* tail: everything still in the ring after the join */
#undef DRAIN
    DP_CHECK (ordered);
    DP_CHECK (got + dp_tlm_dropped (t) == (uint64_t)pa.n_events);
    dp_tlm_destroy (t);
  }

  /* ── DP_DEFINE_POD_STATE_TLM: blob deterministic, attachment live ── */
  {
    dp_tlm_t    *t = dp_tlm_create (256);
    mock_state_t a = { 0.5, 7, { t, 3, 0 } };

    /* Blob must not depend on the attachment: attached vs detached
     * instances with identical running state serialize identically. */
    mock_state_t detached = a;
    detached.tlm.ctx      = NULL;
    detached.tlm.id_x     = 0;
    uint8_t blob_a[sizeof (dp_state_hdr_t) + sizeof (mock_state_t)];
    uint8_t blob_b[sizeof (blob_a)];
    DP_CHECK (mock_state_bytes (&a) == sizeof (blob_a));
    mock_get_state (&a, blob_a);
    mock_get_state (&detached, blob_b);
    DP_CHECK (memcmp (blob_a, blob_b, sizeof (blob_a)) == 0);

    /* Restore into an attached instance: running state comes from the
     * blob, the receiver's live attachment survives. */
    dp_tlm_t    *t2 = dp_tlm_create (256);
    mock_state_t b  = { 9.9, 1, { t2, 5, 0 } };
    DP_CHECK (mock_set_state (&b, blob_a) == DP_OK);
    DP_CHECK (b.phase == 0.5 && b.count == 7);
    DP_CHECK (b.tlm.ctx == t2 && b.tlm.id_x == 5);

    /* Envelope reject still applies. */
    blob_a[0] ^= 0xff;
    DP_CHECK (mock_set_state (&b, blob_a) == DP_ERR_INVALID);
    dp_tlm_destroy (t2);
    dp_tlm_destroy (t);
  }

  /* ── block_bound: the number the whole lossless story rests on ────────── */
  {
    dp_tlm_t *t = dp_tlm_create (1 << 12);

    /* No probes registered means no bound to state -- not "zero records". */
    DP_CHECK (dp_tlm_block_bound (t, 256) == 0);

    DP_CHECK (dp_tlm_probe (t, "a", 1) == 0);
    DP_CHECK (dp_tlm_block_bound (t, 256) == 256);
    DP_CHECK (dp_tlm_probe (t, "b", 1) == 1);
    DP_CHECK (dp_tlm_block_bound (t, 256) == 512);

    /* Decimation must NOT shrink the bound. Probes registered together share
       a phase, so a decim-D probe still emits its whole burst on the same
       event -- decim thins the SERIES, never the worst-case block. Dividing
       here is the tempting bug that would silently under-size the ring. */
    DP_CHECK (dp_tlm_probe (t, "b", 8) == 1);
    DP_CHECK (dp_tlm_block_bound (t, 256) == 512);

    /* Degenerate inputs say "no bound" rather than a plausible-looking 0. */
    DP_CHECK (dp_tlm_block_bound (t, 0) == 0);
    DP_CHECK (dp_tlm_block_bound (NULL, 256) == 0);

    /* Saturate rather than wrap: a wrapped product would size the ring SMALL,
       the one failure this function exists to make impossible. */
    DP_CHECK (dp_tlm_block_bound (t, (size_t)-1) == (size_t)-1);

    /* What an object holds counts with the block; the most stated wins. */
    dp_tlm_hold (t, 1000);
    dp_tlm_hold (t, 10);
    dp_tlm_hold (NULL, 5000);
    DP_CHECK (dp_tlm_block_bound (t, 1) == 2 * 1001);
    DP_CHECK (dp_tlm_block_bound (t, 0) == 0);
    DP_CHECK (dp_tlm_block_bound (t, (size_t)-1) == (size_t)-1);

    /* Ids are slots, and probe_id_at is the accessor that says so. */
    DP_CHECK (dp_tlm_probe_id_at (t, 0) == 0);
    DP_CHECK (dp_tlm_probe_id_at (t, 1) == 1);
    DP_CHECK (dp_tlm_probe_id_at (t, 2) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_probe_id_at (NULL, 0) == DP_ERR_INVALID);

    dp_tlm_destroy (t);
  }

  /* ── avail / resize: the consumer's snapshot and the boundary's grow ──── */
  {
    dp_tlm_t *t  = dp_tlm_create (1 << 12);
    int       id = dp_tlm_probe (t, "x", 1);
    DP_CHECK (dp_tlm_avail (t) == 0);
    DP_CHECK (dp_tlm_avail (NULL) == 0);
    for (int i = 0; i < 5; i++)
      dp_tlm_emit (t, id, (double)i);
    DP_CHECK (dp_tlm_avail (t) == 5);

    /* avail() must not consume: reading it twice reads the same 5. */
    DP_CHECK (dp_tlm_avail (t) == 5);
    dp_tlm_rec_t got[8];
    DP_CHECK (dp_tlm_read (t, 8, got, 8) == 5);
    DP_CHECK (dp_tlm_avail (t) == 0);

    /* Already big enough -> no-op, and cheap enough to call every boundary. */
    size_t cap0 = dp_tlm_capacity (t);
    DP_CHECK (dp_tlm_resize (t, cap0 / 2) == DP_OK);
    DP_CHECK (dp_tlm_capacity (t) == cap0);

    /* Growth gives exactly what was asked -- the ring takes any size. */
    DP_CHECK (dp_tlm_resize (t, cap0 + 1) == DP_OK);
    DP_CHECK (dp_tlm_capacity (t) == cap0 + 1);
    /* ...so asking again is the no-op the boundary re-check relies on: an
       odd size does not keep re-allocating because it "is not big enough". */
    DP_CHECK (dp_tlm_resize (t, cap0 + 1) == DP_OK);
    DP_CHECK (dp_tlm_capacity (t) == cap0 + 1);

    DP_CHECK (dp_tlm_resize (NULL, 16) == DP_ERR_INVALID);

    /* The fresh ring is usable, and the probe registry survived the swap. */
    dp_tlm_emit (t, id, 42.0);
    DP_CHECK (dp_tlm_read (t, 8, got, 8) == 1 && got[0].value == 42.0f);
    dp_tlm_destroy (t);
  }

  /* ── stats: one snapshot, taken together ──────────────────────────────── */
  {
    dp_tlm_t *t = dp_tlm_create (1 << 12);
    int       a = dp_tlm_probe (t, "a", 1);
    int       b = dp_tlm_probe (t, "b", 1);
    for (int i = 0; i < 3; i++)
      dp_tlm_emit (t, a, 1.0);
    dp_tlm_emit (t, b, 2.0);

    dp_tlm_stats_t s = dp_tlm_stats (t);
    DP_CHECK (s.probes == 2);
    DP_CHECK (s.capacity == dp_tlm_capacity (t));
    DP_CHECK (s.dropped == 0);
    /* emitted is the SUM across probes, not any single probe's count -- 4,
       not 3 and not 1. */
    DP_CHECK (s.emitted == 4);

    dp_tlm_stats_t z = dp_tlm_stats (NULL);
    DP_CHECK (z.probes == 0 && z.capacity == 0 && z.emitted == 0
              && z.dropped == 0);
    dp_tlm_destroy (t);
  }

  /* ── set_decim: retune, never register. A typo here used to create a probe
     nothing emits to and report success (it was Python composing probe() over
     a lookup); the C form refuses instead. ─────────────────────────────────*/
  {
    dp_tlm_t *t = dp_tlm_create (1 << 12);
    DP_CHECK (dp_tlm_probe (t, "sd", 4) == 0);
    DP_CHECK (dp_tlm_set_decim (t, "sd", 2) == DP_OK);

    /* It really retuned, and re-primed the phase so the next event emits. */
    dp_tlm_rec_t buf[8];
    for (int i = 0; i < 4; i++)
      dp_tlm_emit (t, 0, (double)i);
    DP_CHECK (dp_tlm_read (t, 8, buf, 8) == 2); /* decim 2 over 4 events */

    /* An unknown name is an ERROR, not a silent registration. */
    DP_CHECK (dp_tlm_set_decim (t, "typo", 2) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_probe_count (t) == 1);
    DP_CHECK (dp_tlm_set_decim (t, "sd", 0) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_set_decim (NULL, "sd", 2) == DP_ERR_INVALID);
    dp_tlm_destroy (t);
  }

  /* ── read(): the buffer is the limit, and reading is destructive ─────── */
  {
    dp_tlm_t    *t  = dp_tlm_create (1 << 12);
    int          id = dp_tlm_probe (t, "rw", 1);
    dp_tlm_rec_t buf[64];
    for (int i = 0; i < 10; i++)
      dp_tlm_emit (t, id, (double)i);

    DP_CHECK (dp_tlm_read_max_out (t) == 10);
    DP_CHECK (dp_tlm_read_max_out (NULL) == 0);

    /* A short buffer takes what fits and leaves the rest -- it does not
       truncate the ring. */
    DP_CHECK (dp_tlm_read (t, 4, buf, 4) == 4);
    DP_CHECK (buf[0].value == 0.0f && buf[3].value == 3.0f);
    DP_CHECK (dp_tlm_avail (t) == 6);

    /* An ample buffer takes the remainder, and no more than exists. */
    DP_CHECK (dp_tlm_read (t, 64, buf, 64) == 6);
    DP_CHECK (buf[0].value == 4.0f && buf[5].value == 9.0f);
    DP_CHECK (dp_tlm_avail (t) == 0);
    DP_CHECK (dp_tlm_read (t, 64, buf, 64) == 0);
    dp_tlm_destroy (t);
  }

  /* ── read() NULL-safety: the one accessor that used to dereference ────── */
  {
    dp_tlm_rec_t out[4];
    DP_CHECK (dp_tlm_read (NULL, 4, out, 4) == 0);
    dp_tlm_t *t = dp_tlm_create (1 << 12);
    DP_CHECK (dp_tlm_read (t, 4, NULL, 4) == 0);
    dp_tlm_destroy (t);
  }

  /* ── demux: counts size what the fill writes ──────────────────────────── */
  {
    /* Interleaved on purpose: a per-probe filter and a one-pass demux agree
     * on contiguous input, so only interleaving can tell them apart. */
    dp_tlm_rec_t recs[6]
        = { { 10, 1.0f, 0, 0 }, { 11, 2.0f, 1, 0 }, { 12, 3.0f, 0, 0 },
            { 13, 4.0f, 2, 0 }, { 14, 5.0f, 1, 0 }, { 15, 6.0f, 0, 0 } };
    size_t counts[3];

    dp_tlm_demux_counts (recs, 6, counts, 3);
    DP_CHECK (counts[0] == 3 && counts[1] == 2 && counts[2] == 1);

    float     v0[3], v1[2], v2[1];
    uint64_t  n0[3], n1[2], n2[1];
    float    *values[3] = { v0, v1, v2 };
    uint64_t *index[3]  = { n0, n1, n2 };
    size_t    caps[3]   = { 3, 2, 1 };

    dp_tlm_demux (recs, 6, values, index, caps, 3);
    /* FIFO order preserved within each probe, values paired to their n. */
    DP_CHECK (v0[0] == 1.0f && v0[1] == 3.0f && v0[2] == 6.0f);
    DP_CHECK (n0[0] == 10 && n0[1] == 12 && n0[2] == 15);
    DP_CHECK (v1[0] == 2.0f && v1[1] == 5.0f);
    DP_CHECK (n1[0] == 11 && n1[1] == 14);
    DP_CHECK (v2[0] == 4.0f && n2[0] == 13);

    /* index = NULL is values-only, not a crash. */
    float  v0b[3], v1b[2], v2b[1];
    float *vonly[3] = { v0b, v1b, v2b };
    dp_tlm_demux (recs, 6, vonly, NULL, caps, 3);
    DP_CHECK (v0b[0] == 1.0f && v0b[2] == 6.0f);

    /* A stale (too-small) count truncates rather than overrunning: cap
     * probe 0 at one record and the second and third must not be written. */
    float  guard[3]    = { -1.0f, -1.0f, -1.0f };
    float *one[3]      = { guard, NULL, NULL };
    size_t smallcap[3] = { 1, 0, 0 };
    dp_tlm_demux (recs, 6, one, NULL, smallcap, 3);
    DP_CHECK (guard[0] == 1.0f && guard[1] == -1.0f && guard[2] == -1.0f);

    /* Ids past the caller's table belong to another context: skipped, and
     * they must not shift anyone else's placement. */
    dp_tlm_rec_t alien[3]
        = { { 20, 7.0f, 0, 0 }, { 21, 8.0f, 9, 0 }, { 22, 9.0f, 0, 0 } };
    size_t c1[1];
    dp_tlm_demux_counts (alien, 3, c1, 1);
    DP_CHECK (c1[0] == 2);
    float  va[2]     = { -1.0f, -1.0f };
    float *valien[1] = { va };
    size_t capa[1]   = { 2 };
    dp_tlm_demux (alien, 3, valien, NULL, capa, 1);
    DP_CHECK (va[0] == 7.0f && va[1] == 9.0f);

    /* NULL-safety on both halves. */
    dp_tlm_demux_counts (NULL, 4, counts, 3);
    DP_CHECK (counts[0] == 0 && counts[1] == 0 && counts[2] == 0);
    dp_tlm_demux_counts (recs, 6, NULL, 3);
    dp_tlm_demux (NULL, 6, values, index, caps, 3);
    dp_tlm_demux (recs, 6, values, index, NULL, 3);
  }

  /* ── an object's event: its own, or on its composer's enable ─────────── */
  {
    dp_tlm_t      *t  = dp_tlm_create (64);
    dp_tlm_event_t ev = { 0, 0 };
    dp_tlm_rec_t   r[4];
    const int      en = dp_tlm_event_attach (&ev, t, DP_TLM_OWN, "a", "up");
    const int      p  = dp_tlm_probe_on (t, "a.v", 1, en);
    DP_CHECK (en > 0 && ev.enable == en && ev.own && p >= 0);
    DP_CHECK (strcmp (t->enables[en].name, "a.up") == 0);
    const int32_t id  = p;
    const double  one = 1.0;
#define EVENT(ev_, taken, at)                                                 \
  (dp_tlm_event_take (t, (ev_), (taken)),                                     \
   dp_tlm_events (t, (ev_), &id, 1, &(size_t){ (at) }, &one, 1))

    /* No index given: the samples it has taken. One given numbers the next
       block, and the one after that goes on from it. */
    EVENT (&ev, 100, 39);
    dp_tlm_set_now (t, 5000);
    EVENT (&ev, 100, 39);
    EVENT (&ev, 100, 39);
    DP_CHECK (dp_tlm_read (t, 0, r, 4) == 3);
    DP_CHECK (r[0].n == 39 && r[1].n == 5039 && r[2].n == 5139);

    /* Samples lost, and then a recording entered earlier on; two indices with
       no sample between them, of which the later one holds. 2^60 + 1 is a
       number no double can hold. */
    const uint64_t late = ((uint64_t)1 << 60) + 1;
    dp_tlm_set_now (t, late);
    EVENT (&ev, 64, 0);
    dp_tlm_set_now (t, 77);
    dp_tlm_set_now (t, 30);
    EVENT (&ev, 0, 0); /* a block may take nothing yet */
    EVENT (&ev, 8, 7);
    DP_CHECK (dp_tlm_read (t, 0, r, 4) == 3);
    DP_CHECK (r[0].n == late && r[1].n == 30 && r[2].n == 37);

    /* Started over: number 0, sample 0, and the index given for a block
       already taken is not used again. */
    dp_tlm_event_restart (t, &ev);
    DP_CHECK (t->enables[en].events == 0);
    EVENT (&ev, 10, 4);
    DP_CHECK (dp_tlm_read (t, 0, r, 4) == 1 && r[0].n == 4);
    DP_CHECK (t->enables[en].number == 0 && t->enables[en].events == 1);
    dp_tlm_event_restart (NULL, &ev); /* nobody watches */
    dp_tlm_event_take (NULL, &ev, 1);
    dp_tlm_events (NULL, &ev, &id, 1, &(size_t){ 0 }, &one, 1);

    /* A part's calls do nothing: it reports at the sample its owner latched,
       and its reset leaves the owner's events and count alone. */
    dp_tlm_event_t part = { 0, 0 };
    DP_CHECK (dp_tlm_event_attach (&part, t, en, "a.b", "up") == en);
    DP_CHECK (part.enable == en && !part.own);
    dp_tlm_event_take (t, &ev, 100);
    dp_tlm_latch (t, en, t->enables[en].first + 50);
    EVENT (&part, 1000, 7);
    dp_tlm_event_restart (t, &part);
    DP_CHECK (t->enables[en].events == 2);
    EVENT (&ev, 1, 0);
    DP_CHECK (dp_tlm_read (t, 0, r, 4) == 2 && r[0].n == 60 && r[1].n == 110);

    /* And keeps the events its owner's numbers say: every row of number 4,
       none of number 3. */
    const int32_t half = dp_tlm_probe_on (t, "a.half", 2, en);
    DP_CHECK (t->enables[en].number == 2);
    for (uint64_t at = 200; at < 202; at++)
      {
        dp_tlm_latch (t, en, at);
        dp_tlm_events (t, &part, &half, 1, (size_t[]){ 5, 6 },
                       (double[]){ 1.0, 2.0 }, 2);
      }
    DP_CHECK (dp_tlm_read (t, 0, r, 4) == 2 && r[0].n == 201 && r[1].n == 201);
    DP_CHECK (r[1].value == 2.0f && dp_tlm_emitted (t, half) == 2);

    /* Refused, and what was there stays. */
    const dp_tlm_event_t was = ev;
    DP_CHECK (dp_tlm_event_attach (&ev, t, 99, "a", "up") == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_event_attach (&ev, t, -2, "a", "up") == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_event_attach (&ev, NULL, 0, "a", "up") == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_event_attach (&ev, t, DP_TLM_OWN,
                                   "a.prefix.too.long.for.a.name.xx", "up")
              == DP_ERR_INVALID);
    DP_CHECK (ev.own == was.own && ev.enable == was.enable);

    /* Attached again, both its samples and its events start at 0. */
    DP_CHECK (t->enables[en].events != 0);
    DP_CHECK (dp_tlm_event_attach (&ev, t, DP_TLM_OWN, "a", "up") == en);
    DP_CHECK (t->enables[en].events == 0);
    EVENT (&ev, 1, 0);
    DP_CHECK (dp_tlm_read (t, 0, r, 4) == 1 && r[0].n == 0);
#undef EVENT
    dp_tlm_destroy (t);
  }

  /* ── a block of events: what an emit for each value gives ───────────── */
  {
    enum
    {
      ON  = 7,
      NEV = 200 /* over three stretches */
    };
    static const char *const name[ON]
        = { "r.a", "r.b", "r.cad", "r.d3", "r.all", "r.d70", "r.own" };
    static const uint32_t decim[ON] = { 1, 1, 1, 3, 1, 70, 4 };
    static dp_tlm_rec_t   got[3][ON * NEV * 2];
    size_t                n[3];
    uint64_t              made[3][ON];
    static double         v[NEV][ON + 1];
    static size_t         at[NEV];
    for (size_t i = 0; i < NEV; i++)
      {
        at[i] = 7 * i + (i > 90 ? 500 : 0) - (i % 5 == 1 ? 7 : 0);
        for (int c = 0; c <= ON; c++)
          v[i][c] = (double)((i * 37 + (size_t)c * 11) % 101) / 3.0 - 17.0;
      }
    v[20][4] = NAN;
    for (int way = 0; way < 3; way++) /* by emits, in one call, cut up */
      {
        dp_tlm_t      *t = dp_tlm_create (1 << 13);
        dp_tlm_event_t ev;
        const int      e = dp_tlm_event_attach (&ev, t, DP_TLM_OWN, "r", "up");
        int32_t        id[ON + 1];
        for (int c = 0; c < ON; c++)
          id[c] = dp_tlm_probe_on (t, name[c], decim[c], e);
        id[ON] = -1; /* a probe the object does not have */
        DP_REQUIRE (dp_tlm_set_cadence (t, "r.cad", 100, NULL) == DP_OK);
        DP_REQUIRE (dp_tlm_set_cadence (t, "r.all", 50, "last,min,max,mean")
                    == DP_OK);
        dp_tlm_set_now (t, 1000);
        dp_tlm_event_take (t, &ev, 5000);
        for (size_t i = 0; way == 0 && i < NEV; i++)
          {
            dp_tlm_latch (t, e, t->enables[e].first + at[i]);
            for (int c = 0; c <= ON; c++)
              dp_tlm_emit (t, id[c], v[i][c]);
          }
        if (way == 1)
          dp_tlm_events (t, &ev, id, ON + 1, at, v[0], NEV);
        for (size_t i = 0, k = 0; way == 2 && i < NEV; i += k)
          {
            k = 1 + i % 23 < NEV - i ? 1 + i % 23 : NEV - i;
            dp_tlm_events (t, &ev, id, ON + 1, at + i, v[i], k);
          }
        DP_CHECK (t->enables[e].events == NEV);
        DP_CHECK (t->enables[e].number == NEV - 1);
        DP_CHECK (t->enables[e].n == 1000 + at[NEV - 1]);
        /* Probe by probe: a window's record may come before its event's. */
        static dp_tlm_rec_t all[ON * NEV * 2];
        const size_t        m = dp_tlm_read (t, 0, all, ON * NEV * 2);
        n[way]                = 0;
        for (size_t q = 0; q < dp_tlm_probe_count (t); q++)
          for (size_t i = 0; i < m; i++)
            if (all[i].probe == q)
              got[way][n[way]++] = all[i];
        DP_CHECK (n[way] == m && dp_tlm_dropped (t) == 0);
        for (int c = 0; c < ON; c++)
          made[way][c] = dp_tlm_emitted (t, id[c]);
        dp_tlm_destroy (t);
      }
    DP_CHECK (made[0][0] == NEV && made[0][3] == 67 && made[0][5] == 3);
    DP_CHECK (made[0][2] > 10 && made[0][4] > 20);
    for (int way = 1; way < 3; way++)
      {
        DP_CHECK (n[way] == n[0]);
        DP_CHECK (memcmp (got[way], got[0], n[0] * sizeof got[0][0]) == 0);
        DP_CHECK (memcmp (made[way], made[0], sizeof made[0]) == 0);
      }

    /* On the block's enable every report is on its index, and is thinned by
       its probe's own count. */
    dp_tlm_t      *t = dp_tlm_create (64);
    dp_tlm_event_t ev;
    dp_tlm_rec_t   r[64];
    DP_CHECK (dp_tlm_event_attach (&ev, t, 0, "b", "up") == 0);
    int32_t id[2] = { dp_tlm_probe (t, "b.x", 3), dp_tlm_probe (t, "b.y", 1) };
    dp_tlm_set_now (t, 4096);
    const double w[4][2] = { { 0, 10 }, { 1, 11 }, { 2, 12 }, { 3, 13 } };
    dp_tlm_events (t, &ev, id, 2, at, w[0], 4);
    dp_tlm_events (t, &ev, id, 2, at, w[0], 4);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 8 + 3);
    DP_CHECK (r[0].probe == id[0] && r[0].value == 0.0f && r[0].n == 4096);
    DP_CHECK (r[4].probe == id[0] && r[4].value == 3.0f);
    DP_CHECK (r[8].probe == id[0] && r[8].value == 2.0f);
    dp_tlm_events (NULL, &ev, id, 2, at, w[0], 4);
    dp_tlm_destroy (t);

    /* A ring with room for two and a half events takes two, whole; what it
       has no room for is counted, and is no probe's record. */
    t = dp_tlm_create (5);
    DP_REQUIRE (dp_tlm_event_attach (&ev, t, DP_TLM_OWN, "f", "up") > 0);
    id[0] = dp_tlm_probe_on (t, "f.x", 1, ev.enable);
    id[1] = dp_tlm_probe_on (t, "f.y", 1, ev.enable);
    dp_tlm_events (t, &ev, id, 2, at, w[0], 4);
    DP_CHECK (dp_tlm_dropped (t) == 4);
    DP_CHECK (dp_tlm_emitted (t, id[0]) == 2
              && dp_tlm_emitted (t, id[1]) == 2);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 4 && r[3].value == 11.0f);
    dp_tlm_destroy (t);

    /* A block of more samples than 32 bits count: the place is not cut. */
    if (sizeof (size_t) > 4)
      {
        const size_t places[2] = { 5, (size_t)0xffffffffu + 6u };
        t                      = dp_tlm_create (8);
        DP_REQUIRE (dp_tlm_event_attach (&ev, t, DP_TLM_OWN, "g", "up") > 0);
        id[0] = dp_tlm_probe_on (t, "g.x", 1, ev.enable);
        id[1] = -1;
        dp_tlm_event_take (t, &ev, places[1] + 1);
        dp_tlm_events (t, &ev, id, 2, places, w[0], 2);
        DP_CHECK (dp_tlm_read (t, 0, r, 64) == 2 && r[0].n == 5);
        DP_CHECK (r[1].n == (uint64_t)0x100000005);
        dp_tlm_destroy (t);
      }
  }

  /* ── an enable: probes on it share its place and its number ──────────── */
  {
    dp_tlm_t *t = dp_tlm_create (256);
    int       e = dp_tlm_enable (t, "rx.epoch");
    int       a = dp_tlm_probe_on (t, "rx.code.e", 1, e);
    int       b = dp_tlm_probe_on (t, "rx.car.freq", 1, e);
    int       k = dp_tlm_probe (t, "rx.agc", 1);
    DP_CHECK (e == 1 && a == 0 && b == 1 && k == 2);

    dp_tlm_rec_t r[8];
    dp_tlm_set_now (t, 4096);
    /* Never latched: at the block's index, as a probe of the block is. */
    dp_tlm_emit (t, a, 1.0);
    /* Then two events in one block, each at its own place, while the block's
     * probe stays at the block. */
    dp_tlm_latch (t, e, 5000);
    dp_tlm_emit (t, a, 2.0);
    dp_tlm_emit (t, b, 3.0);
    dp_tlm_latch (t, e, 7750);
    dp_tlm_emit (t, b, 4.0);
    dp_tlm_emit (t, k, 5.0);
    DP_CHECK (dp_tlm_read (t, 0, r, 8) == 5);
    DP_CHECK (r[0].n == 4096 && r[0].value == 1.0f);
    DP_CHECK (r[1].n == 5000 && r[2].n == 5000);
    DP_CHECK (r[3].n == 7750 && r[4].n == 4096);
    for (int i = 0; i < 5; i++)
      DP_CHECK (r[i].flags == 0);

    /* Detached, and enables that are not one's to latch: no-ops. */
    dp_tlm_latch (NULL, e, 1);
    dp_tlm_latch (t, 0, 1);
    dp_tlm_latch (t, -1, 1);
    dp_tlm_latch (t, DP_TLM_MAX_ENABLES, 1);
    dp_tlm_emit (t, k, 0.0);
    DP_CHECK (dp_tlm_read (t, 0, r, 8) == 1 && r[0].n == 4096);
    dp_tlm_destroy (t);
  }

  /* ── thinned by the event's number, so a silence shifts nothing ──────── */
  {
    dp_tlm_t *t = dp_tlm_create (256);
    int       e = dp_tlm_enable (t, "rx.epoch");
    int       a = dp_tlm_probe_on (t, "a", 8, e);
    int       b = dp_tlm_probe_on (t, "b", 8, e);
    int       c = dp_tlm_probe (t, "c", 8); /* its own reports */
    for (uint64_t i = 0; i < 64; i++)
      {
        dp_tlm_latch (t, e, i);
        dp_tlm_emit (t, a, 0.0);
        if (i < 16 || i >= 29) /* silent for 13 events, 16 to 28 */
          {
            dp_tlm_emit (t, b, 0.0);
            dp_tlm_emit (t, c, (double)i);
          }
      }
    dp_tlm_rec_t r[64];
    size_t       n    = dp_tlm_read (t, 0, r, 64);
    uint64_t     at_a = 0, at_b = 0;
    int          c_off = 0;
    for (size_t i = 0; i < n; i++)
      {
        at_a |= r[i].probe == a ? (uint64_t)1 << r[i].n : 0;
        at_b |= r[i].probe == b ? (uint64_t)1 << r[i].n : 0;
        c_off += r[i].probe == c && ((int)r[i].value & 7) != 0;
      }
    DP_CHECK (at_a == 0x0101010101010101u);
    /* All of a's events but the two it was silent at, 16 and 24. */
    DP_CHECK (at_b == 0x0101010100000101u);
    /* The control: a counter in the probe leaves the multiples of 8. */
    DP_CHECK (c_off > 0);
    dp_tlm_destroy (t);
  }

  /* ── registered again in mid-run: the id and the events stay ─────────── */
  {
    dp_tlm_t    *t = dp_tlm_create (256);
    const int    e = dp_tlm_enable (t, "rx.symbol");
    const int    p = dp_tlm_probe_on (t, "rx.sym", 1, e);
    dp_tlm_rec_t r[8];
    for (uint64_t i = 0; i < 5; i++)
      {
        if (i == 3) /* events 3 and 4 follow: only 4 is kept */
          {
            DP_CHECK (dp_tlm_read (t, 0, r, 8) == 3);
            DP_CHECK (dp_tlm_enable (t, "rx.symbol") == e);
            DP_CHECK (dp_tlm_probe_on (t, "rx.sym", 2, e) == p);
          }
        dp_tlm_latch (t, e, 100 + i);
        dp_tlm_emit (t, p, 0.0);
      }
    DP_CHECK (dp_tlm_read (t, 0, r, 8) == 1 && r[0].n == 104);
    dp_tlm_destroy (t);
  }

  /* ── what setting an enable up refuses ───────────────────────────────── */
  {
    dp_tlm_t *t = dp_tlm_create (256);
    int       e = dp_tlm_enable (t, "rx.epoch");
    DP_CHECK (dp_tlm_enable (t, "tx.epoch") == e + 1);
    DP_CHECK (dp_tlm_enable (t, "rx.dwell") == e + 2);
    DP_CHECK (dp_tlm_enable (NULL, "rx.epoch") == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_enable (t, NULL) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_enable (t, "block") == DP_ERR_INVALID); /* id 0's */
    DP_CHECK (dp_tlm_enable (t, "a_name_of_thirty_two_characters_")
              == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_probe_on (t, "p", 1, -1) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_probe_on (t, "p", 1, e + 3) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_probe_count (t) == 0); /* refused, not half made */

    /* A full table refuses the next, and has_room_for() says so before. */
    dp_tlm_t *want = dp_tlm_create (1);
    char      pre[DP_TLM_NAME_MAX];
    DP_CHECK (dp_tlm_enable (want, "new.epoch") == 1);
    for (int i = e + 3; i < DP_TLM_MAX_ENABLES; i++)
      {
        DP_CHECK (dp_tlm_has_room_for (t, want));
        (void)snprintf (pre, sizeof pre, "p%d", i);
        DP_CHECK (dp_tlm_enable (t, pre) == i);
      }
    DP_CHECK (!dp_tlm_has_room_for (t, want));
    DP_CHECK (dp_tlm_enable (t, "new.epoch") == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_enable (t, "rx.epoch") == e); /* known: fits */
    dp_tlm_destroy (want);
    dp_tlm_destroy (t);
  }

  /* ── a cadence: every window, against the raw records ────────────────── */
  {
    static cad_rec_t ref, got;
    DP_REQUIRE (cad_run (0, &ref) == 0);
    DP_CHECK (cad_wrong (&ref) == 0);
    /* 400000 samples hold the multiples 0 to 390000: the epochs have an event
     * for each, the symbols none for those inside the fade. */
    DP_CHECK (ref.n[0] == 40 && ref.n[1] == 40 && ref.n[3] == 40);
    DP_CHECK (ref.n[4] == 30 && ref.n[5] == 30 && ref.n[7] == 30);
    /* Two enables, one cadence: a symbol's window ends on a row that the
     * epochs have too. */
    size_t shared = 0;
    for (size_t i = 0; i < ref.n[4]; i++)
      for (size_t j = 0; j < ref.n[0]; j++)
        shared += ref.r[4][i].n == ref.r[0][j].n;
    DP_CHECK (shared == ref.n[4]);
    /* The one epoch without lock shows in the min of its window and not in
     * the last. */
    size_t min_low = 0, last_low = 0;
    for (size_t i = 0; i < ref.n[8]; i++)
      last_low += ref.r[8][i].value == 0.0f;
    for (size_t i = 0; i < ref.n[9]; i++)
      min_low += ref.r[9][i].value == 0.0f;
    DP_CHECK (ref.n[8] == 40 && ref.n[9] == 40);
    DP_CHECK (min_low == 1 && last_low == 0);
    /* In blocks, some much shorter than the fade, through a capture sized
     * for one: the same records, and none dropped. */
    static const size_t sizes[] = { 1, 999, 4096, 10000, 50001 };
    for (size_t k = 0; k < sizeof sizes / sizeof sizes[0]; k++)
      {
        DP_REQUIRE (cad_run (sizes[k], &got) == 0);
        DP_CHECK (memcmp (got.n, ref.n, sizeof ref.n) == 0);
        size_t differ = 0;
        for (int c = 0; c < CAD_PROBES; c++)
          for (size_t i = 0; i < got.n[c] && i < ref.n[c]; i++)
            differ += memcmp (&got.r[c][i], &ref.r[c][i], sizeof got.r[c][i])
                      != 0;
        DP_CHECK (differ == 0);
      }
  }

  /* ── a cadence: the events no run of a receiver has every time ───────── */
  {
    dp_tlm_t    *t = dp_tlm_create (4096);
    int          e = dp_tlm_enable (t, "rx.epoch");
    int          a = dp_tlm_probe_on (t, "rx.code.e", 8, e);
    int          o = dp_tlm_probe_on (t, "rxother", 1, e);
    dp_tlm_rec_t r[64];
    DP_CHECK (dp_tlm_set_cadence (t, "rx", 1000, NULL) == DP_OK);
    DP_CHECK (dp_tlm_cadence (t, a, NULL) == 1000);
    DP_CHECK (dp_tlm_cadence (t, o, NULL) == 0); /* "rx" is no prefix of it */

    /* An event ON a multiple is that multiple's; one past it is the next's. */
    cad_event (t, e, a, 0, 1.0);
    cad_event (t, e, a, 1000, 2.0);
    cad_event (t, e, a, 1001, 3.0);
    cad_event (t, e, a, 2000, 4.0);
    cad_event (t, e, a, 2001, 5.0);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 3);
    DP_CHECK (r[0].n == 0 && r[0].value == 1.0f);
    DP_CHECK (r[1].n == 1000 && r[1].value == 2.0f);
    DP_CHECK (r[2].n == 2000 && r[2].value == 4.0f);

    cad_event (t, e, a, 3001, 6.0);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 1);
    DP_CHECK (r[0].n == 3000 && r[0].value == 5.0f);

    /* A jump forward of 1e12 samples passes 1e9 multiples: one record, and
     * no loop over them, which at 1e9 would be seconds. */
    cad_event (t, e, a, 1000000003000, 7.0);
    cad_event (t, e, a, 1000000003001, 8.0);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 2);
    DP_CHECK (r[0].n == 4000 && r[0].value == 6.0f);
    DP_CHECK (r[1].n == 1000000003000 && r[1].value == 7.0f);

    /* A jump back drops the window that was open, and is not silent until
     * the old index comes round again. */
    cad_event (t, e, a, 100, 9.0);
    cad_event (t, e, a, 1500, 10.0);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 1);
    DP_CHECK (r[0].n == 1000 && r[0].value == 9.0f);

    /* The end of a run: what the input has reached is written, once, and a
     * multiple it has not reached is not. */
    dp_tlm_set_now (t, 1999);
    dp_tlm_flush (t);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 0);
    dp_tlm_set_now (t, 2000);
    dp_tlm_flush (t);
    dp_tlm_flush (t);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 1);
    DP_CHECK (r[0].n == 2000 && r[0].value == 10.0f);
    dp_tlm_flush (NULL);
    /* Or the last sample an object has taken. Not one that has taken nothing
     * since the index went back: it is gone, and stood at 1,000,000. */
    {
      dp_tlm_t      *u   = dp_tlm_create (64);
      dp_tlm_event_t was = { 0, 0 }, is = { 0, 0 };
      DP_REQUIRE (dp_tlm_event_attach (&was, u, DP_TLM_OWN, "was", "up") > 0);
      const int en = dp_tlm_event_attach (&is, u, DP_TLM_OWN, "is", "up");
      const int p  = dp_tlm_probe_on (u, "is.x", 1, en);
      const int k  = dp_tlm_probe (u, "is.block", 1);
      DP_CHECK (dp_tlm_set_cadence (u, "is", 1000, NULL) == DP_OK);
      dp_tlm_set_now (u, 0);
      dp_tlm_event_take (u, &was, 1000001);
      dp_tlm_set_now (u, 0);
      dp_tlm_event_take (u, &is, 600);
      dp_tlm_events (u, &is, &(int32_t){ p }, 1, &(size_t){ 500 },
                     &(double){ 1.0 }, 1);
      dp_tlm_set_now (u, 600);
      dp_tlm_emit (u, k, 2.0);
      dp_tlm_event_take (u, &is, 400); /* to 999 */
      dp_tlm_flush (u);
      DP_CHECK (dp_tlm_read (u, 0, r, 64) == 0);
      dp_tlm_event_take (u, &is, 1);
      dp_tlm_flush (u);
      DP_CHECK (dp_tlm_read (u, 0, r, 64) == 2);
      DP_CHECK (r[0].n == 1000 && r[1].n == 1000);
      dp_tlm_destroy (u);
    }

    /* A NaN: the mean is one, min and max pass over it, wherever it is. */
    DP_CHECK (dp_tlm_set_cadence (t, "rx.code.e", 1000, "min,mean,max")
              == DP_OK);
    int lo = dp_tlm_probe_id (t, "rx.code.e.min");
    int hi = dp_tlm_probe_id (t, "rx.code.e.max");
    int av = dp_tlm_probe_id (t, "rx.code.e.mean");
    DP_REQUIRE (lo >= 0 && hi >= 0 && av >= 0);
    uint32_t which = 0;
    DP_CHECK (dp_tlm_cadence (t, lo, &which) == 1000 && which == DP_TLM_MIN);
    DP_CHECK (dp_tlm_cadence (t, a, &which) == 0 && which == 0);
    DP_CHECK (dp_tlm_block_bound (t, 10) == 10 * (size_t)5);
    cad_event (t, e, a, 100, (double)NAN);
    cad_event (t, e, a, 200, 2.0);
    cad_event (t, e, a, 300, (double)NAN);
    cad_event (t, e, a, 400, 5.0);
    cad_event (t, e, a, 1100, 1.0);
    cad_event (t, e, a, 1200, 2.0);
    cad_event (t, e, a, 2100, 0.0);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 6); /* and none of the last */
    for (int i = 0; i < 6; i++)
      {
        const float want = r[i].probe == lo   ? (i < 3 ? 2.0f : 1.0f)
                           : r[i].probe == hi ? (i < 3 ? 5.0f : 2.0f)
                                              : (i < 3 ? NAN : 1.5f);
        DP_CHECK (r[i].n == (i < 3 ? 1000u : 2000u));
        DP_CHECK (isnan (want) ? isnan (r[i].value) : r[i].value == want);
      }

    /* The samplers' own probes are not taken for an object's: by the prefix
     * they are passed over, and by name refused. */
    const uint32_t before = t->n_probes;
    DP_CHECK (dp_tlm_set_cadence (t, "rx", 500, "last,min") == DP_OK);
    DP_CHECK (t->n_probes == before);
    DP_CHECK (dp_tlm_set_cadence (t, "rx.code.e.min", 5, NULL)
              == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_set_decim (t, "rx.code.e.min", 5) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_cadence (t, hi, NULL) == 0); /* no longer asked for */
    /* Nor does an object get one: two would write to it. A dry run sees it
     * too. One no cadence reports under any more is free. */
    DP_CHECK (dp_tlm_probe_on (t, "rx.code.e.min", 1, e) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_probe (t, "rx.code.e.min", 1) == DP_ERR_INVALID);
    {
      dp_tlm_t *want = dp_tlm_create (1);
      DP_CHECK (dp_tlm_probe (want, "rx.code.e.max", 1) == 0);
      DP_CHECK (dp_tlm_has_room_for (t, want));
      DP_CHECK (dp_tlm_probe (want, "rx.code.e.min", 1) == 1);
      DP_CHECK (!dp_tlm_has_room_for (t, want));
      dp_tlm_destroy (want);
    }
    DP_CHECK (dp_tlm_probe_on (t, "rx.code.e.max", 1, e) == hi);
    DP_CHECK (dp_tlm_set_cadence (t, "rx.code.e", 5, "max")
              == DP_ERR_INVALID); /* it is the object's now */

    /* A part attached again in mid-run keeps the caller's cadence; setting
     * the decimation, or 0, ends it. */
    DP_CHECK (dp_tlm_probe_on (t, "rx.code.e", 4, e) == a);
    DP_CHECK (dp_tlm_cadence (t, a, NULL) == 500);
    DP_CHECK (dp_tlm_set_decim (t, "rx.code.e", 1) == DP_OK);
    DP_CHECK (dp_tlm_cadence (t, a, NULL) == 0);
    cad_event (t, e, a, 7, 3.0);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 1 && r[0].n == 7);
    DP_CHECK (dp_tlm_set_cadence (t, "rx.code.e", 5, NULL) == DP_OK);
    DP_CHECK (dp_tlm_set_cadence (t, "rx.code.e", 0, NULL) == DP_OK);
    DP_CHECK (dp_tlm_cadence (t, a, NULL) == 0);

    /* A probe of the block: on a cadence, and off it back to every third of
     * its own reports, the next one first. */
    const int y = dp_tlm_probe (t, "blk.y", 3);
    DP_REQUIRE (dp_tlm_set_cadence (t, "blk", 10, NULL) == DP_OK);
    for (int k = 0; k < 3; k++)
      {
        dp_tlm_set_now (t, (uint64_t)k * 10 + 1);
        dp_tlm_emit (t, y, (double)k);
      }
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 2 && r[0].n == 10 && r[1].n == 20
              && r[1].value == 1.0f);
    /* All a block reports is on its first sample: a row takes the last of
     * it, and none falls inside. */
    dp_tlm_set_now (t, 30);
    for (int k = 0; k < 40; k++)
      dp_tlm_emit (t, y, 100.0 + k);
    dp_tlm_set_now (t, 70);
    dp_tlm_emit (t, y, 200.0);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 1 && r[0].n == 30
              && r[0].value == 139.0f);
    dp_tlm_set_now (t, 21);
    DP_CHECK (dp_tlm_set_cadence (t, "blk", 0, NULL) == DP_OK);
    for (int k = 0; k < 4; k++)
      dp_tlm_emit (t, y, 10.0 + k);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 2 && r[0].value == 10.0f
              && r[1].value == 13.0f && r[0].n == 21);

    /* Refused, and with nothing changed. */
    int full = dp_tlm_probe_on (t, "rx.a_name_of_28_bytes_so_far", 1, e);
    int mine = dp_tlm_probe_on (t, "rx.x.max", 1, e);
    DP_REQUIRE (full >= 0 && mine >= 0);
    DP_REQUIRE (dp_tlm_probe_on (t, "rx.x", 1, e) >= 0);
    const uint32_t n = t->n_probes;
    DP_CHECK (dp_tlm_set_cadence (t, "rx", 5, "mean") == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_set_cadence (t, "rx.x", 5, "max") == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_set_cadence (t, "r", 5, NULL) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_set_cadence (t, "rx.code.e.x", 5, NULL)
              == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_set_cadence (t, "rx", 5, "") == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_set_cadence (t, "rx", 5, "min,") == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_set_cadence (t, "rx", 5, "median") == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_set_cadence (t, NULL, 5, NULL) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_set_cadence (NULL, "rx", 5, NULL) == DP_ERR_INVALID);
    DP_CHECK (t->n_probes == n && dp_tlm_cadence (t, a, NULL) == 0);
    DP_CHECK (dp_tlm_set_cadence (t, "rx.x", 5, "min") == DP_OK);
    dp_tlm_destroy (t);
  }

  /* ── timestamps: each event by its own block ─────────────────────────── */
  {
    const dp_tlm_rec_t r[]
        = { { 5, 0.0f, 0, 0 }, { 10, 0.0f, 0, 0 },   { 1010, 0.0f, 0, 0 },
            { 7, 0.0f, 0, 0 }, { 2500, 0.0f, 0, 0 }, { 3001, 0.0f, 0, 0 } };
    const uint64_t at[] = { 10, 1000, 2000, 3000 };
    /* The clock runs 7 ns late by the second block; nobody timed the third. */
    const int64_t ns[] = { 5000, 995007, DP_TLM_NO_STAMP, 2995000 };
    int64_t       out[6];
    DP_CHECK (dp_tlm_stamps (r, 6, at, ns, 4, 1e6, out) == DP_OK);
    DP_CHECK (out[0] == DP_TLM_NO_STAMP && out[1] == 5000);
    DP_CHECK (out[2] == 1005007 && out[3] == DP_TLM_NO_STAMP);
    DP_CHECK (out[4] == DP_TLM_NO_STAMP && out[5] == 2996000);
    const uint64_t flat[] = { 10, 10 }, back[] = { 10, 9 };
    DP_CHECK (dp_tlm_stamps (r, 6, flat, ns, 2, 1e6, out) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_stamps (r, 6, back, ns, 2, 1e6, out) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_stamps (r, 6, at, ns, 0, 1e6, out) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_stamps (r, 6, at, ns, 4, 0.0, out) == DP_ERR_INVALID);
  }

  /* ── any object, any event: an AGC that names its own ────────────────── */
  {
    enum
    {
      N = 6000
    };
    uint64_t want[256], got[2][256];
    size_t   n_want = 0, n_got[2] = { 0, 0 };
    for (int pass = 0; pass < 2; pass++)
      {
        const size_t    size = pass ? 77 : N;
        dp_tlm_t       *t    = dp_tlm_create (1024);
        dp_agc_state_t *agc  = dp_agc_create (0.0, 0.0025, 0.05);
        dp_tlm_event_t  ev;
        DP_REQUIRE (agc != NULL);
        agc->gain_update_period = 64;
        int en = dp_tlm_event_attach (&ev, t, DP_TLM_OWN, "agc", "update");
        const int32_t id = dp_tlm_probe_on (t, "agc.gain", 1, en);
        for (size_t at = 0; at < N; at += size)
          {
            const size_t len = N - at < size ? N - at : size;
            dp_tlm_set_now (t, 70000 + at);
            dp_tlm_event_take (t, &ev, len);
            for (size_t i = 0; i < len; i++)
              {
                const double was = agc->gain_db;
                (void)dp_agc_step (agc, 0.25f);
                if (agc->gain_db == was)
                  continue;
                if (!pass && n_want < 256)
                  want[n_want++] = 70000 + at + i;
                dp_tlm_events (t, &ev, &id, 1, &i, &agc->gain_db, 1);
              }
          }
        dp_tlm_rec_t r[256];
        n_got[pass] = dp_tlm_read (t, 0, r, 256);
        for (size_t i = 0; i < n_got[pass]; i++)
          got[pass][i] = r[i].n;
        dp_agc_destroy (agc);
        dp_tlm_destroy (t);
      }
    DP_CHECK (n_want > 10 && n_got[0] == n_want && n_got[1] == n_want);
    DP_CHECK (memcmp (got[0], want, n_want * sizeof *want) == 0);
    DP_CHECK (memcmp (got[1], want, n_want * sizeof *want) == 0);
  }

  /* ── dp_tlm_name_join: the prefix.suffix join every set_telemetry uses ── */
  {
    char nm[DP_TLM_NAME_MAX];
    DP_CHECK (dp_tlm_name_join (nm, "agc", "gain_db") == DP_OK);
    DP_CHECK (strcmp (nm, "agc.gain_db") == 0);

    /* The longest joined name is DP_TLM_NAME_MAX - 1 = 31 bytes: a 24-byte
     * prefix and "locked" (6) fit exactly; one more byte does not. */
    char p24[25], p25[26];
    memset (p24, 'a', 24);
    p24[24] = '\0';
    memset (p25, 'a', 25);
    p25[25] = '\0';
    DP_CHECK (dp_tlm_name_join (nm, p24, "locked") == DP_OK);
    DP_CHECK (strlen (nm) == DP_TLM_NAME_MAX - 1);
    DP_CHECK (dp_tlm_name_join (nm, p25, "locked") == DP_ERR_INVALID);

    /* Suffixes may carry dots, as the mpsk receiver's "car.locked" does. */
    DP_CHECK (dp_tlm_name_join (nm, "rx", "car.locked") == DP_OK);
    DP_CHECK (strcmp (nm, "rx.car.locked") == 0);

    DP_CHECK (dp_tlm_name_join (nm, NULL, "y") == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_name_join (nm, "x", NULL) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_name_join (NULL, "x", "y") == DP_ERR_INVALID);
  }

  /* ── dp_tlm_event_block: a part's block lies where its owner says, for that
     block alone, its events numbered on; and a probe on a cadence reads the
     same places. Sabotage: the map kept for the next block, or not used by
     the cadence -> red. ── */
  {
    dp_tlm_t      *t  = dp_tlm_create (1 << 8);
    dp_tlm_event_t ev = { 0 };
    DP_REQUIRE (t != NULL);
    const int en = dp_tlm_event_attach (&ev, t, DP_TLM_OWN, "p", "symbol");
    DP_REQUIRE (en > 0);
    const int32_t  id[2]    = { dp_tlm_probe_on (t, "p.a", 1, en),
                                dp_tlm_probe_on (t, "p.b", 2, en) };
    const uint64_t place[4] = { 5100, 5350, 5350, 5600 };
    const size_t   at[3]    = { 0, 2, 3 };
    const double   v[3][2]  = { { 1, 10 }, { 2, 20 }, { 3, 30 } };
    dp_tlm_event_block (t, &ev, 0, place);
    dp_tlm_event_take (t, &ev, 4);
    dp_tlm_events (t, &ev, id, 2, at, v[0], 3);
    /* The next block has no place given: it follows the last sample. */
    dp_tlm_event_take (t, &ev, 4);
    dp_tlm_events (t, &ev, id, 2, at, v[0], 1);
    /* And one that is the input's own, from sample 9000 on. */
    dp_tlm_event_block (t, &ev, 9000, NULL);
    dp_tlm_event_take (t, &ev, 4);
    dp_tlm_events (t, &ev, id, 2, at + 1, v[1], 2);
    dp_tlm_rec_t   r[16];
    const size_t   n      = dp_tlm_read (t, 0, r, 16);
    const uint64_t a_n[6] = { 5100, 5350, 5600, 5601, 9002, 9003 };
    const uint64_t b_n[3] = { 5100, 5600, 9002 };
    size_t         a = 0, b = 0;
    DP_CHECK (n == 9);
    for (size_t i = 0; i < n; i++)
      if (r[i].probe == (uint16_t)id[0])
        DP_CHECK (a < 6 && r[i].n == a_n[a++]);
      else
        DP_CHECK (b < 3 && r[i].n == b_n[b++]);
    DP_CHECK (a == 6 && b == 3);
    /* A part on its owner's enable has no block of its own to place. */
    dp_tlm_event_t part = { 0 };
    DP_CHECK (dp_tlm_event_attach (&part, t, en, "p", "symbol") == en);
    const uint64_t was = t->enables[en].next;
    dp_tlm_event_block (t, &part, 1, NULL);
    DP_CHECK (t->enables[en].next == was);
    dp_tlm_event_block (NULL, &ev, 1, NULL);
    dp_tlm_destroy (t);
  }
  {
    dp_tlm_t      *t  = dp_tlm_create (1 << 8);
    dp_tlm_event_t ev = { 0 };
    DP_REQUIRE (t != NULL);
    const int     en = dp_tlm_event_attach (&ev, t, DP_TLM_OWN, "p", "symbol");
    const int32_t id = dp_tlm_probe_on (t, "p.a", 1, en);
    DP_REQUIRE (id >= 0 && dp_tlm_set_cadence (t, "p.a", 100, NULL) == DP_OK);
    const uint64_t place[3] = { 130, 180, 290 };
    const size_t   at[3]    = { 0, 1, 2 };
    const double   v[3]     = { 1, 2, 3 };
    dp_tlm_event_block (t, &ev, 0, place);
    dp_tlm_event_take (t, &ev, 3);
    dp_tlm_events (t, &ev, &id, 1, at, v, 3);
    dp_tlm_rec_t r[4];
    DP_CHECK (dp_tlm_read (t, 0, r, 4) == 1);
    DP_CHECK (r[0].n == 200 && r[0].value == 2.0f);
    dp_tlm_destroy (t);
  }

  size_t skipped[3] = { 0, 0, 0 };
  for (int mode = 0; mode < 3; mode++)
    if (nx_run (mode, &skipped[mode]))
      return 1;
  DP_CHECK (skipped[0] == 0 && skipped[1] > 500 && skipped[2] > 500);
  if (state_rules () || full_ring ())
    return 1;

  DP_TEST_END ("test_dp_tlm_core");
}
