/*
 * test_frame_reader_core.c -- frames out of a stream of bits.
 *
 * Two kinds of check. Streams built by hand, where the frames sent are known.
 * And an ORACLE: the rules of docs/design/frames.md read a
 * second time, slowly, over the whole stream at once, with no store, no
 * events and no state. The reader has to agree with it on noisy streams,
 * however they are cut into calls and wherever the state is saved.
 */
#include "doppler/ccsds/ccsds_415_frame.h"
#include "doppler/ccsds_tc/ccsds_tc.h"
#include "doppler/ccsds_tm/ccsds_tm_frame.h"
#include "doppler/dp_syncword.h"
#include "doppler/frame_reader/frame_reader_core.h"
#include "doppler/frame_reader/frame_reader_private.h"
#include "dp_alloc_inject_test.h"
#include "dp_chunk_inv.h"
#include "dp_rng_test.h"
#include "dp_state_test.h"
#include "dp_test.h"

#include <stdlib.h>
#include <string.h>

enum
{
  LEAD   = DP_CCSDS_415_CODE_ONLY_SYM + DP_CCSDS_415_ACQ_BITS,
  HDR    = 16 + 40, /* the start sequence and the header */
  CAP    = 400000,
  ROWS   = 4000,
  MAX415 = 16 + 8 * 1024
};

static uint8_t  S[CAP];
static size_t   n_s;
static uint32_t rng = 4214u;

static void
put (const uint8_t *b, size_t n, unsigned inv)
{
  for (size_t i = 0; i < n; i++)
    S[n_s++] = (uint8_t)(b[i] ^ inv);
}

static void
put_random (size_t n)
{
  for (size_t i = 0; i < n; i++)
    S[n_s++] = (uint8_t)(dp_xs32 (&rng) >> 31);
}

/* One 415 frame from its start sequence on; `acq` bits of the run before it.
   Returns the stream index of its start. */
static size_t
put_415 (size_t octets, unsigned seq, unsigned inv, size_t acq,
         const uint8_t *data, uint8_t *sent)
{
  static uint8_t           period[LEAD + MAX415];
  static uint8_t           rnd[8 * DP_CCSDS_415_DATA_MAX];
  dp_ccsds_415_frame_cfg_t c = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  c.seq                      = seq;
  if (!data)
    {
      for (size_t i = 0; i < 8 * octets; i++)
        rnd[i] = (uint8_t)(dp_xs32 (&rng) >> 31);
      data = rnd;
    }
  const size_t n = dp_ccsds_415_period (&c, data, octets, period,
                                        sizeof period, NULL, NULL);
  if (n == 0)
    DP_RECORD_FAIL ();
  put (period + LEAD - acq, acq, inv);
  const size_t at = n_s;
  put (period + LEAD, n - LEAD, inv);
  if (sent)
    memcpy (sent, data, 8 * octets);
  return at;
}

static dp_frame_reader_state_t *
reader_415 (void)
{
  dp_ccsds_415_frame_t f;
  const char          *why = NULL;
  if (dp_ccsds_415_frame_desc (&f, NULL, 17, NULL) != 0)
    return NULL;
  dp_frame_reader_state_t *r
      = dp_frame_reader_create (&f.desc, -1, 0, 0.0, &why);
  memset (&f, 0xA5, sizeof f); /* copied: the caller's may go */
  if (!r)
    printf ("  refused: %s\n", why ? why : "(no reason)");
  return r;
}

/* ── the oracle ───────────────────────────────────────────────────────── */

typedef struct
{
  dp_frame_reader_row_t row[ROWS];
  size_t                n, good, bad;
} result_t;

typedef struct
{
  size_t at, len;
  int    inv, verdict; /* 1, 0 or -1; 2 = no frame; 3 = refused, inside */
  dp_wfm_frame_rx_t rx;
} seen_t;

static void
oracle (const dp_wfm_frame_desc_t *frame, size_t lead, size_t n_marker,
        const uint8_t *marker, unsigned errors, size_t shortest,
        size_t longest, result_t *o)
{
  static seen_t  p[ROWS];
  static uint8_t w[LEAD + MAX415 + 64];
  size_t         np = 0;
  memset (o, 0, sizeof *o);
  dp_wfm_frame_ops_t ops;
  dp_ccsds_tm_frame_ops (&ops, NULL);

  for (size_t at = 0; at + shortest <= n_s; at++)
    {
      unsigned d = 0;
      for (size_t i = 0; i < n_marker; i++)
        d += S[at + i] ^ marker[i];
      if (d > errors && n_marker - d > errors)
        continue;
      dp_wfm_frame_desc_t        t = *frame;
      dp_wfm_frame_desc_layout_t l;
      const unsigned             inv = d > errors;
      DP_CHECK (np < ROWS);
      if (np == ROWS)
        return;
      seen_t *e = &p[np++];
      memset (e, 0, sizeof *e);
      e->at  = at;
      e->inv = (int)inv;
      (void)dp_wfm_frame_desc_layout (&t, &l);
      memset (w, 0, lead);
      const int k = dp_wfm_frame_field_index (&t, "length");
      if (k >= 0)
        {
          uint64_t v = 0;
          for (size_t i = 0; i < l.field_bits[k]; i++)
            v = 2u * v + (S[at + l.field_off[k] - lead + i] ^ inv);
          if (dp_wfm_frame_desc_resize (&t, v, NULL) != 0)
            {
              e->verdict = 2;
              continue;
            }
          (void)dp_wfm_frame_desc_layout (&t, &l);
        }
      e->len = l.frame_bits - lead;
      for (unsigned i = 0; i < t.n_fields; i++)
        if (t.field[i].fixed) /* all zeros in the frames of this test */
          for (size_t b = 0; b < l.field_bits[i]; b++)
            if (S[at + l.field_off[i] - lead + b] ^ inv)
              e->verdict = 2;
      if (e->verdict == 2)
        continue;
      if (at + e->len > n_s)
        {
          e->verdict = 4; /* not ended: nothing is said of it yet */
          continue;
        }
      for (size_t i = 0; i < e->len; i++)
        w[lead + i] = (uint8_t)(S[at + i] ^ inv);
      e->verdict = dp_wfm_frame_check (&t, &ops, w, &e->rx);
    }

  /* Given out in the order they end, unless inside a good one. */
  for (size_t end = 0; end <= n_s; end++)
    for (size_t i = 0; i < np; i++)
      {
        if (p[i].at + p[i].len != end || p[i].len == 0
            || (p[i].verdict != 1 && p[i].verdict != -1))
          continue;
        for (size_t j = 0; j < i; j++)
          if (p[j].verdict == 1 && p[j].at + p[j].len <= end
              && p[i].at < p[j].at + p[j].len)
            p[i].verdict = 3;
        if (p[i].verdict == 3)
          continue;
        dp_frame_reader_row_t *r = &o->row[o->n++];
        r->at                    = p[i].at;
        r->n_bits                = lead + p[i].len;
        r->inverted              = (uint8_t)p[i].inv;
        r->passed                = p[i].verdict == 1;
        o->good += p[i].verdict == 1;
      }
  /* Bad ones, earliest first, once a longest frame has passed. */
  size_t bad_end = 0;
  for (size_t i = 0; i < np; i++)
    {
      if (p[i].verdict != 0 || p[i].at + longest > n_s || p[i].at < bad_end)
        continue;
      int in = 0;
      for (size_t j = 0; j < i; j++)
        in |= p[j].verdict == 1 && p[i].at < p[j].at + p[j].len;
      if (in)
        continue;
      o->bad++;
      bad_end = p[i].at + p[i].len;
    }
}

/* Push S in pieces of up to `piece` bits (0: one call). With `save`, every
   piece goes to a new reader restored from the one before. */
static int
run (const dp_wfm_frame_desc_t *frame, size_t piece, int save, result_t *o)
{
  memset (o, 0, sizeof *o);
  dp_frame_reader_state_t *r
      = dp_frame_reader_create (frame, -1, 0, 0.0, NULL);
  DP_REQUIRE (r != NULL);
  uint8_t *blob = malloc (dp_frame_reader_state_bytes (r));
  DP_REQUIRE (blob != NULL);
  uint32_t st = 77u;
  for (size_t i = 0; i < n_s;)
    {
      size_t n = piece ? 1u + dp_xs32 (&st) % piece : n_s;
      n        = n < n_s - i ? n : n_s - i;
      if (save && i)
        {
          dp_frame_reader_get_state (r, blob);
          dp_frame_reader_destroy (r);
          r = dp_frame_reader_create (frame, -1, 0, 0.0, NULL);
          DP_REQUIRE (r != NULL);
          DP_REQUIRE (dp_frame_reader_set_state (r, blob) == DP_OK);
        }
      const size_t got = dp_frame_reader_push (r, S + i, n);
      DP_REQUIRE (o->n + got <= ROWS);
      DP_CHECK (dp_frame_reader_frames (r, 0, o->row + o->n, ROWS - o->n)
                == got);
      o->n += got;
      i += n;
    }
  o->good = dp_frame_reader_get_good_frames (r);
  o->bad  = dp_frame_reader_get_bad_frames (r);
  dp_frame_reader_destroy (r);
  free (blob);
  return 0;
}

