/**
 * @file dp_live_cost.c
 * @brief What the live values take of a program's time, and whether a write to
 *        their file ever holds it up.
 *
 * A pool of one and of ten receivers, each holding a CCSDS 415.1-B-1 link of
 * its own at 2.2 GHz and 10 dB Es/N0 with frames of 256 octets (16 in
 * --check), is pushed a piece of signal at a time. After each push it sets
 * its live values and sends them if it is time to. Both are timed, each by
 * itself, once every signal is held: the share is the second over the first.
 * The look at the clock that is in each is measured too, and taken out. The
 * pool has one thread for one receiver, and its own choice for ten, so the
 * push is as short as it gets.
 *
 * A second pool without live values takes the same pushes, in turn with the
 * first and before it every other time. `twin` is how much longer the first
 * one's pushes took, the live values not counted. Both do the same work, so it
 * is what the machine alone makes of a difference. `sent` is how many of the
 * pushes had a message go out, and `sent us` what one took on average. They go
 * out by the clock, so a slow signal generator here makes more of them for the
 * same pushes than a program on a live input has.
 *
 *   validate_dp_live_cost [where]    the table. `where` is dp_live_create()'s:
 *                                    the default file, unless it says another
 *   validate_dp_live_cost --control  the same table with no live values at all
 *   validate_dp_live_cost --stall    a message a call for a minute, and the
 *                                    longest calls of them
 *   validate_dp_live_cost --check    a short run with frames of 16 octets, and
 *                                    what the live values must not change: the
 *                                    pool's output. The report is made from
 *                                    this one
 *   ... --emit                       as CSV blocks, for the report
 */
#include "doppler/dp_live/dp_live_async_dsss.h"
#include "doppler/stream/stream.h"
#include "doppler/timing/timing_core.h"
#include "dp_live_test.h"
#include "jm_bench.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FC DP_CCSDS_415_FC_LO
#define FS DP_CCSDS_415_FS
#define OCTETS 256u
#define MOST 10

static uint8_t code[DP_CCSDS_415_SF];
static size_t  octets = OCTETS; /* of data in a frame        */
static int     control;         /* the live values are left out */

typedef struct
{
  int             k;
  dp_live_sent_t  sent[MOST];
  dp_air_t        air;
  float _Complex *x;
} scene_t;

/* Emitter e's Doppler: 290 Hz apart inside the span. */
static double
doppler (int e)
{
  return -1300.0 + 290.0 * e;
}

static int
scene_make (scene_t *s, int k, double end_s, size_t push)
{
  dp_air_emitter_t           em[MOST];
  dp_ccsds_415_frame_t       f;
  dp_wfm_frame_desc_layout_t l;
  memset (s, 0, sizeof *s);
  s->k = k;
  DP_REQUIRE (!dp_ccsds_415_frame_desc (&f, NULL, octets, NULL));
  DP_REQUIRE (!dp_wfm_frame_desc_layout (&f.desc, &l));
  const size_t n
      = 1u + (size_t)(end_s * DP_CCSDS_415_SYM_TEST / (double)l.frame_bits);
  for (int e = 0; e < k; e++)
    {
      if (dp_live_sent_make (&s->sent[e], n, octets, 77u + (uint32_t)e))
        return 1;
      /* And 31 us apart in time. */
      em[e] = dp_live_emitter (&s->sent[e], code, FC, doppler (e),
                               0.0101 + 31e-6 * e, 5u + (uint32_t)e);
    }
  s->x = (float _Complex *)malloc (push * sizeof *s->x);
  DP_REQUIRE (s->x);
  DP_REQUIRE (dp_air_init (&s->air, em, k, FS, em[0].cn0_dbhz, 99u, push));
  return 0;
}

static void
scene_free (scene_t *s)
{
  for (int e = 0; e < s->k; e++)
    dp_live_sent_free (&s->sent[e]);
  dp_air_free (&s->air);
  free (s->x);
}

static int
ascending (const void *a, const void *b)
{
  const double d = *(const double *)a - *(const double *)b;
  return (d > 0) - (d < 0);
}

