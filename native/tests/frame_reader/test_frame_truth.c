/*
 * test_frame_truth.c -- received frames compared with what was sent.
 *
 * The frames are the reader's own: described, rendered, damaged and pushed as
 * a user does it. The test knows of every frame where it was put and how many
 * of its data bits were turned, so a frame compared with a wrong one shows.
 */
#include "doppler/ccsds/ccsds_415_frame.h"
#include "doppler/frame_reader/frame_reader_core.h"
#include "doppler/pn/pn_core.h"
#include "dp_rng_test.h"
#include "dp_test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum
{
  LEAD = DP_CCSDS_415_CODE_ONLY_SYM + DP_CCSDS_415_ACQ_BITS,
  HDR  = 16 + 40, /* the start sequence and the header */
  MOST = 1200,    /* frames */
  CAP  = 6000000,
  DATA = 8 * DP_CCSDS_415_DATA_MAX
};

/* What was sent, and what became of it. */
typedef struct
{
  uint64_t at;    /* where its marker was put; NONE when it was not */
  size_t   n;     /* data bits */
  size_t   wrong; /* of those, turned */
} put_t;

#define NONE UINT64_MAX

static uint8_t                 *S;
static size_t                   n_s;
static put_t                    sent[MOST];
static size_t                   n_sent;
static uint32_t                 rng = 4214u;
static dp_frame_reader_state_t *R;
static dp_frame_truth_row_t    *row;
static size_t                   n_row;
static int                      all_of_it; /* put() turns any bit */

static void
put_random (size_t n)
{
  for (size_t i = 0; i < n; i++)
    S[n_s++] = (uint8_t)(dp_xs32 (&rng) >> 31);
}

static void
begin (void)
{
  dp_ccsds_415_frame_t f;
  dp_frame_reader_destroy (R);
  (void)dp_ccsds_415_frame_desc (&f, NULL, 17, NULL);
  R   = dp_frame_reader_create (&f.desc, -1, 0, 0.0, NULL);
  n_s = n_sent = n_row = 0;
}

/* One 415 frame with this data. `ber` turns bits behind its marker, or with
   `all_of_it` any bits, so that markers are missed as well. `there`
   0: only noise came of it, for as long as it took. -1: it was dropped, and
   the next one came in its place. Returns the data as it stands in S. */
static uint8_t *
put (const uint8_t *data, size_t octets, double ber, unsigned inv, int there)
{
  static uint8_t           period[LEAD + HDR + DATA + 64];
  dp_ccsds_415_frame_cfg_t c = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  put_t                   *p = &sent[n_sent++];
  p->at                      = NONE;
  p->n                       = 8u * octets;
  p->wrong                   = 0;
  if (there < 0)
    return NULL;
  const size_t n = dp_ccsds_415_period (&c, data, octets, period,
                                        sizeof period, NULL, NULL);
  if (!n)
    DP_RECORD_FAIL ();
  if (!there)
    {
      put_random (n);
      return NULL;
    }
  p->at               = n_s + LEAD;
  const size_t header = LEAD + 16u, first = LEAD + HDR;
  for (size_t i = 0; i < n; i++)
    {
      unsigned e = 0;
      if ((all_of_it || i >= header) && ber > 0.0)
        e = dp_uni (&rng) <= ber;
      p->wrong += e && i >= first && i < first + p->n;
      S[n_s++] = (uint8_t)(period[i] ^ e ^ inv);
    }
  return S + p->at + HDR;
}

static uint8_t *
random_data (size_t octets)
{
  static uint8_t d[DATA];
  for (size_t i = 0; i < 8u * octets; i++)
    d[i] = (uint8_t)(dp_xs32 (&rng) >> 31);
  return d;
}

/* Push what stands in S from `from` on, in pieces, and keep the rows. */
static void
push (size_t from, size_t piece, int end)
{
  for (size_t i = from; i < n_s; i += piece)
    {
      const size_t n = n_s - i < piece ? n_s - i : piece;
      (void)dp_frame_reader_push (R, S + i, n);
      if (end && i + n == n_s)
        dp_frame_reader_end (R);
      n_row += dp_frame_reader_compared (R, 0, row + n_row, MOST - n_row);
    }
}

/* Every row against what was put there. Returns the rows that are of a wrong
   frame, or whose count is wrong; `first` is the sent frame of row 0's
   number 0; with a sequence that is the first one placed. */
static size_t
first_placed (void)
{
  for (size_t i = 0; n_row && i < n_sent; i++)
    if (sent[i].at == row[0].at)
      return i;
  return 0;
}

