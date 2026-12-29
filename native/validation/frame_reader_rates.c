/**
 * @file frame_reader_rates.c
 * @brief Frames lost, false frames, and how low fer() reads, against Es/N0.
 *
 * BPSK, one symbol a bit, noise from `awgn`, hard decisions, no receiver.
 * Frames follow each other with nothing between them. With `p` the bit error
 * rate, a frame is lost as often as its marker has more errors than are
 * allowed or what follows is beyond repair:
 *
 * - CCSDS 415.1-B-1, L octets: 1 - S(16, 1) (1-p)^(8L), S(n, t) being the
 *   chance of at most t errors in n bits;
 * - CCSDS telemetry, RS(255,223) five deep: 1 - S(32, 3) C^5, where C is the
 *   chance of at most 16 wrong octets of 255.
 *
 * Each measured rate has to hold that in its interval. The failing case is in
 * the check as well: at the levels where they differ, the rate without the
 * marker's allowed error, or with one octet less repaired, has to be outside.
 *
 * fer() knows nothing of a frame whose marker was missed, and counts one bad
 * frame where a damaged length covers several. It has to be no higher than
 * the true rate, and the table says how far below it is.
 *
 * Where the rest goes is counted for the shortest frame: starts missed, frames
 * refused for their length or a fixed bit, and frames a bad one covers. That
 * applies the reader's rule a second time, over the whole stream at once, and
 * has to come to the reader's own count.
 *
 * The tolerance the reader works out for a marker is measured both ways, on
 * four markers and with a description that has no check, so that every start
 * is given out:
 *
 * - a marker alone, with 1 bit in 80 and 1 in 10 wrong: how often it is
 *   missed. At 1 in 10, where the tolerance is chosen, none is missed more
 *   often than 0xEB90 with its one error;
 * - noise alone: how often it starts. 64 bits start once in 1e11, so there
 *   none may be seen, and the table gives the bound that leaves.
 *
 * ber() is held to the bit error rate itself: with the whole run ahead of
 * each marker, and with runs 20 and 203 bits short of the described one,
 * behind frames that are lost as well as good ones. The failing case is the
 * plain count over the described run, which takes what stands there for known.
 * With 1 bit in 20 wrong it still holds, and with 1 in 5 it reads low.
 *
 * true_fer() and true_ber() are held to the same worked-out rates, with the
 * data given frame by frame and as PN9, PN15 and PN23, the frames one behind
 * the other with nothing between them. Random bits stand ahead of the first
 * and behind the last. The failing cases: the rate without the marker's
 * allowed error, and fer(), which does not see a missed start.
 *
 * How many frames with a sequence are told by their data alone, as the first
 * one has to be, is measured with one frame a reader, in both forms of PN and
 * inverted, against the share that the rule promises at least.
 *
 *   frame_reader_rates            4,000 lost frames a point, 4 to 10 dB
 *   frame_reader_rates --check    300 a point, at fewer points
 */
#include "doppler/awgn/awgn_core.h"
#include "doppler/ccsds/ccsds_415_frame.h"
#include "doppler/ccsds_tm/ccsds_tm_frame.h"
#include "doppler/dp_complex.h"
#include "doppler/dp_syncword.h"
#include "doppler/frame_reader/frame_reader_core.h"
#include "doppler/pn/pn_core.h"
#include "dp_rng_test.h"
#include "dp_stats_test.h"
#include "dp_test.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A normal quantile for 1 false alarm in 1,000 on one comparison. */
#define Z_1_IN_1000 3.29
#define CONF_1_IN_1000 0.999

enum
{
  LEAD415 = DP_CCSDS_415_CODE_ONLY_SYM + DP_CCSDS_415_ACQ_BITS,
  START   = 16,
  DEPTH   = 5,
  INFO    = 8 * 223 * DEPTH,
  CODED   = 8 * 255 * DEPTH,
  BATCH   = 1 << 18, /* bits a call, about */
  BITS    = BATCH + 32 + CODED,
  ROWS    = 1 << 14
};

static uint8_t sent[BITS], rx[BITS], data_bits[BITS];

typedef struct
{
  double sent, right, wrong; /* wrong: given out, and not what was sent */
  double bad;                /* counted bad before end() */
  dp_rate_interval_t fer;
} counts_t;

/* Writes one frame with its data; returns the bits from the marker on. */
typedef size_t (*make_fn) (void *arg, const uint8_t *data, uint8_t *out);

static double
at_most (int n, int t, double p)
{
  double sum = 0.0;
  for (int k = 0; k <= t; k++)
    sum += exp (lgamma (n + 1.0) - lgamma (k + 1.0) - lgamma (n - k + 1.0)
                + k * log (p) + (n - k) * log1p (-p));
  return sum;
}