static int
all_locked (const dp_async_dsss_pool_state_t *p)
{
  for (size_t i = 0; i < p->n_receivers; i++)
    if (!dp_async_dsss_pool_status (p, i).locked)
      return 0;
  return 1;
}

/* What the message says of each held signal, against the scene. */
typedef struct
{
  size_t n, frames, wrong;
  double chips, hz;
} told_t;

static void
look (const scene_t *s, const dp_live_t *live, uint64_t at, told_t *t)
{
  static char text[DP_LIVE_MAX_BYTES];
  (void)dp_live_read_json (live, text, sizeof text);
  for (int r = 0; r < s->k; r++)
    {
      char item[16];
      snprintf (item, sizeof item, "rx.%d", r);
      if (!dp_live_is (text, item, "lock", "yes"))
        continue;
      const double hz = dp_live_num (text, item, "doppler");
      int          e  = 0;
      for (int i = 1; i < s->k; i++)
        if (fabs (hz - doppler (i)) < fabs (hz - doppler (e)))
          e = i;
      t->n++;
      t->hz    = fmax (t->hz, fabs (hz - doppler (e)));
      t->chips = fmax (
          t->chips, dp_live_apart (dp_live_num (text, item, "code_phase"),
                                   dp_live_true_phase (&s->air, FC, e, at)));
      if (dp_live_at (text, item, "data")[0] != '"')
        continue;
      size_t k = 0;
      while (k < s->sent[e].n
             && !dp_live_is (text, item, "data",
                             dp_live_sent_data (&s->sent[e], k)))
        k++;
      t->frames++;
      t->wrong += k == s->sent[e].n;
    }
}

/* What one look at the clock takes: each timed span has one in it. */
static double
clock_read (void)
{
  enum
  {
    N = 100000
  };
  const uint64_t t0 = jm_bench_now_ns ();
  for (int i = 1; i < N; i++)
    (void)jm_bench_now_ns ();
  return jm_bench_elapsed_sec (t0, jm_bench_now_ns ()) / N;
}

static double
push_timed (dp_async_dsss_pool_state_t *q, const float _Complex *x, size_t n)
{
  const uint64_t t0 = jm_bench_now_ns ();
  (void)dp_async_dsss_pool_push (q, x, n);
  return jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
}

/* How many messages there have been. */
static uint64_t
messages (const dp_live_t *live)
{
  static uint64_t m[DP_LIVE_MAX_BYTES / 8u];
  dp_header_t     h;
  if (!dp_live_read (live, m, sizeof m))
    return 0;
  memcpy (&h, m, sizeof h);
  return h.sequence + 1u;
}

