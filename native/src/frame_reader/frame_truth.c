/* frame_truth.c -- received frames compared with what was sent.
 *
 * Starts come in stream order. Each is tried
 *
 *   1. where the last placed frame says the next ones are, and
 *   2. against everything that may have been sent, together with the starts
 *      right ahead of it that could not be placed (`run`): frames too short to
 *      be told apart one by one can be told together.
 *
 * Both ask for agreement that random data reaches once in a million over all
 * the places tried. Nothing is ever placed because it fits best.
 */
#include "doppler/frame_reader/frame_truth.h"

#include "doppler/clib_common.h"
#include "doppler/dp_syncword.h"
#include "doppler/pn/pn_core.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum
{
  FROM_NOTHING,
  FROM_LIST,
  FROM_PN
};

/* A frame of the list. */
typedef struct
{
  uint8_t *data;
  size_t   n;
} sent_t;

/* A start that is not placed yet, its data in `run_bits`. */
typedef struct
{
  dp_frame_truth_start_t s;
  size_t                 n;
} held_t;

struct dp_frame_truth
{
  dp_frame_truth_geometry_t g;
  int                       from;
  uint8_t                  *got;  /* one frame's data, as received */
  uint8_t                  *want; /* and as sent                   */

  /* the list: wait[head .. n_wait) are not decided */
  sent_t *wait;
  size_t  head, n_wait, cap_wait;

  /* the sequence, as a Fibonacci register whose bits are the next `length` of
     it. Read the other way round, a polynomial's sequence is that of its
     reciprocal, so [0] makes PN's "fibonacci" and [1] its "galois". */
  dp_pn_state_t *pn[2];
  uint32_t       length;
  int            kind, flip; /* which, and whether complemented */
  int            afresh;     /* 1: starts again in each frame, 0: runs on,
                                -1: not known yet */

  /* the last placed frame */
  int      placed; /* there is one                            */
  int      joined; /* and the stream has not broken since     */
  uint64_t at;
  size_t   total, data_bits; /* to the marker behind it    */
  int64_t  extra, odd; /* what the gap between frames has over the described
                          one, and the last frame that differed from that */
  uint64_t reg;        /* the sequence at its data's first bit */
  uint64_t next;       /* number of the frame behind it        */

  held_t  *run; /* right behind each other */
  size_t   n_run, cap_run;
  uint8_t *run_bits, *run_want;
  size_t   n_bits, cap_bits, cap_want;

  size_t limit_n, limit_places; /* the limit last worked out */
  double limit_pfa;
  int    limit;

  dp_frame_truth_counts_t count;
  uint64_t                wrong_bits, bits;
  dp_frame_truth_row_t   *row;
  size_t                  n_row, cap_row;
};

static void
grow (void **p, size_t *cap, size_t need, size_t size)
{
  if (need <= *cap)
    return;
  size_t c = *cap ? *cap : 16u;
  while (c < need)
    c *= 2u;
  *p   = dp_xreallocn (*p, c, size);
  *cap = c;
}

dp_frame_truth_t *
dp_frame_truth_create (const dp_frame_truth_geometry_t *g)
{
  dp_frame_truth_t *t = dp_xcalloc (1, sizeof *t);
  t->g                = *g;
  t->afresh           = -1;
  t->got              = dp_xmalloc (g->longest + 1u);
  t->want             = dp_xmalloc (g->longest + 1u);
  return t;
}

void
dp_frame_truth_destroy (dp_frame_truth_t *t)
{
  if (!t)
    return;
  for (size_t i = t->head; i < t->n_wait; i++)
    free (t->wait[i].data);
  for (int k = 0; k < 2; k++)
    if (t->pn[k])
      dp_pn_destroy (t->pn[k]);
  free (t->wait);
  free (t->got);
  free (t->want);
  free (t->run);
  free (t->run_bits);
  free (t->run_want);
  free (t->row);
  free (t);
}