/* `n` bits as hard decisions after noise. */
static void
through_noise (dp_awgn_state_t *g, const uint8_t *b, size_t n, uint8_t *got)
{
  float complex z[1024];
  for (size_t i = 0; i < n; i += 1024)
    {
      const size_t m = n - i < 1024 ? n - i : 1024;
      dp_awgn_generate (g, m, z, 1024);
      for (size_t k = 0; k < m; k++)
        got[i + k] = (b[i + k] ? -1.0f : 1.0f) + crealf (z[k]) < 0.0f;
    }
}

static int
measure (const dp_wfm_frame_desc_t *d, make_fn make, void *arg, size_t len,
         size_t n_data, double esn0_db, double frames, counts_t *c,
         uint8_t *keep, uint8_t *right)
{
  static dp_frame_reader_row_t row[ROWS];
  static uint8_t               got[CODED];
  const size_t                 many = BATCH / len ? BATCH / len : 1u;
  uint32_t                     st   = 4214u;
  dp_frame_reader_state_t     *r
      = dp_frame_reader_create (d, -1, 0, CONF_1_IN_1000, NULL);
  dp_awgn_state_t *g = dp_awgn_create (
      4214u, dp_awgn_amplitude_for_snr ((float)esn0_db, 1.0f));
  DP_REQUIRE (r != NULL && g != NULL);

  memset (c, 0, sizeof *c);
  for (uint64_t from = 0; c->sent < frames; from += many * len)
    {
      for (size_t i = 0; i < many * n_data; i++)
        data_bits[i] = (uint8_t)(dp_xs32 (&st) >> 31);
      for (size_t f = 0; f < many; f++)
        DP_REQUIRE (make (arg, data_bits + f * n_data, sent + f * len) == len);
      through_noise (g, sent, many * len, rx);
      if (keep)
        memcpy (keep + from, rx, many * len);
      const size_t k = dp_frame_reader_push (r, rx, many * len);
      DP_REQUIRE (dp_frame_reader_frames (r, 0, row, ROWS) == k);
      for (size_t i = 0; i < k; i++)
        {
          const uint64_t at = row[i].at - from;
          const int      ok
              = row[i].at >= from && at % len == 0 && !row[i].inverted
                && row[i].passed && row[i].data_bits == n_data
                && dp_frame_reader_frame_data (r, i, got, sizeof got, NULL)
                       == n_data
                && memcmp (got, data_bits + at / len * n_data, n_data) == 0;
          c->right += ok;
          if (right && ok)
            right[row[i].at / len] = 1;
          c->wrong += !ok;
        }
      c->sent += (double)many;
    }
  c->bad = (double)dp_frame_reader_get_bad_frames (r);
  dp_frame_reader_end (r);
  c->fer = dp_frame_reader_fer (r);
  dp_awgn_destroy (g);
  dp_frame_reader_destroy (r);
  return 0;
}

/* One row: the rate measured, against the one worked out and against the one
   of the failing case (0 where the two are too close to tell apart). */
static void
judge (const char *what, double db, const counts_t *c, double want,
       double control)
{
  const double n = c->sent, lost = n - c->right;
  double       lo, hi, wlo, whi;
  dp_wilson_z (lost, n, Z_1_IN_1000, &lo, &hi);
  dp_wilson_z (c->wrong, n, Z_1_IN_1000, &wlo, &whi);
  printf ("%-9s %4.1f  %9.0f %6.0f  %.3e (%.3e to %.3e)  %.3e   %.3e "
          "(%.3e to %.3e)  %5.1f %%   %2.0f (under %.1e)\n",
          what, db, n, lost, lost / n, lo, hi, want, c->fer.p_hat, c->fer.lo,
          c->fer.hi,
          lost > 0.0 ? 100.0 * (1.0 - c->fer.p_hat / (lost / n)) : 0.0,
          c->wrong, whi);
  DP_CHECK_MSG (lo <= want && want <= hi, "frames lost as worked out");
  if (control > 0.0)
    DP_CHECK_MSG (!(lo <= control && control <= hi),
                  "the failing case: not the rate with less repaired");
  DP_CHECK_MSG (c->fer.lo <= hi, "fer() is not above the true rate");
  DP_CHECK_MSG (wlo <= lost / n / 65536.0,
                "no more false frames than a CRC of 16 bits lets through");
}

static void marker_bits (uint32_t word, int n, uint8_t *bits);

/* ── the 415 frame ────────────────────────────────────────────────────── */