static int
same (const result_t *a, const result_t *b)
{
  if (a->n != b->n || a->good != b->good || a->bad != b->bad)
    {
      printf ("  rows %zu/%zu good %zu/%zu bad %zu/%zu\n", a->n, b->n, a->good,
              b->good, a->bad, b->bad);
      return 0;
    }
  for (size_t i = 0; i < a->n; i++)
    if (a->row[i].at != b->row[i].at || a->row[i].n_bits != b->row[i].n_bits
        || a->row[i].inverted != b->row[i].inverted
        || a->row[i].passed != b->row[i].passed)
      return 0;
  return 1;
}

/* ── known streams ────────────────────────────────────────────────────── */

/* Every length, both polarities, runs of any length and idle bits or none
   between the frames: each comes out once, in its place, with its data. */
static int
test_known_frames (void)
{
  static uint8_t           sent[8 * DP_CCSDS_415_DATA_MAX];
  static uint8_t           got[LEAD + MAX415];
  static const size_t      octets[] = { 1, 2, 17, 64, 511, 1017, 1 };
  static const size_t      idle[]   = { 0, 8, 64, 1 };
  dp_frame_reader_state_t *r        = reader_415 ();
  DP_REQUIRE (r != NULL);
  DP_CHECK (dp_frame_reader_get_max_errors (r) == 1);
  size_t good = 0;
  for (size_t i = 0; i < 28; i++)
    {
      const size_t   k   = octets[i % 7];
      const unsigned inv = i & 1u;
      n_s                = 0;
      put_random (idle[i % 4]);
      const size_t at
          = put_415 (k, (unsigned)i, inv, i % 3 ? 128 : 0, NULL, sent);
      const size_t   flip = at + (i * 5u) % 16u;
      const uint64_t t0   = r->at;
      if (i % 2)
        S[flip] ^= 1u; /* one error in the marker is allowed */

      /* all but the last bit: nothing; the last bit: the frame */
      DP_CHECK (dp_frame_reader_push (r, S, n_s - 1) == 0);
      DP_REQUIRE (dp_frame_reader_push (r, S + n_s - 1, 1) == 1);
      dp_frame_reader_row_t row;
      DP_REQUIRE (dp_frame_reader_frames (r, 0, &row, 1) == 1);
      DP_CHECK (row.at == t0 + at && row.inverted == inv && row.passed == 1
                && row.units == 1 && row.ok == 1 && row.checked == 1);
      DP_CHECK (row.n_bits == LEAD + HDR + 8 * k + 16
                && row.data_bits == 8 * k);
      DP_CHECK (dp_frame_reader_frame_data (r, 0, got, sizeof got, NULL)
                    == 8 * k
                && memcmp (got, sent, 8 * k) == 0);
      DP_CHECK (dp_frame_reader_frame_bits (r, 0, got, sizeof got, NULL)
                == row.n_bits);
      DP_CHECK_MSG (got[0] == 0 && got[LEAD - 128] == 1 && got[LEAD] == 1
                        && memcmp (got + LEAD + HDR, sent, 8 * k) == 0,
                    "the frame in its described layout and polarity");
      DP_CHECK (dp_frame_reader_frame_data_max_out (r) == 8 * k
                && dp_frame_reader_frame_bits_max_out (r) == row.n_bits);
      const char *why = NULL;
      DP_CHECK (dp_frame_reader_frame_data (r, 1, got, sizeof got, &why) == 0
                && why && strstr (why, "no frame"));
      DP_CHECK (dp_frame_reader_frame_data (r, 0, got, 8 * k - 1, &why) == 0
                && strstr (why, "shorter"));
      DP_CHECK (dp_frame_reader_get_good_frames (r) == ++good);
    }
  dp_frame_reader_end (r);
  DP_CHECK (dp_frame_reader_get_bad_frames (r) == 0);
  dp_frame_reader_destroy (r);
  return 0;
}

/* Good frames back to back, more of them than the longest one is long: every
   one comes out in its place however the stream is cut. Most of the time the
   reader holds several that have ended and one that has not, where a compiler
   can take the one event for the other (doppler#4318). */
static int
test_clean_frames_any_cut (void)
{
  enum
  {
    FRAMES = 200
  };
  static size_t       at[FRAMES];
  static result_t     got;
  static const size_t piece[] = { 1, 156, 781, 3906, 0 };
  n_s                         = 0;
  for (size_t i = 0; i < FRAMES; i++)
    {
      put_random (i % 97u);
      at[i] = put_415 (64, (unsigned)i & 255u, 0, 128, NULL, NULL);
    }
  for (size_t k = 0; k < sizeof piece / sizeof *piece; k++)
    {
      DP_REQUIRE (run (dp_ccsds_415_frame_default (), piece[k], 0, &got) == 0);
      size_t in_place = 0;
      for (size_t i = 0; i < FRAMES && i < got.n; i++)
        in_place += got.row[i].at == at[i];
      if (in_place != FRAMES || got.good != FRAMES)
        printf ("  pieces of up to %zu bits (0: one call): %zu of %d frames "
                "came out\n",
                piece[k], got.good, FRAMES);
      DP_CHECK_MSG (in_place == FRAMES && got.n == FRAMES
                        && got.good == FRAMES,
                    "every clean frame comes out, however the stream is cut");
    }
  return 0;
}

/* What is no frame, what is a bad one, and when a bad one counts. */
static int
test_bad_and_none (void)
{
  dp_frame_reader_state_t *r = reader_415 ();
  DP_REQUIRE (r != NULL);
  n_s             = 0;
  const size_t at = put_415 (17, 0, 0, 128, NULL, NULL);
  S[at + HDR + 5] ^= 1u; /* a data bit */
  const size_t due = at + MAX415;
  memset (S + n_s, 0, MAX415);
  DP_CHECK (dp_frame_reader_push (r, S, due - 1) == 0);
  DP_CHECK_MSG (dp_frame_reader_get_bad_frames (r) == 0,
                "a longer frame could still turn out good and cover it");
  DP_CHECK (dp_frame_reader_push (r, S + due - 1, 1) == 0);
  DP_CHECK_MSG (dp_frame_reader_get_bad_frames (r) == 1,
                "one longest frame after its start it counts");
  const dp_rate_interval_t f = dp_frame_reader_fer (r);
  DP_CHECK (f.errors == 1 && f.hi > f.lo);

  /* a wrong version, a wrong spare bit, a length no frame has: no frame */
  static const size_t bit[] = { 16, 17, 20, 21 };
  for (size_t i = 0; i < 5; i++)
    {
      dp_frame_reader_reset (r);
      n_s            = 0;
      const size_t b = put_415 (17, 0, 0, 0, NULL, NULL);
      if (i < 4)
        S[b + bit[i]] ^= 1u;
      else
        memset (S + b + 38, 0, 10); /* the length field: 0 */
      memset (S + n_s, 0, MAX415);
      DP_CHECK (dp_frame_reader_push (r, S, b + MAX415) == 0);
      DP_CHECK (dp_frame_reader_get_bad_frames (r) == 0);
    }

  /* a damaged length holds nothing up: the frame behind it comes out with
     its own last bit, and the damaged one counts once */
  dp_frame_reader_reset (r);
  n_s             = 0;
  const size_t d1 = put_415 (17, 0, 0, 0, NULL, NULL);
  S[d1 + 38] ^= 1u; /* 512 octets longer */
  put_415 (17, 1, 0, 0, NULL, NULL);
  DP_CHECK (dp_frame_reader_push (r, S, n_s - 1) == 0);
  DP_CHECK (dp_frame_reader_push (r, S + n_s - 1, 1) == 1);
  memset (S, 0, MAX415);
  DP_CHECK (dp_frame_reader_push (r, S, MAX415) == 0);
  DP_CHECK (dp_frame_reader_get_good_frames (r) == 1
            && dp_frame_reader_get_bad_frames (r) == 1);

  /* the signal lost: a frame under way is bad once its length is read */
  for (int read = 0; read < 2; read++)
    {
      dp_frame_reader_reset (r);
      n_s            = 0;
      const size_t e = put_415 (64, 0, 0, 0, NULL, NULL);
      DP_CHECK (dp_frame_reader_push (r, S, e + 16 + 64 - !read) == 0);
      dp__frame_reader_lost (r);
      DP_CHECK (dp_frame_reader_get_bad_frames (r) == (size_t)read);
      DP_CHECK_MSG (dp_frame_reader_push (r, S + e + 80, n_s - e - 80) == 0,
                    "what follows a loss is another stream");
      n_s                      = 0;
      const size_t          e2 = put_415 (1, 0, 0, 0, NULL, NULL);
      const uint64_t        t  = r->at;
      dp_frame_reader_row_t row;
      DP_REQUIRE (dp_frame_reader_push (r, S, n_s) == 1);
      (void)dp_frame_reader_frames (r, 0, &row, 1);
      DP_CHECK_MSG (row.at == t + e2, "`at` goes on counting");
    }
  dp_frame_reader_destroy (r);
  return 0;
}