const char *
dp_frame_truth_add (dp_frame_truth_t *t, const uint8_t *data, size_t n)
{
  if (t->from == FROM_PN)
    return "set_truth_pn() has said already what is sent: call either "
           "set_truth_pn() once or add_truth() for each frame, and reset() "
           "to change from one to the other";
  if (n == 0 || !t->g.total (t->g.ctx, n))
    return "no frame of this description has this much data";
  if (t->head && t->head * 2u >= t->n_wait)
    {
      memmove (t->wait, t->wait + t->head,
               (t->n_wait - t->head) * sizeof *t->wait);
      t->n_wait -= t->head;
      t->head = 0;
    }
  grow ((void **)&t->wait, &t->cap_wait, t->n_wait + 1u, sizeof *t->wait);
  sent_t *w = &t->wait[t->n_wait++];
  w->data   = dp_xmalloc (n);
  w->n      = n;
  for (size_t i = 0; i < n; i++)
    w->data[i] = data[i] & 1u;
  t->from = FROM_LIST;
  return NULL;
}

const char *
dp_frame_truth_set_pn (dp_frame_truth_t *t, uint32_t length, uint64_t poly)
{
  if (t->from == FROM_LIST)
    return "add_truth() has given frames already: call either "
           "set_truth_pn() once or add_truth() for each frame, and reset() "
           "to change from one to the other";
  if (t->from == FROM_PN)
    return "set_truth_pn() was called already: call reset() first to change "
           "the sequence";
  if (length < 2 || length > 62)
    return "length must be 2 to 62, the bits of the sequence's register: 9 "
           "for PN9";
  const uint64_t top = (uint64_t)1 << (length - 1u);
  if (!poly)
    poly = dp_pn_mls_poly (length);
  if (!(poly & top) || (poly & ~dp_pn_register_mask (length)))
    return "poly is not a polynomial of this length: its highest bit is bit "
           "length - 1";
  /* Bit b of a mask is the term x^(b+1); the reciprocal has x^(length-b-1). */
  uint64_t back = top;
  for (uint32_t b = 0; b + 1u < length; b++)
    if (poly >> b & 1u)
      back |= (uint64_t)1 << (length - 2u - b);
  t->pn[0] = dp_pn_create (poly, 1u, length, DP_PN_FIBONACCI);
  t->pn[1] = dp_pn_create (back, 1u, length, DP_PN_FIBONACCI);
  if (!t->pn[0] || !t->pn[1])
    {
      for (int k = 0; k < 2; k++)
        {
          if (t->pn[k])
            dp_pn_destroy (t->pn[k]);
          t->pn[k] = NULL;
        }
      return "no memory for the sequence";
    }
  t->length = length;
  t->from   = FROM_PN;
  return NULL;
}

/* ── how much agreement is enough ─────────────────────────────────────── */

static int
limit_at (dp_frame_truth_t *t, size_t n, size_t places, double pfa)
{
  if (n != t->limit_n || places != t->limit_places || pfa != t->limit_pfa)
    {
      t->limit        = dp_syncword_max_errors (n, places, pfa);
      t->limit_n      = n;
      t->limit_places = places;
      t->limit_pfa    = pfa;
    }
  return t->limit;
}

/* The most errors `n` bits may have against `places` things they could be;
   -1 when they are too few to tell even without one. */
static int
limit (dp_frame_truth_t *t, size_t n, size_t places)
{
  return limit_at (t, n, places, DP_FRAME_TRUTH_PFA);
}

/* The same against any state of the sequence, tried in `share` such searches:
   2^length states in two forms. A long register has more of them than a
   size_t counts, so they divide the probability instead. The factor for the
   two polarities is in dp_syncword_max_errors(). */
static int
limit_any_state (dp_frame_truth_t *t, size_t n, size_t share)
{
  return limit_at (t, n, share,
                   ldexp (DP_FRAME_TRUTH_PFA, -(int)t->length - 1));
}

static size_t
differ (const uint8_t *a, const uint8_t *b, size_t n)
{
  size_t e = 0;
  for (size_t i = 0; i < n; i++)
    e += (size_t)((a[i] ^ b[i]) & 1u);
  return e;
}

/* ── the sequence ─────────────────────────────────────────────────────── */

/* `n` bits of it from the register `reg` on; returns the register behind
   them. `out` may be NULL. */
