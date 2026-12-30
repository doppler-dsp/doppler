/*
 * test_adr_frames.c -- the frames the async receiver reads from its symbols
 * (doppler#4214): the ones that were sent, with the place each began at,
 * however the input is cut, over a save and over a lost signal.
 *
 * The signal is the 415.1-B-1 point's, at 2.2 GHz and an Es/N0 where no bit
 * is wrong, with frames of our own: short ones of several lengths, so that a
 * run of 2 s holds many. What was sent is known bit for bit, and where on the
 * input it sits comes from the scene (dp_air_truth()).
 */
#include "doppler/async_dsss_receiver/async_dsss_receiver_private.h"
#include "doppler/ccsds_tm/ccsds_tm_frame.h"
#include "dp_dsss_test.h"
#include "dp_gap_frame_test.h"
#include "dp_rng_test.h"
#include "dp_s415_test.h"
#include "dp_test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FC DP_CCSDS_415_FC_LO
#define FS DP_CCSDS_415_FS
#define N_IN ((size_t)(2.0 * FS))
#define N_SENT 40u
#define PERIOD_MAX                                                            \
  2048u /* bits: a period of the longest data sent, 64 octets */

/* What is sent: N_SENT periods one behind the other. */
typedef struct
{
  uint8_t *bits;
  size_t   n_bits;
  size_t   marker[N_SENT]; /* where each one's marker begins, a bit index  */
  size_t   octets[N_SENT];
  uint8_t  data[N_SENT][8 * 64];
} sent_t;

static void
make_sent (sent_t *s, uint32_t seed)
{
  static const size_t octets[] = { 8, 1, 40, 17, 64 };
  memset (s, 0, sizeof *s);
  s->bits = dp_xmalloc (N_SENT * (size_t)PERIOD_MAX);
  for (size_t k = 0; k < N_SENT; k++)
    {
      s->octets[k] = octets[k % 5u];
      for (size_t i = 0; i < 8u * s->octets[k]; i++)
        s->data[k][i] = dp_bit (&seed) < 0;
      s->marker[k]
          = s->n_bits + DP_CCSDS_415_CODE_ONLY_SYM + DP_CCSDS_415_ACQ_BITS;
      const size_t n
          = dp_ccsds_415_period (NULL, s->data[k], s->octets[k],
                                 s->bits + s->n_bits, PERIOD_MAX, NULL, NULL);
      DP_CHECK (n > 0);
      s->n_bits += n;
    }
}

/* The frames a run gave out, their data, and its counts. */
typedef struct
{
  dp_frame_reader_row_t row[2 * N_SENT];
  uint8_t               data[2 * N_SENT][8 * 64];
  size_t                n;
  size_t                good, bad;
} got_t;

static uint8_t code[1023];

static dp_async_dsss_receiver_state_t *
new_rx (const dp_wfm_frame_desc_t *frame)
{
  const char                     *why = NULL;
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create_ccsds415 (
      code, DP_CCSDS_415_SF, FC, DP_CCSDS_415_FADE_HOLD_S, true, FS, true,
      DP_CCSDS_415_SYM_TEST, frame, -1, 0, 0.0, &why);
  DP_CHECK (rx != NULL && !why);
  return rx;
}

/* The rows of the last steps(), added to `g`. */
static void
take (const dp_async_dsss_receiver_state_t *rx, got_t *g)
{
  const size_t room = sizeof g->row / sizeof *g->row - g->n;
  const size_t n = dp_async_dsss_receiver_frames (rx, 0, g->row + g->n, room);
  DP_CHECK (n == dp_async_dsss_receiver_frames_max_out (rx));
  for (size_t i = 0; i < n; i++)
    {
      const size_t bits = dp_async_dsss_receiver_frame_data (
          rx, i, g->data[g->n + i], sizeof g->data[0], NULL);
      DP_CHECK (bits == g->row[g->n + i].data_bits);
    }
  g->n += n;
  g->good = dp_async_dsss_receiver_get_good_frames (rx);
  g->bad  = dp_async_dsss_receiver_get_bad_frames (rx);
}

/* The input in calls: `cut` 0 is a steady 65,536 samples, else each call's
   length is drawn from that seed, 1 to 200,000 samples, one in four of them
   into room for a single symbol. With `saves`, every so many calls the
   receiver is saved, thrown away, and a new one goes on. Every symbol it
   gives is kept in `sym` when that is not NULL. With `turned` 0 the receiver
   does not put the symbols' sign right by the code-only gap. */
static void
run (const float _Complex *x, size_t len, int turned, uint32_t cut,
     size_t saves, float _Complex *sym, size_t *n_sym, got_t *g)
{
  dp_async_dsss_receiver_state_t *rx = new_rx (dp_ccsds_415_frame_default ());
  if (!turned)
    DP_CHECK (dp_async_dsss_receiver_configure_reference (rx, 0) == DP_OK);
  static float _Complex out[1 << 16];
  memset (g, 0, sizeof *g);
  size_t calls = 0, at = 0, ns = 0;
  while (at < len)
    {
      size_t n = 65536, room = 1 << 16;
      if (cut)
        {
          n = 1u + dp_xs32 (&cut) % 200000u;
          if (dp_xs32 (&cut) % 4u == 0)
            {
              n    = 1u + n % 3000u;
              room = 1;
            }
        }
      if (n > len - at)
        n = len - at;
      const size_t made
          = dp_async_dsss_receiver_steps (rx, x + at, n, out, room);
      at += dp_async_dsss_receiver_get_consumed (rx);
      if (sym)
        memcpy (sym + ns, out, made * sizeof *out);
      ns += made;
      take (rx, g);
      if (saves && ++calls % saves == 0)
        {
          void *blob = dp_xmalloc (dp_async_dsss_receiver_state_bytes (rx));
          dp_async_dsss_receiver_get_state (rx, blob);
          dp_async_dsss_receiver_destroy (rx);
          rx = new_rx (dp_ccsds_415_frame_default ());
          DP_CHECK (dp_async_dsss_receiver_set_state (rx, blob) == DP_OK);
          free (blob);
        }
    }
  if (n_sym)
    *n_sym = ns;
  dp_async_dsss_receiver_destroy (rx);
}

static int
same (const got_t *a, const got_t *b)
{
  if (a->n != b->n || a->good != b->good || a->bad != b->bad)
    return 0;
  for (size_t i = 0; i < a->n; i++)
    if (memcmp (&a->row[i], &b->row[i], sizeof a->row[i]) != 0
        || memcmp (a->data[i], b->data[i], (size_t)a->row[i].data_bits) != 0)
      return 0;
  return 1;
}

static dp_air_emitter_t
emitter (const sent_t *s, double esn0_db)
{
  dp_air_emitter_t e = dp_s415_emitter (
      code, FC, 700.0, 5.0, dp_ccsds_415_cn0 (esn0_db, DP_CCSDS_415_SYM_TEST),
      DP_S415_START_ON_EDGE, 7u);
  e.code_only_sym = 0;
  e.frame_sym     = 0;
  e.bits          = s->bits;
  e.n_bits        = s->n_bits;
  return e;
}

