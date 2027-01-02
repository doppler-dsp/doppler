/*
 * frame_reader_core.c -- frames out of a stream of bits.
 *
 * The rules are docs/design/frames.md, "A continuous signal" and
 * "What is counted". Two things make the code short:
 *
 * - Everything that happens to a start happens at a bit fixed by where it is:
 *   its length is read `shortest` bits after it, its frame ends after the
 *   length it states, and it is settled `longest` bits after it. So push()
 *   finds the starts in what arrived and then takes the events in the order
 *   of their bits, and how the stream was cut into calls cannot matter.
 * - A start is settled when it leaves the store. By then every frame that
 *   began before it has ended, so whether it lies in a good one is known.
 */
#include "doppler/frame_reader/frame_reader_core.h"
#include "doppler/ccsds_tc/ccsds_tc.h"
#include "doppler/dp_hash64.h"
#include "doppler/dp_syncword.h"
#include "doppler/frame_reader/frame_reader_private.h"

#include <stdlib.h>
#include <string.h>

/* What became of a start. */
enum
{
  FR_OPEN = 0, /* its frame has not ended                              */
  FR_DEAD,     /* no frame: an impossible length or a wrong fixed field */
  FR_BAD,      /* ended, and its check failed                          */
  FR_CUT,      /* the stream ended inside it: covers, and is no count  */
  FR_GOOD,     /* given out, and its check passed: it owns its span    */
  FR_OTHER     /* ended, and neither: unchecked, or inside a good one   */
};

struct dp_frame_reader_start
{
  uint64_t at;  /* stream index of the marker's first bit */
  size_t   len; /* bits from there to the frame's end; 0 = not read yet */
  int      inverted;
  int      what;
};

/* A frame of this push. A good one's bits are its row's; a failed one's are
   in a slot of their own, and the newest DP__FRAME_READER_BAD have one. */
typedef struct
{
  uint64_t at;
  size_t   from; /* in `out`, or the count of failed ones before it */
  size_t   n_bits;
  int      check;
} told_t;

struct dp__frame_reader_told
{
  uint64_t last;   /* the number of the newest */
  uint64_t starts; /* how often that went back to 0 */
  told_t  *one;    /* output: the last push's */
  size_t   n, cap;
  uint8_t *bad;   /* the slots, made with the first failed frame */
  size_t   n_bad; /* failed ones in the last push */
};

/* ── what the description says, worked out once ───────────────────────── */

static int
stage_covers (const dp_wfm_frame_desc_t *d, unsigned s, unsigned field)
{
  return field >= d->stage[s].first_field
         && field - d->stage[s].first_field < d->stage[s].n_fields;
}

/* Are a field's bits on the air the described ones? A CRC leaves what it
   covers alone; any other stage may change it or correct it. */
static int
sent_as_is (const dp_wfm_frame_desc_t *d, unsigned field)
{
  for (unsigned s = 0; s < d->n_stages; s++)
    if (d->stage[s].kind != DP_WFM_STAGE_CRC16 && stage_covers (d, s, field))
      return 0;
  return 1;
}

/* One undo over zeros: does every kernel take a frame of this length? */
static int
decodes (const dp_wfm_frame_desc_t *d, const dp_wfm_frame_ops_t *ops,
         uint8_t *work, size_t bits)
{
  dp_wfm_frame_rx_t rx;
  memset (work, 0, bits);
  rx.n_stages = DP_WFM_FRAME_MAX_STAGES + 1u;
  (void)dp_wfm_frame_check (d, ops, work, &rx);
  return rx.n_stages <= DP_WFM_FRAME_MAX_STAGES; /* else left unwritten */
}

static void
free_all (dp_frame_reader_state_t *s)
{
  if (!s)
    return;
  dp_frame_meter_destroy (s->meter);
  free (s->given);
  free (s->marker);
  free (s->store);
  free (s->work);
  free (s->start);
  free (s->row);
  free (s->where);
  free (s->out);
  if (s->told)
    {
      free (s->told->one);
      free (s->told->bad);
      free (s->told);
    }
  free (s);
}