static uint64_t
sequence (dp_frame_truth_t *t, int kind, int flip, uint64_t reg, size_t n,
          uint8_t *out)
{
  dp_pn_state_t *pn = t->pn[kind];
  pn->reg           = reg;
  for (size_t i = 0; i < n; i++)
    {
      const uint8_t b = dp_pn_step (pn);
      if (out)
        out[i] = (uint8_t)(b ^ (unsigned)flip);
    }
  return pn->reg;
}

/* The register `n` bits earlier. The bit that goes back in is the one the
   feedback made the newest from. */
static uint64_t
before (const dp_pn_state_t *pn, uint64_t reg, size_t n)
{
  while (n--)
    {
      const uint64_t newest = reg >> pn->topshift & 1u;
      const uint64_t rest   = reg << 1 & pn->mask;
      reg = rest
            | (newest ^ (uint64_t)__builtin_parityll (rest & pn->fib_taps));
    }
  return reg;
}

/* ── how far apart frames stand ─────────────────────────────────────── */

/* From one marker to the next. The gap between frames may not be the one
   described, and then the data shows it (learn()). */
static size_t
total (const dp_frame_truth_t *t, size_t data_bits)
{
  const size_t x = t->g.total (t->g.ctx, data_bits);
  return x ? (size_t)((int64_t)x + t->extra) : 0u;
}

static size_t
data_in (const dp_frame_truth_t *t, size_t bits)
{
  const int64_t x = (int64_t)bits - t->extra;
  return x > 0 ? t->g.data_in (t->g.ctx, (size_t)x) : 0u;
}

/* The start at `at` is the frame sent right behind the last placed one, by its
   data. So their distance is the gap. Bits lost or gained once are no gap: it
   takes two in a row that agree. */
static void
learn (dp_frame_truth_t *t, uint64_t at)
{
  const int64_t is
      = (int64_t)(at - t->at) - (int64_t)t->g.total (t->g.ctx, t->data_bits);
  if (is == t->odd)
    t->extra = is;
  t->odd = is;
}

/* A frame's own bits, without the gap behind it. */
static size_t
own (const dp_frame_truth_t *t, size_t data_bits)
{
  return t->g.total (t->g.ctx, data_bits) - t->g.ahead;
}

/* ── placing ──────────────────────────────────────────────────────────── */

static dp_frame_truth_row_t *
new_row (dp_frame_truth_t *t, size_t data_bits)
{
  grow ((void **)&t->row, &t->cap_row, t->n_row + 1u, sizeof *t->row);
  dp_frame_truth_row_t *r = &t->row[t->n_row++];
  memset (r, 0, sizeof *r);
  r->sent      = t->next++;
  r->data_bits = data_bits;
  return r;
}

static void
missed (dp_frame_truth_t *t, size_t data_bits)
{
  new_row (t, data_bits)->missed = 1;
  t->count.missed++;
}

/* May the start have `n` data bits? One that passed its check has what it
   says; the length field of any other may be damaged. */
static int
may_have (const dp_frame_truth_start_t *s, size_t n)
{
  return s->verdict != 1 || s->data_bits == n;
}

/* `s` is the next frame sent, `n` bits of data: `got` as received and `want`
   as sent. */
static void
place (dp_frame_truth_t *t, const dp_frame_truth_start_t *s,
       const uint8_t *got, const uint8_t *want, size_t n)
{
  const size_t          e = differ (got, want, n);
  dp_frame_truth_row_t *r = new_row (t, n);
  r->at                   = s->at;
  r->wrong_bits           = e;
  r->bad                  = s->verdict == 0;
  r->wrong                = !r->bad && (e != 0 || !may_have (s, n));
  r->good                 = !r->bad && !r->wrong;
  t->count.good += r->good;
  t->count.bad += r->bad;
  t->count.wrong += r->wrong;
  t->wrong_bits += e;
  t->bits += n;
  t->placed = t->joined = 1;
  t->at                 = s->at;
  t->data_bits          = n;
  t->total              = total (t, n);
}

/* The first of the starts that wait for company leaves: nothing fits it. */
static void
give_up (dp_frame_truth_t *t, size_t many)
{
  size_t bits = 0;
  for (size_t i = 0; i < many; i++)
    {
      t->count.unplaced += t->run[i].s.verdict == 1;
      bits += t->run[i].n;
    }
  if (!many)
    return;
  t->n_run -= many;
  t->n_bits -= bits;
  memmove (t->run, t->run + many, t->n_run * sizeof *t->run);
  memmove (t->run_bits, t->run_bits + bits, t->n_bits);
}

