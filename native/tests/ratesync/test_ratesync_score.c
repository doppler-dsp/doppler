/* test_ratesync_score.c -- rs_score() on records built by hand, where what
 * it must say is known. One short noiseless run (test_recorded()) holds
 * that rs_run() fills in what the scorer reads.
 *
 * The good record passes rs_score_held(). Each bad one differs from it in
 * one way and must fail, with the field that names it set. A steady offset
 * is the one that rs_score_held() doesn't judge: it must be in the rms.
 */
#include "dp_test.h"
#include "ratesync/ratesync_score_test.h"

#define N 400
#define FV 100
#define SETTLE 50
#define SYM0 7L

static double        pos[N];
static long          sym[N];
static double        ctrl[N];
static unsigned char state[N], valid[N];
static rs_rec_t      r;

#define IN0 ((FV + 1) * 8L) /* inputs taken when first valid */
#define CMAX 1e-2           /* the readout's range           */

/* Output i reads symbol SYM0 + i, +-0.01 of a symbol off, valid from FV. */
static void
good (void)
{
  r.pos      = pos;
  r.sym      = sym;
  r.state    = state;
  r.valid    = valid;
  r.ctrl     = ctrl;
  r.valid_in = IN0;
  r.lost_in  = 0;
  for (size_t i = 0; i < N; i++)
    {
      sym[i]   = SYM0 + (long)i;
      pos[i]   = (double)sym[i] + (i % 2 ? 0.01 : -0.01);
      state[i] = i < 50 ? RATESYNC_ACQUIRING : RATESYNC_TRACKING;
      valid[i] = i >= FV;
      ctrl[i]  = 1e-3;
    }
}

/* Outputs `from` on, moved by `d` symbols. */
static void
shift (size_t from, double d)
{
  for (size_t i = from; i < N; i++)
    {
      pos[i] += d;
      sym[i] = (long)floor (pos[i] + 0.5);
    }
}

static int
score (size_t n, long last, rs_score_t *o)
{
  (void)rs_score (&r, n, SETTLE, last, CMAX, o);
  return rs_score_held (o, &r, IN0, SYM0 + FV);
}

#define LAST (SYM0 + N - 1)

static void
test_error (void)
{
  rs_score_t o;

  good ();
  DP_CHECK (score (N, LAST, &o));
  DP_CHECK (o.first_valid == FV && o.n == N - FV - SETTLE);
  DP_CHECK_NEAR (o.rms, 0.01, 1e-12);
  DP_CHECK_NEAR (o.mean, 0.0, 1e-12);
  DP_CHECK_NEAR (o.worst, 0.01, 1e-12);

  /* a steady offset is in the rms, not removed as a mean */
  good ();
  shift (0, 0.05);
  DP_CHECK (score (N, LAST, &o));
  DP_CHECK_NEAR (o.mean, 0.05, 1e-12);
  DP_CHECK_NEAR (o.rms, sqrt (0.05 * 0.05 + 0.01 * 0.01), 1e-12);
}

static void
test_slips (void)
{
  rs_score_t o;

  /* one symbol skipped and one read twice: a slip each way, a symbol of
     error in the rms, and the wrong symbol at the end */
  for (int d = -1; d <= 1; d += 2)
    {
      good ();
      shift (300, (double)d);
      DP_CHECK (!score (N, LAST, &o));
      DP_CHECK (o.slips == 1 && o.whole == d);
      DP_CHECK_NEAR (o.worst, 1.01, 1e-12);
      DP_CHECK (o.rms > 0.5);
    }

  /* a slip and its reverse: the end is right, and it still fails */
  good ();
  shift (300, 1.0);
  shift (320, -1.0);
  DP_CHECK (!score (N, LAST, &o));
  DP_CHECK (o.slips == 2 && o.whole == 0);

  /* a slip inside the settling time counts, though its error isn't timed */
  good ();
  shift (FV + 10, 1.0);
  shift (FV + 12, -1.0);
  DP_CHECK (!score (N, LAST, &o));
  DP_CHECK (o.slips == 2);
  DP_CHECK_NEAR (o.rms, 0.01, 1e-12);

  /* a slip BEFORE the first valid output isn't one after it, but it starts
     the run on the wrong symbol: `first` fails it, and nothing else does */
  good ();
  shift (FV - 10, 1.0);
  DP_CHECK (!score (N, LAST + 1, &o));
  DP_CHECK (!o.slips && !o.lost && !o.whole && !o.missing);
  DP_CHECK (rs_score_held (&o, &r, IN0, -1));
}