/* `at` counts from creation or reset(), over end() and a saved state. For
   frames that follow each other it advances by n_bits, and a bit lost on the
   way shows as -1. */
static int
test_at (void)
{
  dp_frame_reader_state_t *r = reader_415 ();
  DP_REQUIRE (r != NULL);
  uint8_t *blob = malloc (dp_frame_reader_state_bytes (r));
  DP_REQUIRE (blob != NULL);
  dp_frame_reader_row_t row[4];
  for (int lost = 0; lost < 2; lost++)
    {
      dp_frame_reader_reset (r);
      n_s = 0;
      for (unsigned i = 0; i < 4; i++)
        {
          static uint8_t           p[LEAD + MAX415], d[8 * 9];
          dp_ccsds_415_frame_cfg_t c = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
          const size_t n = dp_ccsds_415_period (&c, d, 2u * i + 1u, p,
                                                sizeof p, NULL, NULL);
          DP_REQUIRE (n > 0);
          put (p, n, 0);
          if (i == 1 && lost)
            n_s--; /* the next run's first bit takes its last one's place */
          if (i == 1)
            {
              DP_REQUIRE (dp_frame_reader_push (r, S, n_s)
                          == (size_t)(2 - lost));
              (void)dp_frame_reader_frames (r, 0, row, 2);
              dp_frame_reader_get_state (r, blob);
              dp_frame_reader_reset (r);
              DP_REQUIRE (dp_frame_reader_set_state (r, blob) == DP_OK);
              n_s = 0;
            }
        }
      DP_REQUIRE (dp_frame_reader_push (r, S, n_s) == 2);
      (void)dp_frame_reader_frames (r, 0, row + 2, 2);
      DP_CHECK (row[0].at == LEAD);
      DP_CHECK (row[3].at == row[2].at + row[2].n_bits);
      if (!lost)
        DP_CHECK (row[2].at == row[1].at + row[1].n_bits
                  && row[1].at == row[0].at + row[0].n_bits);
      else
        DP_CHECK (row[2].at
                  == row[0].at + row[0].n_bits + LEAD + HDR + 8 * 3 + 16 - 1);
      dp_frame_reader_end (r);
      DP_REQUIRE (dp_frame_reader_push (r, S, LEAD + HDR + 8 * 5 + 16) == 1);
      dp_frame_reader_row_t after;
      (void)dp_frame_reader_frames (r, 0, &after, 1);
      DP_CHECK (after.at == row[3].at + row[3].n_bits);
    }
  free (blob);
  dp_frame_reader_destroy (r);
  return 0;
}

/* A whole frame in another one's data: both come out, the inner one first.
   And the same with the state saved between the two ends. */
static int
test_inner_frame (void)
{
  for (int save = 0; save < 2; save++)
    {
      uint8_t                  data[8 * 40], *blob;
      dp_frame_reader_state_t *r = reader_415 ();
      DP_REQUIRE (r != NULL);
      n_s = 0;
      put_415 (17, 9, 0, 0, NULL, NULL);
      for (size_t i = 0; i < sizeof data; i++)
        data[i] = (uint8_t)(i % 5 == 0);
      memcpy (data + 8, S, n_s);
      const size_t in_end = HDR + 8 + n_s;
      n_s                 = 0;
      put_415 (40, 3, 0, 0, data, NULL);
      dp_frame_reader_row_t row;
      DP_CHECK (dp_frame_reader_push (r, S, in_end) == 1);
      (void)dp_frame_reader_frames (r, 0, &row, 1);
      DP_CHECK (row.at == HDR + 8);
      if (save)
        {
          blob = malloc (dp_frame_reader_state_bytes (r));
          DP_REQUIRE (blob != NULL);
          dp_frame_reader_get_state (r, blob);
          dp_frame_reader_destroy (r);
          r = reader_415 ();
          DP_REQUIRE (r != NULL);
          DP_CHECK (dp_frame_reader_set_state (r, blob) == DP_OK);
          free (blob);
        }
      DP_CHECK (dp_frame_reader_push (r, S + in_end, n_s - in_end) == 1);
      (void)dp_frame_reader_frames (r, 0, &row, 1);
      DP_CHECK (row.at == 0 && row.passed == 1);
      DP_CHECK (dp_frame_reader_get_good_frames (r) == 2);
      dp_frame_reader_end (r);
      DP_CHECK (dp_frame_reader_get_bad_frames (r) == 0);
      dp_frame_reader_destroy (r);
    }
  return 0;
}

/* Two good frames that overlap: the second starts in the first one's data and
   ends behind it. Both pass their checks; only the first is given out. Once
   while the first one's start is still held, and once, behind the longest
   frame there is, when it has left the store. */
static int
test_overlap (void)
{
  enum
  {
    K2 = 12
  };
  static const size_t k1[2] = { 17, DP_CCSDS_415_DATA_MAX };
  static uint8_t      a[MAX415 + 64], b[HDR + 8 * K2 + 16];
  static uint8_t      d1[8 * DP_CCSDS_415_DATA_MAX];
  for (int i = 0; i < 2; i++)
    {
      uint8_t                  d2[8 * K2] = { 0 };
      const size_t             n1         = 8 * k1[i];
      dp_frame_reader_state_t *r          = reader_415 ();
      DP_REQUIRE (r != NULL);

      memset (d1, 0, sizeof d1);
      n_s = 0;
      put_415 (K2, 2, 0, 0, d2, NULL); /* for its marker and header */
      memcpy (d1 + n1 - HDR, S, HDR);
      n_s = 0;
      put_415 (k1[i], 1, 0, 0, d1, NULL);
      const size_t na = n_s;
      DP_REQUIRE (na <= sizeof a);
      memcpy (a, S, na);
      memcpy (d2, a + na - 16, 16); /* the first one's CRC is its data */
      n_s = 0;
      put_415 (K2, 2, 0, 0, d2, NULL);
      memcpy (b, S, sizeof b);

      /* the second one by itself is a good frame */
      DP_CHECK (dp_frame_reader_push (r, b, sizeof b) == 1);
      dp_frame_reader_reset (r);
      n_s = 0;
      put (a, na, 0);
      put (b + HDR + 16, sizeof b - HDR - 16, 0);
      DP_CHECK (dp_frame_reader_push (r, S, na) == 1);
      DP_CHECK (i ? r->good_end == na : r->good_end == 0);
      DP_CHECK_MSG (dp_frame_reader_push (r, S + na, n_s - na) == 0,
                    "a frame that starts in a good one is dropped");
      dp_frame_reader_end (r);
      DP_CHECK (dp_frame_reader_get_good_frames (r) == 1
                && dp_frame_reader_get_bad_frames (r) == 0);
      dp_frame_reader_destroy (r);
    }
  return 0;
}

/* A good frame holds a good one, and behind that a damaged one: the outer one
   covers both, although the inner one's start is settled after it. */
static int
test_good_end_only_grows (void)
{
  dp_frame_reader_state_t *r = reader_415 ();
  DP_REQUIRE (r != NULL);
  uint8_t data[8 * 60] = { 0 };
  n_s                  = 0;
  put_415 (9, 4, 0, 0, NULL, NULL);
  put_415 (9, 5, 0, 0, NULL, NULL);
  S[n_s - 20] ^= 1u;
  DP_REQUIRE (n_s + 8 < sizeof data);
  memcpy (data + 8, S, n_s);
  n_s = 0;
  put_415 (60, 3, 0, 0, data, NULL);
  DP_CHECK (dp_frame_reader_push (r, S, n_s) == 2);
  dp_frame_reader_end (r);
  DP_CHECK (dp_frame_reader_get_good_frames (r) == 2);
  DP_CHECK_MSG (dp_frame_reader_get_bad_frames (r) == 0,
                "a damaged frame in a good one's data does not count");
  dp_frame_reader_destroy (r);
  return 0;
}

/* Whether S holds `frame` at `at`, its marker with the errors allowed. */
static int
frame_at (size_t at, const uint8_t *frame, size_t len, int max_errors)
{
  int d = 0;
  for (int i = 0; i < 16; i++)
    d += S[at + (size_t)i] != frame[i];
  return d <= max_errors && memcmp (S + at + 16, frame + 16, len - 16) == 0;
}