/* ── placing by the list ──────────────────────────────────────────────── */

static void
drop_first (dp_frame_truth_t *t)
{
  free (t->wait[t->head++].data);
}

/* `s` is the frame `k` of the list; those ahead of it never came. */
static void
place_listed (dp_frame_truth_t *t, const dp_frame_truth_start_t *s,
              const uint8_t *got, size_t k)
{
  int next = t->placed && t->joined;
  while (t->head < k)
    {
      missed (t, t->wait[t->head].n);
      drop_first (t);
      next = 0;
    }
  if (next)
    learn (t, s->at);
  place (t, s, got, t->wait[k].data, t->wait[k].n);
  drop_first (t);
}

/* Where the last placed frame and the lengths of the list put a frame. */
static int
listed_by_distance (dp_frame_truth_t *t, const dp_frame_truth_start_t *s)
{
  uint64_t at = t->at + t->total;
  for (size_t k = t->head; k < t->n_wait && at <= s->at; k++)
    {
      const size_t n = t->wait[k].n;
      if (at == s->at)
        {
          if (!may_have (s, n) || !t->g.read (t->g.ctx, s, n, t->got))
            return 0;
          /* Too short to tell, the distance has to do; but one that passed
             its check should then have the very data. */
          const int    most = limit (t, n, 1u);
          const size_t e    = differ (t->got, t->wait[k].data, n);
          if (most >= 0 ? e > (size_t)most : e && s->verdict == 1)
            return 0;
          place_listed (t, s, t->got, k);
          return 1;
        }
      at += total (t, n);
    }
  return 0;
}

/* One start, read at the length of each frame that waits. */
static int
listed_alone (dp_frame_truth_t *t, const dp_frame_truth_start_t *s)
{
  const size_t places = t->n_wait - t->head;
  size_t       have = 0, fits = 0, which = 0;
  int          ok = 0;
  for (size_t k = t->head; k < t->n_wait && fits < 2u; k++)
    {
      const size_t n = t->wait[k].n;
      if (!may_have (s, n))
        continue;
      const int most = limit (t, n, places);
      if (most < 0)
        continue;
      if (n != have)
        {
          ok   = t->g.read (t->g.ctx, s, n, t->got);
          have = n;
        }
      if (ok && differ (t->got, t->wait[k].data, n) <= (size_t)most && !fits++)
        which = k;
    }
  /* Data that repeats: the first frame ever is the first one sent. */
  if (fits == 0 || (fits > 1u && (t->placed || which != t->head)))
    return 0;
  if (!t->g.read (t->g.ctx, s, t->wait[which].n, t->got))
    return 0;
  place_listed (t, s, t->got, which);
  return 1;
}

/* All of the run, each at the length it says itself. */
static int
listed_run (dp_frame_truth_t *t)
{
  const size_t waiting = t->n_wait - t->head;
  if (waiting < t->n_run)
    return 0;
  const size_t places = waiting - t->n_run + 1u;
  const int    most   = limit (t, t->n_bits, places);
  size_t       fits = 0, which = 0;
  if (most < 0)
    return 0;
  for (size_t k = t->head; k + t->n_run <= t->n_wait && fits < 2u; k++)
    {
      size_t e = 0, off = 0, i = 0;
      for (; i < t->n_run && t->wait[k + i].n == t->run[i].n; i++)
        {
          e += differ (t->run_bits + off, t->wait[k + i].data, t->run[i].n);
          off += t->run[i].n;
        }
      if (i == t->n_run && e <= (size_t)most && !fits++)
        which = k;
    }
  if (fits == 0 || (fits > 1u && (t->placed || which != t->head)))
    return 0;
  size_t off = 0;
  for (size_t i = 0; i < t->n_run; i++)
    {
      place_listed (t, &t->run[i].s, t->run_bits + off, i ? t->head : which);
      off += t->run[i].n;
    }
  t->n_run = t->n_bits = 0;
  return 1;
}

/* ── placing by the sequence ──────────────────────────────────────────── */

/* The lengths a start's data may have: what it says itself, the last placed
   frame's, and up to each start behind it. */