dp_frame_reader_state_t *
dp_frame_reader_create (const dp_wfm_frame_desc_t *frame, int max_errors,
                        size_t target_errors, double conf, const char **why)
{
  const char                *no = NULL;
  dp_wfm_frame_desc_layout_t l;
  size_t                     n = 0, off = 0, gap = 0;

  dp_frame_reader_state_t *s = dp_xcalloc (1, sizeof *s);
  s->told                    = dp_xcalloc (1, sizeof *s->told);
  if (!frame)
    {
      no = "a frame reader needs a frame description";
      goto refuse;
    }
  s->d = *frame;

  /* A convolutional code covers the marker too, so it is undone before a
     frame can be found: the bits pushed here come out of the Viterbi, and
     the frame read is the one without that last stage. */
  if (s->d.n_stages && s->d.stage[s->d.n_stages - 1u].emit_num)
    s->d.n_stages--;

  if (dp_wfm_frame_desc_marker (&s->d, NULL, 0, &n, &off, &gap, &no) != 0)
    goto refuse;
  s->marker = dp_xmalloc (n);
  if (dp_wfm_frame_desc_marker (&s->d, s->marker, n, &n, &off, &gap, &no) != 0)
    goto refuse;
  s->n_marker = n;
  s->lead     = off;

  s->max_errors
      = max_errors < 0
            ? dp_syncword_marker_errors (s->marker, n, DP_SYNCWORD_REF_BER)
            : max_errors;
  if (s->max_errors < 0)
    {
      no = "the marker is too short, or too much like itself a few bits "
           "away, to be told from random data: use a longer one, or give "
           "max_errors";
      goto refuse;
    }
  if ((size_t)s->max_errors >= (n + 1u) / 2u)
    {
      no = "max_errors has to be less than half the marker, or every "
           "stretch of bits is one";
      goto refuse;
    }

  /* The description's own bits, before its pointers are let go: what stands
     ahead of the marker, and what the fixed fields hold. */
  (void)dp_wfm_frame_desc_layout (&s->d, &l);
  s->count    = -1;
  s->data     = dp_wfm_frame_desc_data_field (&s->d, NULL);
  size_t held = 0;
  for (unsigned i = 0; i < s->d.n_fields; i++)
    {
      if (s->d.field[i].count_fields && l.field_bits[i])
        s->count = (int)i;
      if (l.field_off[i] < off || s->d.field[i].fixed)
        held += l.field_bits[i];
    }
  s->given = dp_xmalloc (held ? held : 1u);
  held     = 0;
  for (unsigned i = 0; i < s->d.n_fields; i++)
    if (l.field_off[i] < off || s->d.field[i].fixed)
      {
        if (dp_wfm_field_render (&s->d.field[i], s->given + held,
                                 l.field_bits[i])
            != l.field_bits[i])
          {
            no = "a field ahead of the marker, or a fixed one, does not "
                 "generate";
            goto refuse;
          }
        s->given_off[i] = held;
        held += l.field_bits[i];
      }
  s->n_given = held;
  for (unsigned i = 0; i < s->d.n_fields; i++)
    s->d.field[i].seq.bits = NULL; /* the caller's; layout needs none */

  if (s->count >= 0
      && (!sent_as_is (&s->d, (unsigned)s->count)
          || (s->data >= 0 && s->data < s->count)))
    {
      no = "the frame's length has to stand ahead of the data, and no stage "
           "but a CRC may cover it: the reader needs it before the frame has "
           "ended";
      goto refuse;
    }

  /* The two lengths everything is timed by, from the marker on. */
  s->shortest = dp_wfm_frame_desc_min_bits (&s->d);
  s->longest  = dp_wfm_frame_desc_max_bits (&s->d);
  if (s->shortest <= off || s->longest <= off)
    {
      no = "the longest frame its length field can say does not lay out: "
           "give the field fewer bits";
      goto refuse;
    }
  s->shortest -= off;
  s->longest -= off;

  s->work  = dp_mallocn (off + s->longest, sizeof *s->work);
  s->store = dp_mallocn (s->longest, sizeof (uint8_t[2]));
  if (!s->work || !s->store)
    {
      no = "out of memory for the longest frame its length field can say";
      goto refuse;
    }
  dp_ccsds_tc_frame_ops (&s->ops, 1);
  dp_wfm_frame_desc_t longest = s->d;
  if (s->count >= 0)
    (void)dp_wfm_frame_desc_resize (
        &longest, UINT64_MAX >> (64u - s->d.field[s->count].bits), NULL);
  if (!decodes (&s->d, &s->ops, s->work, l.frame_bits)
      || !decodes (&longest, &s->ops, s->work, off + s->longest))
    {
      no = "a stage of the description refuses the fields it covers";
      goto refuse;
    }

  s->meter = dp_frame_meter_create (target_errors, conf);
  if (!s->meter)
    {
      no = conf < 0.0 || conf >= 1.0 ? "conf has to lie in (0, 1)"
                                     : "out of memory";
      goto refuse;
    }
  return s;

refuse:
  if (why)
    *why = no;
  free_all (s);
  return NULL;
}