/* One symbol lost, or read twice, anywhere from the run before a frame to its
   last bit: a receiver's symbol slip. In the gap or the acquisition sequence
   it costs nothing. In the data or the check that one frame is bad, and in the
   marker or the header it is bad or not seen, but for a slip that costs the
   marker no more than the error allowed in it. The frames on either side are
   read each time, once, in their place with their own data.
   Sabotage: no start looked for inside an open frame -> a slip that makes the
   length longer takes the next frame with it. */
static int
test_symbol_slip (void)
{
  enum
  {
    K      = 24,
    PERIOD = LEAD + HDR + 8 * K + 16,
    LEN    = PERIOD - LEAD
  };
  static uint8_t whole[3 * PERIOD], sent[3][8 * K], got[8 * K];
  n_s = 0;
  for (unsigned i = 0; i < 3; i++)
    put_415 (K, i, 0, LEAD, NULL, sent[i]);
  DP_REQUIRE (n_s == sizeof whole);
  memcpy (whole, S, sizeof whole);

  dp_frame_reader_state_t *r = reader_415 ();
  DP_REQUIRE (r != NULL);
  size_t n_kept = 0, n_lost = 0, n_bad = 0;
  for (size_t twice = 0; twice < 2; twice++)
    for (size_t k = PERIOD; k < 2 * PERIOD; k++)
      {
        const size_t rest = k + 1 - twice; /* bit k again, or not at all */
        n_s               = 0;
        put (whole, k + twice, 0);
        put (whole + rest, sizeof whole - rest, 0);

        /* The middle frame's bits, where it was or one bit along. */
        const size_t was   = PERIOD + LEAD;
        const size_t along = was - 1 + 2 * twice;
        const int    e     = r->max_errors;
        const int    held  = frame_at (was, whole + was, LEN, e);
        const int    kept  = held || frame_at (along, whole + was, LEN, e);
        const size_t at[3] = { LEAD, held ? was : along, along + PERIOD };

        dp_frame_reader_reset (r);
        const size_t          n = dp_frame_reader_push (r, S, n_s);
        dp_frame_reader_row_t row[3];
        DP_REQUIRE_MSG (n == (kept ? 3u : 2u),
                        "every frame but the one that slipped");
        DP_REQUIRE (dp_frame_reader_frames (r, 0, row, 3) == n);
        for (size_t i = 0; i < n; i++)
          {
            const size_t f = i && !kept ? 2 : i;
            DP_CHECK (row[i].passed && row[i].at == at[f]);
            DP_CHECK (dp_frame_reader_frame_data (r, i, got, sizeof got, NULL)
                          == sizeof got
                      && memcmp (got, sent[f], sizeof got) == 0);
          }
        dp_frame_reader_end (r);
        const size_t bad = dp_frame_reader_get_bad_frames (r);
        if (k < was)
          DP_CHECK_MSG (kept && bad == 0, "a slip ahead of a frame is free");
        else if (k >= was + HDR && !kept)
          DP_CHECK_MSG (bad == 1, "a slip in the data is one bad frame");
        else
          DP_CHECK (bad <= !kept);
        n_kept += (size_t)kept;
        n_lost += (size_t)!kept;
        n_bad += bad;
      }
  printf ("  a symbol lost, and one doubled, at each of %d places: the frame "
          "read %zu times, not read %zu, and counted bad %zu of those\n",
          (int)PERIOD, n_kept, n_lost, n_bad);
  DP_CHECK (n_kept >= 2 * (size_t)LEAD && n_lost > (size_t)LEN);
  dp_frame_reader_destroy (r);
  return 0;
}

/* The longest frame there is, saved with one bit to come: a blob holds every
   bit that a start can still need. */
static int
test_saved_before_the_last_bit (void)
{
  dp_frame_reader_state_t *r = reader_415 (), *q = reader_415 ();
  DP_REQUIRE (r != NULL && q != NULL);
  uint8_t *blob = malloc (dp_frame_reader_state_bytes (r));
  DP_REQUIRE (blob != NULL);
  n_s = 0;
  put_415 (DP_CCSDS_415_DATA_MAX, 0, 0, 0, NULL, NULL);
  DP_CHECK (dp_frame_reader_push (r, S, n_s - 1) == 0);
  dp_frame_reader_get_state (r, blob);
  DP_REQUIRE (dp_frame_reader_set_state (q, blob) == DP_OK);
  DP_CHECK (dp_frame_reader_push (q, S + n_s - 1, 1) == 1);
  free (blob);
  dp_frame_reader_destroy (r);
  dp_frame_reader_destroy (q);
  return 0;
}

/* A frame the input stops in is in no count, wherever it stops, until all of
   it came. Then it is good, or bad with a wrong bit. When the signal is lost
   it is bad as soon as its length has been read, with the shortest frame. */
static int
test_end_in_a_frame (void)
{
  dp_frame_reader_state_t *r = reader_415 ();
  DP_REQUIRE (r != NULL);
  for (int wrong = 0; wrong < 2; wrong++)
    for (int lost = 0; lost < 2; lost++)
      {
        n_s = 0;
        put_415 (17, 0, 0, 0, NULL, NULL);
        const size_t at   = put_415 (17, 1, 0, 0, NULL, NULL);
        const size_t last = n_s;
        put_415 (17, 2, 0, 0, NULL, NULL);
        S[at + HDR + 9] ^= (uint8_t)wrong;
        DP_REQUIRE (last + 20 < n_s && at + r->shortest < last);
        for (size_t n = at; n <= last + 20; n++)
          {
            dp_frame_reader_reset (r);
            (void)dp_frame_reader_push (r, S, n);
            if (lost)
              dp__frame_reader_lost (r);
            else
              dp_frame_reader_end (r);
            const int    in  = n >= last;
            const size_t bad = in ? wrong : lost && n >= at + r->shortest;
            DP_CHECK (dp_frame_reader_get_good_frames (r)
                          == (size_t)(1 + (in && !wrong))
                      && dp_frame_reader_get_bad_frames (r) == bad
                      && dp_frame_reader_fer (r).errors == bad);
          }
      }
  dp_frame_reader_destroy (r);
  return 0;
}

/* What looks like a frame in the data of the one the input stops in is not
   judged alone. A good one goes out, as it does before end(). */
static int
test_end_covers_its_data (void)
{
  static uint8_t           data[8 * DP_CCSDS_415_DATA_MAX];
  static uint8_t           inner[LEAD + MAX415];
  dp_frame_reader_state_t *r = reader_415 ();
  DP_REQUIRE (r != NULL);
  dp_ccsds_415_frame_cfg_t c = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  const size_t             n
      = dp_ccsds_415_period (&c, data, 2, inner, sizeof inner, NULL, NULL)
        - LEAD;
  DP_REQUIRE (n < 1000 && n + LEAD <= sizeof inner);
  for (int wrong = 0; wrong < 2; wrong++)
    for (int within = 0; within < 2; within++)
      {
        memset (data, 0, sizeof data);
        memcpy (data + 1000, inner + LEAD, n);
        data[1000 + HDR + 9] ^= (uint8_t)wrong;
        n_s = 0;
        if (within)
          put_415 (DP_CCSDS_415_DATA_MAX, 0, 0, 0, data, NULL);
        else /* the failing case: with no frame around it, it counts */
          put (data, sizeof data, 0);
        dp_frame_reader_reset (r);
        (void)dp_frame_reader_push (r, S, 4000);
        dp_frame_reader_end (r);
        DP_CHECK (dp_frame_reader_get_good_frames (r) == (size_t)!wrong);
        DP_CHECK_MSG (dp_frame_reader_get_bad_frames (r)
                          == (size_t)(wrong && !within),
                      "a marker in the data of a cut frame is no bad frame");
      }
  dp_frame_reader_destroy (r);
  return 0;
}

/* Nothing carries over end(): no half marker, and no bad frame's span. */
static int
test_end_is_a_break (void)
{
  dp_frame_reader_state_t *r = reader_415 ();
  DP_REQUIRE (r != NULL);
  n_s = 0;
  put_415 (17, 0, 0, 0, NULL, NULL);
  DP_CHECK (dp_frame_reader_push (r, S, 8) == 0);
  dp_frame_reader_end (r);
  DP_CHECK_MSG (dp_frame_reader_push (r, S + 8, n_s - 8) == 0,
                "a marker cut in two by end() is none");

  dp_frame_reader_reset (r);
  n_s = 0;
  put_415 (900, 0, 0, 0, NULL, NULL);
  DP_CHECK (dp_frame_reader_push (r, S, 200) == 0);
  dp__frame_reader_lost (r);
  n_s = 0;
  put_415 (17, 0, 0, 0, NULL, NULL);
  S[HDR + 1] ^= 1u;
  DP_CHECK (dp_frame_reader_push (r, S, n_s) == 0);
  dp_frame_reader_end (r);
  DP_CHECK_MSG (dp_frame_reader_get_bad_frames (r) == 2,
                "a bad frame of the next stream is not the lost one's");
  dp_frame_reader_destroy (r);
  return 0;
}