static int
check_one_signal (void)
{
  static sent_t s;
  static got_t  ref, got;
  make_sent (&s, 11u);
  const dp_air_emitter_t e   = emitter (&s, 14.0);
  float _Complex        *x   = dp_xmallocn (N_IN, sizeof *x);
  float _Complex        *sym = dp_xmallocn (N_IN / 1000u, sizeof *sym);
  dp_air_t               air;
  DP_REQUIRE (dp_air_init (&air, &e, 1, FS,
                           dp_ccsds_415_cn0 (14.0, DP_CCSDS_415_SYM_TEST), 99u,
                           N_IN));
  DP_REQUIRE (dp_air_next (&air, x, N_IN));

  size_t n_sym = 0;
  run (x, N_IN, 1, 0, 0, sym, &n_sym, &ref);
  printf ("  %zu frames good, %zu bad\n", ref.good, ref.bad);

  /* From the first one given out to the last: every frame sent, in order,
     whole, and where it was sent. */
  DP_REQUIRE (ref.n >= 5 && ref.good == ref.n && ref.bad == 0);
  size_t first = 0;
  while (
      first < N_SENT
      && !(ref.row[0].data_bits == 8u * s.octets[first]
           && memcmp (ref.data[0], s.data[first], 8u * s.octets[first]) == 0))
    first++;
  DP_REQUIRE (first + ref.n <= N_SENT);
  const double cps   = e.chip_rate / e.sym_rate;
  double       worst = 0.0, early = 0.0;
  for (size_t i = 0; i < ref.n; i++)
    {
      const size_t                 k = first + i;
      const dp_frame_reader_row_t *r = &ref.row[i];
      DP_CHECK (r->passed == 1 && r->data_bits == 8u * s.octets[k]
                && memcmp (ref.data[i], s.data[k], 8u * s.octets[k]) == 0);
      /* the symbol on the air at that sample, and samples a symbol */
      const double at = dp_air_truth (&air, 0, r->at).tx_chips / cps;
      const double d  = (at - (double)s.marker[k]) * FS / e.sym_rate;
      if (r->at < (uint64_t)(0.5 * FS))
        early = fmax (early, fabs (d));
      else
        worst = fmax (worst, fabs (d));
    }
  printf ("  a frame's place is at most %.0f samples off, %.0f in the first "
          "0.5 s\n",
          worst, early);
  /* The timing loop's own scatter is under 2 % of a symbol here once it has
     settled. A twentieth tells that from a symbol or half of one. While it
     pulls in it is off by more, and never by half a symbol. */
  DP_CHECK (early < 0.5 * FS / e.sym_rate);
  DP_CHECK (worst < 0.05 * FS / e.sym_rate);

  /* However the input is cut, and over a save every few calls. */
  run (x, N_IN, 1, 5u, 0, NULL, NULL, &got);
  DP_CHECK_MSG (same (&ref, &got), "any cut of the input gives the same");
  run (x, N_IN, 1, 0, 3, NULL, NULL, &got);
  DP_CHECK_MSG (same (&ref, &got), "so does a save every 3 calls");
  run (x, N_IN, 1, 6u, 7, NULL, NULL, &got);
  DP_CHECK_MSG (same (&ref, &got), "and both together");

  /* The other sign: the same frames, each inverted the other way. */
  for (size_t i = 0; i < N_IN; i++)
    x[i] = -x[i];
  run (x, N_IN, 1, 0, 0, NULL, NULL, &got);
  DP_CHECK (got.n == ref.n && ref.n > 0
            && got.row[0].inverted != ref.row[0].inverted);
  for (size_t i = 0; i < got.n; i++)
    got.row[i].inverted ^= 1u;
  DP_CHECK_MSG (same (&ref, &got), "and the same frames when it is inverted");

  /* A reader of one's own, given the symbols as they were demodulated, finds
     the same ones with the same sign. */
  run (x, N_IN, 0, 0, 0, sym, &n_sym, &got);
  DP_CHECK (got.n == ref.n);
  dp_frame_reader_state_t *own = dp_frame_reader_create (
      dp_ccsds_415_frame_default (), -1, 0, 0.0, NULL);
  uint8_t *bits = dp_xmalloc (n_sym);
  for (size_t i = 0; i < n_sym; i++)
    bits[i] = crealf (sym[i]) < 0.0f;
  DP_CHECK (dp_frame_reader_push (own, bits, n_sym) == ref.n);
  DP_CHECK (dp_frame_reader_get_good_frames (own) == ref.good);
  for (size_t i = 0; i < ref.n; i++)
    {
      uint8_t d[8 * 64];
      DP_CHECK (dp_frame_reader_frame_data (own, i, d, sizeof d, NULL)
                    == ref.row[i].data_bits
                && memcmp (d, ref.data[i], (size_t)ref.row[i].data_bits) == 0);
      dp_frame_reader_row_t row[2 * N_SENT];
      DP_REQUIRE (dp_frame_reader_frames (own, 0, row, 2 * N_SENT) == ref.n);
      DP_CHECK (row[i].inverted == got.row[i].inverted);
    }
  dp_frame_reader_destroy (own);
  free (bits);
  free (sym);
  free (x);
  free (s.bits);
  dp_air_free (&air);
  return 0;
}

/* The longest frame there is, with the whole Doppler of a pass on it: 20 parts
   in a million, by which a symbol is shorter. Its place is as good as that of
   a short one. Counted back in symbols of the nominal length, it is a fifth of
   a symbol off, which is worked out here as the failing case. */
static int
check_long_frame (void)
{
  enum
  {
    OCTETS = 1017,
    HAS    = 3
  };
  const double ppm = 20.0, limit = 0.05;
  const size_t period
      = DP_CCSDS_415_CODE_ONLY_SYM + DP_CCSDS_415_ACQ_BITS + 16u + 8u * 1024u;
  uint8_t *bits = dp_xmalloc (HAS * period), data[8 * OCTETS];
  uint32_t seed = 31u;
  for (size_t k = 0; k < HAS; k++)
    {
      for (size_t i = 0; i < sizeof data; i++)
        data[i] = dp_bit (&seed) < 0;
      DP_REQUIRE (dp_ccsds_415_period (NULL, data, OCTETS, bits + k * period,
                                       period, NULL, NULL)
                  == period);
    }
  sent_t           none = { .bits = bits, .n_bits = HAS * period };
  dp_air_emitter_t e    = emitter (&none, 14.0);
  e.f0_hz               = ppm * 1e-6 * FC;
  e.rate_hz_s           = 0.0;

  const char                     *why = NULL;
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create_ccsds415 (
      code, DP_CCSDS_415_SF, FC, DP_CCSDS_415_FADE_HOLD_S, true, FS, false,
      DP_CCSDS_415_SYM_TEST, dp_ccsds_415_frame_default (), -1, 0, 0.0, &why);
  DP_REQUIRE (rx != NULL);
  static float _Complex x[1 << 16], out[1 << 16];
  const size_t block = 1u << 16;
  dp_air_t     air;
  DP_REQUIRE (dp_air_init (&air, &e, 1, FS,
                           dp_ccsds_415_cn0 (14.0, DP_CCSDS_415_SYM_TEST), 5u,
                           block));
  const double cps = e.chip_rate / e.sym_rate;
  const size_t n   = (size_t)((double)(HAS * period) / e.sym_rate * FS);
  size_t       got = 0;
  for (size_t at = 0; at < n; at += block)
    {
      DP_REQUIRE (dp_air_next (&air, x, block));
      (void)dp_async_dsss_receiver_steps (rx, x, block, out, block);
      dp_frame_reader_row_t r;
      if (!dp_async_dsss_receiver_frames (rx, 0, &r, 1))
        continue;
      const double is = dp_air_truth (&air, 0, r.at).tx_chips / cps;
      const double was
          = (double)DP_CCSDS_415_CODE_ONLY_SYM + (double)DP_CCSDS_415_ACQ_BITS;
      const double off     = remainder (is - was, (double)period);
      const double nominal = ppm * 1e-6 * (double)r.n_bits;
      printf ("  %zu octets, not compensated: %.3f symbol off; counted in "
              "nominal symbols %.3f more\n",
              (size_t)r.data_bits / 8u, off, nominal);
      DP_CHECK (r.data_bits == 8u * OCTETS);
      DP_CHECK_MSG (fabs (off) < limit, "a long frame's place");
      DP_CHECK_MSG (nominal - fabs (off) > limit, "the failing case");
      got++;
    }
  DP_CHECK (got >= 1);
  dp_air_free (&air);
  dp_async_dsss_receiver_destroy (rx);
  free (bits);
  return 0;
}

/* The signal goes in the middle of a frame, and another comes later. The
   frame that was cut counts as bad, the counts go on, and the second signal's
   frames come out. Then a reset forgets it all. */
static int
check_lost_signal (void)
{
  static sent_t s[2];
  static got_t  got;
  make_sent (&s[0], 21u);
  make_sent (&s[1], 22u);
  dp_air_emitter_t e[2] = { emitter (&s[0], 14.0), emitter (&s[1], 14.0) };
  /* in the data of the sixth frame, one of 8 octets */
  e[0].off_s = ((double)s[0].marker[5] + 60.0) / e[0].sym_rate;
  e[1].lag_s = e[0].off_s + 0.5;
  e[1].f0_hz = -400.0;
  dp_air_t     air;
  const size_t block = 1u << 16;
  DP_REQUIRE (dp_air_init (&air, e, 2, FS,
                           dp_ccsds_415_cn0 (14.0, DP_CCSDS_415_SYM_TEST), 7u,
                           block));
  dp_async_dsss_receiver_state_t *rx = new_rx (dp_ccsds_415_frame_default ());
  static float _Complex x[1 << 16], out[1 << 16];
  memset (&got, 0, sizeof got);
  size_t       good_1 = 0, lost = 0;
  int          was = 0;
  const size_t n   = (size_t)((e[1].lag_s + 1.6) * FS);
  for (size_t at = 0; at < n; at += block)
    {
      DP_REQUIRE (dp_air_next (&air, x, block));
      (void)dp_async_dsss_receiver_steps (rx, x, block, out, block);
      take (rx, &got);
      const int tr = rx->state == DP_ASYNC_DSSS_RX_TRACKING;
      if (was && !tr && !lost++)
        {
          good_1 = got.good;
          printf ("  let go: %zu good, %zu bad\n", got.good, got.bad);
          DP_CHECK_MSG (got.bad >= 1, "the frame that was cut is a bad one");
        }
      was = tr;
    }
  printf ("  at the end: %zu good, %zu bad\n", got.good, got.bad);
  DP_CHECK (lost >= 1 && good_1 >= 1);
  DP_CHECK_MSG (got.good >= good_1 + 2, "the next signal's frames are read");
  DP_CHECK (got.good == got.n);
  for (size_t i = 0; i < got.n; i++)
    {
      const sent_t *w     = &s[i >= good_1];
      int           found = 0;
      for (size_t k = 0; k < N_SENT; k++)
        found |= got.row[i].data_bits == 8u * w->octets[k]
                 && memcmp (got.data[i], w->data[k], 8u * w->octets[k]) == 0;
      DP_CHECK_MSG (found, "every frame given out was sent");
    }
  const dp_rate_interval_t f = dp_async_dsss_receiver_fer (rx);
  DP_CHECK (f.errors == got.bad && f.symbols == got.good + got.bad);

  dp_async_dsss_receiver_reset (rx);
  DP_CHECK (dp_async_dsss_receiver_get_good_frames (rx) == 0
            && dp_async_dsss_receiver_get_bad_frames (rx) == 0
            && dp_async_dsss_receiver_frames_max_out (rx) == 0);
  dp_async_dsss_receiver_destroy (rx);
  dp_air_free (&air);
  free (s[0].bits);
  free (s[1].bits);
  return 0;
}

