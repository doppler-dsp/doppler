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
#include "doppler/dp_tlm_capture/dp_tlm_capture_core.h"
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

/* ── carries for the enable tests ──────────────────────────────────────────
 */

/* A part that starts `*owner` samples into its owner's stream. */
static dp_tlm_at_t
carry_add (const void *owner, dp_tlm_at_t at)
{
  at.n += *(const int64_t *)owner;
  return at;
}

/* A part whose input runs at half its owner's rate. */
static dp_tlm_at_t
carry_twice (const void *owner, dp_tlm_at_t at)
{
  (void)owner;
  uint64_t f = (uint64_t)at.frac * 2;
  return (dp_tlm_at_t){ at.n * 2 + (int64_t)(f >> 32), (uint32_t)f, 0 };
}

/* Cannot place anything before sample `*owner`. */
static dp_tlm_at_t
carry_from (const void *owner, dp_tlm_at_t at)
{
  at.unplaced = at.n < *(const int64_t *)owner;
  return at;
}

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
cad_event (dp_tlm_t *t, int e, int id, int64_t n, double v)
{
  dp_tlm_latch (t, e, (dp_tlm_at_t){ n, 0, 0 });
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
              dp_tlm_latch (t, ep, (dp_tlm_at_t){ (int64_t)i, 0, 0 });
              dp_tlm_emit (t, e, v);
              dp_tlm_emit (t, re, v);
              dp_tlm_emit (t, l, i != 2750 * 41);
              dp_tlm_emit (t, rl, i != 2750 * 41);
            }
          if (i % 3701 == 0 && (i <= 100000 || i > 200000))
            {
              dp_tlm_latch (t, sy, (dp_tlm_at_t){ (int64_t)i, 0, 0 });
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

int
main (void)
{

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

  /* ── events without a place taken out, and counted ───────────────────── */
  {
    const dp_tlm_rec_t recs[4] = { { DP_TLM_UNPLACED, 1.0f, 0, 0 },
                                   { 1000, 2.0f, 1, 0 },
                                   { DP_TLM_UNPLACED, 3.0f, 1, 0 },
                                   { DP_TLM_UNPLACED - 1, 4.0f, 0, 0 } };
    dp_tlm_rec_t       out[4]  = { { 0 } };
    DP_CHECK (dp_tlm_placed (recs, 4, NULL) == 2);
    DP_CHECK (dp_tlm_placed (recs, 4, out) == 2);
    DP_CHECK (out[0].n == 1000 && out[0].value == 2.0f && out[0].probe == 1);
    DP_CHECK (out[1].n == DP_TLM_UNPLACED - 1 && out[1].value == 4.0f);
    DP_CHECK (out[2].value == 0.0f); /* nothing past what it kept */
    DP_CHECK (dp_tlm_placed (NULL, 4, out) == 0);
  }

  /* ── attached in mid-track: symbols from before the input's start ─────── */
  {
    dp_tlm_t       *t = dp_tlm_create (64);
    dp_tlm_count_t *c = dp_tlm_count (t, "rx", 1000); /* taken already */
    int             e = dp_tlm_enable (t, "rx.symbol");
    int             i = dp_tlm_probe_on (t, "rx.sym.i", 1, e);
    int             q = dp_tlm_probe_on (t, "rx.sym.q", 1, e);
    DP_REQUIRE (c != NULL && i >= 0 && q >= 0);
    dp_tlm_enable_carry (t, e, dp_tlm_count_carry, c);
    dp_tlm_rec_t raw[16], r[16];
    for (int pass = 0; pass < 2; pass++)
      {
        dp_tlm_count_restart (c, 1000);
        dp_tlm_set_now (t, 0);
        dp_tlm_count_take (c, 100);
        /* Held from before: 990 and 995 are ahead of the caller's 0. */
        for (int64_t at = 990; at < 1020; at += 5)
          {
            dp_tlm_latch (t, e, (dp_tlm_at_t){ at, 0, 0 });
            dp_tlm_emit (t, i, (double)at);
            dp_tlm_emit (t, q, (double)-at);
          }
        if (pass == 0)
          { /* dp_tlm_read() keeps every record, and counts nothing. */
            DP_CHECK (dp_tlm_read (t, 0, raw, 16) == 12);
            DP_CHECK (raw[0].n == DP_TLM_UNPLACED);
            DP_CHECK (dp_tlm_unplaced (t) == 0);
          }
      }
    /* A request counts the records left out, too: these two are gone. */
    DP_CHECK (dp_tlm_read_placed (t, 2, r, 16) == 0);
    DP_CHECK (dp_tlm_unplaced (t) == 2);
    DP_CHECK (dp_tlm_read_placed (t, 0, r, 16) == 8);
    DP_CHECK (dp_tlm_unplaced (t) == 4);
    for (int k = 0; k < 8; k += 2)
      DP_CHECK (r[k].probe == i && r[k + 1].probe == q
                && r[k].n == (uint64_t)(k / 2 * 5) && r[k + 1].n == r[k].n
                && r[k].value == 1000.0f + (float)r[k].n
                && r[k + 1].value == -r[k].value);
    DP_CHECK (dp_tlm_read_placed (t, 0, r, 16) == 0);
    DP_CHECK (dp_tlm_read_placed (NULL, 0, r, 16) == 0);
    DP_CHECK (dp_tlm_unplaced (t) == 4 && dp_tlm_unplaced (NULL) == 0);
    dp_tlm_destroy (t);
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
    /* Never latched: unplaced, and still reported. */
    dp_tlm_emit (t, a, 1.0);
    /* Then two events in one block, each at its own place, while the block's
     * probe stays at the block. */
    dp_tlm_latch (t, e, (dp_tlm_at_t){ 5000, 0x40000000u, 0 });
    dp_tlm_emit (t, a, 2.0);
    dp_tlm_emit (t, b, 3.0);
    dp_tlm_latch (t, e, (dp_tlm_at_t){ 7750, 0, 0 });
    dp_tlm_emit (t, b, 4.0);
    dp_tlm_emit (t, k, 5.0);
    DP_CHECK (dp_tlm_read (t, 0, r, 8) == 5);
    DP_CHECK (r[0].n == DP_TLM_UNPLACED && r[0].value == 1.0f);
    DP_CHECK (r[1].n == 5000 && r[2].n == 5000);
    DP_CHECK (r[3].n == 7750 && r[4].n == 4096);
    for (int i = 0; i < 5; i++)
      DP_CHECK (r[i].flags == 0);

    /* The sample the event lies IN, however near the next one is, also
     * where a double could not tell the two apart. */
    const int64_t late = ((int64_t)1 << 60) + 1;
    dp_tlm_latch (t, e, (dp_tlm_at_t){ late, 0xFFFFFFFFu, 0 });
    dp_tlm_emit (t, a, 0.0);
    DP_CHECK (dp_tlm_read (t, 0, r, 8) == 1 && r[0].n == (uint64_t)late);

    /* Detached, and enables that are not one's to latch: no-ops. */
    dp_tlm_latch (NULL, e, (dp_tlm_at_t){ 1, 0, 0 });
    dp_tlm_latch (t, 0, (dp_tlm_at_t){ 1, 0, 0 });
    dp_tlm_latch (t, -1, (dp_tlm_at_t){ 1, 0, 0 });
    dp_tlm_latch (t, DP_TLM_MAX_ENABLES, (dp_tlm_at_t){ 1, 0, 0 });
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
    for (int64_t i = 0; i < 64; i++)
      {
        dp_tlm_latch (t, e, (dp_tlm_at_t){ i, 0, 0 });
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

  /* ── carries run in the order added, and pass an unplaced event on ───── */
  {
    dp_tlm_t     *t    = dp_tlm_create (256);
    const int64_t add  = 100;
    const int64_t from = 300;
    int           e    = dp_tlm_enable (t, "rx.symbol");
    int           p    = dp_tlm_probe_on (t, "rx.sym", 1, e);
    dp_tlm_rec_t  r[8];
    DP_CHECK (dp_tlm_enable_carry (t, e, carry_twice, NULL) == DP_OK);
    DP_CHECK (dp_tlm_enable_carry (t, e, carry_from, &from) == DP_OK);
    DP_CHECK (dp_tlm_enable_carry (t, e, carry_add, &add) == DP_OK);

    dp_tlm_latch (t, e, (dp_tlm_at_t){ 200, 0x80000000u, 0 });
    dp_tlm_emit (t, p, 0.0);
    /* Before 300: not placed, and carry_add, which would make a number of
     * it again, does not run. */
    dp_tlm_latch (t, e, (dp_tlm_at_t){ 100, 0, 0 });
    dp_tlm_emit (t, p, 1.0);
    /* Unplaced from the start: carry_twice would hand back 1000, placed. */
    dp_tlm_latch (t, e, (dp_tlm_at_t){ 500, 0, 1 });
    dp_tlm_emit (t, p, 2.0);
    DP_CHECK (dp_tlm_read (t, 0, r, 8) == 3);
    /* 200.5 -> 401 -> 501. Cut to a sample on the way it would be 500, and
     * with the 100 added first 601. */
    DP_CHECK (r[0].n == 501);
    DP_CHECK (r[1].n == DP_TLM_UNPLACED && r[2].n == DP_TLM_UNPLACED);

    /* Registered again in mid-run: same id, the carries gone and not run a
     * second time, the events counted on. A restart is what starts them over.
     */
    DP_CHECK (dp_tlm_enable (t, "rx.symbol") == e);
    dp_tlm_probe_on (t, "rx.sym", 2, e);
    for (int i = 0; i < 2; i++) /* events 3 and 4: only 4 is kept */
      {
        dp_tlm_latch (t, e, (dp_tlm_at_t){ i, 0, 0 });
        dp_tlm_emit (t, p, 0.0);
      }
    DP_CHECK (dp_tlm_read (t, 0, r, 8) == 1 && r[0].n == 1);
    DP_CHECK (dp_tlm_enable_restart (t, e, 0) == DP_OK);
    for (int i = 0; i < 2; i++) /* events 0 and 1: only 0 is kept */
      {
        dp_tlm_latch (t, e, (dp_tlm_at_t){ i, 0, 0 });
        dp_tlm_emit (t, p, 0.0);
      }
    DP_CHECK (dp_tlm_read (t, 0, r, 8) == 1 && r[0].n == 0);
    /* Three symbols held from before a restore go unreported: the first new
     * one is number 3, so of 3 and 4 it is 4 that decim 2 keeps. */
    DP_CHECK (dp_tlm_enable_restart (t, e, 3) == DP_OK);
    for (int i = 3; i < 5; i++)
      {
        dp_tlm_latch (t, e, (dp_tlm_at_t){ i, 0, 0 });
        dp_tlm_emit (t, p, 0.0);
      }
    DP_CHECK (dp_tlm_read (t, 0, r, 8) == 1 && r[0].n == 4);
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
    DP_CHECK (dp_tlm_enable_carry (t, 0, carry_twice, NULL) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_enable_carry (t, e, NULL, NULL) == DP_ERR_INVALID);
    for (int i = 0; i < DP_TLM_MAX_CARRIES; i++)
      DP_CHECK (dp_tlm_enable_carry (t, e, carry_twice, NULL) == DP_OK);
    DP_CHECK (dp_tlm_enable_carry (t, e, carry_twice, NULL) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_enable_delay (t, e, 12.5) == DP_OK);
    DP_CHECK (dp_tlm_enable_delay (t, e, (double)NAN) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_enable_delay (t, 0, 1.0) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_enable_restart (t, 0, 0) == DP_ERR_INVALID);
    DP_CHECK (dp_tlm_enable_restart (NULL, e, 0) == DP_ERR_INVALID);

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

  /* ── an object's count: the caller's index, jumps, and what is held ──── */
  {
    dp_tlm_t       *t = dp_tlm_create (1);
    dp_tlm_count_t *c = dp_tlm_count (t, "rx", 0);
    DP_REQUIRE (c != NULL);
#define AT(x) dp_tlm_count_carry (c, (dp_tlm_at_t){ (x), 7, 0 })

    /* No index given: the object's own count, and the fraction untouched. */
    DP_CHECK (dp_tlm_count_take (c, 64) == 0);
    DP_CHECK (dp_tlm_count_take (c, 0) == 64);
    DP_CHECK (dp_tlm_count_take (NULL, 10) == 0);
    DP_CHECK (AT (50).n == 50 && AT (50).frac == 7);

    /* Given once, it runs on; blocks in step with it leave no trace. */
    const int64_t base = (int64_t)1 << 40;
    dp_tlm_set_now (t, (uint64_t)base);
    DP_CHECK (dp_tlm_count_take (c, 64) == 64);
    DP_CHECK (dp_tlm_count_take (c, 64) == 128); /* no new index */
    DP_CHECK (AT (200).n == base + 136);
    size_t kept = c->n;
    for (uint64_t own = 192; own < 1024; own += 64)
      {
        dp_tlm_set_now (t, (uint64_t)base + own - 64);
        dp_tlm_count_take (c, own < 960 ? 64 : 40);
      }
    DP_CHECK (c->n == kept && c->taken == 1000);

    /* 40 of 64 were taken at 960: the rest comes again under its own index,
     * and is no jump. An object that counts what it was OFFERED makes one. */
    dp_tlm_count_t *offered = dp_tlm_count (t, "wrong", 0);
    *offered                = *c;
    offered->taken          = 1024;
    dp_tlm_set_now (t, (uint64_t)base + 1000 - 64);
    dp_tlm_count_take (c, 24);
    dp_tlm_count_take (offered, 64);
    DP_CHECK (c->n == kept && AT (1010).n == base + 946);
    DP_CHECK (offered->n > kept);
    /* It was copied whole, links and all: put it back among the others. */
    offered->next = c;
    strcpy (offered->name, "wrong");

    /* A jump moves what comes after it and nothing before, on or back. */
    dp_tlm_set_now (t, (uint64_t)base + 5000);
    dp_tlm_count_take (c, 76);
    DP_CHECK (AT (1023).n == base + 959);
    DP_CHECK (AT (1024).n == base + 5000);
    dp_tlm_set_now (t, 30); /* a recording entered earlier on */
    dp_tlm_count_take (c, 0);
    DP_CHECK (AT (1099).n == base + 5075);
    DP_CHECK (AT (1100).n == 30);

    /* Two indices with no sample between them: the later one holds. */
    dp_tlm_set_now (t, 77);
    dp_tlm_count_take (c, 1);
    DP_CHECK (AT (1100).n == 77 && AT (1099).n == base + 5075);

    /* A jump at every one-sample block. What is kept is placed right, and
     * what is not is unplaced: never by the stretch beside it. */
    int wrong = 0, placed = 0;
    for (int64_t own = 1101; own < 3000; own++)
      {
        dp_tlm_set_now (t, (uint64_t)own * 10);
        dp_tlm_count_take (c, 1);
        for (int64_t old = own; own >= 1300 && old > own - 100; old--)
          {
            const dp_tlm_at_t r = AT (old);
            wrong += !r.unplaced && r.n != old * 10;
            placed += !r.unplaced;
          }
      }
    DP_CHECK (wrong == 0);
    DP_CHECK (placed == (3000 - 1300) * DP_TLM_COUNT_SPANS);

    /* Started over: the object's own count again, until a new index. The
     * one given for the block before is not taken for the next. */
    dp_tlm_set_now (t, 123456);
    dp_tlm_count_take (c, 1);
    dp_tlm_count_restart (c, 0);
    DP_CHECK (dp_tlm_count_take (c, 64) == 0 && AT (5).n == 5);
    dp_tlm_set_now (t, 1000);
    dp_tlm_count_take (c, 1);
    DP_CHECK (AT (64).n == 1000 && AT (63).n == 63);
    dp_tlm_count_restart (NULL, 0);

    /* The prefix given again: the same count, started where it is told. An
     * object that has taken 5000 still holds the last few of them, and they
     * are numbered back from the first index. */
    DP_CHECK (dp_tlm_count (t, "rx", 5000) == c);
    dp_tlm_set_now (t, 9000);
    DP_CHECK (dp_tlm_count_take (c, 1) == 5000);
    DP_CHECK (AT (5000).n == 9000 && AT (4990).n == 8990);
    DP_CHECK (dp_tlm_count (t, "tx", 0) != c);
    DP_CHECK (dp_tlm_count (NULL, "rx", 0) == NULL);
    DP_CHECK (dp_tlm_count (t, NULL, 0) == NULL);
    DP_CHECK (dp_tlm_count (t, "a_name_of_thirty_two_characters_", 0) == NULL);
#undef AT
    dp_tlm_destroy (t);
  }

  /* ── an event before the caller's sample 0 ───────────────────────────── */
  {
    /* Five before its first sample: wrapped, a number far past every end. */
    dp_tlm_t       *t = dp_tlm_create (8);
    dp_tlm_count_t *c = dp_tlm_count (t, "rx", 0);
    int             e = dp_tlm_enable (t, "rx.epoch");
    int             p = dp_tlm_probe_on (t, "rx.e", 1, e);
    dp_tlm_rec_t    r[2];
    DP_REQUIRE (c != NULL);
    dp_tlm_enable_carry (t, e, dp_tlm_count_carry, c);
    for (int k = 0; k < 2; k++)
      {
        dp_tlm_count_restart (c, 0);
        dp_tlm_set_now (t, k ? 1 : 1000);
        dp_tlm_count_take (c, 1);
        dp_tlm_latch (t, e, (dp_tlm_at_t){ -5, 0xFFFFFFFFu, 0 });
        dp_tlm_emit (t, p, 0.0);
      }
    DP_CHECK (dp_tlm_read (t, 0, r, 2) == 2);
    DP_CHECK (r[0].n == 995 && r[1].n == DP_TLM_UNPLACED);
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

    /* Attached in mid-track the first events have no place, and `n` of all
     * ones is past every multiple: they write and change nothing. */
    dp_tlm_latch (t, e, (dp_tlm_at_t){ 0, 0, 1 });
    dp_tlm_emit (t, a, 99.0);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 0);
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
    /* Or the last sample an object's count has taken. */
    dp_tlm_count_t *c = dp_tlm_count (t, "rx", 0);
    DP_REQUIRE (c != NULL);
    cad_event (t, e, a, 2500, 11.0);
    (void)dp_tlm_count_take (c, 1000); /* 2000 to 2999 */
    dp_tlm_flush (t);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 0);
    (void)dp_tlm_count_take (c, 1);
    dp_tlm_flush (t);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 1 && r[0].n == 3000);

    /* Not one that has taken nothing since the index went back: its object is
     * gone, and stood at 1,000,000. */
    (void)dp_tlm_count_take (c, 1000000);
    dp_tlm_set_now (t, 0);
    dp_tlm_count_t *c2 = dp_tlm_count (t, "new", 0);
    DP_REQUIRE (c2 != NULL);
    (void)dp_tlm_count_take (c2, 600);
    cad_event (t, e, a, 500, 12.0);
    dp_tlm_flush (t);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 0);
    (void)dp_tlm_count_take (c2, 401); /* to 1000 */
    dp_tlm_flush (t);
    DP_CHECK (dp_tlm_read (t, 0, r, 64) == 1 && r[0].n == 1000);
    /* And an event on an object's own count goes by that count, where nobody
     * gives an index and the gone one cannot be told from it. */
    {
      dp_tlm_t       *u   = dp_tlm_create (64);
      dp_tlm_count_t *was = dp_tlm_count (u, "was", 0);
      (void)dp_tlm_count_take (was, 1000000);
      dp_tlm_count_t *is = dp_tlm_count (u, "is", 0);
      const int       en = dp_tlm_enable (u, "is.event");
      const int       p  = dp_tlm_probe_on (u, "is.x", 1, en);
      DP_CHECK (dp_tlm_enable_carry (u, en, dp_tlm_count_carry, is) == DP_OK);
      DP_CHECK (dp_tlm_set_cadence (u, "is", 1000, NULL) == DP_OK);
      const int64_t at = dp_tlm_count_take (is, 600);
      dp_tlm_latch (u, en, (dp_tlm_at_t){ at + 500, 0, 0 });
      dp_tlm_emit (u, p, 1.0);
      dp_tlm_flush (u);
      DP_CHECK (dp_tlm_read (u, 0, r, 64) == 0);
      (void)dp_tlm_count_take (is, 401);
      dp_tlm_flush (u);
      DP_CHECK (dp_tlm_read (u, 0, r, 64) == 1 && r[0].n == 1000);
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
        = { { 5, 0.0f, 0, 0 },    { 10, 0.0f, 0, 0 },
            { 1010, 0.0f, 0, 0 }, { DP_TLM_UNPLACED, 0.0f, 0, 0 },
            { 2500, 0.0f, 0, 0 }, { 3001, 0.0f, 0, 0 } };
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
        dp_tlm_count_t *c    = dp_tlm_count (t, "agc", 0);
        DP_REQUIRE (agc != NULL && c != NULL);
        agc->gain_update_period = 64;
        int en                  = dp_tlm_enable (t, "agc.update");
        int id                  = dp_tlm_probe_on (t, "agc.gain", 1, en);
        dp_tlm_enable_carry (t, en, dp_tlm_count_carry, c);
        for (size_t at = 0; at < N; at += size)
          {
            const size_t len = N - at < size ? N - at : size;
            dp_tlm_set_now (t, 70000 + at);
            const int64_t own = DP_TLM_TAKE (c, len);
            for (size_t i = 0; i < len; i++)
              {
                const double was = agc->gain_db;
                (void)dp_agc_step (agc, 0.25f);
                if (agc->gain_db == was)
                  continue;
                if (!pass && n_want < 256)
                  want[n_want++] = 70000 + at + i;
                DP_TLM_LATCH (t, en, (dp_tlm_at_t){ own + (int64_t)i, 0, 0 });
                DP_TLM (t, id, agc->gain_db);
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

  DP_TEST_END ("test_dp_tlm_core");
}