/* A fixed field under a stage is looked at once the frame is decoded, and in
   a frame of one length a loss looks at those that are sent as they are. */
static int
test_fixed_fields (void)
{
  static const uint8_t word[16]
      = { 1, 1, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0 };
  static const uint8_t id[8] = { 1, 0, 1, 1, 0, 0, 1, 0 };
  static const uint8_t no[8] = { 1, 0, 1, 1, 0, 0, 1, 1 };
  const dp_wfm_seq_t   w
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = word, .len = 16 };
  const dp_wfm_seq_t p        = { .kind = DP_WFM_SEQ_DATA, .len = 64 };
  uint8_t            data[64] = { 1 }, tx[16 + 8 + 64 + 16];
  dp_wfm_frame_ops_t ops;
  dp_ccsds_tm_frame_ops (&ops, NULL);

  for (int covered = 0; covered < 2; covered++)
    {
      dp_frame_reader_state_t *r = NULL;
      for (int wrong = 0; wrong < 2; wrong++)
        {
          const dp_wfm_seq_t  h = { .kind = DP_WFM_SEQ_LITERAL,
                                    .bits = wrong ? no : id,
                                    .len  = 8 };
          dp_wfm_frame_desc_t d = { 0 };
          (void)dp_wfm_frame_add_field (&d, "sync", &w, 1);
          (void)dp_wfm_frame_add_field (&d, "id", &h, 1);
          (void)dp_wfm_frame_add_field (&d, "data", &p, 1);
          (void)dp_wfm_frame_add_derived (&d, "crc", 16);
          DP_REQUIRE (
              dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_CRC16, "id", "crc")
              == 0);
          if (covered)
            DP_REQUIRE (dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_RANDOMISE,
                                                "id", "crc")
                        == 1);
          DP_REQUIRE (dp_wfm_frame_set_fixed (&d, "id") == 0);
          if (!r)
            r = dp_frame_reader_create (&d, -1, 0, 0.0, NULL);
          DP_REQUIRE (r != NULL);
          DP_REQUIRE (
              dp_wfm_frame_assemble_data (&d, &ops, data, tx, sizeof tx)
              == sizeof tx);
          DP_CHECK (dp_frame_reader_push (r, tx, sizeof tx) == (size_t)!wrong);
          dp_frame_reader_reset (r);
          /* cut short: under a stage the field is not known yet */
          DP_CHECK (dp_frame_reader_push (r, tx, 60) == 0);
          dp__frame_reader_lost (r);
          DP_CHECK (dp_frame_reader_get_bad_frames (r)
                    == (size_t)(covered || !wrong));
          dp_frame_reader_reset (r);
        }
      dp_frame_reader_destroy (r);
    }

  /* Behind the data of a frame that says its own length, a fixed field comes
     in after the length was read. Wrong, it is no frame: neither given out,
     nor counted when the check fails, nor when it is cut short behind it.
     The marker may be fixed as well: its errors are max_errors' business. */
  {
    dp_wfm_frame_desc_t   d[2];
    const dp_wfm_seq_t    body = { .kind = DP_WFM_SEQ_DATA, .len = 64 };
    dp_frame_reader_row_t row;
    static uint8_t        bits[2][16 + 8 + 64 + 8 + 16];
    for (int wrong = 0; wrong < 2; wrong++)
      {
        const dp_wfm_seq_t h = { .kind = DP_WFM_SEQ_LITERAL,
                                 .bits = wrong ? no : id,
                                 .len  = 8 };
        memset (&d[wrong], 0, sizeof d[wrong]);
        (void)dp_wfm_frame_add_field (&d[wrong], "sync", &w, 1);
        (void)dp_wfm_frame_add_derived (&d[wrong], "length", 8);
        (void)dp_wfm_frame_add_field (&d[wrong], "data", &body, 1);
        (void)dp_wfm_frame_add_field (&d[wrong], "tail", &h, 1);
        (void)dp_wfm_frame_add_derived (&d[wrong], "crc", 16);
        DP_REQUIRE (
            dp_wfm_frame_set_count (&d[wrong], "length", "data", "data", 8, 0)
            == 0);
        DP_REQUIRE (dp_wfm_frame_add_stage (&d[wrong], DP_WFM_STAGE_CRC16,
                                            "length", "crc")
                    == 0);
        DP_REQUIRE (dp_wfm_frame_set_fixed (&d[wrong], "tail") == 0
                    && dp_wfm_frame_set_fixed (&d[wrong], "sync") == 0);
        DP_REQUIRE (dp_wfm_frame_assemble_data (
                        &d[wrong], &ops, data, bits[wrong], sizeof bits[wrong])
                    == sizeof bits[wrong]);
      }
    dp_frame_reader_state_t *r
        = dp_frame_reader_create (&d[0], -1, 0, 0.0, NULL);
    DP_REQUIRE (r != NULL && dp_frame_reader_get_max_errors (r) == 1);
    const size_t nb = sizeof bits[0];
    for (int wrong = 0; wrong < 2; wrong++)
      for (int how = 0; how < 3; how++) /* whole, damaged, cut short */
        {
          uint8_t tx[sizeof bits[0]];
          memcpy (tx, bits[wrong], nb);
          tx[30] ^= (uint8_t)(how == 1);
          dp_frame_reader_reset (r);
          const size_t out
              = dp_frame_reader_push (r, tx, how == 2 ? nb - 8 : nb);
          if (how == 2)
            dp__frame_reader_lost (r);
          else
            dp_frame_reader_end (r);
          DP_CHECK (out == (size_t)(!wrong && how == 0));
          DP_CHECK (dp_frame_reader_get_bad_frames (r)
                    == (size_t)(!wrong && how != 0));
        }
    dp_frame_reader_reset (r);
    bits[0][5] ^= 1u;
    DP_CHECK_MSG (dp_frame_reader_push (r, bits[0], nb) == 1,
                  "a fixed marker keeps its tolerance");
    (void)dp_frame_reader_frames (r, 0, &row, 1);
    DP_CHECK (row.at == 0 && row.passed == 1);
    dp_frame_reader_destroy (r);
  }

  /* a length no reader can see before the frame has ended */
  const char         *why = NULL;
  dp_wfm_frame_desc_t c   = { 0 };
  (void)dp_wfm_frame_add_field (&c, "sync", &w, 1);
  (void)dp_wfm_frame_add_derived (&c, "length", 8);
  (void)dp_wfm_frame_add_field (&c, "data", &p, 1);
  DP_REQUIRE (dp_wfm_frame_set_count (&c, "length", "data", "data", 8, 0)
              == 0);
  dp_frame_reader_state_t *ok = dp_frame_reader_create (&c, -1, 0, 0.0, &why);
  DP_CHECK (ok != NULL);
  dp_frame_reader_destroy (ok);
  DP_REQUIRE (
      dp_wfm_frame_add_stage (&c, DP_WFM_STAGE_RANDOMISE, "length", "data")
      == 0);
  DP_CHECK (!dp_frame_reader_create (&c, -1, 0, 0.0, &why)
            && strstr (why, "no stage but a CRC"));
  return 0;
}

/* ── against the oracle ───────────────────────────────────────────────── */

static int
test_against_oracle (void)
{
  static result_t      want, got;
  dp_ccsds_415_frame_t f;
  uint8_t              marker[16];
  for (int i = 0; i < 16; i++)
    marker[i] = (uint8_t)((DP_CCSDS_415_START_SEQ >> (15 - i)) & 1u);
  DP_REQUIRE (dp_ccsds_415_frame_desc (&f, NULL, 17, NULL) == 0);

  size_t rows = 0, bad = 0;
  for (int scene = 0; scene < 4; scene++)
    {
      /* bit errors: none, 1 in 1000, 1 in 100; the last scene's data hold
         the start sequence every 32 bits */
      const double ber = scene == 1 ? 1e-3 : scene == 2 ? 1e-2 : 2e-4;
      n_s              = 0;
      for (int i = 0; n_s < 60000; i++)
        {
          static uint8_t data[8 * DP_CCSDS_415_DATA_MAX];
          const size_t   k = 1u + dp_xs32 (&rng) % (i % 4 ? 40u : 900u);
          for (size_t b = 0; b < 8 * k; b++)
            data[b] = scene == 3 && b % 32 < 16
                          ? marker[b % 32]
                          : (uint8_t)(dp_xs32 (&rng) >> 31);
          put_random (dp_xs32 (&rng) % 3 ? 0u : dp_xs32 (&rng) % 200u);
          put_415 (k, (unsigned)i & 255u, dp_xs32 (&rng) >> 31, 0, data, NULL);
        }
      put_random (MAX415);
      for (size_t i = 0; scene && i < n_s; i++)
        S[i] ^= (uint8_t)(dp_uni (&rng) < ber);

      oracle (&f.desc, LEAD, 16, marker, 1u, 16 + 64, MAX415, &want);
      DP_REQUIRE (run (&f.desc, 0, 0, &got) == 0);
      DP_CHECK_MSG (same (&got, &want), "in one call");
      DP_REQUIRE (run (&f.desc, 700, 0, &got) == 0);
      DP_CHECK_MSG (same (&got, &want), "in pieces");
      DP_REQUIRE (run (&f.desc, 1500, 1, &got) == 0);
      DP_CHECK_MSG (same (&got, &want), "saved and restored at every call");
      rows += want.n;
      bad += want.bad;
      printf ("  scene %d: %zu frames, %zu bad\n", scene, want.n, want.bad);
    }
  DP_CHECK_MSG (rows > 100 && bad > 50, "the scenes hold both outcomes");

  /* bit by bit, on a stretch */
  n_s = 0;
  for (int i = 0; i < 12; i++)
    put_415 (1u + (unsigned)i, 0, i & 1u, 0, NULL, NULL);
  S[HDR + 3] ^= 1u;
  put_random (MAX415);
  oracle (&f.desc, LEAD, 16, marker, 1u, 16 + 64, MAX415, &want);
  DP_REQUIRE (run (&f.desc, 1, 0, &got) == 0);
  DP_CHECK_MSG (same (&got, &want) && want.n == 11 && want.bad >= 1,
                "one bit a call");
  return 0;
}