static size_t
misplaced (size_t first)
{
  size_t bad = 0;
  for (size_t i = 0; i < n_row; i++)
    {
      const dp_frame_truth_row_t *g = &row[i];
      const size_t                k = (size_t)g->sent + first;
      const int                   ok
          = k < n_sent && sent[k].n == g->data_bits
            && g->good + g->bad + g->wrong + g->missed == 1
            && (g->missed
                || (sent[k].at == g->at && sent[k].wrong == g->wrong_bits));
      if (!ok && !bad++ && k < n_sent)
        printf ("  row %zu, sent %zu: at %lld for %lld, %zu bits for %zu, %zu "
                "wrong for %zu, missed %d\n",
                i, k, (long long)g->at, (long long)sent[k].at,
                (size_t)g->data_bits, sent[k].n, (size_t)g->wrong_bits,
                sent[k].wrong, g->missed);
    }
  return bad;
}

static dp_frame_truth_counts_t
counts (void)
{
  return dp_frame_reader_truth_counts (R);
}

/* ── a list ───────────────────────────────────────────────────────────── */

static void
give (const uint8_t *data, size_t octets)
{
  const char *why = "";
  if (dp_frame_reader_add_truth (R, data, 8u * octets, &why) != DP_OK)
    {
      printf ("  refused: %s\n", why);
      DP_RECORD_FAIL ();
    }
}

static void
test_list (void)
{
  /* Every fault at once: bits turned, frames lost, noise between, either
     polarity; cut into pieces of several sizes. Then lengths from 1 octet on,
     or some frames that were never sent. Not both: a short one is known by
     its distance alone, and that is off when one ahead of it was not sent. */
  static const size_t PIECE[] = { 97, 4096, CAP };
  for (size_t k = 0; k < 6; k++)
    {
      const int dropped = k >= 3;
      begin ();
      size_t lost = 0, wrong = 0, bits = 0;
      for (size_t i = 0; i < 400; i++)
        {
          const size_t oct
              = (dropped ? 20u : 1u) + dp_xs32 (&rng) % (i % 3 ? 100u : 6u);
          const unsigned inv   = dp_xs32 (&rng) & 1u;
          const int      there = dp_uni (&rng) > 0.1    ? 1
                                 : !dropped || (i & 1u) ? 0
                                                        : -1;
          const double   ber   = dp_uni (&rng) > 0.5 ? 0.0 : 0.03;
          uint8_t       *d     = random_data (oct);
          give (d, oct);
          put (d, oct, ber, inv, there);
          if (dp_uni (&rng) < 0.1)
            put_random (dp_xs32 (&rng) % 3000u);
        }
      put_random (9000);
      push (0, PIECE[k % 3], 1);
      const dp_frame_truth_counts_t c = counts ();
      DP_CHECK (misplaced (0) == 0);
      DP_CHECK (n_row > 380);
      DP_CHECK (c.good + c.bad + c.wrong + c.missed == n_row);
      DP_CHECK (c.good + c.bad + c.wrong + c.missed + c.waiting == 400);
      DP_CHECK (c.gaps == 0);
      for (size_t i = 0; i < n_row; i++)
        {
          lost += !row[i].good;
          wrong += row[i].wrong_bits;
          bits += row[i].missed ? 0u : row[i].data_bits;
        }
      const dp_rate_interval_t f = dp_frame_reader_true_fer (R);
      const dp_rate_interval_t b = dp_frame_reader_true_ber (R);
      DP_CHECK (f.errors == lost && f.symbols == n_row);
      DP_CHECK (b.errors == wrong && b.symbols == bits && wrong > 0);
      printf ("  list, pieces of %zu: %zu rows, good %zu bad %zu missed %zu "
              "unplaced %zu waiting %zu\n",
              PIECE[k % 3], n_row, c.good, c.bad, c.missed, c.unplaced,
              c.waiting);
    }
}

static void
test_list_clean (void)
{
  /* Nothing went wrong, so nothing may be missed or unplaced, however short
     the first frames are, and with the same data in all. */
  for (int same = 0; same < 2; same++)
    for (size_t oct = 1; oct <= 64; oct *= 8)
      {
        begin ();
        uint8_t first[DATA];
        memcpy (first, random_data (64), 512);
        for (size_t i = 0; i < 50; i++)
          {
            const size_t   n = i < 5 ? oct : 64u;
            const uint8_t *d = same ? first : random_data (n);
            give (d, n);
            put (d, n, 0.0, 0, 1);
          }
        push (0, 1000, 1);
        const dp_frame_truth_counts_t c = counts ();
        DP_CHECK (c.good == 50 && c.missed == 0 && c.unplaced == 0);
        DP_CHECK (c.waiting == 0 && misplaced (0) == 0);
      }
}