void
dp_frame_reader_destroy (dp_frame_reader_state_t *state)
{
  free_all (state);
}

void
dp_frame_reader_reset (dp_frame_reader_state_t *state)
{
  dp_frame_meter_reset (state->meter);
  state->at = state->good_end = state->bad_end = 0;
  state->held = state->n_start = 0;
  dp__frame_reader_drop_rows (state);
  state->told->last = 0;
  state->told->starts++;
}

/* ── one start, event by event ────────────────────────────────────────── */

/* The stored bits of a start; everything asked for is still there. */
static const uint8_t *
bits_at (const dp_frame_reader_state_t *s, uint64_t at)
{
  return s->store + (s->held - (size_t)(s->at - at));
}

/* Do the fixed fields in the first `have` bits from the marker hold what the
   description gives? `raw` asks only for those sent as they are, in the
   stream's own polarity; otherwise `b` is a decoded frame. The marker is not
   asked: how many errors it may have is max_errors. */
static int
fixed_hold (const dp_frame_reader_state_t *s, const dp_wfm_frame_desc_t *d,
            const uint8_t *b, size_t have, int inverted, int raw)
{
  dp_wfm_frame_desc_layout_t l;
  if (dp_wfm_frame_desc_layout (d, &l) != 0)
    return 0;
  for (unsigned i = 0; i < d->n_fields; i++)
    {
      if (!d->field[i].fixed || l.field_off[i] <= s->lead
          || l.field_off[i] - s->lead + l.field_bits[i] > have
          || (raw && !sent_as_is (d, i)))
        continue;
      const uint8_t *got  = b + (l.field_off[i] - s->lead);
      const uint8_t *want = s->given + s->given_off[i];
      for (size_t k = 0; k < l.field_bits[i]; k++)
        if (((got[k] ^ want[k]) & 1u) != (unsigned)inverted)
          return 0;
    }
  return 1;
}

/* The description with this start's length; 0 if no frame has it. */
static int
sized (const dp_frame_reader_state_t *s, const struct dp_frame_reader_start *p,
       dp_wfm_frame_desc_t *d, size_t *len)
{
  dp_wfm_frame_desc_layout_t l;
  *d = s->d;
  (void)dp_wfm_frame_desc_layout (d, &l);
  if (s->count >= 0)
    {
      const uint8_t *b
          = bits_at (s, p->at) + (l.field_off[s->count] - s->lead);
      uint64_t v = 0;
      for (size_t k = 0; k < l.field_bits[s->count]; k++)
        v = v << 1 | ((b[k] ^ (unsigned)p->inverted) & 1u);
      if (dp_wfm_frame_desc_resize (d, v, NULL) != 0
          || dp_wfm_frame_desc_layout (d, &l) != 0)
        return 0;
    }
  *len = l.frame_bits - s->lead;
  return 1;
}

