/* test_ratesync_readout.c -- where rs_strobe_read() says a symbol was read,
 * against a truth that doesn't use it: a slow tone.
 *
 * The cascade's filters are symmetric, so an output read at input instant
 * `t` carries exp(j w t) at the tone's own phase there, times a real gain.
 * The returned symbol's phase over `w` is where it was read, to a whole
 * tone period, which is far longer than any error judged here.
 *
 * The loop is open (bn 0) and the control is written before each input.
 * That is how a symbol comes to be the first, second, third or fourth
 * output of one input: a steered rate near 4 makes four. Only a transient
 * does that in use, but the readout has to be right in one.
 *
 * Bounds, set before anything was measured:
 *   - at the nominal rate and up to 1% off it: 1.59e-4 symbol, 1% of the
 *     0.0159 symbol rms the RateSync harness judges;
 *   - steered to the converter's limit: 1/16 of an input, a quarter of the
 *     closest two outputs there.
 *
 * Controls: one output out, one input out and one symbol out must each miss
 * the bound that held, and so must the readout taken AFTER the step, which
 * is the next output's and not the symbol's. Each of the four places must
 * have been reached, or the test fails.
 *
 * What this doesn't show: a readout error in a state the test doesn't
 * reach, or one that grows slowly over a longer stream than this one.
 */
#include "dp_test.h"
#include "ratesync/ratesync_settle_test.h"

#include <math.h>
#include <stdio.h>

#define TWO_PI 6.283185307179586476925
#define SPS 8.0
#define W (TWO_PI / 4096.0) /* the tone: one cycle in 4096 inputs */
#define FINE (1.59e-4 * SPS)
#define COARSE (1.0 / 16.0)

/* `x` less the nearest whole tone period, in inputs. */
static double
wrap (double x)
{
  const double per = TWO_PI / W;
  return x - per * floor (x / per + 0.5);
}

typedef struct
{
  double worst;    /* |readout - tone|, inputs                   */
  double out, in1; /* the least miss one output, one input out   */
  double sym;      /* ... one symbol out                         */
  double after;    /* ... the readout taken after the step       */
  long   n[4];     /* symbols that were the 1st .. 4th output    */
} seen_t;

/* Open loop at control `c`, after the cascade has filled. */
static int
run (int ted, double c, seen_t *o)
{
  dp_ratesync_state_t *s = dp_ratesync_create (SPS, RATESYNC_PULSE_IANDD, 0.35,
                                               8, 8, 1024, 0.0, 0.707, ted);
  if (!s)
    return 0;
  o->worst = 0.0;
  o->out = o->in1 = o->sym = o->after = INFINITY;
  memset (o->n, 0, sizeof o->n);
  for (long i = 0; i < 40000; i++)
    {
      s->loop.ctrl = c;
      const double per
          = s->decim / fmin (s->loop.term_rate + c, s->mf->ctrl_rate_max);
      size_t       ahead;
      const double at = rs_strobe_read (s, &ahead);
      float _Complex y;
      const float _Complex x
          = (float)cos (W * (double)i) + (float)sin (W * (double)i) * I;
      if (!ratesync_step (s, x, &y) || i < 2000)
        continue;
      const double tone = (double)cargf (y) / W;
      const double e    = fabs (wrap (at - tone));
      const double late = fabs (wrap (dp_ratesync_next_read (s) - tone));
      if (ahead < 4u)
        o->n[ahead]++;
      o->worst = fmax (o->worst, e);
      for (int sg = -1; sg <= 1; sg += 2)
        {
          o->out = fmin (o->out, fabs (wrap (at + sg * per - tone)));
          o->in1 = fmin (o->in1, fabs (wrap (at + sg - tone)));
          o->sym = fmin (o->sym, fabs (wrap (at + sg * SPS - tone)));
        }
      o->after = fmin (o->after, late);
    }
  dp_ratesync_destroy (s);
  return 1;
}

static void
held (const char *what, int ted, double c, double bound, long place[4])
{
  seen_t o;
  DP_CHECK (run (ted, c, &o));
  printf ("  %-10s ctrl %+7.3f: worst %.3e inputs (bound %.3e); 1st..4th "
          "%ld %ld %ld %ld\n",
          what, c, o.worst, bound, o.n[0], o.n[1], o.n[2], o.n[3]);
  DP_CHECK (o.worst <= bound);
  DP_CHECK (o.out > bound);
  DP_CHECK (o.in1 > bound);
  DP_CHECK (o.sym > bound);
  DP_CHECK (o.after > bound);
  for (int k = 0; k < 4; k++)
    place[k] += o.n[k];
}

int
main (void)
{
  const int    teds[]   = { RATESYNC_TED_GARDNER, RATESYNC_TED_DERIVATIVE };
  const char  *names[]  = { "gardner", "derivative" };
  const double fine[]   = { 0.0, 1e-6, -1e-6, 1e-3, -1e-3, 1e-2, -1e-2 };
  const double coarse[] = { 0.37, 1.31, 2.17, 2.63, 2.95, 7.0 };
  for (int d = 0; d < 2; d++)
    {
      long place[4] = { 0 };
      for (size_t i = 0; i < sizeof fine / sizeof *fine; i++)
        held (names[d], teds[d], fine[i], FINE, place);
      for (size_t i = 0; i < sizeof coarse / sizeof *coarse; i++)
        held (names[d], teds[d], coarse[i], COARSE, place);
      for (int k = 0; k < 4; k++)
        DP_CHECK (place[k] > 100);
    }
  DP_TEST_END ("test_ratesync_readout");
}