static void
test_missing (void)
{
  rs_score_t o;

  /* an output lost from the middle of the record */
  good ();
  for (size_t i = 300; i + 1 < N; i++)
    {
      pos[i] = pos[i + 1];
      sym[i] = sym[i + 1];
    }
  DP_CHECK (!score (N - 1, LAST, &o));
  DP_CHECK (o.missing == 1 && o.slips == 1);

  /* the record ends one symbol early: no slip, one symbol missing */
  good ();
  DP_CHECK (!score (N - 1, LAST, &o));
  DP_CHECK (o.missing == 1 && !o.slips && !o.whole);
}

static void
test_state (void)
{
  rs_score_t o;

  /* one output not TRACKING, and one not valid, then back */
  good ();
  state[250] = RATESYNC_ACQUIRING;
  DP_CHECK (!score (N, LAST, &o));
  DP_CHECK (o.lost == 1);
  good ();
  valid[250] = 0;
  DP_CHECK (!score (N, LAST, &o));
  DP_CHECK (o.lost == 1 && o.first_valid == FV);

  /* a loss and return between two outputs, which no output shows */
  good ();
  r.lost_in = 1;
  DP_CHECK (!score (N, LAST, &o));
  DP_CHECK (!o.lost && !o.slips && !o.missing);

  /* late: one input past the limit fails, at it passes; and never valid */
  good ();
  DP_CHECK (score (N, LAST, &o));
  DP_CHECK (!rs_score_held (&o, &r, IN0 - 1, SYM0 + FV));
  r.valid_in = -1;
  DP_CHECK (!rs_score_held (&o, &r, IN0, SYM0 + FV));
  good ();
  for (size_t i = 0; i < N; i++)
    valid[i] = 0;
  DP_CHECK (!rs_score (&r, N, SETTLE, LAST, CMAX, &o));
  DP_CHECK (o.first_valid == -1);
  DP_CHECK (!rs_score_held (&o, &r, IN0, -1));

  /* nothing left to time after the settling time */
  good ();
  DP_CHECK (
      !rs_score (&r, FV + SETTLE, SETTLE, SYM0 + FV + SETTLE - 1, CMAX, &o));
  DP_CHECK (!rs_score_held (&o, &r, IN0, -1));
  DP_CHECK (
      rs_score (&r, FV + SETTLE + 1, SETTLE, SYM0 + FV + SETTLE, CMAX, &o));
  DP_CHECK (rs_score_held (&o, &r, IN0, -1));
}

/* rs_watch(): one valid flag after each input. */
static void
test_watch (void)
{
  const int in[] = { 0, 0, 1, 1, 0, 0, 1, 1 };
  rs_rec_t  w    = { 0 };
  w.valid_in     = -1;
  for (long i = 0; i < 8; i++)
    rs_watch (&w, i + 1, in[i]);
  DP_CHECK (w.valid_in == 3 && w.lost_in == 2);
  /* sampled every fourth input, as an output would, the loss is gone */
  rs_rec_t g = { 0 };
  g.valid_in = -1;
  for (long i = 3; i < 8; i += 4)
    rs_watch (&g, i + 1, in[i]);
  DP_CHECK (g.valid_in == 4 && g.lost_in == 0);
}

/* A timed output off the readout's range, NAN, or not recorded: counted,
   and not one that isn't timed. At the range's edge it is held. */
static void
test_readout_range (void)
{
  rs_score_t o;
  good ();
  ctrl[300] = CMAX;
  DP_CHECK (score (N, LAST, &o) && !o.unknown);
  ctrl[300] = CMAX * 1.0001;
  DP_CHECK (score (N, LAST, &o) && o.unknown == 1);
  ctrl[300] = NAN;
  DP_CHECK (score (N, LAST, &o) && o.unknown == 1);
  ctrl[300]             = 1e-3;
  ctrl[FV + SETTLE - 1] = 1.0;
  DP_CHECK (score (N, LAST, &o) && !o.unknown);
  r.ctrl = NULL;
  DP_CHECK (score (N, LAST, &o) && o.unknown == (long)o.n);
}