static void
test_list_nothing_there (void)
{
  /* Random bits, and frames that were never announced: nothing is placed. */
  begin ();
  for (size_t i = 0; i < 100; i++)
    give (random_data (17), 17);
  put_random (1000000);
  for (size_t i = 0; i < 20; i++)
    {
      put (random_data (17), 17, 0.0, 0, 1);
      put_random (50);
    }
  push (0, 5000, 1);
  const dp_frame_truth_counts_t c = counts ();
  DP_CHECK (n_row == 0 && c.waiting == 100);
  DP_CHECK (c.unplaced == 20);
  DP_CHECK (dp_frame_reader_true_ber (R).symbols == 0);
  DP_CHECK (dp_frame_reader_true_fer (R).symbols == 0);
}

static void
test_list_order_and_wrong (void)
{
  /* Sent as 0 1 2 3 4, received as 0 3 1 4: 1 is late, and only forward
     goes. */
  static uint8_t d[5][DATA];
  begin ();
  for (size_t i = 0; i < 5; i++)
    {
      memcpy (d[i], random_data (20), 160);
      give (d[i], 20);
    }
  static const size_t ORDER[] = { 0, 3, 1, 4 };
  for (size_t i = 0; i < 4; i++)
    put (d[ORDER[i]], 20, 0.0, 0, 1);
  push (0, CAP, 1);
  dp_frame_truth_counts_t c = counts ();
  DP_CHECK (c.good == 3 && c.missed == 2 && c.unplaced == 1);

  /* Passed its check, and is not what was sent: 3 bits differ. */
  begin ();
  uint8_t other[160];
  memcpy (other, d[1], 160);
  other[3] ^= 1u;
  other[77] ^= 1u;
  other[159] ^= 1u;
  give (d[0], 20);
  give (other, 20);
  put (d[0], 20, 0.0, 0, 1);
  put (d[1], 20, 0.0, 0, 1);
  push (0, CAP, 1);
  c = counts ();
  DP_CHECK (c.good == 1 && c.wrong == 1 && c.bad == 0);
  DP_CHECK (n_row == 2 && row[1].wrong == 1 && row[1].wrong_bits == 3);
  DP_CHECK (dp_frame_reader_true_fer (R).errors == 1);
}

/* A bad frame of one octet right behind another is the next one sent. Behind
   end() the distance says nothing, since the stream may have stood still while
   a frame was sent: the good frame behind it tells which one it is. */
static void
test_list_break (void)
{
  for (int broken = 0; broken < 2; broken++)
    {
      static const size_t OCT[] = { 17, 1, 1, 17 };
      uint8_t             d[4][DATA];
      begin ();
      for (size_t i = 0; i < 4; i++)
        {
          memcpy (d[i], random_data (OCT[i]), 8u * OCT[i]);
          give (d[i], OCT[i]);
        }
      put (d[0], 17, 0.0, 0, 1);
      push (0, CAP, broken);
      const size_t from = n_s;
      put (d[1], 1, 0.0, 0, -1);
      *put (d[2], 1, 0.0, 0, 1) ^= 1u;
      put (d[3], 17, 0.0, 0, 1);
      push (from, CAP, 1);
      const dp_frame_truth_counts_t c = counts ();
      DP_CHECK (c.good == 2 && c.bad == 1 && c.missed == 1 && n_row == 4);
      DP_CHECK (row[broken ? 2 : 1].at == sent[2].at);
      DP_CHECK (row[broken ? 1 : 2].at == 0);
    }
}

/* A bad frame is read at the length that was sent, not at the one its damaged
   header says. */
static void
test_list_length_damaged (void)
{
  begin ();
  for (size_t i = 0; i < 12; i++)
    {
      const uint8_t *d = random_data (20);
      give (d, 20);
      uint8_t *s = put (d, 20, 0.0, 0, 1);
      if (i == 4 || i == 8)
        s[-9] ^= 1u; /* the last bit of the length, ahead of 8 bits more */
    }
  push (0, CAP, 1);
  const dp_frame_truth_counts_t c = counts ();
  DP_CHECK (c.good == 10 && c.bad == 2 && c.missed == 0);
  DP_CHECK (misplaced (0) == 0);
}

/* The same data in all: behind a break in which frames were lost, a frame
   could be any of those that wait, and none is placed. */
static void
test_list_all_alike (void)
{
  uint8_t d[DATA];
  begin ();
  memcpy (d, random_data (20), 160);
  for (size_t i = 0; i < 12; i++)
    give (d, 20);
  for (size_t i = 0; i < 3; i++)
    put (d, 20, 0.0, 0, 1);
  push (0, CAP, 1);
  const size_t from = n_s;
  for (size_t i = 0; i < 5; i++)
    put (d, 20, 0.0, 0, 1);
  push (from, CAP, 1);
  const dp_frame_truth_counts_t c = counts ();
  DP_CHECK (c.good == 3 && c.unplaced == 5 && c.missed == 0);
}