/* What is refused, with the receiver as it was. */
static int
check_refusals (void)
{
  const dp_wfm_frame_desc_t      *frame = dp_ccsds_415_frame_default ();
  const char                     *why   = NULL;
  dp_async_dsss_receiver_state_t *rx    = new_rx (frame);

  /* a code over the marker */
  dp_wfm_frame_desc_t     coded;
  uint8_t                 info[8 * 223] = { 0 };
  dp_ccsds_tm_frame_cfg_t cfg
      = { .rs_depth = 1, .randomise = 1, .attach_asm = 1, .convolutional = 1 };
  DP_REQUIRE (dp_ccsds_tm_frame_describe (&cfg, 223, info, &coded) == 0);
  DP_CHECK (dp__async_dsss_receiver_set_frame (rx, &coded, -1, 0, 0.0, &why)
                == DP_ERR_INVALID
            && why && strstr (why, "frame=None") && strstr (why, "Viterbi"));
  /* what the reader refuses, in its own words */
  why = NULL;
  DP_CHECK (dp__async_dsss_receiver_set_frame (rx, frame, 9, 0, 0.0, &why)
                == DP_ERR_INVALID
            && why && strstr (why, "half the marker"));

  /* a state saved with another frame, or with none */
  dp_ccsds_415_frame_t     other;
  dp_ccsds_415_frame_cfg_t c = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  DP_REQUIRE (dp_ccsds_415_frame_desc (&other, &c, 1, NULL) == 0);
  other.start[5] ^= 1u; /* the same size, another marker */
  dp_async_dsss_receiver_state_t *with = new_rx (&other.desc);
  dp_async_dsss_receiver_state_t *none = new_rx (NULL);
  const size_t                    n = dp_async_dsss_receiver_state_bytes (rx);
  printf ("  state: %zu bytes, %zu with no frame\n", n,
          dp_async_dsss_receiver_state_bytes (none));
  DP_REQUIRE (n == dp_async_dsss_receiver_state_bytes (with));
  uint8_t *was = dp_xmalloc (n), *now = dp_xmalloc (n);
  static float _Complex x[4096], out[64];
  for (size_t i = 0; i < 4096; i++)
    x[i] = 1.0f;
  (void)dp_async_dsss_receiver_steps (with, x, 4096, out, 64);
  dp_async_dsss_receiver_get_state (rx, was);
  dp_async_dsss_receiver_get_state (with, now);
  DP_CHECK (dp_async_dsss_receiver_set_state (rx, now) == DP_ERR_INVALID);
  dp_async_dsss_receiver_get_state (rx, now);
  DP_CHECK_MSG (memcmp (was, now, n) == 0, "refused before anything changed");
  dp_async_dsss_receiver_get_state (none, now);
  DP_CHECK (dp_async_dsss_receiver_set_state (rx, now) == DP_ERR_INVALID);
  /* the control: its own state is taken */
  DP_CHECK (dp_async_dsss_receiver_set_state (rx, was) == DP_OK);

  /* with no frame there are none, and asking for one says so */
  uint8_t d[8];
  why = NULL;
  DP_CHECK (dp_async_dsss_receiver_frames (none, 0, NULL, 0) == 0
            && dp_async_dsss_receiver_get_enough (none) == 0
            && dp_async_dsss_receiver_fer (none).symbols == 0);
  DP_CHECK (dp_async_dsss_receiver_frame_data (none, 0, d, sizeof d, &why) == 0
            && why && strstr (why, "frame=None"));
  why = NULL;
  DP_CHECK (dp_async_dsss_receiver_frame_bits (rx, 0, d, sizeof d, &why) == 0
            && why);
  free (was);
  free (now);
  dp_async_dsss_receiver_destroy (rx);
  dp_async_dsss_receiver_destroy (with);
  dp_async_dsss_receiver_destroy (none);
  return 0;
}

/* Two signals at once, one of which goes and leaves its receiver to a third,
   on a pool: whatever a push holds, and on one thread or three, each
   receiver's rows are the same, all that was sent, and counted once. */
static int
pool_run (const float _Complex *x, size_t len, int threads, uint32_t cut,
          got_t g[2], uint64_t *released)
{
  const char *why = NULL;
  /* With reacquire off a receiver that lost its signal stays lost until the
     pool lets it go, which is what the counts have to live through. */
  dp_ccsds_415_rx_t a;
  DP_REQUIRE (dp_ccsds_415_rx (&a, DP_CCSDS_415_SF, FC,
                               DP_CCSDS_415_FADE_HOLD_S, true, FS, true,
                               DP_CCSDS_415_SYM_TEST, &why)
              == 0);
  dp_async_dsss_pool_state_t *p = dp_async_dsss_pool_create_why (
      code, DP_CCSDS_415_SF, 2, a.chip_rate, a.symbol_rate, a.sample_rate, a.m,
      a.cn0_dbhz, a.pfa, a.pd, a.doppler_uncertainty, a.segments, a.sps,
      a.differential, a.refine_max_error_db, a.refine_samples_per_symbol,
      a.refine_design_margin_db, a.refine_n_fft, a.refine_zero_pad,
      a.refine_sequential, a.refine_max_n_blocks, a.carrier_freq_hz,
      a.fade_hold_s, false, dp_ccsds_415_frame_default (), a.doppler_rate,
      threads, a.refine, -1, 0, 0.0, &why);
  DP_REQUIRE (p != NULL && !why);
  memset (g, 0, 2 * sizeof *g);
  for (size_t at = 0; at < len;)
    {
      size_t n = cut ? 1u + dp_xs32 (&cut) % 400000u : len;
      if (n > len - at)
        n = len - at;
      (void)dp_async_dsss_pool_push (p, x + at, n);
      at += n;
      for (size_t i = 0; i < 2; i++)
        {
          const size_t m = dp_async_dsss_pool_frames (p, i, g[i].row + g[i].n,
                                                      2 * N_SENT - g[i].n);
          DP_CHECK (m <= dp_async_dsss_pool_frames_max_out (p));
          for (size_t k = 0; k < m; k++)
            DP_CHECK (dp_async_dsss_pool_frame_data (p, i, k,
                                                     g[i].data[g[i].n + k],
                                                     sizeof g[i].data[0], NULL)
                      == g[i].row[g[i].n + k].data_bits);
          g[i].n += m;
          g[i].good = dp_async_dsss_pool_good_frames (p, i);
          g[i].bad  = dp_async_dsss_pool_bad_frames (p, i);
          DP_CHECK (dp_async_dsss_pool_fer (p, i).symbols
                    == g[i].good + g[i].bad);
        }
    }
  *released = p->released_lost;

  /* a receiver the pool does not have */
  uint8_t d[8];
  DP_CHECK (dp_async_dsss_pool_frames (p, 2, NULL, 0) == 0
            && dp_async_dsss_pool_good_frames (p, 2) == 0
            && dp_async_dsss_pool_bad_frames (p, 2) == 0
            && dp_async_dsss_pool_enough (p, 2) == 0
            && dp_async_dsss_pool_fer (p, 2).symbols == 0);
  DP_CHECK (dp_async_dsss_pool_frame_data (p, 2, 0, d, sizeof d, &why) == 0
            && why && strstr (why, "no receiver"));
  why = NULL;
  DP_CHECK (dp_async_dsss_pool_frame_bits (p, 2, 0, d, sizeof d, &why) == 0
            && why && strstr (why, "no receiver"));
  dp_async_dsss_pool_reset (p);
  DP_CHECK (dp_async_dsss_pool_frames_max_out (p) == 0
            && dp_async_dsss_pool_good_frames (p, 0) == 0
            && dp_async_dsss_pool_good_frames (p, 1) == 0);
  dp_async_dsss_pool_destroy (p);
  return 0;
}