/* The shortest legal frame is in: its length is read, or it is no frame. */
static void
read_length (dp_frame_reader_state_t *s, struct dp_frame_reader_start *p)
{
  dp_wfm_frame_desc_t d;
  if (!sized (s, p, &d, &p->len)
      || !fixed_hold (s, &d, bits_at (s, p->at), s->shortest, p->inverted, 1))
    p->what = FR_DEAD;
}

/* Does a start lie in a good frame that was given out? */
static int
inside_good (const dp_frame_reader_state_t *s, uint64_t at)
{
  if (at < s->good_end)
    return 1;
  for (size_t i = 0; i < s->n_start && s->start[i].at < at; i++)
    if (s->start[i].what == FR_GOOD && at < s->start[i].at + s->start[i].len)
      return 1;
  return 0;
}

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

/* One more frame for dp__frame_reader_told(). */
static void
tell (dp_frame_reader_state_t *s, uint64_t at, size_t from, size_t n_bits,
      int check)
{
  struct dp__frame_reader_told *t = s->told;
  grow ((void **)&t->one, &t->cap, t->n + 1u, sizeof *t->one);
  t->one[t->n++] = (told_t){ at, from, n_bits, check };
  t->last++;
}

/* The frame's last bit is in: decode it, and give it out unless its check
   failed. `quiet` works the outcome out again after a restore: the frame was
   given out, and counted, before the state was saved. */
static void
end_frame (dp_frame_reader_state_t *s, struct dp_frame_reader_start *p,
           int quiet)
{
  dp_wfm_frame_desc_t        d;
  dp_wfm_frame_desc_layout_t l;
  dp_wfm_frame_rx_t          rx;
  size_t                     len = 0;
  (void)sized (s, p, &d, &len);
  (void)dp_wfm_frame_desc_layout (&d, &l);

  /* Fixed fields behind the shortest frame's end are in only now. A wrong
     one says this is no frame, whatever its check says. */
  if (!fixed_hold (s, &d, bits_at (s, p->at), len, p->inverted, 1))
    {
      p->what = FR_DEAD;
      return;
    }

  /* The whole frame in the description's own layout. What stands ahead of
     the marker was not looked at, so it is the description's. */
  memcpy (s->work, s->given, s->lead);
  const uint8_t *b = bits_at (s, p->at);
  for (size_t k = 0; k < len; k++)
    s->work[s->lead + k] = (uint8_t)((b[k] ^ (unsigned)p->inverted) & 1u);

  memset (&rx, 0, sizeof rx);
  const int verdict = dp_wfm_frame_check (&d, &s->ops, s->work, &rx);
  if (verdict == 0)
    {
      p->what = FR_BAD;
      return;
    }
  if (!fixed_hold (s, &d, s->work + s->lead, len, 0, 0))
    {
      p->what = FR_DEAD;
      return;
    }
  if (inside_good (s, p->at))
    {
      p->what = FR_OTHER;
      return;
    }
  p->what = verdict == 1 ? FR_GOOD : FR_OTHER;
  if (quiet)
    return;

  /* With no check there is nothing to count: the meter would take it for
     delivered, and its rate would be that of a clean link. */
  if (verdict == 1)
    dp_frame_meter_add (s->meter, 1, 1);
  grow ((void **)&s->row, &s->cap_row, s->n_row + 1u, sizeof *s->row);
  grow ((void **)&s->out, &s->cap_out, s->n_out + l.frame_bits, 1u);
  grow ((void **)&s->where, &s->cap_where, 2u * (s->n_row + 1u),
        sizeof *s->where);
  s->where[2u * s->n_row] = s->n_out;
  s->where[2u * s->n_row + 1u]
      = s->n_out + (s->data >= 0 ? l.field_off[s->data] : 0u);
  dp_frame_reader_row_t *r = &s->row[s->n_row++];
  memset (r, 0, sizeof *r);
  r->at                           = p->at;
  r->inverted                     = (uint8_t)p->inverted;
  r->passed                       = (uint8_t)(verdict == 1);
  const dp_wfm_frame_stage_rx_t t = dp_wfm_frame_rx_total (&rx);
  r->checked                      = rx.checked;
  r->units                        = t.units;
  r->ok                           = t.ok;
  r->corrected                    = t.corrected;
  r->symbols                      = t.symbols;
  r->n_bits                       = l.frame_bits;
  r->data_bits                    = s->data >= 0 ? l.field_bits[s->data] : 0u;
  memcpy (s->out + s->n_out, s->work, l.frame_bits);
  tell (s, p->at, s->n_out, l.frame_bits, verdict);
  s->n_out += l.frame_bits;
}