enum
{
  MOST_LENGTHS = 10
};

typedef struct
{
  size_t n;
  int    ends; /* a start stands right where such a frame ends */
  int    sure; /* something else than a damaged header says it */
} length_t;

static size_t
add_length (length_t *of, size_t n, size_t x, int ends, int sure)
{
  size_t i = 0;
  while (i < n && of[i].n != x)
    i++;
  if (x == 0 || i == MOST_LENGTHS)
    return n;
  of[i].ends = ends || (i < n && of[i].ends);
  of[i].sure = sure || (i < n && of[i].sure);
  of[i].n    = x;
  return i == n ? n + 1u : n;
}

static size_t
lengths_of (dp_frame_truth_t *t, const dp_frame_truth_start_t *s,
            const uint64_t *later, size_t n_later, length_t *of)
{
  size_t n = add_length (of, 0, s->data_bits, 0, s->verdict == 1);
  if (t->placed)
    n = add_length (of, n, t->data_bits, 0, 1);
  for (size_t i = 0; i < n_later; i++)
    n = add_length (of, n, data_in (t, (size_t)(later[i] - s->at)), 1, 1);
  return n;
}

enum
{
  MOST_WINDOWS = 64, /* stretches of `length` bits looked at in a frame */
  LOOK         = 64, /* bits looked at first behind one                */
  LOOK_ERRORS  = 24  /* and the errors they may have: 1 frame in 4,000 has
                        more at 1 bit in 5 wrong                       */
};

/* Are `e` errors in `n` bits nearer to none than to the half that random bits
   have? */
static int
nearer_none (size_t e, size_t n)
{
  return 4u * e < n;
}

/* Data that is too good for random bits need not be this start's. A frame
   further on may lie among the bits behind a false start, and where place and
   sequence are off by as much it agrees. Then the bits ahead of that frame do
   not, the first ones among them. */
static int
is_its_own (const uint8_t *got, const uint8_t *want, size_t n)
{
  const size_t first = n < LOOK ? n : LOOK;
  return nearer_none (differ (got, want, n), n)
         && nearer_none (differ (got, want, first), first);
}

/* The errors of `n` bits against the sequence from `reg` on, which is left in
   `want`. */
static size_t
errors_from (dp_frame_truth_t *t, int kind, int flip, uint64_t reg,
             const uint8_t *got, size_t n, uint8_t *want)
{
  (void)sequence (t, kind, flip, reg, n, want);
  return differ (got, want, n);
}

/* A damaged frame may pass its check by chance, of 16 bits 1 in 65,536, and
   its length may be what was damaged. So the length that passed is taken at
   once only when all its bits agree. Else the others are asked as well. */
static int
is_passed (const dp_frame_truth_start_t *s, size_t i)
{
  return s->verdict == 1 && i == 0;
}

/* How well a length is spoken for by its bits, of which `e` are wrong. A
   stretch more counts for it when its errors are nearer to none than to the
   half that random bits have: a length damaged into a shorter one agrees as
   well, and says less. The marker of the frame behind it, right where this
   one would end, counts as so many bits that agree. Of two that are as good
   the later in the list is taken: the last placed frame's before the one that
   a damaged header says. */
static int64_t
score (const dp_frame_truth_t *t, const length_t *of, size_t e)
{
  return (int64_t)(of->n + (of->ends ? t->g.marker : 0u)) - 4 * (int64_t)e;
}

/* Behind the last placed frame, at a distance that says how many bits of the
   sequence lie between: whole frames of its length, or one of another. A
   sequence that runs on confirms the number, since it has gone just as far.
   One that starts afresh does not, so there it has to be frames of one
   length, this one too. */