/* The two properties every object of this kind owes, by the shared tests: the
   output, rows and data both, is the stream's and not the calls'; and a state
   blob holds all of the state. */
static void *
ci_create (void *frame)
{
  return dp_frame_reader_create (frame, -1, 0, 0.0, NULL);
}

static void
ci_destroy (void *obj)
{
  dp_frame_reader_destroy (obj);
}

static size_t
ci_push (void *obj, const void *in, size_t n, void *out, size_t out_cap)
{
  dp_frame_reader_state_t     *r = obj;
  uint8_t                     *o = out;
  size_t                       w = 0;
  static dp_frame_reader_row_t rows[ROWS];
  const size_t                 k = dp_frame_reader_push (r, in, n);
  if (dp_frame_reader_frames (r, 0, rows, ROWS) != k)
    return out_cap + 1u;
  for (size_t i = 0; i < k; i++)
    {
      const dp_frame_reader_row_t row = rows[i];
      const uint64_t              v[]
          = { row.at, row.n_bits,  row.data_bits, row.checked, row.units,
              row.ok, row.symbols, row.inverted,  row.passed };
      if (w + sizeof v + row.data_bits > out_cap)
        return out_cap + 1u;
      memcpy (o + w, v, sizeof v);
      w += sizeof v;
      w += dp_frame_reader_frame_data (r, i, o + w, out_cap - w, NULL);
    }
  return w;
}

static int
test_shared_properties (void)
{
  dp_ccsds_415_frame_t f;
  DP_REQUIRE (dp_ccsds_415_frame_desc (&f, NULL, 17, NULL) == 0);
  n_s = 0;
  for (unsigned i = 0; i < 30; i++)
    put_415 (1u + 7u * i, i, i & 1u, 0, NULL, NULL);
  for (size_t i = 0; i < n_s; i++)
    S[i] ^= (uint8_t)(dp_uni (&rng) < 5e-4);
  const dp_ci_spec_t spec = { .name     = "frame_reader",
                              .create   = ci_create,
                              .destroy  = ci_destroy,
                              .process  = ci_push,
                              .arg      = &f.desc,
                              .in_size  = 1,
                              .out_size = 1,
                              .out_cap  = CAP,
                              .frame_n  = HDR };
  DP_CHECK (dp_chunk_invariance (&spec, S, n_s) == 0);

  dp_frame_reader_state_t *a = ci_create (&f.desc), *b = ci_create (&f.desc);
  DP_REQUIRE (a != NULL && b != NULL);
  dp_frame_reader_push (a, S, n_s - 40u); /* in the middle of a frame */
  DP_CHECK (dp_frame_reader_get_good_frames (a) > 0);
  DP_STATE_ROUNDTRIP_TEST (dp_frame_reader, a, b);
  dp_frame_reader_destroy (a);
  dp_frame_reader_destroy (b);
  return 0;
}

/* ── another frame: the CCSDS telemetry frame, coded ──────────────────── */

static int
test_telemetry_frame (void)
{
  enum
  {
    DEPTH = 5,
    INFO  = 8 * 223 * DEPTH,
    CODED = 8 * 255 * DEPTH,
    NB    = 32 + CODED
  };
  static uint8_t     asm_bits[32], data[INFO], tx[NB], got[NB];
  const uint32_t     word = 0x1ACFFC1Du;
  const dp_wfm_seq_t w
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = asm_bits, .len = 32 };
  const dp_wfm_seq_t p = { .kind = DP_WFM_SEQ_DATA, .len = INFO };
  dp_wfm_frame_ops_t ops;
  for (int i = 0; i < 32; i++)
    asm_bits[i] = (uint8_t)((word >> (31 - i)) & 1u);
  for (size_t i = 0; i < INFO; i++)
    data[i] = (uint8_t)(dp_xs32 (&rng) >> 31);
  dp_ccsds_tm_frame_ops (&ops, NULL);

  dp_wfm_frame_desc_t d = { 0 };
  DP_REQUIRE (dp_wfm_frame_add_field (&d, "marker", &w, 1) == 0);
  DP_REQUIRE (dp_wfm_frame_add_field (&d, "frame", &p, 1) == 1);
  DP_REQUIRE (dp_wfm_frame_add_derived (&d, "parity", CODED - INFO) == 2);
  const int rs
      = dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_RS, "frame", "parity");
  DP_REQUIRE (rs == 0);
  d.stage[rs].depth = DEPTH;
  DP_REQUIRE (
      dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_RANDOMISE, "frame", "parity")
      == 1);
  DP_REQUIRE (dp_wfm_frame_assemble_data (&d, &ops, data, tx, NB) == NB);

  /* the whole description, the convolutional code included, is accepted and
     read without that stage */
  dp_wfm_frame_desc_t whole = d;
  const int           cv
      = dp_wfm_frame_add_stage (&whole, DP_WFM_STAGE_CONV, "marker", "parity");
  DP_REQUIRE (cv == 2);
  whole.stage[cv].emit_num = 2u;
  whole.stage[cv].emit_den = 1u;

  const char              *why = NULL;
  dp_frame_reader_state_t *r
      = dp_frame_reader_create (&whole, -1, 0, 0.0, &why);
  DP_REQUIRE_MSG (r != NULL, why ? why : "refused");
  DP_CHECK_MSG (dp_frame_reader_get_max_errors (r) == 3,
                "three errors in the 32-bit marker");

  /* a burst of 80 symbols is repaired and says so; one of 81 is refused */
  static const size_t burst[] = { 0, 40, 80, 81 };
  for (size_t i = 0; i < 4; i++)
    for (unsigned inv = 0; inv < 2; inv++)
      {
        n_s = 0;
        put (tx, NB, inv);
        for (size_t b = 0; b < 3; b++)
          S[3 + 6 * b] ^= 1u;
        for (size_t o = 0; o < burst[i]; o++)
          S[32 + 8 * (100 + o)] ^= 1u;
        const size_t          n = dp_frame_reader_push (r, S, n_s);
        dp_frame_reader_row_t row;
        DP_CHECK (n == (burst[i] <= 80));
        if (n != 1)
          continue;
        (void)dp_frame_reader_frames (r, 0, &row, 1);
        DP_CHECK (row.inverted == inv && row.checked == 2 && row.units == 5
                  && row.ok == 5 && row.symbols == burst[i]
                  && row.n_bits == NB);
        DP_CHECK (dp_frame_reader_frame_data (r, 0, got, sizeof got, NULL)
                      == INFO
                  && memcmp (got, data, INFO) == 0);
      }
  dp_frame_reader_end (r);
  DP_CHECK (dp_frame_reader_get_good_frames (r) == 6
            && dp_frame_reader_get_bad_frames (r) == 2);
  dp_frame_reader_destroy (r);
  return 0;
}

/* The coded uplink frame: BCH codewords, a CRC and the uplink's randomizer,
   all undone by the reader. One error a codeword is repaired and counted, and
   two in one codeword lose the frame. */