static int
check_pool (void)
{
  static sent_t s[3];
  static got_t  ref[2], got[2];
  for (uint32_t i = 0; i < 3; i++)
    make_sent (&s[i], 31u + i);
  dp_air_emitter_t e[3] = { emitter (&s[0], 14.0), emitter (&s[1], 14.0),
                            emitter (&s[2], 14.0) };
  e[1].f0_hz            = -500.0;
  e[1].frame_off        = 0;
  e[1].lag_s            = 0.0502;
  e[0].off_s            = ((double)s[0].marker[5] + 60.0) / e[0].sym_rate;
  e[2].f0_hz            = 200.0;
  e[2].lag_s            = e[0].off_s + 0.6003;
  const size_t    n     = (size_t)((e[2].lag_s + 1.6) * FS);
  float _Complex *x     = dp_xmallocn (n, sizeof *x);
  dp_air_t        air;
  DP_REQUIRE (dp_air_init (
      &air, e, 3, FS, dp_ccsds_415_cn0 (14.0, DP_CCSDS_415_SYM_TEST), 5u, n));
  DP_REQUIRE (dp_air_next (&air, x, n));
  uint64_t lost = 0, l = 0;
  DP_REQUIRE (pool_run (x, n, 1, 0, ref, &lost) == 0);
  size_t from[3] = { 0 };
  for (size_t i = 0; i < 2; i++)
    {
      printf ("  pool, receiver %zu: %zu good, %zu bad\n", i, ref[i].good,
              ref[i].bad);
      DP_CHECK (ref[i].good == ref[i].n);
      for (size_t r = 0; r < ref[i].n; r++)
        {
          int of = -1;
          for (int q = 0; q < 3; q++)
            for (size_t k = 0; k < N_SENT; k++)
              if (ref[i].row[r].data_bits == 8u * s[q].octets[k]
                  && memcmp (ref[i].data[r], s[q].data[k], 8u * s[q].octets[k])
                         == 0)
                of = q;
          DP_REQUIRE_MSG (of >= 0, "every frame given out was sent");
          from[of]++;
        }
    }
  printf ("  frames of each signal: %zu, %zu, %zu; %llu let go\n", from[0],
          from[1], from[2], (unsigned long long)lost);
  DP_CHECK (from[0] >= 2 && from[1] >= 6 && from[2] >= 2 && lost >= 1);
  /* The counts go on through the release: one receiver read two signals. */
  DP_CHECK (ref[0].good + ref[1].good == from[0] + from[1] + from[2]);

  DP_REQUIRE (pool_run (x, n, 3, 0, got, &l) == 0);
  DP_CHECK_MSG (same (&ref[0], &got[0]) && same (&ref[1], &got[1])
                    && l == lost,
                "three threads give the same");
  DP_REQUIRE (pool_run (x, n, 3, 77u, got, &l) == 0);
  DP_CHECK_MSG (same (&ref[0], &got[0]) && same (&ref[1], &got[1])
                    && l == lost,
                "and so does any size of push");
  free (x);
  dp_air_free (&air);
  for (int i = 0; i < 3; i++)
    free (s[i].bits);
  return 0;
}

/* The recording ends, and end() brings out what is still inside. The last
   frame that is received whole is the fourth, of 17 octets. */
enum
{
  LAST     = 3,
  N_DRAWS  = 8,
  END_SYMS = 20,   /* a pool can hold a frame back by 19: 16 of a group, and
                      what its receiver holds */
  LAST_CALL = 3600 /* samples, under a code period: with no room for the
                      symbols a longer call is not taken */
};

/* The first symbol behind the LAST frame. */
static size_t
behind_last (const sent_t *s)
{
  return s->marker[LAST + 1] - DP_CCSDS_415_ACQ_BITS
         - DP_CCSDS_415_CODE_ONLY_SYM;
}

/* Input samples with which the first `sym` symbols of emitter `w` have
   arrived. */
static size_t
arrived (const dp_air_t *air, size_t w, const dp_air_emitter_t *e, size_t sym)
{
  const double cps = e->chip_rate / e->sym_rate;
  double       n   = ((double)sym / e->sym_rate + e->lag_s) * FS;
  for (int i = 0; i < 4; i++)
    n += ((double)sym - dp_air_truth (air, w, (uint64_t)n).tx_chips / cps) * FS
         / e->sym_rate;
  return (size_t)ceil (n);
}

static float _Complex *
scene (dp_air_t *air, const dp_air_emitter_t *e, size_t n_e, size_t n)
{
  float _Complex *x = dp_xmallocn (n, sizeof *x);
  DP_CHECK (dp_air_init (air, e, (int)n_e, FS,
                         dp_ccsds_415_cn0 (14.0, DP_CCSDS_415_SYM_TEST), 9u, n)
            && dp_air_next (air, x, n));
  return x;
}

static void
feed (dp_async_dsss_receiver_state_t *rx, const float _Complex *x, size_t from,
      size_t to)
{
  static float _Complex out[1 << 16];
  for (size_t at = from, n; at < to; at += n)
    {
      n = to - at < 65536u ? to - at : 65536u;
      (void)dp_async_dsss_receiver_steps (rx, x + at, n, out, 1 << 16);
    }
}

/* Whether the newest row is the LAST frame, whole. */
static int
is_last (const dp_async_dsss_receiver_state_t *rx, const sent_t *s)
{
  uint8_t      d[8 * 64];
  const size_t n = dp_async_dsss_receiver_frames_max_out (rx);
  return n >= 1
         && dp_async_dsss_receiver_frame_data (rx, n - 1, d, sizeof d, NULL)
                == 8u * s->octets[LAST]
         && memcmp (d, s->data[LAST], 8u * s->octets[LAST]) == 0;
}

static int
state_same (const dp_async_dsss_receiver_state_t *rx, const uint8_t *blob)
{
  const size_t n   = dp_async_dsss_receiver_state_bytes (rx);
  uint8_t     *now = dp_xmalloc (n);
  dp_async_dsss_receiver_get_state (rx, now);
  const int same_ = memcmp (blob, now, n) == 0;
  free (now);
  return same_;
}

/* Wherever the input stops behind a frame's last symbol, the frame is good
 * and none is bad. Sooner it is in no count: nobody can say whether it would
 * have been good, and no symbol is made of zeros. With a wrong bit it is bad,
 * once all of it came. Each draw starts elsewhere in a symbol, so that what
 * waits for the rest of its code period differs. `sweep` stops the input at
 * every symbol of the frame from its marker on, not at its last two alone.
 *
 * Sabotage: no zeros fed, the carry left out, symbols past the input's end
 * pushed, the pool's carry not fed, a frame under way counted, the rest of
 * the last code period not zeroed -> red each. */