/* One row: `k` receivers, `push` samples at a time, `n` pushes timed. */
static int
row (const char *where, int k, size_t push, size_t n, int emit, told_t *told)
{
  uint64_t     at      = 0;
  const int    threads = k == 1 ? 1 : 0;
  const double end_s   = 6.0 + (double)(n * push) / FS;
  scene_t      s;
  if (scene_make (&s, k, end_s, push))
    return 1;
  dp_async_dsss_pool_state_t *p
      = dp_s415_pool (code, FC, (size_t)k, 0.4, threads);
  /* The same pool with no live view, for its output. */
  dp_async_dsss_pool_state_t *q
      = dp_s415_pool (code, FC, (size_t)k, 0.4, threads);
  const char *why  = NULL;
  dp_live_t  *live = dp__live_create_why (where, &why);
  DP_REQUIRE_MSG (p && q && live, why ? why : "no pool");
  const int    in_file = dp_live_path (live) != NULL;
  const double clock   = clock_read ();
  double      *a       = (double *)malloc (n * sizeof *a),
         *b            = (double *)malloc (n * sizeof *b);
  DP_REQUIRE (a && b);

  double   sum_a = 0.0, sum_b = 0.0, sum_c = 0.0;
  double   sum_sent = 0.0;
  size_t   got = 0, differ = 0, sent = 0;
  uint64_t sequence = 0;
  for (double t = 0.0; got < n && t < end_s; t += (double)push / FS)
    {
      DP_REQUIRE (dp_air_next (&s.air, s.x, push));
      const int held = all_locked (p);
      double    twin = 0.0;
      /* By the pool's groups: the pushes that fill one do no work. */
      const int first = (int)(at / p->group & 1u);
      if (first)
        twin = push_timed (q, s.x, push);
      const uint64_t t0 = jm_bench_now_ns ();
      (void)dp_async_dsss_pool_push (p, s.x, push);
      const uint64_t t1 = jm_bench_now_ns ();
      if (!control)
        {
          dp_async_dsss_pool_live (p, live);
          (void)dp_live_send (live);
        }
      const uint64_t t2  = jm_bench_now_ns ();
      const uint64_t was = sequence;
      sequence           = messages (live);
      at += push;
      if (told)
        {
          dp_live_make_due (live);
          dp_async_dsss_pool_live (p, live);
          (void)dp_live_send (live);
          look (&s, live, at - p->carry_len, told);
          sequence = messages (live);
        }
      if (!first)
        twin = push_timed (q, s.x, push);
      for (size_t i = 0; i < p->n_receivers; i++)
        differ += p->n_sym[i] != q->n_sym[i]
                  || memcmp (p->sym_buf + i * p->sym_cap,
                             q->sym_buf + i * q->sym_cap,
                             p->n_sym[i] * sizeof *p->sym_buf)
                         != 0;
      if (!held)
        continue;
      sum_a += a[got] = jm_bench_elapsed_sec (t0, t1) - clock;
      sum_c += twin - clock;
      if (sequence != was)
        {
          sent++;
          sum_sent += jm_bench_elapsed_sec (t1, t2) - clock;
        }
      sum_b += b[got++] = jm_bench_elapsed_sec (t1, t2) - clock;
    }
  DP_CHECK_MSG (got == n, "every signal was held for the whole run");
  DP_CHECK_MSG (differ == 0, "the live values change nothing in the pool");
  if (got)
    {
      qsort (a, got, sizeof *a, ascending);
      qsort (b, got, sizeof *b, ascending);
      printf (emit ? "%d,%zu,%d,%zu,%zu,%.2f,%.2f,%.3f,%.2f,%.3f,%.3f,%.3f,%"
                     "zu,%.1f\n"
                   : "| %9d | %7zu | %4d | %6zu | %6zu | %9.1f | %9.1f | "
                     "%9.3f | %9.1f | %6.2f %% | %5.3f | %5.1f %% | %4zu | "
                     "%7.1f |\n",
              k, push, in_file, got, differ, a[got / 2] * 1e6,
              a[got - 1] * 1e6, b[got / 2] * 1e6, b[got - 1] * 1e6,
              100.0 * sum_b / sum_a, clock * 1e6,
              100.0 * (sum_a / sum_c - 1.0), sent,
              sent ? 1e6 * sum_sent / (double)sent : 0.0);
    }
  free (a);
  free (b);
  dp_async_dsss_pool_destroy (p);
  dp_async_dsss_pool_destroy (q);
  dp_live_destroy (live);
  scene_free (&s);
  return 0;
}

/* A writer and a reader of one file at full speed. */
static int
half (void)
{
  char            path[512], say[1280];
  int             bad;
  dp_live_place_t w, r;
  snprintf (path, sizeof path, "%s/dp_live_half_%llu", dp_test_tmpdir (),
            (unsigned long long)dp_real_ns ());
  DP_REQUIRE (!dp__live_place_open (&w, path, 1, say, sizeof say, &bad));
  DP_REQUIRE (!dp__live_place_open (&r, path, 0, say, sizeof say, &bad));
  dp_live_race_t c = { .w = w.word, .r = r.word, .rounds = 1000000 };
  dp_live_race (&c);
  DP_CHECK (c.got > 0 && c.last && !c.torn && !c.back);
  printf ("#half\nsent,read,torn,back,last\n%llu,%zu,%zu,%zu,%d\n",
          (unsigned long long)c.rounds, c.got, c.torn, c.back, c.last);
  dp__live_place_close (&r);
  dp__live_place_close (&w);
  remove (path);
  return 0;
}