static int
follows (dp_frame_truth_t *t, const dp_frame_truth_start_t *s,
         const length_t *of, size_t n_of)
{
  const uint64_t gone = s->at - t->at;
  size_t         many = 0, between = 0;
  if (gone % t->total == 0)
    many = (size_t)(gone / t->total) - 1u;
  else if (gone > t->total && (between = data_in (t, (size_t)gone - t->total)))
    many = 1;
  else
    return 0;
  const size_t skipped = between ? between : many * t->data_bits;

  uint64_t reg[2] = { 0, t->reg }; /* it runs on, or starts again */
  if (t->afresh != 1)
    reg[0]
        = sequence (t, t->kind, t->flip, t->reg, t->data_bits + skipped, NULL);
  int     best = -1, equal = 0, sure = 0;
  int64_t top = INT64_MIN;
  size_t  n   = 0;
  for (size_t i = 0; i < n_of; i++)
    {
      const int most = limit (t, of[i].n, 2u * n_of);
      if (most < 0 || !t->g.read (t->g.ctx, s, of[i].n, t->got))
        continue;
      size_t e[2] = { SIZE_MAX, SIZE_MAX };
      for (int k = 0; k < 2; k++)
        if (t->afresh != !k
            && !(k && many && (between || of[i].n != t->data_bits)))
          {
            e[k] = errors_from (t, t->kind, t->flip, reg[k], t->got, of[i].n,
                                t->want);
            if (!is_passed (s, i) && !is_its_own (t->got, t->want, of[i].n))
              e[k] = SIZE_MAX;
          }
      const int k = e[1] < e[0];
      if (e[k] > (size_t)most || score (t, &of[i], e[k]) < top)
        continue;
      top   = score (t, &of[i], e[k]);
      best  = k;
      equal = e[0] == e[1];
      n     = of[i].n;
      sure  = of[i].sure;
      if (is_passed (s, i) && e[k] == 0)
        break;
    }
  if (best >= 0 && !sure)
    return 0;
  if (best < 0)
    {
      /* Too short to tell: the distance alone, for frames of one length. */
      n = t->data_bits;
      if (between || t->afresh < 0 || limit (t, n, 2u * n_of) >= 0
          || !may_have (s, n) || !t->g.read (t->g.ctx, s, n, t->got))
        return 0;
      best = t->afresh;
      if (errors_from (t, t->kind, t->flip, reg[best], t->got, n, t->want)
          && s->verdict == 1)
        return 0;
    }
  (void)t->g.read (t->g.ctx, s, n, t->got);
  (void)sequence (t, t->kind, t->flip, reg[best], n, t->want);
  if (t->afresh < 0 && !equal)
    t->afresh = best;
  t->odd = t->extra;
  while (many--)
    missed (t, between ? between : t->data_bits);
  place (t, s, t->got, t->want, n);
  t->reg = reg[best];
  return 1;
}

/* Any state of the sequence, as one of `share` such searches. `length` bits
   without an error give it, and then all of the `n` have to agree. Of those
   that do, the one with the fewest errors: where a sequence has few ones, as
   behind a register with a single one in it, both forms may be within the
   limit. Two different ones with as few leave it open, and nothing is placed.
   Returns 1 with the form, the sign and the register at the first bit. */
static int
find_state (dp_frame_truth_t *t, const uint8_t *got, size_t n, size_t share,
            uint8_t *want, int *kind, int *flip, uint64_t *reg)
{
  const int most = limit_any_state (t, n, share);
  if (most < 0)
    return 0;
  size_t best = (size_t)most + 1u;
  int    open = 0;
  for (size_t w = 0, tried = 0;
       best && w + t->length <= n && tried < MOST_WINDOWS;
       w += t->length, tried++)
    for (int f = 0; f < 2; f++)
      {
        uint64_t r = 0;
        for (uint32_t i = 0; i < t->length; i++)
          r |= (uint64_t)((got[w + i] ^ (unsigned)f) & 1u) << i;
        if (!r)
          continue;
        for (int k = 0; k < 2; k++)
          {
            /* A look at the next bits spares most of the work. */
            size_t ahead      = n - w - t->length;
            ahead             = ahead < LOOK ? ahead : LOOK;
            const uint64_t on = sequence (t, k, f, r, t->length, NULL);
            if (errors_from (t, k, f, on, got + w + t->length, ahead, want)
                > LOOK_ERRORS)
              continue;
            const uint64_t first = before (t->pn[k], r, w);
            const size_t   e     = errors_from (t, k, f, first, got, n, want);
            if (e > best || e > (size_t)most || !is_its_own (got, want, n))
              continue;
            const int same = *kind == k && *flip == f && *reg == first;
            open           = e == best && (open || !same);
            best           = e;
            *kind          = k;
            *flip          = f;
            *reg           = first;
          }
      }
  if (best > (size_t)most || open)
    return 0;
  (void)sequence (t, *kind, *flip, *reg, n, want);
  return 1;
}