/* A frame that counts as bad, with what came of it. Its bits are all still
   stored: it is settled when the longest frame from its start on is in. */
static void
tell_bad (dp_frame_reader_state_t *s, const struct dp_frame_reader_start *p)
{
  struct dp__frame_reader_told *t    = s->told;
  const size_t                  slot = s->lead + s->longest;
  if (!t->bad)
    t->bad = (uint8_t *)dp_xmallocn (DP__FRAME_READER_BAD, slot);
  const size_t   came = (size_t)(s->at - p->at);
  const size_t   have = p->len < came ? p->len : came;
  const uint8_t *b    = bits_at (s, p->at);
  uint8_t       *to   = t->bad + t->n_bad % DP__FRAME_READER_BAD * slot;
  memcpy (to, s->given, s->lead);
  for (size_t k = 0; k < have; k++)
    to[s->lead + k] = (uint8_t)((b[k] ^ (unsigned)p->inverted) & 1u);
  if (have == p->len)
    {
      /* Its stages are undone as far as they go. Of a part none is. */
      dp_wfm_frame_desc_t d;
      dp_wfm_frame_rx_t   rx;
      size_t              len = 0;
      memset (&rx, 0, sizeof rx);
      if (sized (s, p, &d, &len))
        (void)dp_wfm_frame_check (&d, &s->ops, to, &rx);
    }
  tell (s, p->at, t->n_bad++, s->lead + have, 0);
}

/* The oldest start leaves: nothing that could still turn out good covers it,
   so now a bad frame counts, or lies in one that did or that was cut. */
static void
settle_first (dp_frame_reader_state_t *s)
{
  const struct dp_frame_reader_start p   = s->start[0];
  const uint64_t                     end = p.at + p.len;
  if (p.what == FR_GOOD && end > s->good_end)
    s->good_end = end;
  if ((p.what == FR_BAD || p.what == FR_CUT) && p.at >= s->good_end
      && p.at >= s->bad_end)
    {
      s->bad_end = end;
      if (p.what == FR_BAD)
        {
          dp_frame_meter_add (s->meter, 1, 0);
          tell_bad (s, &p);
        }
    }
  s->n_start--;
  memmove (s->start, s->start + 1, s->n_start * sizeof *s->start);
}

/* ── the stream ───────────────────────────────────────────────────────── */

/* Add every start whose marker ends in the last `fresh` stored bits. */
static void
find_starts (dp_frame_reader_state_t *s, size_t fresh)
{
  size_t            from = s->held > fresh + s->n_marker - 1u
                               ? s->held - fresh - (s->n_marker - 1u)
                               : 0u;
  dp_syncword_hit_t h;
  while (dp_syncword_search (s->store + from, s->held - from, s->marker,
                             s->n_marker, (unsigned)s->max_errors, &h))
    {
      from += h.offset;
      grow ((void **)&s->start, &s->cap_start, s->n_start + 1u,
            sizeof *s->start);
      struct dp_frame_reader_start *p = &s->start[s->n_start++];
      p->at                           = s->at - (s->held - from);
      p->len                          = 0;
      p->inverted                     = h.inverted;
      p->what                         = FR_OPEN;
      from++;
    }
}

/* Take every event up to the bits that are in, in stream order. At one bit
   the lengths are read first, then frames end, then starts are settled; among
   equals the earlier start goes first. */