/* A message of ten receivers at every call, for `seconds`. */
static int
stall (const char *where, double seconds)
{
  enum
  {
    WORST = 5
  };
  double      worst[WORST] = { 0 }, sum = 0.0;
  size_t      n    = 0;
  const char *why  = NULL;
  dp_live_t  *live = dp__live_create_why (where, &why);
  DP_REQUIRE_MSG (live, why);
  char data[2 * OCTETS + 1];
  memset (data, 'a', sizeof data - 1);
  data[sizeof data - 1] = '\0';
  const uint64_t from   = jm_bench_now_ns ();
  while (jm_bench_elapsed_sec (from, jm_bench_now_ns ()) < seconds)
    {
      for (size_t i = 0; i < MOST; i++)
        {
          dp_live_t *at = dp_live_item (live, "rx", i);
          dp_live_set (at, "since", (double)n);
          dp_live_set_text (at, "frame.data", data);
        }
      const uint64_t t0 = jm_bench_now_ns ();
      DP_CHECK (dp__live_send_now (live) == DP_OK);
      double took = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
      sum += took;
      n++;
      for (int w = 0; w < WORST; w++)
        if (took > worst[w])
          {
            const double was = worst[w];
            worst[w]         = took;
            took             = was;
          }
    }
  const char *path = dp_live_path (live);
  printf ("%zu messages to %s, mean %.1f us; the longest, us:", n,
          path ? "a file" : "memory", 1e6 * sum / (double)n);
  for (int w = 0; w < WORST; w++)
    printf (" %.0f", worst[w] * 1e6);
  puts ("");
  dp_live_destroy (live);
  return 0;
}

int
main (int argc, char **argv)
{
  int         check = 0, emit = 0, hold = 0;
  const char *where = NULL;
  for (int i = 1; i < argc; i++)
    if (!strcmp (argv[i], "--check"))
      check = 1;
    else if (!strcmp (argv[i], "--emit"))
      emit = 1;
    else if (!strcmp (argv[i], "--control"))
      control = 1;
    else if (!strcmp (argv[i], "--stall"))
      hold = 1;
    else if (argv[i][0] == '-')
      {
        fprintf (stderr, "%s is no option of this program\n", argv[i]);
        return 2;
      }
    else
      where = argv[i];
  dp_dsss_gold_1023 (code);
  if (check)
    octets = 16;
  /* A run in CTest must not write to the file somebody is watching. */
  if (check && !where)
    where = "dp-live-check";
  if (hold)
    {
      if (stall (where, 60.0))
        return 1;
      DP_TEST_END ("validate_dp_live_cost");
    }
  if (emit)
    puts ("#cost\nreceivers,push,file,pushes,differ,push_us,push_worst_us,"
          "live_us,live_worst_us,share_pct,clock_us,twin_pct,sent,sent_us");
  else
    puts ("| receivers |  push n | file | pushes | differ | push us   | "
          "worst     | live us   | worst     | share    | clock | twin    | "
          "sent | sent us |");
  /* A code period, rounded up; sixteen, the pool's own group; and one size
     for a file. */
  static const size_t PUSH[] = { 3501, 56000, 65536 };
  told_t              told   = { 0 };
  for (int k = 1; k <= MOST; k += MOST - 1)
    for (size_t i = 0; i < 3; i++)
      {
        if (check && i != 1)
          continue;
        /* Long enough for a frame of each. */
        const double s = check ? 0.4 : 4.0;
        if (row (where, k, PUSH[i], (size_t)(s * FS / (double)PUSH[i]), emit,
                 check ? &told : NULL))
          return 1;
      }
  if (check)
    {
      /* A half-chip is where a look at the code phase would mislead. */
      DP_CHECK (told.n > 0 && told.frames > 0 && !told.wrong);
      DP_CHECK (told.chips < 0.5 && told.hz < 15.0);
      printf ("#told\nlooks,chips,hz,frames,wrong\n%zu,%.3f,%.2f,%zu,%zu\n",
              told.n, told.chips, told.hz, told.frames, told.wrong);
      if (half ())
        return 1;
    }
  if (emit)
    DP_TEST_EMIT_END ("validate_dp_live_cost");
  DP_TEST_END ("validate_dp_live_cost");
}