static int
check_end_anywhere (unsigned draw, int sweep, int wrong)
{
  static sent_t s;
  make_sent (&s, 41u + draw);
  s.bits[s.marker[LAST] + 16u + 40u + 9u] ^= (uint8_t)wrong;
  dp_air_emitter_t e = emitter (&s, 14.0);
  e.lag_s            = (double)draw / N_DRAWS / e.sym_rate;
  dp_air_t        air;
  float _Complex *x      = scene (&air, &e, 1, N_IN);
  const size_t    behind = behind_last (&s);
  const size_t    first  = sweep ? s.marker[LAST] : behind - 1u;
  const size_t    before = arrived (&air, 0, &e, first - 30u);

  dp_async_dsss_receiver_state_t *rx  = new_rx (dp_ccsds_415_frame_default ());
  const char                     *why = NULL;
  dp_async_dsss_pool_state_t     *p   = dp_async_dsss_pool_create_ccsds415 (
      code, DP_CCSDS_415_SF, 1, FC, DP_CCSDS_415_FADE_HOLD_S, 1, true, FS,
      DP_CCSDS_415_SYM_TEST, dp_ccsds_415_frame_default (), -1, 0, 0.0, &why);
  DP_REQUIRE (p != NULL);
  feed (rx, x, 0, before);
  (void)dp_async_dsss_pool_push (p, x, before);
  uint8_t *b_rx = dp_xmalloc (dp_async_dsss_receiver_state_bytes (rx));
  uint8_t *b_p  = dp_xmalloc (dp_async_dsss_pool_state_bytes (p));
  dp_async_dsss_receiver_get_state (rx, b_rx);
  dp_async_dsss_pool_get_state (p, b_p);
  const size_t good_rx = dp_async_dsss_receiver_get_good_frames (rx);
  const size_t good_p  = dp_async_dsss_pool_good_frames (p, 0);
  DP_REQUIRE (good_rx >= 1 && good_p >= 1);

  size_t inside_rx = 0, inside_p = 0;
  for (size_t stop = first; stop <= behind + END_SYMS; stop++)
    {
      const size_t good = stop >= behind && !wrong;
      const size_t bad  = stop >= behind && wrong;
      const size_t cut  = arrived (&air, 0, &e, stop);
      DP_REQUIRE (dp_async_dsss_receiver_set_state (rx, b_rx) == DP_OK
                  && dp_async_dsss_pool_set_state (p, b_p) == DP_OK);

      feed (rx, x, before, cut);
      size_t out = dp_async_dsss_receiver_get_good_frames (rx) - good_rx;
      inside_rx += good && !out;
      dp_async_dsss_receiver_end (rx);
      DP_CHECK_MSG (dp_async_dsss_receiver_get_good_frames (rx)
                            == good_rx + good
                        && dp_async_dsss_receiver_get_bad_frames (rx) == bad
                        && dp_async_dsss_receiver_fer (rx).errors == bad
                        && (out || is_last (rx, &s) == (int)good),
                    "the receiver counts its last frame once all of it came");

      (void)dp_async_dsss_pool_push (p, x + before, cut - before);
      out = dp_async_dsss_pool_good_frames (p, 0) - good_p;
      inside_p += good && !out;
      dp_async_dsss_pool_end (p);
      DP_CHECK_MSG (dp_async_dsss_pool_good_frames (p, 0) == good_p + good
                        && dp_async_dsss_pool_bad_frames (p, 0) == bad
                        && dp_async_dsss_pool_fer (p, 0).errors == bad
                        && (out || is_last (p->rx[0], &s) == (int)good),
                    "the pool counts its last frame once all of it came");
    }
  if (!wrong)
    {
      /* Inside the last symbol, past its middle: what is missing of it is
         zeros, whatever stood there. A restored state can have old samples
         in their place; here they are the symbol's own, turned against it. */
      const size_t cut
          = arrived (&air, 0, &e, behind) - (size_t)(0.3 * FS / e.sym_rate);
      for (int old = 0; old < 2; old++)
        {
          DP_REQUIRE (dp_async_dsss_receiver_set_state (rx, b_rx) == DP_OK);
          feed (rx, x, before, cut);
          DP_REQUIRE (rx->state == DP_ASYNC_DSSS_RX_TRACKING);
          const float _Complex *in = x + cut - rx->car_carry_len;
          for (size_t i = rx->car_carry_len; old && i < rx->tsamps; i++)
            rx->car_carry_buf[i] = -5.0f * in[i];
          dp_async_dsss_receiver_end (rx);
          DP_CHECK_MSG (dp_async_dsss_receiver_get_good_frames (rx)
                            == good_rx + 1u,
                        "zeros stand behind the input, not old samples");
        }
      printf ("  of %d cuts the last frame was still inside at: %zu, in the "
              "pool %zu\n",
              END_SYMS + 1, inside_rx, inside_p);
      /* the failing case is among them, and so is the other */
      DP_CHECK (inside_rx >= 1 && inside_rx <= END_SYMS && inside_p > inside_rx
                && inside_p <= END_SYMS);
    }
  free (b_rx);
  free (b_p);
  dp_async_dsss_receiver_destroy (rx);
  dp_async_dsss_pool_destroy (p);
  dp_air_free (&air);
  free (x);
  free (s.bits);
  return 0;
}

/* What else end() does and leaves alone, on a recording whose last frame has a
 * wrong bit. What follows that frame is too short to rule out a longer good
 * one over it, so it is in no count before end().
 *
 * Sabotage: the rows kept, `consumed` or the held symbols cleared, the
 * signal kept, telemetry left on, samples_in moved on -> red each. */
static int
check_end (void)
{
  static sent_t s;
  make_sent (&s, 41u);
  s.bits[s.marker[LAST] + 16u + 40u + 9u] ^= 1u;
  const dp_air_emitter_t e = emitter (&s, 14.0);
  dp_air_t               air;
  float _Complex        *x   = scene (&air, &e, 1, N_IN);
  const size_t           cut = arrived (&air, 0, &e, behind_last (&s) + 2u);

  dp_async_dsss_receiver_state_t *rx = new_rx (dp_ccsds_415_frame_default ());
  dp_async_dsss_receiver_state_t *on = new_rx (dp_ccsds_415_frame_default ());
  static float _Complex out[1 << 16], want[1 << 16];
  uint8_t *blob = dp_xmalloc (dp_async_dsss_receiver_state_bytes (rx));

  /* searching, it starts afresh: a second end() changes not a bit */
  feed (rx, x, 0, 4096);
  DP_REQUIRE (rx->state == DP_ASYNC_DSSS_RX_SEARCHING);
  dp_async_dsss_receiver_end (rx);
  DP_CHECK (rx->state == DP_ASYNC_DSSS_RX_SEARCHING && rx->samples_in == 4096);
  dp_async_dsss_receiver_get_state (rx, blob);
  dp_async_dsss_receiver_end (rx);
  DP_CHECK_MSG (state_same (rx, blob), "ended twice is ended once");

  /* the last call's symbols do not fit, and wait in the receiver */
  dp_tlm_t *tlm = dp_tlm_create (1u << 20);
  DP_REQUIRE (
      tlm && dp_async_dsss_receiver_set_telemetry (rx, tlm, "rx", 1) == DP_OK);
  feed (rx, x, 4096, cut - LAST_CALL);
  feed (on, x, 0, 4096);
  dp_async_dsss_receiver_end (on);
  feed (on, x, 4096, cut - LAST_CALL);
  DP_CHECK (
      dp_async_dsss_receiver_steps (rx, x + cut - LAST_CALL, LAST_CALL, out, 0)
      == 0);
  const size_t held = dp_async_dsss_receiver_steps (on, x + cut - LAST_CALL,
                                                    LAST_CALL, want, 1 << 16);
  const size_t good = dp_async_dsss_receiver_get_good_frames (rx);
  DP_REQUIRE (good >= 1 && held >= 1
              && rx->state == DP_ASYNC_DSSS_RX_TRACKING);
  DP_CHECK_MSG (dp_async_dsss_receiver_get_bad_frames (rx) == 0,
                "the failed frame is in no count yet");
  dp_async_dsss_receiver_get_state (rx, blob);
  const size_t records = dp_tlm_avail (tlm);
  DP_CHECK (records > 0);
  dp_async_dsss_receiver_end (rx);
  DP_CHECK_MSG (dp_tlm_avail (tlm) == records, "no record is written");
  DP_CHECK_MSG (dp_async_dsss_receiver_get_bad_frames (rx) == 1
                    && dp_async_dsss_receiver_get_good_frames (rx) == good
                    && dp_async_dsss_receiver_fer (rx).errors == 1
                    && dp_async_dsss_receiver_fer (rx).symbols == good + 1,
                "end() counts it");
  DP_CHECK (rx->state == DP_ASYNC_DSSS_RX_SEARCHING && rx->samples_in == cut
            && dp_async_dsss_receiver_get_consumed (rx) == LAST_CALL
            && dp_async_dsss_receiver_status (rx).polarity_known == 0);
  DP_CHECK (dp_async_dsss_receiver_steps (rx, NULL, 0, out, 1 << 16) == held
            && memcmp (out, want, held * sizeof *out) == 0);
  dp_async_dsss_receiver_end (rx);
  DP_CHECK_MSG (dp_async_dsss_receiver_get_bad_frames (rx) == 1,
                "and once, however often it is called");

  /* saved before it, and after it */
  DP_REQUIRE (dp_async_dsss_receiver_set_state (on, blob) == DP_OK);
  dp_async_dsss_receiver_end (on);
  DP_CHECK (dp_async_dsss_receiver_get_bad_frames (on) == 1);
  dp_async_dsss_receiver_get_state (rx, blob);
  DP_REQUIRE (dp_async_dsss_receiver_set_state (on, blob) == DP_OK);
  dp_async_dsss_receiver_end (on);
  DP_CHECK_MSG (dp_async_dsss_receiver_get_bad_frames (on) == 1
                    && state_same (on, blob),
                "a saved state has been ended too");

  /* What comes next is searched afresh, its records are written, and `at`
     goes on counting the input. */
  feed (rx, x, cut, N_IN);
  DP_CHECK (dp_tlm_avail (tlm) > records);
  dp_async_dsss_receiver_end (rx);
  DP_CHECK_MSG (dp_async_dsss_receiver_get_good_frames (rx) > good,
                "the next frames are read");
  DP_CHECK (dp_async_dsss_receiver_get_bad_frames (rx) <= 2);

  /* with reacquire off it stays lost, as after a loss */
  dp_async_dsss_receiver_destroy (on);
  on            = new_rx (dp_ccsds_415_frame_default ());
  on->reacquire = false; /* create_why()'s; the 415 one always searches */
  feed (on, x, 0, cut);
  dp_async_dsss_receiver_end (on);
  DP_CHECK (on->state == DP_ASYNC_DSSS_RX_LOST
            && dp_async_dsss_receiver_get_bad_frames (on) == 1);
  dp_async_dsss_receiver_get_state (on, blob);
  DP_CHECK_MSG (dp_async_dsss_receiver_set_state (on, blob) == DP_OK
                    && state_same (on, blob),
                "lost by end(), its state can be saved");
  dp_async_dsss_receiver_destroy (on);

  /* `at` of a frame end() brings out is on the input clock too, and with no
     frame the signal is let go all the same */
  on = new_rx (NULL);
  feed (on, x, 0, cut);
  DP_CHECK (on->state == DP_ASYNC_DSSS_RX_TRACKING);
  dp_async_dsss_receiver_end (on);
  DP_CHECK (on->state == DP_ASYNC_DSSS_RX_SEARCHING
            && dp_async_dsss_receiver_get_bad_frames (on) == 0);
  dp_async_dsss_receiver_destroy (on);
  on = new_rx (dp_ccsds_415_frame_default ());
  s.bits[s.marker[LAST] + 16u + 40u + 9u] ^= 1u;
  dp_air_t        air2;
  float _Complex *y = scene (&air2, &e, 1, cut);
  feed (on, y, 0, arrived (&air2, 0, &e, behind_last (&s)));
  DP_CHECK (dp_async_dsss_receiver_frames_max_out (on) == 0);
  dp_async_dsss_receiver_end (on);
  dp_frame_reader_row_t r;
  DP_REQUIRE (dp_async_dsss_receiver_frames (on, 0, &r, 1) == 1);
  const double cps = e.chip_rate / e.sym_rate;
  const double off
      = dp_air_truth (&air2, 0, r.at).tx_chips / cps - (double)s.marker[LAST];
  printf ("  the frame end() brought out is placed %.3f symbols off\n", off);
  DP_CHECK (fabs (off) < 0.5);
  dp_async_dsss_receiver_end (on);
  DP_CHECK_MSG (dp_async_dsss_receiver_frames_max_out (on) == 0,
                "a second end() gives it out no more");
  dp_async_dsss_receiver_destroy (on);
  dp_air_free (&air2);
  free (y);

  dp_async_dsss_receiver_destroy (rx);
  dp_tlm_destroy (tlm);
  free (blob);
  dp_air_free (&air);
  free (x);
  free (s.bits);
  return 0;
}