static void
take_events (dp_frame_reader_state_t *s, uint64_t upto, int quiet)
{
  for (;;)
    {
      uint64_t when = UINT64_MAX;
      int      kind = 3;
      size_t   who  = 0;
      for (size_t i = 0; i < s->n_start; i++)
        {
          const struct dp_frame_reader_start *p = &s->start[i];
          uint64_t                            t = p->at + s->longest;
          int                                 k = 2;
          if (p->what == FR_OPEN)
            {
              k = p->len ? 1 : 0;
              t = p->at + (p->len ? p->len : s->shortest);
            }
          if (t < when || (t == when && k < kind))
            {
              when = t;
              kind = k;
              who  = i;
            }
        }
      if (when > upto || kind == 3)
        return;
      if (kind == 0)
        read_length (s, &s->start[who]);
      else if (kind == 1)
        end_frame (s, &s->start[who], quiet);
      else
        settle_first (s);
    }
}

void
dp__frame_reader_drop_rows (dp_frame_reader_state_t *state)
{
  state->n_row = state->n_out = 0;
  state->told->n = state->told->n_bad = 0;
}

uint64_t
dp__frame_reader_told_last (const dp_frame_reader_state_t *state)
{
  return state->told->last;
}

uint64_t
dp__frame_reader_told_starts (const dp_frame_reader_state_t *state)
{
  return state->told->starts;
}

int
dp__frame_reader_told (const dp_frame_reader_state_t *state, size_t i,
                       dp__frame_told_t *out)
{
  const struct dp__frame_reader_told *t = state->told;
  if (i >= t->n)
    return 0;
  const told_t  *one  = &t->one[i];
  const uint8_t *bits = NULL;
  if (one->check)
    bits = state->out + one->from;
  else if (t->n_bad - one->from <= DP__FRAME_READER_BAD)
    bits = t->bad
           + one->from % DP__FRAME_READER_BAD * (state->lead + state->longest);
  *out = (dp__frame_told_t){ t->last - (t->n - 1u - i),
                             one->at,
                             bits,
                             one->n_bits,
                             state->lead,
                             one->check };
  return 1;
}

size_t
dp_frame_reader_push (dp_frame_reader_state_t *state, const uint8_t *bits,
                      size_t n)
{
  dp__frame_reader_drop_rows (state);
  return dp__frame_reader_push_on (state, bits, n);
}

size_t
dp__frame_reader_push_on (dp_frame_reader_state_t *state, const uint8_t *bits,
                          size_t n)
{
  const size_t before = state->n_row;
  while (n)
    {
      /* The last `longest - 1` bits are all that a start still open can
         need; the store is twice the longest frame, so it slides rarely. */
      if (state->held == 2u * state->longest)
        {
          const size_t keep = state->longest - 1u;
          memmove (state->store, state->store + state->held - keep, keep);
          state->held = keep;
        }
      const size_t room = 2u * state->longest - state->held;
      const size_t take = n < room ? n : room;
      for (size_t k = 0; k < take; k++)
        state->store[state->held + k] = bits[k] & 1u;
      state->held += take;
      state->at += take;
      bits += take;
      n -= take;
      find_starts (state, take);
      take_events (state, state->at, 0);
    }
  return state->n_row - before;
}

/* Settle every start. One whose frame has not ended is bad with `lost`, and
   in no count without. It covers what starts in it either way: a marker in its
   data is no frame that failed. */
static void
close_stream (dp_frame_reader_state_t *state, int lost)
{
  for (size_t i = 0; i < state->n_start; i++)
    {
      struct dp_frame_reader_start *p = &state->start[i];
      if (p->what != FR_OPEN)
        continue;
      /* Under way: its length is known and its last bits never come. */
      const size_t        have = (size_t)(state->at - p->at);
      dp_wfm_frame_desc_t d;
      const int known = (p->len || state->count < 0)
                        && sized (state, p, &d, &p->len)
                        && fixed_hold (state, &d, bits_at (state, p->at), have,
                                       p->inverted, 1);
      p->what         = !known ? FR_DEAD : lost ? FR_BAD : FR_CUT;
    }
  while (state->n_start)
    settle_first (state);
  /* What comes next does not follow on: no marker is half in the old stream,
     and a frame lost there covers nothing here. */
  state->held    = 0;
  state->bad_end = state->at;
}