static int
test_uplink_frame (void)
{
  enum
  {
    OCTETS = 22, /* 192 bits with the CRC: 4 codewords of 56, 32 of fill */
    WORDS  = 4,
    NB     = 16 + 64 * WORDS + 64
  };
  static uint8_t      data[8 * OCTETS], tx[NB], got[NB];
  dp_wfm_frame_desc_t d;
  dp_wfm_frame_ops_t  ops;
  const char         *why = NULL;
  dp_ccsds_tc_frame_ops (&ops, 1);
  DP_REQUIRE (dp_ccsds_tc_frame_describe (OCTETS, NULL, &d) == 0);
  dp_frame_reader_state_t *r = dp_frame_reader_create (&d, -1, 0, 0.0, &why);
  DP_REQUIRE_MSG (r != NULL, why ? why : "refused");

  size_t good = 0;
  for (size_t hit = 0; hit <= WORDS + 1; hit++)
    for (unsigned inv = 0; inv < 2; inv++)
      {
        for (size_t i = 0; i < sizeof data; i++)
          data[i] = (uint8_t)(dp_xs32 (&rng) >> 31);
        DP_REQUIRE (dp_wfm_frame_assemble_data (&d, &ops, data, tx, NB) == NB);
        n_s             = 0;
        const size_t at = 37u;
        memset (S, 0, at);
        n_s = at;
        put (tx, NB, inv);
        /* one in each of `hit` codewords; the last case has a second in one */
        const size_t words = hit > WORDS ? WORDS : hit;
        for (size_t w = 0; w < words; w++)
          S[at + 16 + 64 * w + (7 * w + hit) % 63] ^= 1u;
        if (hit > WORDS)
          S[at + 16 + 60] ^= 1u;

        const uint64_t        t0 = r->at;
        const size_t          n  = dp_frame_reader_push (r, S, n_s);
        dp_frame_reader_row_t row;
        DP_CHECK (n == (hit <= WORDS));
        if (n != 1)
          continue;
        good++;
        (void)dp_frame_reader_frames (r, 0, &row, 1);
        DP_CHECK (row.at == t0 + at && row.inverted == inv && row.passed == 1
                  && row.n_bits == NB);
        DP_CHECK_MSG (row.checked == 3 && row.units == WORDS + 1
                          && row.ok == WORDS + 1,
                      "the codewords and the CRC, and not the randomizer");
        DP_CHECK (row.corrected == hit && row.symbols == hit);
        DP_CHECK (dp_frame_reader_frame_data (r, 0, got, sizeof got, NULL)
                      == sizeof data
                  && memcmp (got, data, sizeof data) == 0);
      }
  dp_frame_reader_end (r);
  DP_CHECK (good == 2 * (WORDS + 1)
            && dp_frame_reader_get_good_frames (r) == good);
  DP_CHECK (dp_frame_reader_get_bad_frames (r) >= 2);
  dp_frame_reader_destroy (r);
  return 0;
}

/* The uplink's randomizer with no code: the reader takes it off, and only
   the CRC counts as a check. */
static int
test_uplink_randomizer (void)
{
  enum
  {
    INFO = 64,
    NB   = 16 + INFO + 16
  };
  static uint8_t     start[16], data[INFO], tx[NB], got[NB];
  const dp_wfm_seq_t w
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = start, .len = 16 };
  const dp_wfm_seq_t  p = { .kind = DP_WFM_SEQ_DATA, .len = INFO };
  dp_wfm_frame_desc_t d = { 0 };
  dp_wfm_frame_ops_t  ops;
  const char         *why = NULL;
  for (int i = 0; i < 16; i++)
    start[i] = (uint8_t)((DP_CCSDS_TC_START_SEQ >> (15 - i)) & 1u);
  for (size_t i = 0; i < INFO; i++)
    data[i] = (uint8_t)(dp_xs32 (&rng) >> 31);
  DP_REQUIRE (dp_wfm_frame_add_field (&d, "start", &w, 1) == 0);
  DP_REQUIRE (dp_wfm_frame_add_field (&d, "frame", &p, 1) == 1);
  DP_REQUIRE (dp_wfm_frame_add_derived (&d, "fecf", 16) == 2);
  DP_REQUIRE (dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_CRC16, "frame", "fecf")
              == 0);
  const int k
      = dp_wfm_frame_add_stage (&d, DP_WFM_STAGE_RANDOMISE, "frame", "fecf");
  DP_REQUIRE (k == 1);
  d.stage[k].depth = DP_CCSDS_TC_RAND_DEPTH;
  dp_ccsds_tc_frame_ops (&ops, 1);
  DP_REQUIRE (dp_wfm_frame_assemble_data (&d, &ops, data, tx, NB) == NB);
  DP_CHECK_MSG (memcmp (tx + 16, data, INFO) != 0, "it is randomized");

  dp_frame_reader_state_t *r = dp_frame_reader_create (&d, -1, 0, 0.0, &why);
  DP_REQUIRE_MSG (r != NULL, why ? why : "refused");
  DP_REQUIRE (dp_frame_reader_push (r, tx, NB) == 1);
  dp_frame_reader_row_t row;
  (void)dp_frame_reader_frames (r, 0, &row, 1);
  DP_CHECK (row.passed == 1 && row.checked == 2 && row.units == 1
            && row.ok == 1);
  DP_CHECK (dp_frame_reader_frame_data (r, 0, got, sizeof got, NULL) == INFO
            && memcmp (got, data, INFO) == 0);
  dp_frame_reader_destroy (r);
  return 0;
}

/* ── no check, refusals, state ────────────────────────────────────────── */

static int
test_unchecked_and_refused (void)
{
  static const uint8_t word[16]
      = { 1, 1, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1, 0, 0, 0, 0 };
  static const uint8_t run_[16]
      = { 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0 };
  const dp_wfm_seq_t w
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = word, .len = 16 };
  const dp_wfm_seq_t t
      = { .kind = DP_WFM_SEQ_LITERAL, .bits = run_, .len = 16 };
  const dp_wfm_seq_t p   = { .kind = DP_WFM_SEQ_DATA, .len = 64 };
  const char        *why = NULL;

  /* nothing to check: given out as such, and neither count moves */
  dp_wfm_frame_desc_t d = { 0 };
  (void)dp_wfm_frame_add_field (&d, "sync", &w, 1);
  (void)dp_wfm_frame_add_field (&d, "data", &p, 1);
  dp_frame_reader_state_t *r = dp_frame_reader_create (&d, 0, 0, 0.0, &why);
  DP_REQUIRE (r != NULL);
  n_s = 0;
  put (word, 16, 0);
  for (size_t i = 0; i < 64; i++)
    S[n_s++] = 0;
  DP_REQUIRE (dp_frame_reader_push (r, S, n_s) == 1);
  dp_frame_reader_row_t row;
  (void)dp_frame_reader_frames (r, 0, &row, 1);
  DP_CHECK (row.passed == 0 && row.units == 0 && row.checked == 0);
  DP_CHECK (dp_frame_reader_get_good_frames (r) == 0
            && dp_frame_reader_get_bad_frames (r) == 0);
  /* a hundred of them: from one, the upper end would be 1 either way */
  for (int i = 1; i < 100; i++)
    DP_CHECK (dp_frame_reader_push (r, S, n_s) == 1);
  const dp_rate_interval_t none = dp_frame_reader_fer (r);
  DP_CHECK_MSG (none.lo == 0.0 && none.hi == 1.0,
                "with nothing checked the rate is not known");

  /* a blob of another description, a damaged one, a wrong tolerance */
  dp_frame_reader_state_t *o = dp_frame_reader_create (&d, 1, 0, 0.0, NULL);
  DP_REQUIRE (o != NULL);
  const size_t nb   = dp_frame_reader_state_bytes (r);
  uint8_t     *blob = malloc (nb);
  DP_REQUIRE (blob != NULL && nb == dp_frame_reader_state_bytes (o));
  dp_frame_reader_get_state (r, blob);
  DP_CHECK (dp_frame_reader_set_state (o, blob) == DP_ERR_INVALID);
  DP_CHECK (o->at == 0);
  DP_CHECK (dp_frame_reader_set_state (r, blob) == DP_OK);
  blob[0] ^= 1u;
  DP_CHECK (dp_frame_reader_set_state (r, blob) == DP_ERR_INVALID);
  blob[0] ^= 1u;
  blob[nb - 5u] = 7u; /* a stored bit that is none: they come last */
  DP_CHECK (dp_frame_reader_set_state (r, blob) == DP_ERR_INVALID);
  DP_CHECK (r->at == 100u * n_s);
  free (blob);
  dp_frame_reader_destroy (o);
  dp_frame_reader_destroy (r);

  /* refusals, each in its own words */
  DP_CHECK (!dp_frame_reader_create (NULL, -1, 0, 0.0, &why)
            && strstr (why, "description"));
  DP_CHECK (!dp_frame_reader_create (&d, 8, 0, 0.0, &why)
            && strstr (why, "half"));
  DP_CHECK (!dp_frame_reader_create (&d, -1, 0, 1.0, &why)
            && strstr (why, "conf"));
  dp_wfm_frame_desc_t a = { 0 };
  (void)dp_wfm_frame_add_field (&a, "sync", &t, 1);
  (void)dp_wfm_frame_add_field (&a, "data", &p, 1);
  DP_CHECK (!dp_frame_reader_create (&a, -1, 0, 0.0, &why)
            && strstr (why, "like itself"));
  r = dp_frame_reader_create (&a, 0, 0, 0.0, &why);
  DP_CHECK_MSG (r != NULL, "the caller's own tolerance is taken");
  dp_frame_reader_destroy (r);
  dp_wfm_frame_desc_t u = { 0 };
  (void)dp_wfm_frame_add_field (&u, "sync", &w, 1);
  (void)dp_wfm_frame_add_field (&u, "id", &w, 1);
  (void)dp_wfm_frame_add_field (&u, "data", &p, 1);
  DP_CHECK (!dp_frame_reader_create (&u, -1, 0, 0.0, &why)
            && strstr (why, "set_marker"));
  dp_wfm_frame_desc_t b = { 0 };
  (void)dp_wfm_frame_add_field (&b, "sync", &w, 1);
  (void)dp_wfm_frame_add_field (&b, "data", &p, 1);
  (void)dp_wfm_frame_add_derived (&b, "length", 8);
  DP_REQUIRE (dp_wfm_frame_set_count (&b, "length", "data", "data", 8, 0)
              == 0);
  DP_CHECK (!dp_frame_reader_create (&b, -1, 0, 0.0, &why)
            && strstr (why, "ahead of the data"));
  return 0;
}