static size_t
make_415 (void *arg, const uint8_t *data, uint8_t *out)
{
  static uint8_t                 period[LEAD415 + START + 8 * 1024];
  const size_t                   octets = *(const size_t *)arg;
  const dp_ccsds_415_frame_cfg_t c      = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  const size_t n = dp_ccsds_415_period (&c, data, octets - 7u, period,
                                        sizeof period, NULL, NULL);
  if (n <= LEAD415)
    return 0;
  memcpy (out, period + LEAD415, n - LEAD415);
  return n - LEAD415;
}

static int
rates_415 (int check, double lost)
{
  static const size_t  OCTETS[] = { 8, 64, 1024 };
  dp_ccsds_415_frame_t f;
  DP_REQUIRE (dp_ccsds_415_frame_desc (&f, NULL, 1, NULL) == 0);
  for (int i = 0; i < 3; i++)
    for (double db = 4.0; db <= (check ? 6.0 : 10.0); db += 2.0)
      {
        size_t       octets = OCTETS[i];
        const double p      = 0.5 * erfc (sqrt (pow (10.0, db / 10.0)));
        const double body   = pow (1.0 - p, 8.0 * (double)octets);
        const double want   = 1.0 - at_most (START, 1, p) * body;
        const double exact  = 1.0 - at_most (START, 0, p) * body;
        char         what[16];
        counts_t     c;
        if (measure (&f.desc, make_415, &octets, START + 8u * octets,
                     8u * (octets - 7u), db, lost / want, &c, NULL, NULL))
          return 1;
        snprintf (what, sizeof what, "415 %zu", octets);
        judge (what, db, &c, want, octets == 8 ? exact : 0.0);
      }
  return 0;
}

/* ── where the frames go that fer() does not count ────────────────────── */

/* The reader's counting rule, applied over the whole stream at once with the
   frames sent known: every start, in order; one inside a good frame or inside
   a bad one already counted is not counted. The total has to be the reader's
   own. `cover` 0: a bad frame covers its stated length; else so many bits. */
typedef struct
{
  double missed, refused, covered, counted, stray;
} split_t;

static void
split (const dp_wfm_frame_desc_t *frame, const uint8_t *b, size_t n,
       size_t len, const uint8_t *right, size_t cover, split_t *o)
{
  uint8_t marker[START];
  marker_bits (DP_CCSDS_415_START_SEQ, START, marker);
  dp_wfm_frame_desc_layout_t l;
  dp_wfm_frame_desc_layout (frame, &l);
  const int k        = dp_wfm_frame_field_index (frame, "length");
  uint64_t  good_end = 0, bad_end = 0;
  memset (o, 0, sizeof *o);
  for (size_t at = 0; at + START + 8u * 1024u <= n; at++)
    {
      const int truth = at % len == 0;
      if (truth && right[at / len])
        {
          good_end = at + len;
          continue;
        }
      unsigned d = 0;
      for (int i = 0; i < START; i++)
        d += b[at + (size_t)i] ^ marker[i];
      const unsigned inv = d > 1u;
      if (inv && START - d > 1u)
        {
          o->missed += truth;
          continue;
        }
      uint64_t v   = 0;
      int      bad = 0;
      for (size_t i = 0; i < l.field_bits[k]; i++)
        v = 2u * v + (b[at + l.field_off[k] - LEAD415 + i] ^ inv);
      for (unsigned i = 0; i < frame->n_fields; i++)
        if (frame->field[i].fixed)
          for (size_t j = 0; j < l.field_bits[i]; j++)
            bad |= b[at + l.field_off[i] - LEAD415 + j] ^ inv;
      if (bad || v < 7u) /* the field is the octets less one, 8 at least */
        {
          o->refused += truth;
          continue;
        }
      if (at < good_end)
        continue;
      if (at < bad_end)
        {
          o->covered += truth;
          continue;
        }
      o->counted += truth;
      o->stray += !truth;
      bad_end = at + (cover ? cover : START + 8u * (size_t)(v + 1u));
    }
}