/* rs_run() records what rs_score() reads. The first valid output is the
   one the input count names, its symbols are due in turn, and the control
   is the loop's: 0 with the loop open, above 0 when it is closed from a
   start off the eye. */
static void
test_recorded (void)
{
  enum
  {
    M = 1200
  };
  static double        e[M], p[M], c[M];
  static long          k[M];
  static unsigned char st[M], va[M];
  rs_rec_t             w = { 0 };
  rs_run_t             q = { 0 };
  rs_score_t           o;
  w.e        = e;
  w.pos      = p;
  w.sym      = k;
  w.state    = st;
  w.valid    = va;
  w.ctrl     = c;
  q.pulse    = RATESYNC_PULSE_IANDD;
  q.sps      = 8.0;
  q.m        = 8;
  q.bn       = 0.005;
  q.seed     = 11u;
  q.detector = RATESYNC_TED_DERIVATIVE;
  q.seeded   = 1;
  q.start    = 0.05;
  DP_CHECK (rs_run (&q, M, &w));
  DP_CHECK (rs_score (&w, M, SETTLE, k[M - 1], INFINITY, &o));
  DP_CHECK (o.first_valid > 0 && o.first_valid < M - SETTLE);
  DP_CHECK (!o.slips && !o.missing && !o.unknown && w.lost_in == 0);
  /* outputs are 8 inputs apart, after the cascade's delay: the count is
     near that output's, not the run's end or its start */
  DP_CHECK (w.valid_in > 8 * (o.first_valid - 2)
            && w.valid_in < 8 * (o.first_valid + 12));
  int moved = 0, bad = 0;
  for (size_t i = 0; i < M; i++)
    {
      moved += c[i] > 0.0;
      bad += !(c[i] >= 0.0);
    }
  DP_CHECK (moved > M / 2 && !bad);
  /* one declaration from unlocked and no drop: one change of the flag */
  DP_CHECK (w.locked_at >= 0 && w.flips == 1);
  q.bn    = 0.0;
  q.start = 0.0;
  DP_CHECK (rs_run (&q, M, &w));
  moved = 0;
  for (size_t i = 0; i < M; i++)
    moved += c[i] != 0.0;
  DP_CHECK (!moved);
}

/* Jumps before the first valid output are counted there and nowhere else. */
static void
test_early (void)
{
  rs_score_t o;
  good ();
  DP_CHECK (score (N, LAST, &o) && !o.early);
  shift (FV - 10, 1.0);
  (void)score (N, LAST + 1, &o);
  DP_CHECK (o.early == 1 && !o.slips);
  good ();
  shift (FV + 10, 1.0);
  (void)score (N, LAST + 1, &o);
  DP_CHECK (!o.early && o.slips == 1);
}

/* The data says where the run ended. A readout one symbol out from its
   first output has no slip and no error: only the data shows it. */
static void
test_end (void)
{
  static signed char dec[N], tru[N + 1];
  uint32_t           g = 3u;
  for (size_t i = 0; i <= N; i++)
    tru[i] = (signed char)dp_bit (&g);
  good ();
  r.dec   = dec;
  r.truth = tru;
  for (size_t i = 0; i < N; i++)
    dec[i] = tru[i];
  DP_CHECK (rs_end_held (&r, N, 200) && !rs_end_errors (&r, N, 200));
  r.truth = tru + 1;
  DP_CHECK (!rs_end_held (&r, N, 200));
  /* a quarter wrong is held, one more isn't; the rest of the run isn't
     counted */
  r.truth = tru;
  for (size_t i = 0; i < 50; i++)
    dec[N - 1 - i] = (signed char)-dec[N - 1 - i];
  dec[0] = (signed char)-dec[0];
  DP_CHECK (rs_end_held (&r, N, 200) && rs_end_errors (&r, N, 200) == 50);
  dec[N - 51] = (signed char)-dec[N - 51];
  DP_CHECK (!rs_end_held (&r, N, 200));
  DP_CHECK (!rs_end_held (&r, 199, 200));
}