void
dp_frame_reader_end (dp_frame_reader_state_t *state)
{
  close_stream (state, 0);
}

void
dp__frame_reader_lost (dp_frame_reader_state_t *state)
{
  close_stream (state, 1);
}

/* ── what push() gave out ─────────────────────────────────────────────── */

size_t
dp_frame_reader_frames_max_out (const dp_frame_reader_state_t *state)
{
  return state->n_row;
}

size_t
dp_frame_reader_frames (const dp_frame_reader_state_t *state, size_t n,
                        dp_frame_reader_row_t *out, size_t max_out)
{
  (void)n; /* see the header: all of the last push's, not a request */
  const size_t rows = state->n_row < max_out ? state->n_row : max_out;
  if (out && rows)
    memcpy (out, state->row, rows * sizeof *out);
  return rows;
}

static size_t
give_bits (const dp_frame_reader_state_t *s, size_t i, int data, uint8_t *out,
           size_t max_out, const char **why)
{
  const char  *no;
  const size_t n = i >= s->n_row ? 0u
                                 : (size_t)(data ? s->row[i].data_bits
                                                 : s->row[i].n_bits);
  if (i >= s->n_row)
    no = "the last push() gave out no frame with that index";
  else if (n == 0)
    no = "the frame description has no data field";
  else if (!out || n > max_out)
    no = "the output is shorter than the frame";
  else
    {
      memcpy (out, s->out + s->where[2u * i + (data ? 1u : 0u)], n);
      return n;
    }
  if (why)
    *why = no;
  return 0;
}

/* The longest of the last push's frames, whole or its data alone. */
static size_t
most_bits (const dp_frame_reader_state_t *s, int data)
{
  size_t most = 0;
  for (size_t i = 0; i < s->n_row; i++)
    {
      const size_t n = (size_t)(data ? s->row[i].data_bits : s->row[i].n_bits);
      most           = n > most ? n : most;
    }
  return most;
}

size_t
dp_frame_reader_frame_bits_max_out (const dp_frame_reader_state_t *state)
{
  return most_bits (state, 0);
}

size_t
dp_frame_reader_frame_bits (const dp_frame_reader_state_t *state, size_t i,
                            uint8_t *out, size_t max_out, const char **why)
{
  return give_bits (state, i, 0, out, max_out, why);
}

size_t
dp_frame_reader_frame_data_max_out (const dp_frame_reader_state_t *state)
{
  return most_bits (state, 1);
}

size_t
dp_frame_reader_frame_data (const dp_frame_reader_state_t *state, size_t i,
                            uint8_t *out, size_t max_out, const char **why)
{
  return give_bits (state, i, 1, out, max_out, why);
}

/* ── the counts, which are the meter's ────────────────────────────────── */

dp_rate_interval_t
dp_frame_reader_fer (const dp_frame_reader_state_t *state)
{
  return dp_frame_meter_fer (state->meter);
}

size_t
dp_frame_reader_get_good_frames (const dp_frame_reader_state_t *state)
{
  return dp_frame_meter_get_crc_passed (state->meter);
}

size_t
dp_frame_reader_get_bad_frames (const dp_frame_reader_state_t *state)
{
  return dp_frame_meter_get_errors (state->meter);
}

int
dp_frame_reader_get_enough (const dp_frame_reader_state_t *state)
{
  return dp_frame_meter_get_enough (state->meter);
}

int
dp_frame_reader_get_max_errors (const dp_frame_reader_state_t *state)
{
  return state->max_errors;
}

/* ── state ────────────────────────────────────────────────────────────── */