static int
splits (int check, double lost)
{
  dp_ccsds_415_frame_t f;
  DP_REQUIRE (dp_ccsds_415_frame_desc (&f, NULL, 1, NULL) == 0);
  printf ("\n415 frames of 8 octets, dB: lost = start missed + refused for "
          "length or a fixed bit + covered by a bad frame + counted\n");
  for (double db = 4.0; db <= (check ? 4.0 : 6.0); db += 2.0)
    {
      size_t       octets = 8;
      const size_t len    = START + 8u * octets;
      const double p      = 0.5 * erfc (sqrt (pow (10.0, db / 10.0)));
      const double want   = 1.0 - at_most (START, 1, p) * pow (1.0 - p, 64.0);
      const size_t cap    = (size_t)(lost / want) * len + 2u * BITS;
      uint8_t     *b = malloc (cap), *right = calloc (cap / len + 1u, 1);
      DP_REQUIRE (b != NULL && right != NULL);
      counts_t c;
      split_t  s, a;
      if (measure (&f.desc, make_415, &octets, len, 8, db, lost / want, &c, b,
                   right))
        return 1;
      const size_t n = (size_t)c.sent * len;
      split (&f.desc, b, n, len, right, 0, &s);
      split (&f.desc, b, n, len, right, len, &a);
      printf ("%4.1f  %5.0f = %5.0f + %5.0f + %5.0f + %5.0f\n", db,
              s.missed + s.refused + s.covered + s.counted, s.missed,
              s.refused, s.covered, s.counted);
      DP_CHECK_MSG (c.bad == s.counted + s.stray,
                    "the rule, applied apart, counts what the reader does");
      DP_CHECK_MSG (c.bad != a.counted + a.stray,
                    "the failing case: not a cover of the shortest frame");
      free (b);
      free (right);
    }
  return 0;
}

/* ── the telemetry frame, with its Reed-Solomon code ──────────────────── */

static size_t
make_tm (void *arg, const uint8_t *data, uint8_t *out)
{
  dp_wfm_frame_ops_t ops;
  dp_ccsds_tm_frame_ops (&ops, NULL);
  return dp_wfm_frame_assemble_data (arg, &ops, data, out, 32 + CODED);
}

static void
marker_bits (uint32_t word, int n, uint8_t *bits)
{
  for (int i = 0; i < n; i++)
    bits[i] = (uint8_t)((word >> (n - 1 - i)) & 1u);
}

static int
rates_tm (int check, double lost)
{
  uint8_t asm_bits[32];
  marker_bits (0x1ACFFC1Du, 32, asm_bits);
  const dp_wfm_seq_t w
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = asm_bits, .len = 32 };
  const dp_wfm_seq_t  p = { .kind = DP_WFM_SEQ_DATA, .len = INFO };
  dp_wfm_frame_desc_t d = { 0 };
  DP_REQUIRE (dp_wfm_frame_add_field (&d, "marker", &w, 1) == 0);
  DP_REQUIRE (dp_wfm_frame_add_field (&d, "frame", &p, 1) == 1);
  DP_REQUIRE (dp_wfm_frame_add_derived (&d, "parity", CODED - INFO) == 2);
  DP_REQUIRE (dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_RS, "frame", "parity")
              == 0);
  d.stage[0].depth = DEPTH;
  DP_REQUIRE (
      dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_RANDOMISE, "frame", "parity")
      == 1);

  const double first = check ? 5.0 : 4.0, last = check ? 5.0 : 6.0;
  for (double db = first; db <= last; db += 0.5)
    {
      const double e     = 0.5 * erfc (sqrt (pow (10.0, db / 10.0)));
      const double octet = 1.0 - pow (1.0 - e, 8.0);
      const double found = at_most (32, 3, e);
      const double want  = 1.0 - found * pow (at_most (255, 16, octet), DEPTH);
      const double less  = 1.0 - found * pow (at_most (255, 15, octet), DEPTH);
      counts_t     c;
      /* a level where nearly nothing is lost ends after 20,000 frames */
      const double frames = fmin (lost / want, 20000.0);
      if (measure (&d, make_tm, &d, 32 + CODED, INFO, db, frames, &c, NULL,
                   NULL))
        return 1;
      judge ("telemetry", db, &c, want, db == 5.0 ? less : 0.0);
    }
  return 0;
}

/* ── the marker alone, and noise alone ──────────────────────────────────── */

/* 0x034776C7272895B0 is CCSDS 131.0-B's marker for its rate 1/2 LDPC codes. */
static const struct
{
  uint32_t word[2];
  int      n, allowed;
} M[] = { { { 0xEB90u }, 16, 1 },
          { { 0xFAF320u }, 24, 2 },
          { { 0x1ACFFC1Du }, 32, 3 },
          { { 0x034776C7u, 0x272895B0u }, 64, 6 } };

enum
{
  MARKERS = sizeof M / sizeof *M
};

/* A reader of marker `i` and 8 bits, with no check. */
static dp_frame_reader_state_t *
marker_alone (int i, uint8_t bits[64])
{
  marker_bits (M[i].word[0], M[i].n < 32 ? M[i].n : 32, bits);
  if (M[i].n > 32)
    marker_bits (M[i].word[1], M[i].n - 32, bits + 32);
  const dp_wfm_seq_t w
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = bits, .len = (size_t)M[i].n };
  const dp_wfm_seq_t  p = { .kind = DP_WFM_SEQ_DATA, .len = 8 };
  dp_wfm_frame_desc_t d = { 0 };
  if (dp_wfm_frame_add_field (&d, "marker", &w, 1) != 0
      || dp_wfm_frame_add_field (&d, "data", &p, 1) != 1)
    return NULL;
  return dp_frame_reader_create (&d, -1, 0, 0, NULL);
}