/* A create that is refused memory says so, and names no argument. Its last
   three allocations are refused, the two stores and the meter; the ones before
   them abort, by the library's rule (dp_xmalloc).
   Sabotage: the meter's refusal blamed on conf again -> red. */
static int
test_refused_memory (void)
{
#ifndef DP_ALLOC_INJECT
  printf ("  SKIP refused memory: no allocation injection here\n");
#else
  dp_ccsds_415_frame_t f;
  DP_REQUIRE (dp_ccsds_415_frame_desc (&f, NULL, 1, NULL) == 0);
  dp_alloc_fail_at = 1000000L;
  dp_frame_reader_destroy (dp_frame_reader_create (&f.desc, -1, 0, 0.0, NULL));
  const long total = 1000000L - dp_alloc_fail_at;
  dp_alloc_fail_at = -1;
  DP_REQUIRE (total > 3);
  for (long k = total - 3; k < total; k++)
    {
      const char *why    = NULL;
      const long  before = dp_alloc_live;
      dp_alloc_fail_at   = k;
      dp_frame_reader_state_t *r
          = dp_frame_reader_create (&f.desc, -1, 0, 0.0, &why);
      const int hit    = dp_alloc_fail_at == -1;
      dp_alloc_fail_at = -1;
      DP_CHECK (hit && r == NULL && dp_alloc_live == before);
      DP_CHECK_MSG (why && strncmp (why, "out of memory", 13) == 0,
                    why ? why : "no cause");
      dp_frame_reader_destroy (r);
    }
#endif
  return 0;
}

/* Is `t` the frame that stands at S + at, `n` bits of it from the marker on?
 */
static int
is_sent (const dp__frame_told_t *t, size_t at, size_t n)
{
  return t->bits && t->at == at && t->n_bits - t->lead == n
         && !memcmp (t->bits + t->lead, S + at, n);
}

/* dp__frame_reader_told() has the frames of a push, the failed ones with the
   bits that came, and the public rows stay those of the good ones. */
static int
test_told (void)
{
  dp_frame_reader_state_t *r = reader_415 ();
  DP_REQUIRE (r != NULL);
  dp__frame_told_t t;
  DP_CHECK (!dp__frame_reader_told (r, 0, &t)
            && dp__frame_reader_told_last (r) == 0);

  /* a bad frame between two good ones, for three ways to cut the stream */
  static const size_t CUT[] = { CAP, 1000, 1 };
  for (size_t c = 0; c < 3; c++)
    {
      dp_frame_reader_reset (r);
      n_s                 = 0;
      const size_t at[3]  = { put_415 (17, 0, 0, 0, NULL, NULL),
                              put_415 (19, 1, 0, 0, NULL, NULL),
                              put_415 (23, 2, 0, 0, NULL, NULL) };
      const size_t len[3] = { 16 + 40 + 17 * 8 + 16, 16 + 40 + 19 * 8 + 16,
                              16 + 40 + 23 * 8 + 16 };
      S[at[1] + 60] ^= 1u; /* in its data */
      memset (S + n_s, 0, MAX415);
      n_s += MAX415;
      size_t   seen = 0, rows = 0, order[3] = { 9, 9, 9 };
      uint64_t number = 0;
      for (size_t k = 0; k < n_s; k += CUT[c])
        {
          const size_t n = n_s - k < CUT[c] ? n_s - k : CUT[c];
          rows += dp_frame_reader_push (r, S + k, n);
          for (size_t i = 0; dp__frame_reader_told (r, i, &t); i++)
            {
              DP_CHECK (t.number == ++number);
              for (size_t f = 0; f < 3 && seen < 3; f++)
                if (t.at == at[f])
                  {
                    DP_CHECK_MSG (is_sent (&t, at[f], len[f]),
                                  "the bits are those that came");
                    DP_CHECK (t.check == (f != 1));
                    order[seen] = f;
                  }
              seen++;
            }
        }
      DP_CHECK (seen == 3 && dp__frame_reader_told_last (r) == 3);
      DP_CHECK_MSG (order[0] == 0 && order[1] == 2 && order[2] == 1,
                    "the bad one is known after the good one behind it");
      DP_CHECK_MSG (rows == 2, "dp_frame_reader_frames() has the good ones");
    }

  /* its bits are right side up in an inverted stream too */
  dp_frame_reader_reset (r);
  n_s            = 0;
  const size_t u = put_415 (17, 0, 0, 0, NULL, NULL);
  S[u + 60] ^= 1u;
  memset (S + n_s, 0, MAX415);
  static uint8_t flipped[CAP];
  for (size_t k = 0; k < n_s + MAX415; k++)
    flipped[k] = S[k] ^ 1u;
  (void)dp_frame_reader_push (r, flipped, n_s + MAX415);
  DP_REQUIRE (dp__frame_reader_told (r, 0, &t));
  DP_CHECK (!t.check && is_sent (&t, u, n_s - u));

  /* the signal lost in a frame: as much of it as came */
  dp_frame_reader_reset (r);
  n_s            = 0;
  const size_t e = put_415 (64, 0, 0, 0, NULL, NULL);
  (void)dp_frame_reader_push (r, S, e + 200);
  dp__frame_reader_lost (r);
  DP_REQUIRE (dp__frame_reader_told (r, 0, &t));
  DP_CHECK (!t.check && is_sent (&t, e, 200));
  DP_CHECK (!dp__frame_reader_told (r, 1, &t));
  (void)dp_frame_reader_push (r, S, 1);
  DP_CHECK_MSG (!dp__frame_reader_told (r, 0, &t), "until the next push");

  /* more failed ones in a push than are kept: the newest have their bits */
  enum
  {
    MANY = DP__FRAME_READER_BAD + 4
  };
  size_t where[MANY];
  dp_frame_reader_reset (r);
  n_s = 0;
  for (int f = 0; f < MANY; f++)
    {
      where[f] = put_415 (17, f, 0, 0, NULL, NULL);
      S[where[f] + 60] ^= 1u;
    }
  const size_t end = n_s;
  DP_REQUIRE (end + MAX415 <= CAP);
  memset (S + end, 0, MAX415);
  DP_CHECK (dp_frame_reader_push (r, S, end + MAX415) == 0);
  for (size_t f = 0; f < MANY; f++)
    {
      DP_REQUIRE (dp__frame_reader_told (r, f, &t));
      DP_CHECK (t.at == where[f] && t.number == f + 1);
      if (f < MANY - DP__FRAME_READER_BAD)
        DP_CHECK (t.bits == NULL);
      else
        DP_CHECK (is_sent (&t, where[f], 16 + 40 + 17 * 8 + 16));
    }
  DP_CHECK (!dp__frame_reader_told (r, MANY, &t));
  dp_frame_reader_destroy (r);
  return 0;
}

int
main (void)
{
  if (test_clean_frames_any_cut () || test_known_frames ()
      || test_bad_and_none () || test_inner_frame () || test_at ()
      || test_overlap () || test_good_end_only_grows () || test_symbol_slip ()
      || test_saved_before_the_last_bit () || test_end_in_a_frame ()
      || test_end_covers_its_data () || test_end_is_a_break ()
      || test_fixed_fields () || test_against_oracle ()
      || test_shared_properties () || test_telemetry_frame ()
      || test_uplink_frame () || test_uplink_randomizer ()
      || test_unchecked_and_refused () || test_told ()
      || test_refused_memory ())
    return 1;
  DP_TEST_END ("frame_reader");
}
