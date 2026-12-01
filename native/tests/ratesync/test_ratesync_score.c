/* test_ratesync_score.c -- rs_score() on records built by hand, where what
 * it must say is known. No loop and no signal runs here.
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
static unsigned char state[N], valid[N];

/* Output i reads symbol SYM0 + i, +-0.01 of a symbol off, valid from FV. */
static void
good (void)
{
  for (size_t i = 0; i < N; i++)
    {
      sym[i]   = SYM0 + (long)i;
      pos[i]   = (double)sym[i] + (i % 2 ? 0.01 : -0.01);
      state[i] = i < 50 ? RATESYNC_ACQUIRING : RATESYNC_TRACKING;
      valid[i] = i >= FV;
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
  (void)rs_score (pos, sym, state, valid, n, SETTLE, last, o);
  return rs_score_held (o, sym, FV, SYM0 + FV);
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
  DP_CHECK (rs_score_held (&o, sym, FV, -1));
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

  /* a false start: valid one output late for the limit, and never valid */
  good ();
  valid[FV] = 0;
  (void)score (N, LAST, &o);
  DP_CHECK (o.first_valid == FV + 1 && !o.lost);
  DP_CHECK (!rs_score_held (&o, sym, FV, SYM0 + FV + 1));
  DP_CHECK (rs_score_held (&o, sym, FV + 1, SYM0 + FV + 1));
  good ();
  for (size_t i = 0; i < N; i++)
    valid[i] = 0;
  DP_CHECK (!rs_score (pos, sym, state, valid, N, SETTLE, LAST, &o));
  DP_CHECK (o.first_valid == -1);
  DP_CHECK (!rs_score_held (&o, sym, FV, -1));

  /* nothing left to time after the settling time */
  good ();
  DP_CHECK (!rs_score (pos, sym, state, valid, FV + SETTLE, SETTLE,
                       SYM0 + FV + SETTLE - 1, &o));
  DP_CHECK (!rs_score_held (&o, sym, FV, -1));
  DP_CHECK (rs_score (pos, sym, state, valid, FV + SETTLE + 1, SETTLE,
                      SYM0 + FV + SETTLE, &o));
  DP_CHECK (rs_score_held (&o, sym, FV, -1));
}

int
main (void)
{
  test_error ();
  test_slips ();
  test_missing ();
  test_state ();
  DP_TEST_END ("test_ratesync_score");
}