static int
missed_markers (double trials)
{
  static const double BER[] = { 1.0 / 80.0, DP_SYNCWORD_REF_BER };
  uint32_t            st    = 42344u;

  printf ("\na marker alone: marker, errors allowed, bits wrong, sent, "
          "missed (interval) / worked out\n");
  for (int e = 0; e < 2; e++)
    for (int i = 0; i < MARKERS; i++)
      {
        uint8_t                  bits[64], got[72];
        dp_frame_reader_state_t *r = marker_alone (i, bits);
        DP_REQUIRE (r != NULL);
        const uint32_t wrong = (uint32_t)(BER[e] * 4294967296.0);
        const size_t   len   = (size_t)M[i].n + 8u;
        double         lost  = 0.0, lo, hi;
        for (double t = 0.0; t < trials; t += 1.0)
          {
            for (size_t k = 0; k < len; k++)
              got[k] = (uint8_t)((k < (size_t)M[i].n ? bits[k] : 0u)
                                 ^ (dp_xs32 (&st) < wrong));
            dp_frame_reader_reset (r);
            lost += dp_frame_reader_push (r, got, len) == 0;
          }
        dp_frame_reader_destroy (r);
        dp_wilson_z (lost, trials, Z_1_IN_1000, &lo, &hi);
        const double want  = 1.0 - at_most (M[i].n, M[i].allowed, BER[e]);
        const double less  = 1.0 - at_most (M[i].n, M[i].allowed - 1, BER[e]);
        const double limit = 1.0 - at_most (16, 1, BER[e]);
        printf ("%2d bits  %d  1 in %2.0f  %.0f  %.3e (%.3e to %.3e) / %.3e\n",
                M[i].n, M[i].allowed, 1.0 / BER[e], trials, lost / trials, lo,
                hi, want);
        DP_CHECK_MSG (lo <= want && want <= hi, "missed as worked out");
        DP_CHECK_MSG (want <= limit * (1.0 + 1e-12) && lo <= limit,
                      "and no more often than 0xEB90 with one error");
        if (e == 1)
          DP_CHECK_MSG (!(lo <= less && less <= hi) && less > limit,
                        "the failing case: one error less misses more often");
      }
  return 0;
}

static int
false_starts (double many, double most)
{
  uint32_t st = 42143u;

  printf ("\nnoise alone: marker, errors allowed, bits, starts, one in / "
          "worked out\n");
  for (int i = 0; i < MARKERS; i++)
    {
      uint8_t                  bits[64];
      dp_frame_reader_state_t *r = marker_alone (i, bits);
      DP_REQUIRE (r != NULL);
      DP_CHECK (dp_frame_reader_get_max_errors (r) == M[i].allowed);

      const double want = 2.0 * at_most (M[i].n, M[i].allowed, 0.5);
      const double less = 2.0 * at_most (M[i].n, M[i].allowed - 1, 0.5);
      double       n = 0.0, starts = 0.0, lo, hi;
      while (n < many / want && n < most)
        {
          for (size_t k = 0; k < BATCH; k++)
            rx[k] = (uint8_t)(dp_xs32 (&st) >> 31);
          starts += (double)dp_frame_reader_push (r, rx, BATCH);
          n += BATCH;
        }
      dp_frame_reader_destroy (r);
      dp_wilson_z (starts, n, Z_1_IN_1000, &lo, &hi);
      if (starts > 0.0)
        printf ("%2d bits  %d  %.0f  %.0f  %.0f (%.0f to %.0f) / %.0f\n",
                M[i].n, M[i].allowed, n, starts, n / starts, 1.0 / hi,
                1.0 / lo, 1.0 / want);
      else
        printf ("%2d bits  %d  %.0f  none  over %.0f / %.3g\n", M[i].n,
                M[i].allowed, n, 1.0 / hi, 1.0 / want);
      DP_CHECK_MSG (lo <= want && want <= hi, "false starts as worked out");
      /* too rare to tell the two apart by counting */
      if (want * n < 1.0)
        {
          DP_CHECK_MSG (starts == 0.0, "none at all from a long marker");
          continue;
        }
      DP_CHECK_MSG (!(lo <= less && less <= hi),
                    "the failing case: not the rate with one error less");
    }
  return 0;
}

/* ── the bits ahead of the marker ─────────────────────────────────────── */