/* Bits lost once are no other gap: the short frames behind, which only their
   distance can place, still stand where the described gap puts them. */
static void
test_list_bits_lost_once (void)
{
  begin ();
  for (size_t i = 0; i < 16; i++)
    {
      const size_t   oct = i < 4 || i == 15 ? 64u : 1u;
      const uint8_t *d   = random_data (oct);
      give (d, oct);
      const size_t from = n_s;
      put (d, oct, 0.0, 0, 1);
      if (i == 3)
        { /* 10 bits of the gap ahead of it */
          memmove (S + from, S + from + 10u, n_s - from - 10u);
          n_s -= 10u;
          sent[i].at -= 10u;
        }
    }
  push (0, CAP, 1);
  const dp_frame_truth_counts_t c = counts ();
  DP_CHECK (c.good == 16 && c.missed == 0 && c.unplaced == 0);
  DP_CHECK (misplaced (0) == 0);
}

/* ── a sequence ───────────────────────────────────────────────────────── */

typedef struct
{
  uint32_t length;
  int      form; /* DP_PN_GALOIS or DP_PN_FIBONACCI */
  unsigned flip;
  int      afresh; /* starts again in each frame */
  uint64_t start;  /* bits in, at the first frame */
} seq_t;

static dp_pn_state_t *pn;

static void
seq_begin (const seq_t *q)
{
  if (pn)
    dp_pn_destroy (pn);
  pn = dp_pn_create (dp_pn_mls_poly (q->length), 1u, q->length, q->form);
  for (uint64_t i = 0; i < q->start; i++)
    (void)dp_pn_step (pn);
}

static uint8_t *
seq_data (const seq_t *q, size_t octets)
{
  static uint8_t d[DATA];
  if (q->afresh)
    seq_begin (q);
  for (size_t i = 0; i < 8u * octets; i++)
    d[i] = (uint8_t)(dp_pn_step (pn) ^ q->flip);
  return d;
}

static void
set_pn (uint32_t length)
{
  const char *why = "";
  if (dp_frame_reader_set_truth_pn (R, length, 0, &why) != DP_OK)
    {
      printf ("  refused: %s\n", why);
      DP_RECORD_FAIL ();
    }
}

static void
test_sequence (void)
{
  static const uint32_t LEN[] = { 9, 11, 15, 23 };
  for (size_t k = 0; k < 32; k++)
    {
      const seq_t q
          = { LEN[k / 8], k & 1 ? DP_PN_FIBONACCI : DP_PN_GALOIS,
              (unsigned)(k >> 1) & 1u, (int)(k >> 2) & 1, 1000u + 77u * k };
      begin ();
      seq_begin (&q);
      set_pn (q.length);
      put_random (5000);
      for (size_t i = 0; i < 200; i++)
        put (seq_data (&q, 17), 17, i % 2 ? 0.02 : 0.0, 0,
             i < 5 || dp_uni (&rng) > 0.1);
      put_random (9000);
      push (0, 3000, 1);
      const dp_frame_truth_counts_t c      = counts ();
      size_t                        absent = 0;
      for (size_t i = 0; i < n_sent; i++)
        absent += sent[i].at == NONE;
      const int ok = misplaced (first_placed ()) == 0 && n_row > 190
                     && c.gaps == 0 && c.unplaced == 0
                     && c.missed + 6 >= absent && c.good >= 60 && c.bad >= 60;
      DP_CHECK (ok);
      if (!ok)
        printf ("  PN%u form %d flip %u afresh %d: rows %zu misplaced %zu "
                "good %zu bad %zu wrong %zu missed %zu (%zu) unplaced %zu "
                "gaps %zu\n",
                q.length, q.form, q.flip, q.afresh, n_row,
                misplaced (first_placed ()), c.good, c.bad, c.wrong, c.missed,
                absent, c.unplaced, c.gaps);
    }
}

/* The gap between the frames is another than described: none at all, 20 or
   203 bits short, or 50 of something else longer. Every frame is compared, the
   bad ones too, by list and by sequence, that runs on or starts afresh. */