/* A blob read with another description would find other frames. */
static uint64_t
description_id (const dp_frame_reader_state_t *s)
{
  uint64_t h = dp_hash64 (DP_HASH64_INIT, s->marker, s->n_marker);
  h          = dp_hash64 (h, s->given, s->n_given);
  for (unsigned i = 0; i < s->d.n_fields; i++)
    {
      const dp_wfm_field_t *f   = &s->d.field[i];
      const uint64_t        v[] = { (uint64_t)f->seq.kind,
                                    f->seq.len,
                                    f->reps,
                                    f->bits,
                                    f->derived_by,
                                    f->count_first,
                                    f->count_fields,
                                    f->count_unit,
                                    (uint64_t)(int64_t)f->count_offset,
                                    f->fixed };
      h                         = dp_hash64 (h, v, sizeof v);
    }
  for (unsigned k = 0; k < s->d.n_stages; k++)
    {
      const dp_wfm_stage_t *g = &s->d.stage[k];
      const uint64_t        v[]
          = { g->kind, g->first_field, g->n_fields, g->depth, g->unit_bits };
      h = dp_hash64 (h, v, sizeof v);
    }
  const uint64_t v[]
      = { s->lead, s->shortest, s->longest, (uint64_t)s->max_errors };
  return dp_hash64 (h, v, sizeof v);
}

size_t
dp_frame_reader_state_bytes (const dp_frame_reader_state_t *state)
{
  return sizeof (dp_state_hdr_t) + 5u * sizeof (uint64_t)
         + (state->longest - 1u) + dp_frame_meter_state_bytes (state->meter);
}

void
dp_frame_reader_get_state (const dp_frame_reader_state_t *state, void *blob)
{
  dp_writer_t  w = dp_writer_init (blob, dp_frame_reader_state_bytes (state));
  const size_t most = state->longest - 1u;
  const size_t keep = state->held < most ? state->held : most;
  dp_w_hdr (&w, DP_FRAME_READER_STATE_MAGIC, DP_FRAME_READER_STATE_VERSION,
            dp_frame_reader_state_bytes (state));
  dp_w_u64 (&w, description_id (state));
  dp_w_u64 (&w, state->at);
  dp_w_u64 (&w, state->good_end);
  dp_w_u64 (&w, state->bad_end);
  dp_w_u64 (&w, keep);
  /* ahead of the stored bits, whose number would leave it unaligned */
  dp_frame_meter_get_state (
      state->meter,
      dp_w_reserve (&w, dp_frame_meter_state_bytes (state->meter)));
  if (keep)
    dp_w_bytes (&w, state->store + state->held - keep, keep);
  dp_w_zeros (&w, most - keep);
}

int
dp_frame_reader_set_state (dp_frame_reader_state_t *state, const void *blob)
{
  const size_t total = dp_frame_reader_state_bytes (state);
  if (dp_state_validate (blob, total, DP_FRAME_READER_STATE_MAGIC,
                         DP_FRAME_READER_STATE_VERSION)
      != DP_OK)
    return DP_ERR_INVALID;
  dp_reader_t r       = dp_reader_init (blob, total);
  r.off               = sizeof (dp_state_hdr_t);
  const size_t   most = state->longest - 1u;
  const uint64_t id   = dp_r_u64 (&r);
  const uint64_t at   = dp_r_u64 (&r);
  const uint64_t good = dp_r_u64 (&r);
  const uint64_t bad  = dp_r_u64 (&r);
  const uint64_t keep = dp_r_u64 (&r);
  if (id != description_id (state) || keep > most || keep > at || good > at
      || bad > at)
    return DP_ERR_INVALID;
  const void *meter
      = dp_r_reserve (&r, dp_frame_meter_state_bytes (state->meter));
  const uint8_t *bits = dp_r_reserve (&r, most);
  for (size_t k = 0; k < most; k++)
    if (bits[k] > 1u)
      return DP_ERR_INVALID;
  if (dp_frame_meter_set_state (state->meter, meter) != DP_OK)
    return DP_ERR_INVALID; /* it checks before it writes: nothing changed */

  memcpy (state->store, bits, (size_t)keep);
  state->held     = (size_t)keep;
  state->at       = at;
  state->good_end = good;
  state->bad_end  = bad;
  state->n_start  = 0;
  dp__frame_reader_drop_rows (state);
  state->told->last = 0;
  state->told->starts++;
  /* The starts and what became of them are in the bits. */
  find_starts (state, state->held);
  take_events (state, state->at, 1);
  return DP_OK;
}