static int
known_bits (int check, double errors)
{
  /* Es/N0, bits missing from the run; 1.31 dB is 1 bit in 20 wrong, and
     -4.51 dB is 1 in 5 */
  static const struct
  {
    double db;
    size_t missing;
  } AT[] = { { -4.51, 0 }, { 1.31, 0 }, { 4.0, 0 },  { 4.0, 20 },
             { 4.0, 203 }, { 6.0, 0 },  { 6.0, 20 }, { 6.0, 203 },
             { 8.0, 0 },   { 8.0, 20 }, { 8.0, 203 } };
  dp_ccsds_415_frame_t f;
  uint8_t              ahead[LEAD415];
  DP_REQUIRE (dp_ccsds_415_frame_desc (&f, NULL, 1, NULL) == 0);
  dp_wfm_frame_desc_layout_t l;
  dp_wfm_frame_desc_layout (&f.desc, &l);
  for (unsigned i = 0; l.field_off[i] < LEAD415; i++)
    DP_REQUIRE (dp_wfm_field_render (&f.desc.field[i], ahead + l.field_off[i],
                                     l.field_bits[i])
                == l.field_bits[i]);

  printf ("\nthe known bits: Es/N0 dB, bits missing from the run, frames "
          "sent, known bits a frame, ber() (interval) / the bit error rate, "
          "the described run counted whole\n");
  for (size_t i = 0; i < sizeof AT / sizeof *AT; i++)
    {
      const double db      = AT[i].db;
      const size_t missing = AT[i].missing;
      if (check && db > 6.0)
        continue;
      /* at 1 in 5 hardly a frame has a piece that counts */
      const double least  = db < 0.0 ? 10000.0 : 0.0;
      const double p      = 0.5 * erfc (sqrt (pow (10.0, db / 10.0)));
      size_t       octets = 24;
      const size_t run    = LEAD415 - missing;
      const size_t len = run + START + 8u * octets, many = BATCH / len;
      uint32_t     st     = 4215u;
      double       frames = 0.0, wrong = 0.0;
      dp_frame_reader_state_t *r
          = dp_frame_reader_create (&f.desc, -1, 0, CONF_1_IN_1000, NULL);
      dp_awgn_state_t *g = dp_awgn_create (
          4215u, dp_awgn_amplitude_for_snr ((float)db, 1.0f));
      DP_REQUIRE (r != NULL && g != NULL);
      while (frames < least || frames * (double)run * p < errors)
        {
          for (size_t k = 0; k < many * 8u * (octets - 7u); k++)
            data_bits[k] = (uint8_t)(dp_xs32 (&st) >> 31);
          for (size_t k = 0; k < many; k++)
            {
              uint8_t *at = sent + k * len;
              memcpy (at, ahead + missing, run);
              DP_REQUIRE (make_415 (&octets,
                                    data_bits + k * 8u * (octets - 7u),
                                    at + run)
                          == len - run);
            }
          through_noise (g, sent, many * len, rx);
          for (size_t k = 1; k < many; k++)
            for (size_t b = 1; b <= LEAD415; b++)
              wrong += rx[k * len + run - b] ^ ahead[LEAD415 - b];
          (void)dp_frame_reader_push (r, rx, many * len);
          frames += (double)many;
        }
      dp_frame_reader_end (r);
      const dp_rate_interval_t b = dp_frame_reader_ber (r);
      const double             whole
          = wrong / (frames * (1.0 - 1.0 / (double)many) * LEAD415);
      printf ("%4.1f  %3zu  %8.0f  %3.0f  %.3e (%.3e to %.3e) / %.3e  "
              "%.3e\n",
              db, missing, frames, (double)b.symbols / frames, b.p_hat, b.lo,
              b.hi, p, whole);
      if (db < 0.0)
        DP_CHECK_MSG (b.symbols > 0 && b.hi < p,
                      "ber() reads low where 1 bit in 5 is wrong");
      else
        DP_CHECK_MSG (b.lo <= p && p <= b.hi, "ber() is the bit error rate");
      if (missing)
        DP_CHECK_MSG (whole > b.hi,
                      "the failing case: not the described run, whole");
      if (db >= 4.0)
        DP_CHECK (b.symbols > 0.4 * (double)run * frames);
      dp_awgn_destroy (g);
      dp_frame_reader_destroy (r);
    }
  return 0;
}

/* ── against what was sent ────────────────────────────────────────────── */

/* The next `n` bits of what is sent: random ones, or those of `pn`. */
static void
next_data (dp_pn_state_t *pn, uint32_t *st, uint8_t *out, size_t n)
{
  for (size_t k = 0; k < n; k++)
    out[k] = pn ? dp_pn_step (pn) : (uint8_t)(dp_xs32 (st) >> 31);
}