static void
test_other_gap (void)
{
  static const int GAP[] = { 0, LEAD - 203, LEAD - 20, LEAD + 50 };
  for (int k = 0; k < 12; k++)
    {
      const int   seq = k % 3, gap = GAP[k / 3];
      const seq_t q
          = { .length = 9, .form = DP_PN_FIBONACCI, .afresh = seq == 2 };
      size_t out = 0, bad = 0, wrong = 0;
      begin ();
      if (seq)
        {
          seq_begin (&q);
          set_pn (9);
        }
      for (size_t i = 0; i < 400; i++)
        {
          const uint8_t *d = seq ? seq_data (&q, 17) : random_data (17);
          if (!seq)
            give (d, 17);
          const size_t from = n_s;
          put (d, 17, i > 1 ? 0.005 : 0.0, 0, 1);
          put_t *p = &sent[n_sent - 1u];
          /* `gap` bits ahead of the marker, the last of the known ones */
          const size_t frame = n_s - p->at, more = gap > LEAD ? 50u : 0u;
          const size_t known = (size_t)gap - more;
          memmove (S + from + more, S + p->at - known, known + frame);
          n_s = from;
          put_random (more);
          n_s += known + frame;
          p->at = n_s - frame;
        }
      push (0, 777, 1);
      for (size_t i = 0; i < n_row; i++)
        {
          bad += row[i].bad;
          wrong += row[i].wrong_bits;
        }
      for (size_t i = 0; i < n_sent; i++)
        out += sent[i].wrong;
      const dp_frame_truth_counts_t c = counts ();
      DP_CHECK (misplaced (first_placed ()) == 0);
      DP_CHECK (c.good + c.bad + c.wrong + c.missed == 400);
      DP_CHECK (c.unplaced == 0);
      /* A sequence that starts afresh cannot show that none is missing until
         the gap is known, two frames on. */
      DP_CHECK (c.gaps <= (seq == 2 ? 2u : 0u));
      if (c.gaps || c.good + c.bad + c.wrong + c.missed != 400)
        printf ("  gap %d, %s: %zu good, %zu bad, %zu wrong, %zu missed, %zu "
                "unplaced, %zu gaps\n",
                gap, seq ? seq == 2 ? "afresh" : "PN9" : "list", c.good, c.bad,
                c.wrong, c.missed, c.unplaced, c.gaps);
      /* 200 bits at 1 in 200: about 6 in 10 are bad, and hardly one is lost
         by its header */
      DP_CHECK (bad > 200 && c.missed < 40);
      DP_CHECK (wrong <= out && wrong > out * 9u / 10u);
    }
}

static void
test_sequence_bad_first (void)
{
  /* No good frame at all: 1 bit in 20 wrong, and all are placed. */
  const seq_t q = { 9, DP_PN_FIBONACCI, 0, 0, 5 };
  begin ();
  seq_begin (&q);
  set_pn (9);
  for (size_t i = 0; i < 100; i++)
    {
      const uint8_t *d = seq_data (&q, 64);
      uint8_t       *s = put (d, 64, 0.05, 0, 1);
      if (sent[i].wrong == 0) /* make sure of it */
        {
          s[40] ^= 1u;
          sent[i].wrong++;
        }
    }
  put_random (9000);
  push (0, CAP, 1);
  const dp_frame_truth_counts_t c = counts ();
  DP_CHECK (c.good == 0);
  DP_CHECK (misplaced (first_placed ()) == 0);
  DP_CHECK (n_row > 90 && c.gaps == 0);
  printf ("  bad first: rows %zu bad %zu missed %zu gaps %zu\n", n_row, c.bad,
          c.missed, c.gaps);
  const dp_rate_interval_t b = dp_frame_reader_true_ber (R);
  DP_CHECK (b.lo < 0.052 && b.hi > 0.048);
}

/* Rows at a place where no frame was put. */
static size_t
at_no_frame (void)
{
  size_t n = 0;
  for (size_t i = 0, k = 0; i < n_row; i++)
    if (!row[i].missed)
      {
        while (k < n_sent && sent[k].at < row[i].at)
          k++;
        n += k == n_sent || sent[k].at != row[i].at;
      }
  return n;
}

/* A weak signal: markers are missed too, the first of each run for certain. A
   false start inside a frame whose marker was missed has the sequence behind
   it, and must not be taken for the frame: that is off by where it stands, so
   true_ber() would read high. At 1e-2 and more no frame passes its check. The
   rates are held to what was put in, true_fer() to every frame sent from the
   first one placed to the last.

   A bad frame's own header may be damaged into another length, and a start a
   few bits off still has known bits ahead where those repeat. Both agree with
   the sequence, so it takes a second start or the sequence going on. */