/* A state was found where nothing led to it. If it is the one right behind the
   last placed frame, nothing is missing: the gap is another than described. In
   a sequence that starts afresh in each frame every state is that one. There
   the distance is taken for the gap if no other frame would fit in between,
   but that nothing is missing cannot be told. */
static void
found_anew (dp_frame_truth_t *t, const dp_frame_truth_start_t *s, int kind,
            int flip, uint64_t reg)
{
  int next = 0, same = 0;
  if (t->placed && t->joined && kind == t->kind && flip == t->flip)
    {
      next = t->afresh != 1
             && reg == sequence (t, kind, flip, t->reg, t->data_bits, NULL);
      same = t->afresh != 0 && reg == t->reg
             && s->at < t->at + t->g.total (t->g.ctx, t->data_bits)
                            + own (t, t->data_bits);
    }
  if (next || same)
    learn (t, s->at);
  t->count.gaps += t->placed && !next;
  t->kind = kind;
  t->flip = flip;
}

/* Is the state the one right behind the last placed frame, or in a sequence
   that starts afresh the very same? A start a few bits off has another. */
static int
goes_on (dp_frame_truth_t *t, int kind, int flip, uint64_t reg)
{
  return t->placed && t->joined && kind == t->kind && flip == t->flip
         && ((t->afresh != 0 && reg == t->reg)
             || (t->afresh != 1
                 && reg
                        == sequence (t, kind, flip, t->reg, t->data_bits,
                                     NULL)));
}

/* The distance did not lead to this start. When its check failed too, a start
   a few bits off, or a length damaged into another, would agree with the
   sequence as well. So something else has to speak for it: a second start,
   right where a frame of this length ends, or a state that goes on from the
   last placed frame. */
static int
sequence_alone (dp_frame_truth_t *t, const dp_frame_truth_start_t *s,
                const length_t *of, size_t n_of)
{
  int      kind = -1, flip = 0;
  uint64_t reg  = 0;
  int64_t  top  = INT64_MIN;
  size_t   n    = 0;
  int      sure = 0;
  for (size_t i = 0; i < n_of; i++)
    {
      int      k = -1, f = 0;
      uint64_t g = 0;
      if (!t->g.read (t->g.ctx, s, of[i].n, t->got)
          || !find_state (t, t->got, of[i].n, n_of, t->want, &k, &f, &g))
        continue;
      const size_t  e  = differ (t->got, t->want, of[i].n);
      const int64_t is = score (t, &of[i], e);
      if (is < top)
        continue;
      top  = is;
      n    = of[i].n;
      kind = k;
      flip = f;
      reg  = g;
      sure = is_passed (s, i) || of[i].ends
             || (of[i].sure && goes_on (t, k, f, g));
      if (is_passed (s, i) && e == 0)
        break;
    }
  if (!n || !sure)
    return 0;
  (void)t->g.read (t->g.ctx, s, n, t->got);
  (void)sequence (t, kind, flip, reg, n, t->want);
  found_anew (t, s, kind, flip, reg);
  place (t, s, t->got, t->want, n);
  t->reg = reg;
  return 1;
}

static int
sequence_run (dp_frame_truth_t *t)
{
  int      kind = -1, flip = 0;
  uint64_t reg = 0;
  grow ((void **)&t->run_want, &t->cap_want, t->n_bits, 1u);
  if (t->n_run < 2u
      || !find_state (t, t->run_bits, t->n_bits, 1u, t->run_want, &kind, &flip,
                      &reg))
    return 0;
  found_anew (t, &t->run[0].s, kind, flip, reg);
  t->afresh  = 0; /* else they would not have agreed together */
  size_t off = 0;
  for (size_t i = 0; i < t->n_run; i++)
    {
      const size_t n = t->run[i].n;
      place (t, &t->run[i].s, t->run_bits + off, t->run_want + off, n);
      t->reg = reg;
      reg    = sequence (t, kind, flip, reg, n, NULL);
      off += n;
    }
  t->n_run = t->n_bits = 0;
  return 1;
}