static int
truths (int check, double lost)
{
  static const uint32_t PN[] = { 0, 9, 15, 23 };
  dp_ccsds_415_frame_t  f;
  DP_REQUIRE (dp_ccsds_415_frame_desc (&f, NULL, 1, NULL) == 0);
  printf ("\nagainst what was sent, 415 frames with 17 octets of data: sent "
          "as, Es/N0 dB, frames, true_fer() (interval) / worked out, fer(), "
          "true_ber() (interval) / the bit error rate, unplaced, gaps\n");
  for (size_t i = 0; i < sizeof PN / sizeof *PN; i++)
    for (double db = 4.0; db <= (check ? 6.0 : 8.0); db += 2.0)
      {
        size_t       octets = 24;
        const size_t len = START + 8u * octets, n = 8u * (octets - 7u);
        const size_t many  = BATCH / len;
        const double p     = 0.5 * erfc (sqrt (pow (10.0, db / 10.0)));
        const double body  = pow (1.0 - p, 8.0 * (double)octets);
        const double want  = 1.0 - at_most (START, 1, p) * body;
        const double exact = 1.0 - at_most (START, 0, p) * body;
        /* enough at 6 dB to tell the failing cases apart */
        const double             more = db == 6.0 ? 30.0 : 1.0;
        uint32_t                 st = 4216u, noise = 4217u;
        double                   frames = 0.0;
        dp_frame_reader_state_t *r
            = dp_frame_reader_create (&f.desc, -1, 0, CONF_1_IN_1000, NULL);
        dp_awgn_state_t *g = dp_awgn_create (
            4216u, dp_awgn_amplitude_for_snr ((float)db, 1.0f));
        dp_pn_state_t *pn = PN[i] ? dp_pn_create (dp_pn_mls_poly (PN[i]), 1u,
                                                  PN[i], DP_PN_FIBONACCI)
                                  : NULL;
        DP_REQUIRE (r != NULL && g != NULL && (pn != NULL) == (PN[i] != 0));
        if (pn)
          DP_REQUIRE (dp_frame_reader_set_truth_pn (r, PN[i], 0, NULL) == 0);
        for (int part = 0; part < 2; part++)
          {
            for (size_t k = 0; k < 20000; k++)
              rx[k] = (uint8_t)(dp_xs32 (&noise) >> 31);
            (void)dp_frame_reader_push (r, rx, 20000);
            while (part == 0 && frames < more * lost / want)
              {
                for (size_t k = 0; k < many; k++)
                  {
                    next_data (pn, &st, data_bits, n);
                    DP_REQUIRE (make_415 (&octets, data_bits, sent + k * len)
                                == len);
                    if (!pn)
                      DP_REQUIRE (
                          dp_frame_reader_add_truth (r, data_bits, n, NULL)
                          == 0);
                  }
                through_noise (g, sent, many * len, rx);
                (void)dp_frame_reader_push (r, rx, many * len);
                frames += (double)many;
              }
          }
        dp_frame_reader_end (r);
        const dp_rate_interval_t      tf    = dp_frame_reader_true_fer (r);
        const dp_rate_interval_t      tb    = dp_frame_reader_true_ber (r);
        const dp_rate_interval_t      fe    = dp_frame_reader_fer (r);
        const dp_frame_truth_counts_t c     = dp_frame_reader_truth_counts (r);
        char                          as[8] = "list";
        if (pn)
          snprintf (as, sizeof as, "PN%u", PN[i]);
        printf ("%-5s %4.1f  %7.0f  %.3e (%.3e to %.3e) / %.3e  %.3e  "
                "%.3e (%.3e to %.3e) / %.3e  %zu  %zu\n",
                as, db, frames, tf.p_hat, tf.lo, tf.hi, want, fe.p_hat,
                tb.p_hat, tb.lo, tb.hi, p, c.unplaced, c.gaps);
        DP_CHECK_MSG (tf.lo <= want && want <= tf.hi,
                      "true_fer() is the rate worked out");
        DP_CHECK_MSG (tb.lo <= p && p <= tb.hi,
                      "true_ber() is the bit error rate");
        DP_CHECK_MSG ((double)tf.symbols > 0.99 * frames,
                      "and covers what was sent");
        if (db == 6.0)
          {
            DP_CHECK_MSG (!(tf.lo <= exact && exact <= tf.hi),
                          "the failing case: not the rate with an exact "
                          "marker");
            DP_CHECK_MSG (!(tf.lo <= fe.p_hat && fe.p_hat <= tf.hi),
                          "the failing case: not fer(), which misses some");
          }
        if (pn)
          dp_pn_destroy (pn);
        dp_awgn_destroy (g);
        dp_frame_reader_destroy (r);
      }
  return 0;
}