static void
test_sequence_weak (void)
{
  static const uint32_t LEN[] = { 15, 9, 23 };
  static const double   BER[] = { 0.01, 0.08, 0.001 };
  all_of_it                   = 1;
  for (size_t k = 0; k < 9; k++)
    {
      const seq_t  q   = { LEN[k / 3], DP_PN_FIBONACCI, 0, 0, 5 };
      const double ber = BER[k % 3];
      size_t       off = 0, good = 0, wrong = 0, bits = 0, put_in = 0, all = 0;
      size_t       fer_all = 0, fer_bad = 0, sent_all = 0, sent_bad = 0;
      for (int draw = 0; draw < 60; draw++)
        {
          begin ();
          seq_begin (&q);
          set_pn (q.length);
          for (size_t i = 0; i < 30; i++)
            {
              uint8_t *d = put (seq_data (&q, 64), 64, ber, 0, 1);
              if (sent[i].wrong == 0 && ber >= 0.01) /* make sure of it */
                {
                  d[40] ^= 1u;
                  sent[i].wrong++;
                }
              for (size_t j = 0; i == 0 && j < 8; j++)
                S[sent[0].at + 2u * j] ^= 1u;
              put_in += sent[i].wrong;
              all += sent[i].n;
            }
          put_random (9000);
          push (0, CAP, 1);
          const dp_frame_truth_counts_t c    = counts ();
          const size_t                  from = first_placed ();
          off += at_no_frame ();
          good += c.good;
          for (size_t i = 0; i < n_row; i++)
            if (!row[i].missed)
              {
                const size_t at = (size_t)row[i].sent + from;
                wrong += row[i].wrong_bits;
                bits += row[i].data_bits;
                if (at >= n_sent || sent[at].at != row[i].at)
                  printf ("  PN%u at %.3f, draw %d: row %zu at %lld is of no "
                          "frame, %zu of %zu wrong\n",
                          q.length, ber, draw, i, (long long)row[i].at,
                          (size_t)row[i].wrong_bits, (size_t)row[i].data_bits);
              }
          const dp_rate_interval_t f = dp_frame_reader_true_fer (R);
          fer_all += f.symbols;
          fer_bad += f.errors;
          sent_all += n_row; /* misplaced(): each row is one sent frame */
          DP_CHECK (misplaced (from) == 0 && c.gaps == 0);
          sent_bad += n_row - c.good;
        }
      /* nine such rows, so each is held to 1 in 10,000 */
      const dp_rate_interval_t is = dp_ber_confidence (wrong, bits, 0.9999);
      printf ("  weak PN%u at %.3f: %zu good, %zu at no frame, %zu frames "
              "compared, BER %.5f [%.5f, %.5f], put in %.5f, FER %zu of %zu\n",
              q.length, ber, good, off, bits / 512u, is.p_hat, is.lo, is.hi,
              (double)put_in / (double)all, fer_bad, fer_all);
      DP_CHECK (off == 0 && bits > all / 2u);
      DP_CHECK (ber < 0.01 ? good > 0 : good == 0);
      DP_CHECK (is.lo <= (double)put_in / (double)all
                && (double)put_in / (double)all <= is.hi);
      DP_CHECK (fer_all == sent_all && fer_bad == sent_bad);
      /* 60 runs of 30 frames, of which a few at an end are not placed */
      DP_CHECK (fer_all > 60u * 24u);
    }
  all_of_it = 0;
}

static void
test_sequence_short (void)
{
  /* 1 octet each: running on they are joined, and none is lost to that. */
  seq_t q = { 9, DP_PN_GALOIS, 0, 0, 300 };
  begin ();
  seq_begin (&q);
  set_pn (9);
  for (size_t i = 0; i < 300; i++)
    put (seq_data (&q, 1), 1, 0.0, 0, 1);
  push (0, CAP, 1);
  dp_frame_truth_counts_t c = counts ();
  DP_CHECK (c.good == 300 && c.unplaced == 0 && c.gaps == 0);
  DP_CHECK (misplaced (0) == 0);

  /* Afresh in each: 8 bits could be many sequences, so none is placed. */
  q.afresh = 1;
  begin ();
  seq_begin (&q);
  set_pn (9);
  for (size_t i = 0; i < 300; i++)
    put (seq_data (&q, 1), 1, 0.0, 0, 1);
  push (0, CAP, 1);
  c = counts ();
  DP_CHECK (n_row == 0 && c.unplaced >= 290);
}

static void
test_sequence_gaps (void)
{
  /* Lengths that change. One frame out can be told; several, or a break,
     cannot, and are said to be a gap. */
  const seq_t q = { 15, DP_PN_FIBONACCI, 1, 0, 9 };
  for (size_t out = 1; out <= 3; out += 2)
    {
      begin ();
      seq_begin (&q);
      set_pn (15);
      for (size_t i = 0; i < 40; i++)
        put (seq_data (&q, 20u + 3u * (i % 7u)), 20u + 3u * (i % 7u), 0.0, 0,
             1);
      /* cut out frames 20 .. 20 + out - 1 */
      const size_t a = (size_t)sent[20].at, b = (size_t)sent[20 + out].at;
      for (size_t i = a; i < b - LEAD; i++)
        S[i] = 0;
      push (0, CAP, 1);
      const dp_frame_truth_counts_t c = counts ();
      DP_CHECK (c.good == 40 - out && c.unplaced == 0);
      DP_CHECK (c.missed == (out == 1 ? 1u : 0u));
      DP_CHECK (c.gaps == (out == 1 ? 0u : 1u));
    }

  begin ();
  seq_begin (&q);
  set_pn (15);
  for (size_t i = 0; i < 10; i++)
    put (seq_data (&q, 30), 30, 0.0, 0, 1);
  push (0, CAP, 1); /* the signal goes, and comes back later */
  const size_t from = n_s;
  for (size_t i = 0; i < 7; i++)
    (void)seq_data (&q, 30);
  for (size_t i = 0; i < 10; i++)
    put (seq_data (&q, 30), 30, 0.0, 0, 1);
  push (from, CAP, 1);
  const dp_frame_truth_counts_t c = counts ();
  DP_CHECK (c.good == 20 && c.gaps == 1 && c.missed == 0 && c.unplaced == 0);
}