/* The good frames of a recording, by the receiver and by the pool. */
static void
read_all (dp_async_dsss_receiver_state_t *rx, dp_async_dsss_pool_state_t *p,
          const float _Complex *x, size_t n, size_t good[2])
{
  const size_t was[2] = { dp_async_dsss_receiver_get_good_frames (rx),
                          dp_async_dsss_pool_good_frames (p, 0) };
  feed (rx, x, 0, n);
  (void)dp_async_dsss_pool_push (p, x, n);
  dp_async_dsss_receiver_end (rx);
  dp_async_dsss_pool_end (p);
  good[0] = dp_async_dsss_receiver_get_good_frames (rx) - was[0];
  good[1] = dp_async_dsss_pool_good_frames (p, 0) - was[1];
}

/* A recording that stops before anyone holds its signal. The search has heard
 * it. With only noise behind it a receiver takes it up all the same, and of
 * another recording it loses a frame, unless end() starts the search afresh.
 * That one is read as after as much noise: the search looks on a grid of the
 * input, so when it finds a signal depends on the place, and a new receiver is
 * at another one.
 *
 * Sabotage: a receiver in its search left alone, a pool with no holder left
 * alone, the search's picks kept -> red each. */
static int
check_end_before_lock (void)
{
  static sent_t s, s2;
  make_sent (&s, 61u);
  make_sent (&s2, 62u);
  const dp_air_emitter_t e = emitter (&s, 14.0), e2 = emitter (&s2, 14.0);
  dp_air_t               air, air2, quiet;
  float _Complex        *x           = scene (&air, &e, 1, N_IN);
  const size_t           n_next      = N_IN / 2u;
  float _Complex        *next        = scene (&air2, &e2, 1, n_next);
  const size_t           n_quiet     = (size_t)(0.3 * FS);
  float _Complex        *noise       = scene (&quiet, NULL, 0, n_quiet);
  const char            *why         = NULL;
  dp_async_dsss_receiver_state_t *rx = new_rx (dp_ccsds_415_frame_default ());
  dp_async_dsss_pool_state_t     *p  = dp_async_dsss_pool_create_ccsds415 (
      code, DP_CCSDS_415_SF, 1, FC, DP_CCSDS_415_FADE_HOLD_S, 1, true, FS,
      DP_CCSDS_415_SYM_TEST, dp_ccsds_415_frame_default (), -1, 0, 0.0, &why);
  DP_REQUIRE (p != NULL);
  uint8_t *b_rx = dp_xmalloc (dp_async_dsss_receiver_state_bytes (rx));
  uint8_t *b_p  = dp_xmalloc (dp_async_dsss_pool_state_bytes (p));
  dp_async_dsss_receiver_get_state (rx, b_rx);
  dp_async_dsss_pool_get_state (p, b_p);

  /* The last sample at which each does not hold the signal yet: the pool looks
     once a group, so it has all but one sample of its next one as well. */
  const size_t step    = p->group;
  size_t       last[2] = { 0, 0 };
  DP_REQUIRE (dp_async_dsss_receiver_set_state (rx, b_rx) == DP_OK
              && dp_async_dsss_pool_set_state (p, b_p) == DP_OK);
  for (; last[0] + step <= N_IN; last[0] += step)
    {
      feed (rx, x, last[0], last[0] + step);
      if (rx->state != DP_ASYNC_DSSS_RX_SEARCHING)
        break;
    }
  while (last[1] + step <= N_IN
         && !dp_async_dsss_pool_push (p, x + last[1], step))
    last[1] += step;
  DP_REQUIRE (last[0] && last[1] && last[0] + step <= N_IN
              && last[1] + step <= N_IN);
  last[1] += step - 1u;
  DP_REQUIRE (last[0] <= n_quiet && last[1] <= n_quiet);

  size_t fresh[4][2]; /* of the next recording, with only noise before it */
  for (size_t k = 5; k <= 8; k++)
    {
      DP_REQUIRE (dp_async_dsss_receiver_set_state (rx, b_rx) == DP_OK
                  && dp_async_dsss_pool_set_state (p, b_p) == DP_OK);
      feed (rx, noise, 0, last[0] * k / 8u);
      (void)dp_async_dsss_pool_push (p, noise, last[1] * k / 8u);
      dp_async_dsss_receiver_end (rx);
      dp_async_dsss_pool_end (p);
      read_all (rx, p, next, n_next, fresh[k - 5u]);
      DP_REQUIRE (fresh[k - 5u][0] >= 2 && fresh[k - 5u][1] >= 2);
    }

  for (int end = 0; end < 2; end++)
    {
      size_t taken[2] = { 0, 0 }, lost[2] = { 0, 0 };
      for (size_t k = 5; k <= 8; k++)
        for (int more = 0; more < 2; more++)
          {
            DP_REQUIRE (dp_async_dsss_receiver_set_state (rx, b_rx) == DP_OK
                        && dp_async_dsss_pool_set_state (p, b_p) == DP_OK);
            feed (rx, x, 0, last[0] * k / 8u);
            DP_REQUIRE (rx->state == DP_ASYNC_DSSS_RX_SEARCHING);
            DP_REQUIRE (dp_async_dsss_pool_push (p, x, last[1] * k / 8u) == 0);
            if (end)
              {
                dp_async_dsss_receiver_end (rx);
                dp_async_dsss_pool_end (p);
              }
            if (more)
              {
                size_t good[2];
                read_all (rx, p, next, n_next, good);
                for (int w = 0; w < 2; w++)
                  lost[w] += good[w] != fresh[k - 5u][w];
                continue;
              }
            int took[2] = { 0, 0 };
            for (size_t at = 0; at + step <= n_quiet; at += step)
              {
                feed (rx, noise, at, at + step);
                took[0] |= rx->state != DP_ASYNC_DSSS_RX_SEARCHING;
                took[1] |= dp_async_dsss_pool_push (p, noise + at, step) != 0;
              }
            taken[0] += (size_t)took[0];
            taken[1] += (size_t)took[1];
          }
      printf ("  stopped before the lock at 4 places, %s end(): held in noise "
              "%zu, in the pool %zu; other frames of the next recording "
              "%zu, %zu\n",
              end ? "with" : "without", taken[0], taken[1], lost[0], lost[1]);
      if (end)
        DP_CHECK_MSG (!taken[0] && !taken[1] && !lost[0] && !lost[1],
                      "what the search heard is gone with end()");
      else /* the failing cases */
        DP_CHECK (taken[0] && taken[1] && lost[0] && lost[1]);
    }
  free (b_rx);
  free (b_p);
  dp_async_dsss_receiver_destroy (rx);
  dp_async_dsss_pool_destroy (p);
  dp_air_free (&air);
  dp_air_free (&air2);
  dp_air_free (&quiet);
  free (x);
  free (next);
  free (noise);
  free (s.bits);
  free (s2.bits);
  return 0;
}