/* The share of single frames that a sequence is found in. */
static int
found_alone (double trials)
{
  static const uint32_t PN[]    = { 9, 11, 15, 23 };
  static const size_t   BYTES[] = { 17, 64 };
  static const double   BER[]   = { 0.0125, 0.1 };
  dp_ccsds_415_frame_t  f;
  uint32_t              st = 4218u;
  DP_REQUIRE (dp_ccsds_415_frame_desc (&f, NULL, 1, NULL) == 0);
  dp_frame_reader_state_t *r
      = dp_frame_reader_create (&f.desc, -1, 0, CONF_1_IN_1000, NULL);
  DP_REQUIRE (r != NULL);
  printf ("\none frame, its sequence found by its data alone: sequence, "
          "octets, bits wrong, frames, not placed (interval) / at most\n");
  for (int i = 0; i < 4; i++)
    for (int o = 0; o < 2; o++)
      for (int e = 0; e < 2; e++)
        {
          const size_t   n = 8u * BYTES[o], L = PN[i];
          size_t         all   = BYTES[o] + 7u;
          const uint32_t wrong = (uint32_t)(BER[e] * 4294967296.0);
          const uint64_t top   = ((uint64_t)1 << L) - 1u;
          /* no stretch of L bits free of errors, over the limit, or a
             quarter of the first 64 wrong */
          const int limit
              = dp_syncword_max_errors (n, (size_t)2 << L, DP_FRAME_TRUTH_PFA);
          const double none
              = pow (1.0 - pow (1.0 - BER[e], (double)L), (double)(n / L));
          const double most = none + 1.0 - at_most ((int)n, limit, BER[e])
                              + 1.0 - at_most (64, 15, BER[e]);
          double       lack = 0.0, lo, hi;
          for (double t = 0.0; t < trials; t += 1.0)
            {
              const uint64_t seed
                  = 1u + ((uint64_t)dp_xs32 (&st) * 65537u) % top;
              const unsigned inv = dp_xs32 (&st) >> 31;
              dp_pn_state_t *pn  = dp_pn_create (
                  dp_pn_mls_poly (PN[i]), seed, PN[i],
                  dp_xs32 (&st) >> 31 ? DP_PN_FIBONACCI : DP_PN_GALOIS);
              DP_REQUIRE (pn != NULL);
              for (size_t k = 0; k < n; k++)
                data_bits[k] = (uint8_t)(dp_pn_step (pn) ^ inv);
              dp_pn_destroy (pn);
              const size_t len = make_415 (&all, data_bits, sent);
              DP_REQUIRE (len != 0);
              /* behind the header, whose damage is another question */
              for (size_t k = START + 40u; k < START + 40u + n; k++)
                sent[k] ^= dp_xs32 (&st) < wrong;
              dp_frame_reader_reset (r);
              DP_REQUIRE (dp_frame_reader_set_truth_pn (r, PN[i], 0, NULL)
                          == 0);
              (void)dp_frame_reader_push (r, sent, len);
              dp_frame_reader_end (r);
              const dp_frame_truth_counts_t c
                  = dp_frame_reader_truth_counts (r);
              lack += c.good + c.bad + c.wrong != 1u;
            }
          dp_wilson_z (lack, trials, Z_1_IN_1000, &lo, &hi);
          printf ("PN%-2u  %2zu  1 in %2.0f  %.0f  %.2e (%.2e to %.2e) / "
                  "%.1e\n",
                  PN[i], BYTES[o], 1.0 / BER[e], trials, lack / trials, lo, hi,
                  most);
          DP_CHECK_MSG (lo <= most, "placed as often as promised");
        }
  dp_frame_reader_destroy (r);
  return 0;
}

int
main (int argc, char **argv)
{
  const int    check = argc > 1 && strcmp (argv[1], "--check") == 0;
  const double lost  = check ? 300.0 : 4000.0;
  printf ("frame, Es/N0 dB, sent, lost, rate lost (interval), worked out, "
          "fer() (interval), how far below, false frames\n");
  if (rates_415 (check, lost))
    return 1;
  if (rates_tm (check, lost))
    return 1;
  if (splits (check, lost))
    return 1;
  if (missed_markers (check ? 20000.0 : 1000000.0))
    return 1;
  if (known_bits (check, check ? 1000.0 : 20000.0))
    return 1;
  if (truths (check, lost))
    return 1;
  if (found_alone (check ? 1000.0 : 100000.0))
    return 1;
  if (false_starts (lost, check ? 4e7 : 2e9))
    return 1;
  DP_TEST_END ("frame_reader_rates");
}