/* Frames too short to tell one by one are placed together. The last of them is
   bad, its length damaged to one octet more, whose bits are its check's: it
   may not be read at that length, though together they agree well enough. */
static void
test_sequence_run_unsure (void)
{
  for (uint64_t draw = 0; draw < 20; draw++)
    {
      const seq_t q = { 9, DP_PN_FIBONACCI, 0, 0, 7 * draw };
      begin ();
      seq_begin (&q);
      set_pn (9);
      for (size_t i = 0; i < 12; i++)
        {
          uint8_t *d = put (seq_data (&q, 3), 3, 0.0, 0, 1);
          if (i == 1)
            d[-9] ^= 1u; /* the last bit of the length */
        }
      push (0, CAP, 1);
      DP_CHECK (n_row >= 10 && misplaced (first_placed ()) == 0);
    }
}

/* A length damaged into a longer one, on a frame that passes its check all the
   same: over bits behind it by chance, here because the check is made to fit.
   It is wrong, and its data is as long as was sent: what stands behind it is
   not compared with the sequence. */
static void
test_sequence_passed_length (void)
{
  static uint8_t           period[LEAD + HDR + DATA + 64];
  static const size_t      OCT[] = { 65, 320 };
  dp_ccsds_415_frame_cfg_t c     = DP_CCSDS_415_FRAME_CFG_DEFAULTS;
  for (size_t k = 0; k < 2; k++)
    {
      const seq_t q = { 9, DP_PN_FIBONACCI, 0, 0, 5 };
      begin ();
      seq_begin (&q);
      set_pn (9);
      for (size_t i = 0; i < 12; i++)
        put (seq_data (&q, 64), 64, 0.0, 0, 1);
      uint8_t *f = S + sent[5].at;
      DP_CHECK (dp_ccsds_415_period (&c, f + HDR, OCT[k], period,
                                     sizeof period, NULL, NULL));
      memcpy (f, period + LEAD, HDR + 8u * OCT[k] + 16u);
      push (0, CAP, 1);
      const dp_frame_truth_counts_t n = counts ();
      DP_CHECK (n_row == 12);
      DP_CHECK (row[5].wrong && row[5].data_bits == 512
                && row[5].wrong_bits == 0);
      DP_CHECK (n.wrong == 1 && n.bad == 0 && n.gaps == 0);
      DP_CHECK (n.missed == 0); /* those it lies over have starts as well */
      printf ("  passed at %zu octets: %zu good, %zu wrong, %zu missed, %zu "
              "gaps; row 5: %zu bits, %zu wrong\n",
              OCT[k], n.good, n.wrong, n.missed, n.gaps,
              (size_t)row[5].data_bits, (size_t)row[5].wrong_bits);
    }
}

/* Random data is no sequence, however long the register: where 2^length
   states do not fit a size_t as well. */
static void
test_sequence_long (void)
{
  static const uint32_t LEN[] = { 31, 58, 61, 62 };
  for (size_t k = 0; k < 4; k++)
    {
      begin ();
      set_pn (LEN[k]);
      for (size_t i = 0; i < 300; i++)
        put (random_data (8u + i % 5u), 8u + i % 5u, i & 1u ? 0.02 : 0.0, 0,
             1);
      push (0, CAP, 1);
      DP_CHECK (n_row == 0);
      if (n_row)
        printf ("  register of %u bits: %zu placed\n", LEN[k], n_row);
    }
  /* and the longest one's own data is found */
  const seq_t q = { 62, DP_PN_FIBONACCI, 0, 0, 5 };
  begin ();
  seq_begin (&q);
  set_pn (62);
  for (size_t i = 0; i < 20; i++)
    put (seq_data (&q, 64), 64, 0.0, 0, 1);
  push (0, CAP, 1);
  DP_CHECK (counts ().good == 20 && misplaced (0) == 0);
}