/* The same place in a frame, and the two things that can happen there. The
 * signal is lost: the frame was sent and did not arrive, so it is bad. The
 * recording is over: it is in no count. The frame is longer than the noise the
 * receiver holds on through, which would otherwise end it, badly. */
static int
check_lost_or_over (void)
{
  enum
  {
    OCTETS = 1017
  };
  static sent_t  s;
  static uint8_t data[8 * OCTETS];
  make_sent (&s, 43u);
  s.n_bits = s.marker[4] - DP_CCSDS_415_ACQ_BITS - DP_CCSDS_415_CODE_ONLY_SYM;
  const size_t n
      = dp_ccsds_415_period (NULL, data, OCTETS, s.bits + s.n_bits,
                             N_SENT * PERIOD_MAX - s.n_bits, NULL, NULL);
  DP_REQUIRE (n > 0);
  s.n_bits += n;
  const dp_air_emitter_t e = emitter (&s, 14.0);
  dp_air_t               air, quiet;
  float _Complex        *x     = scene (&air, &e, 1, N_IN);
  const size_t           cut   = arrived (&air, 0, &e, s.marker[4] + 600u);
  const size_t           off   = (size_t)(2.0 * DP_CCSDS_415_FADE_HOLD_S * FS);
  float _Complex        *noise = scene (&quiet, NULL, 0, off);
  DP_REQUIRE (cut < N_IN);

  for (int lost = 0; lost < 2; lost++)
    {
      dp_async_dsss_receiver_state_t *rx
          = new_rx (dp_ccsds_415_frame_default ());
      feed (rx, x, 0, cut);
      DP_REQUIRE (rx->state == DP_ASYNC_DSSS_RX_TRACKING
                  && dp_async_dsss_receiver_get_good_frames (rx) >= 1
                  && dp_async_dsss_receiver_get_bad_frames (rx) == 0);
      if (lost)
        feed (rx, noise, 0, off);
      else
        dp_async_dsss_receiver_end (rx);
      DP_CHECK (rx->state == DP_ASYNC_DSSS_RX_SEARCHING);
      DP_CHECK_MSG (dp_async_dsss_receiver_get_bad_frames (rx) == (size_t)lost,
                    "a frame under way is bad when its signal is lost, and "
                    "only then");
      dp_async_dsss_receiver_destroy (rx);
    }
  dp_air_free (&air);
  dp_air_free (&quiet);
  free (x);
  free (noise);
  free (s.bits);
  return 0;
}

/* The pool ends every receiver's signal, and goes on with the next push:
 * `at` is the pool's count of the input, whatever was held back.
 *
 * Sabotage: only the first receiver ended -> red; the carry given only to
 * those that hold -> red; the search not drained -> red. */
static int
check_pool_end (void)
{
  static sent_t s[2];
  make_sent (&s[0], 51u);
  make_sent (&s[1], 52u);
  s[0].bits[s[0].marker[LAST] + 16u + 40u + 9u] ^= 1u;
  dp_air_emitter_t e[2] = { emitter (&s[0], 14.0), emitter (&s[1], 14.0) };
  e[1].f0_hz            = -500.0;
  e[1].lag_s            = 0.0502;
  dp_air_t        air;
  const size_t    n   = 2u * N_IN;
  float _Complex *x   = scene (&air, e, 2, n);
  const size_t    cut = arrived (&air, 1, &e[1], behind_last (&s[1]));
  const char     *why = NULL;
  dp_async_dsss_pool_state_t *p = dp_async_dsss_pool_create_ccsds415 (
      code, DP_CCSDS_415_SF, 3, FC, DP_CCSDS_415_FADE_HOLD_S, 1, true, FS,
      DP_CCSDS_415_SYM_TEST, dp_ccsds_415_frame_default (), -1, 0, 0.0, &why);
  DP_REQUIRE (p != NULL);

  const size_t bytes = dp_async_dsss_pool_state_bytes (p);
  uint8_t     *was = dp_xmalloc (bytes), *now = dp_xmalloc (bytes);
  (void)dp_async_dsss_pool_push (p, x, 1000);
  dp_async_dsss_pool_end (p);
  DP_CHECK (p->samples == 1000 && p->released_lost == 0);
  dp_async_dsss_pool_get_state (p, was);
  dp_async_dsss_pool_end (p);
  dp_async_dsss_pool_get_state (p, now);
  DP_CHECK_MSG (memcmp (was, now, bytes) == 0, "ended twice is ended once");
  free (was);
  free (now);

  DP_CHECK (dp_async_dsss_pool_push (p, x + 1000, cut - 1000) == 2);
  DP_REQUIRE (p->carry_len > 0);
  uint8_t *holding = dp_xmalloc (bytes);
  dp_async_dsss_pool_get_state (p, holding);
  size_t good = 0, bad = 0, rows = 0;
  for (int twice = 0; twice < 2; twice++)
    {
      dp_async_dsss_pool_end (p);
      good = bad = rows = 0;
      for (size_t i = 0; i < 3; i++)
        {
          good += dp_async_dsss_pool_good_frames (p, i);
          bad += dp_async_dsss_pool_bad_frames (p, i);
          rows += dp_async_dsss_pool_frames (p, i, NULL, 0) != 0
                  || dp_async_dsss_receiver_frames_max_out (p->rx[i]) != 0;
          DP_CHECK (p->rx[i]->state == DP_ASYNC_DSSS_RX_IDLE
                    && p->rx[i]->samples_in == cut);
        }
      DP_CHECK_MSG (bad == 1, "the damaged frame, once");
      DP_CHECK (rows == (twice ? 0u : 1u)); /* the other signal's last one */
      DP_CHECK (p->released_lost == 2 && p->samples == cut
                && p->search->samples_in == cut && p->carry_len == 0);
    }
  /* What the search heard of the signals is gone too: with only noise to
     follow, nobody takes one up again, wherever in a look it stopped. */
  uint8_t *ended = dp_xmalloc (bytes);
  dp_async_dsss_pool_get_state (p, ended);
  dp_air_t        quiet;
  const size_t    n_quiet = (size_t)(0.3 * FS);
  float _Complex *noise   = scene (&quiet, NULL, 0, n_quiet);
  for (size_t k = 0; k < 8; k++)
    {
      DP_REQUIRE (dp_async_dsss_pool_set_state (p, holding) == DP_OK);
      (void)dp_async_dsss_pool_push (p, x + cut, k * (size_t)(0.01 * FS));
      dp_async_dsss_pool_end (p);
      size_t taken = 0; /* a receiver would refuse it soon: look each time */
      for (size_t at = 0; at + p->group <= n_quiet; at += p->group)
        taken += dp_async_dsss_pool_push (p, noise + at, p->group);
      DP_CHECK_MSG (taken == 0, "a signal that is over is not found in noise");
    }
  dp_air_free (&quiet);
  free (noise);
  DP_REQUIRE (dp_async_dsss_pool_set_state (p, ended) == DP_OK);
  free (ended);
  free (holding);

  const size_t before = good;
  double       worst  = 0.0;
  for (size_t at = cut; at < n; at += 65536u)
    {
      (void)dp_async_dsss_pool_push (p, x + at,
                                     n - at < 65536u ? n - at : 65536u);
      for (size_t i = 0; i < 3; i++)
        {
          dp_frame_reader_row_t r[8];
          const size_t          m = dp_async_dsss_pool_frames (p, i, r, 8);
          for (size_t k = 0; k < m; k++)
            {
              double best = INFINITY;
              for (size_t w = 0; w < 2; w++)
                for (size_t q = 0; q < N_SENT; q++)
                  best = fmin (best,
                               fabs (dp_air_truth (&air, w, r[k].at).tx_chips
                                         / (e[w].chip_rate / e[w].sym_rate)
                                     - (double)s[w].marker[q]));
              worst = fmax (worst, best);
            }
        }
    }
  good = 0;
  for (size_t i = 0; i < 3; i++)
    good += dp_async_dsss_pool_good_frames (p, i);
  printf ("  pool after end(): %zu more good, placed at most %.3f symbols "
          "off\n",
          good - before, worst);
  DP_CHECK_MSG (good >= before + 4, "both signals are found again");
  DP_CHECK (worst < 0.5);
  dp_async_dsss_pool_destroy (p);
  dp_air_free (&air);
  free (x);
  free (s[0].bits);
  free (s[1].bits);
  return 0;
}

/* A receiver from the few arguments a caller may give: the rates, the C/N0
   and the frame, with the 415 point's for the rest. */