/* ── a start ──────────────────────────────────────────────────────────── */

/* Add a start to those it follows right on, or begin anew with it. 0 when it
   has no data that could be read. */
static int
join (dp_frame_truth_t *t, const dp_frame_truth_start_t *s)
{
  const size_t n = s->data_bits;
  if (!n || !t->g.read (t->g.ctx, s, n, t->got))
    return 0;
  if (t->n_run)
    {
      const held_t  *last = &t->run[t->n_run - 1u];
      const uint64_t end  = last->s.at + total (t, last->n);
      /* Noise has starts too: one that is no frame does not end a run that
         may go on behind it. */
      if (s->at < end && s->verdict != 1)
        return 0;
      if (s->at != end)
        give_up (t, t->n_run);
    }
  grow ((void **)&t->run, &t->cap_run, t->n_run + 1u, sizeof *t->run);
  grow ((void **)&t->run_bits, &t->cap_bits, t->n_bits + n, 1u);
  t->run[t->n_run++] = (held_t){ .s = *s, .n = n };
  memcpy (t->run_bits + t->n_bits, t->got, n);
  t->n_bits += n;
  return 1;
}

/* The start alone, against everything that may have been sent. */
static int
alone (dp_frame_truth_t *t, const dp_frame_truth_start_t *s,
       const length_t *of, size_t n_of)
{
  return t->from == FROM_LIST ? listed_alone (t, s)
                              : sequence_alone (t, s, of, n_of);
}

void
dp_frame_truth_start (dp_frame_truth_t *t, const dp_frame_truth_start_t *s,
                      const uint64_t *later, size_t n)
{
  if (t->from == FROM_NOTHING)
    return;
  const int on = t->placed && t->joined;
  if (on && s->at < t->at + own (t, t->data_bits))
    return; /* inside the frame placed last */

  length_t     of[MOST_LENGTHS];
  const size_t n_of
      = t->from == FROM_PN ? lengths_of (t, s, later, n, of) : 0u;
  if (on
      && (t->from == FROM_LIST ? listed_by_distance (t, s)
                               : follows (t, s, of, n_of)))
    {
      give_up (t, t->n_run);
      return;
    }

  /* With those it follows on, before it alone: they were sent as well, and
     behind it they could not be placed any more. */
  const int held = join (t, s);
  /* The last of them has to be sure of its length, as above. */
  if (held && t->n_run > 1u
      && (t->from == FROM_LIST || s->verdict == 1 || of[0].ends)
      && (t->from == FROM_LIST ? listed_run (t) : sequence_run (t)))
    return;
  if (alone (t, s, of, n_of))
    {
      give_up (t, t->n_run - (size_t)held);
      t->n_run = t->n_bits = 0;
      return;
    }
  if (!held || (t->from == FROM_PN && s->verdict != 1 && !of[0].ends))
    return; /* no data to read, noise among the bits of a run, or not sure of
               its length before the next start */
  /* Enough to tell, and nothing fits: the oldest is in the way. */
  while (t->n_run > 1u)
    {
      const size_t n = t->n_bits - t->run[0].n;
      if ((t->from == FROM_LIST ? limit (t, n, t->n_wait - t->head + 1u)
                                : limit_any_state (t, n, 1u))
          < 0)
        break;
      give_up (t, 1u);
    }
}

void
dp_frame_truth_break (dp_frame_truth_t *t)
{
  give_up (t, t->n_run);
  t->joined = 0;
}

/* ── what came out ────────────────────────────────────────────────────── */

void
dp_frame_truth_clear_rows (dp_frame_truth_t *t)
{
  t->n_row = 0;
}

const dp_frame_truth_row_t *
dp_frame_truth_rows (const dp_frame_truth_t *t, size_t *n)
{
  *n = t->n_row;
  return t->row;
}

dp_frame_truth_counts_t
dp_frame_truth_counts (const dp_frame_truth_t *t)
{
  dp_frame_truth_counts_t c = t->count;
  c.waiting                 = t->n_wait - t->head;
  return c;
}

void
dp_frame_truth_bits (const dp_frame_truth_t *t, uint64_t *wrong,
                     uint64_t *bits)
{
  *wrong = t->wrong_bits;
  *bits  = t->bits;
}