static void
test_sequence_not_it (void)
{
  /* Random bits; random data; a sequence of another length. */
  static const uint32_t LEN[] = { 7, 9, 15, 31 };
  for (size_t k = 0; k < 4; k++)
    {
      const seq_t q = { 11, DP_PN_GALOIS, 0, 0, 1 };
      begin ();
      seq_begin (&q);
      set_pn (LEN[k]);
      put_random (500000);
      for (size_t i = 0; i < 100; i++)
        put (random_data (64), 64, 0.0, 0, 1);
      for (size_t i = 0; i < 100; i++)
        put (seq_data (&q, 64), 64, 0.0, 0, 1);
      push (0, 100000, 1);
      const dp_frame_truth_counts_t c = counts ();
      DP_CHECK (n_row == 0 && c.unplaced == 200);
      DP_CHECK (dp_frame_reader_true_ber (R).symbols == 0);
    }
}

/* ── what is refused, and what is forgotten ───────────────────────────── */

static void
test_refused (void)
{
  const char *why = NULL;
  begin ();
  DP_CHECK (dp_frame_reader_true_fer (R).symbols == 0);
  DP_CHECK (counts ().waiting == 0);
  DP_CHECK (dp_frame_reader_add_truth (R, random_data (1), 0, &why)
            == DP_ERR_INVALID);
  DP_CHECK (why && strstr (why, "this much data"));
  DP_CHECK (dp_frame_reader_add_truth (R, random_data (2), 9, &why)
            == DP_ERR_INVALID);
  DP_CHECK (dp_frame_reader_add_truth (R, random_data (2), 16, &why) == DP_OK);
  why = NULL;
  DP_CHECK (dp_frame_reader_set_truth_pn (R, 9, 0, &why) == DP_ERR_INVALID);
  DP_CHECK (why && strstr (why, "add_truth()")
            && strstr (why, "set_truth_pn()") && strstr (why, "reset()"));
  dp_frame_reader_reset (R);
  DP_CHECK (counts ().waiting == 0);
  DP_CHECK (dp_frame_reader_set_truth_pn (R, 1, 0, &why) == DP_ERR_INVALID);
  DP_CHECK (dp_frame_reader_set_truth_pn (R, 63, 0, &why) == DP_ERR_INVALID);
  DP_CHECK (dp_frame_reader_set_truth_pn (R, 9, 0x08, &why) == DP_ERR_INVALID);
  DP_CHECK (dp_frame_reader_set_truth_pn (R, 9, 0x310, &why)
            == DP_ERR_INVALID);
  DP_CHECK (dp_frame_reader_set_truth_pn (R, 9, 0, &why) == DP_OK);
  why = NULL;
  DP_CHECK (dp_frame_reader_add_truth (R, random_data (2), 16, &why)
            == DP_ERR_INVALID);
  DP_CHECK (why && strstr (why, "add_truth()")
            && strstr (why, "set_truth_pn()") && strstr (why, "reset()"));
  DP_CHECK (dp_frame_reader_set_truth_pn (R, 11, 0, &why) == DP_ERR_INVALID);

  /* A restored reader has nothing to compare with until it is told. */
  void *blob = malloc (dp_frame_reader_state_bytes (R));
  dp_frame_reader_get_state (R, blob);
  DP_CHECK (dp_frame_reader_set_state (R, blob) == DP_OK);
  DP_CHECK (dp_frame_reader_add_truth (R, random_data (2), 16, &why) == DP_OK);
  free (blob);
}

int
main (int argc, char **argv)
{
  if (argc > 1) /* another draw: test_frame_truth 7 */
    rng = (uint32_t)strtoul (argv[1], NULL, 10) * 2654435761u;
  S   = malloc (CAP);
  row = malloc (MOST * sizeof *row);
  if (!S || !row)
    return 1;
  test_list ();
  test_list_clean ();
  test_list_nothing_there ();
  test_list_order_and_wrong ();
  test_list_break ();
  test_list_length_damaged ();
  test_list_all_alike ();
  test_list_bits_lost_once ();
  test_sequence ();
  test_other_gap ();
  test_sequence_bad_first ();
  test_sequence_weak ();
  test_sequence_short ();
  test_sequence_run_unsure ();
  test_sequence_passed_length ();
  test_sequence_long ();
  test_sequence_gaps ();
  if (argc > 1)
    test_sequence_not_it ();
  /* Two draws that a check of the errors against half decides: over all of the
     bits, and over the first 64 of them. */
  for (int i = 0; argc == 1 && i < 2; i++)
    {
      rng = (i ? 2776u : 11u) * 2654435761u;
      test_sequence_not_it ();
    }
  test_refused ();
  dp_frame_reader_destroy (R);
  dp_pn_destroy (pn);
  free (S);
  free (row);
  DP_TEST_END ("test_frame_truth");
}