/* The scored average against the preset one. Leaving out the share the
   limit was made for, at its worst, is on the limit; more is over it. */
static void
test_level (void)
{
  static double es[1000];
  rs_rec_t      w = { 0 };
  rs_level_t    o;
  w.es = es;
  for (int out = 100; out <= 200; out += 100)
    {
      double sum = 0.0;
      for (int k = 0; k < 1000; k++)
        sum += es[k] = k < out ? 8.0 : 7.0;
      w.es_avg = sum / 1000.0;
      DP_CHECK (rs_level (&w, out, 999, &o));
      DP_CHECK_NEAR (o.avg, 7.0, 1e-12);
      DP_CHECK_NEAR (o.diff_db, -rs_level_tol_db (out, 1000.0, 8.0), 1e-9);
      DP_CHECK (
          (fabs (o.diff_db) <= rs_level_tol_db (100.0, 1000.0, 8.0) + 1e-9)
          == (out == 100));
    }
  /* a change in the run is in its range, where the average hides it */
  for (int k = 0; k < 1000; k++)
    es[k] = k < 500 ? 8.0 : 7.0;
  w.es_avg = 7.5;
  DP_CHECK (rs_level (&w, 0, 999, &o));
  DP_CHECK_NEAR (o.diff_db, 0.0, 1e-12);
  DP_CHECK (o.lo == 7.0 && o.hi == 8.0);
  DP_CHECK (!rs_level (&w, 995, 999, &o));
  DP_CHECK (!rs_level (&w, -1, 999, &o));
}

/* Each branch of the verdict, each beside the case just across from it. */
static void
test_verdict (void)
{
  const double lim = 0.0159, b = 3.18e-4, t = 1.8946; /* 7 degrees */
  double       ms[8], rms, lo, hi;
#define SAME(x)                                                               \
  for (int i = 0; i < 8; i++)                                                 \
  ms[i] = (x) * (x)
#define VERDICT(unk) rs_verdict (ms, 8, unk, t, b, lim, &rms, &lo, &hi)
  SAME (lim - b - 1e-7);
  DP_CHECK (VERDICT (0) == RS_PASS);
  DP_CHECK_NEAR (rms, lim - b - 1e-7, 1e-12);
  DP_CHECK (VERDICT (1) == RS_UNDECIDED);
  SAME (lim - b + 1e-7); /* passes without b */
  DP_CHECK (VERDICT (0) == RS_UNDECIDED);
  SAME (lim + b - 1e-7); /* fails without b */
  DP_CHECK (VERDICT (0) == RS_UNDECIDED);
  SAME (lim + b + 1e-7);
  DP_CHECK (VERDICT (0) == RS_FAIL);
  DP_CHECK (VERDICT (1) == RS_UNDECIDED);
  /* signals that differ: the bounds by hand. Their mean passes, their
     upper bound doesn't */
  for (int i = 0; i < 8; i++)
    ms[i] = (i % 2 ? 1.5 : 0.5) * 0.015 * 0.015;
  const double h = t * sqrt (2.0 / 7.0) / sqrt (8.0);
  DP_CHECK (VERDICT (0) == RS_UNDECIDED);
  DP_CHECK_NEAR (rms, 0.015, 1e-12);
  DP_CHECK_NEAR (hi, 0.015 * sqrt (1.0 + h), 1e-12);
  DP_CHECK_NEAR (lo, 0.015 * sqrt (1.0 - h), 1e-12);
  DP_CHECK (rms + b <= lim);
  ms[3] = NAN;
  DP_CHECK (VERDICT (0) == RS_UNDECIDED);
  DP_CHECK (rs_verdict (ms, 1, 0, t, b, lim, &rms, &lo, &hi) == RS_UNDECIDED);
#undef VERDICT
#undef SAME
}

int
main (void)
{
  test_early ();
  test_end ();
  test_level ();
  test_verdict ();
  test_recorded ();
  test_watch ();
  test_readout_range ();
  test_error ();
  test_slips ();
  test_missing ();
  test_state ();
  DP_TEST_END ("test_ratesync_score");
}