static dp_async_dsss_receiver_state_t *
few_rx (double chip_rate, double symbol_rate, double sample_rate, double cn0,
        double fc, double hold_s, const dp_wfm_frame_desc_t *frame,
        int max_errors, size_t target_errors, double conf, const char **why)
{
  return dp_async_dsss_receiver_create_why (
      code, DP_CCSDS_415_SF, chip_rate, symbol_rate, sample_rate, 2, cn0, 1e-3,
      0.9, DP_CCSDS_415_SPAN_HZ, 4, 8, 0, 0.5, 4, 14.0, 64, 8, false, 100000,
      fc, hold_s, true, frame, DP_CCSDS_415_R_ENV_HZ_S, true, max_errors,
      target_errors, conf, why);
}

/* What a caller leaves out is worked out, from what they gave.
 *
 * Sabotage: the C/N0 at 3,000 symbols whatever the rate -> red; the chip
 * rate's 0 taken as two samples a chip -> red; the gap not given to the
 * reference -> red; the search's frame kept -> red; the hold time not saved,
 * or set on one receiver of the pool -> red. */
static int
check_what_is_left_out (void)
{
  const dp_wfm_frame_desc_t      *frame = dp_ccsds_415_frame_default ();
  const char                     *why   = NULL;
  dp_async_dsss_receiver_state_t *rx
      = few_rx (0.0, 3000.0, 0.0, 0.0, FC, 0.3, frame, -1, 0, 0.0, &why);
  dp_async_dsss_receiver_state_t *view = new_rx (frame);
  DP_REQUIRE (rx != NULL && view != NULL && !why);
  DP_CHECK (rx->chip_rate == dp_ccsds_415_chip_rate (FC)
            && rx->sample_rate == DP_CCSDS_415_FS
            && rx->cn0_dbhz == dp_ccsds_415_cn0 (4.0, 3000.0));
  /* it is the 415 view's receiver: the same window, search and reference */
  DP_CHECK (rx->code_only_s == view->code_only_s
            && dp_async_dsss_receiver_get_coherent_bins (rx)
                   == dp_async_dsss_receiver_get_coherent_bins (view)
            && dp_async_dsss_receiver_get_coherent_bins (rx) > 1
            && rx->ref_win == DP_CCSDS_415_CODE_ONLY_SYM
            && view->ref_win == DP_CCSDS_415_CODE_ONLY_SYM);
  DP_CHECK (dp_async_dsss_receiver_get_max_errors (rx) == 1
            && dp_async_dsss_receiver_get_max_errors (view) == 1
            && dp_async_dsss_receiver_get_target_errors (rx)
                   == DP_BER_TARGET_ERRORS
            && dp_async_dsss_receiver_get_conf (rx) == DP_BER_CONF);

  /* the hold time moves while it runs, and is saved */
  const size_t n    = dp_async_dsss_receiver_state_bytes (rx);
  uint8_t     *blob = dp_xmalloc (n);
  DP_CHECK (dp_async_dsss_receiver_set_fade_hold_s (rx, 0.5) == DP_OK
            && dp_async_dsss_receiver_get_fade_hold_s (rx) == 0.5
            && rx->fade_hold_samples == 5500000u);
  static const double bad[] = { -1.0, 0.0, 1e-9, INFINITY, NAN };
  for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
    DP_CHECK (dp_async_dsss_receiver_set_fade_hold_s (rx, bad[i])
                  == DP_ERR_INVALID
              && rx->fade_hold_s == 0.5 && rx->fade_hold_samples == 5500000u);
  dp_async_dsss_receiver_get_state (rx, blob);
  DP_CHECK (dp_async_dsss_receiver_set_state (view, blob) == DP_OK
            && view->fade_hold_s == 0.5
            && view->fade_hold_samples == 5500000u);
  free (blob);
  dp_async_dsss_receiver_destroy (rx);
  dp_async_dsss_receiver_destroy (view);

  /* another symbol rate moves the C/N0 and the gap's length in seconds */
  rx = few_rx (0.0, 2000.0, 0.0, 0.0, FC, 0.3, frame, -1, 0, 0.0, &why);
  DP_REQUIRE (rx != NULL);
  DP_CHECK (fabs (rx->cn0_dbhz - (4.0 + 10.0 * log10 (2000.0))) < 1e-12
            && fabs (rx->code_only_s - 275.0 / 2000.0) < 1e-15);
  dp_async_dsss_receiver_destroy (rx);
  /* a chip rate with no sample rate is two samples a chip */
  rx = few_rx (3.2e6, 3000.0, 0.0, 0.0, FC, 0.3, frame, -1, 0, 0.0, &why);
  DP_REQUIRE (rx != NULL);
  DP_CHECK (rx->sample_rate == 6.4e6 && rx->spc == 2.0);
  dp_async_dsss_receiver_destroy (rx);

  /* a gap too short to tell a sign from is no reference, and no refusal */
  static const size_t gaps[] = { 1, 2 };
  for (size_t i = 0; i < 2; i++)
    {
      rx = few_rx (0.0, 3000.0, 0.0, 0.0, FC, 0.3,
                   dp_gap_frame ((double)gaps[i] / 3000.0, 3000.0), -1, 0, 0.0,
                   &why);
      DP_REQUIRE (rx != NULL);
      DP_CHECK (rx->ref_win == 0);
      dp_async_dsss_receiver_destroy (rx);
    }

  /* each refusal says what to do */
  static const struct
  {
    double      chip_rate, fc, hold_s, conf;
    int         max_errors;
    size_t      target;
    const char *says; /* NULL: it is built */
  } row[] = {
    { 0.0, 0.0, 0.3, 0.0, -1, 0, "give carrier_freq_hz" },
    { 0.0, FC, 0.0, 0.0, -1, 0, "reacquire=False" },
    { 0.0, FC, 0.3, 0.0, 1, 0, "there is no frame" },
    { 0.0, FC, 0.3, 0.0, -1, 5, "there is no frame" },
    { 0.0, FC, 0.3, 0.5, -1, 0, "there is no frame" },
    { 0.0, FC, 0.3, DP_BER_CONF, -1, DP_BER_TARGET_ERRORS, NULL },
  };
  for (size_t i = 0; i < sizeof row / sizeof *row; i++)
    {
      why = NULL;
      rx  = few_rx (row[i].chip_rate, 3000.0, 0.0, 0.0, row[i].fc,
                    row[i].hold_s, NULL, row[i].max_errors, row[i].target,
                    row[i].conf, &why);
      DP_CHECK_MSG (row[i].says ? !rx && why && strstr (why, row[i].says)
                                : rx != NULL && !why,
                    row[i].says ? row[i].says : "the defaults are taken");
      if (rx)
        DP_CHECK (rx->ref_win == 0
                  && dp_async_dsss_receiver_get_coherent_bins (rx) == 1
                  && dp_async_dsss_receiver_get_max_errors (rx) == -1);
      dp_async_dsss_receiver_destroy (rx);
    }

  /* the pool: every receiver reads, the search only takes its depth */
  dp_async_dsss_pool_state_t *p = dp_async_dsss_pool_create_ccsds415 (
      code, DP_CCSDS_415_SF, 2, FC, 0.3, 1, true, FS, 3000.0, frame, -1, 0,
      0.0, &why);
  DP_REQUIRE (p != NULL);
  DP_CHECK (dp_async_dsss_pool_get_max_errors (p) == 1
            && dp_async_dsss_pool_get_target_errors (p) == DP_BER_TARGET_ERRORS
            && dp_async_dsss_pool_get_conf (p) == DP_BER_CONF
            && dp_async_dsss_pool_get_coherent_bins (p) > 1
            && p->rx[1]->ref_win == DP_CCSDS_415_CODE_ONLY_SYM
            && p->search->ref_win == 0 && p->search->frames == NULL);
  DP_CHECK (dp_async_dsss_pool_set_fade_hold_s (p, 0.0) == DP_ERR_INVALID
            && dp_async_dsss_pool_get_fade_hold_s (p) == 0.3);
  DP_CHECK (dp_async_dsss_pool_set_fade_hold_s (p, 0.7) == DP_OK
            && p->rx[0]->fade_hold_s == 0.7 && p->rx[1]->fade_hold_s == 0.7);
  dp_async_dsss_pool_destroy (p);
  return 0;
}

int
main (void)
{
  dp_dsss_gold_1023 (code);
  DP_CHECK (check_one_signal () == 0);
  DP_CHECK (check_long_frame () == 0);
  DP_CHECK (check_lost_signal () == 0);
  DP_CHECK (check_pool () == 0);
  for (unsigned draw = 0; draw < N_DRAWS; draw++)
    DP_CHECK (check_end_anywhere (draw, draw == 0, 0) == 0);
  DP_CHECK (check_end_anywhere (1, 1, 1) == 0);
  DP_CHECK (check_end () == 0);
  DP_CHECK (check_lost_or_over () == 0);
  DP_CHECK (check_end_before_lock () == 0);
  DP_CHECK (check_pool_end () == 0);
  DP_CHECK (check_refusals () == 0);
  DP_CHECK (check_what_is_left_out () == 0);
  DP_TEST_END ("test_adr_frames");
}
