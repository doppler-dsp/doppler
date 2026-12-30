/*
 * frame_reader_core.c -- frames out of a stream of bits.
 *
 * The rules are docs/design/async-receiver-frame.md, "Reading frames from the
 * stream". Two things make the code short:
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

#include <stdlib.h>
#include <string.h>

/* What became of a start. */
enum
{
  FR_OPEN = 0, /* its frame has not ended                              */
  FR_DEAD,     /* no frame: an impossible length or a wrong fixed field */
  FR_BAD,      /* ended, and its check failed                          */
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

/* Bits that a start not settled yet can need: its longest frame, short of the
   last bit, and what stands ahead of its marker. */
static size_t
keep_bits (const dp_frame_reader_state_t *s)
{
  return s->longest - 1u + s->lead;
}

static size_t
store_bits (const dp_frame_reader_state_t *s)
{
  return 2u * s->longest + s->lead;
}

static void
free_all (dp_frame_reader_state_t *s)
{
  if (!s)
    return;
  dp_frame_meter_destroy (s->meter);
  dp_frame_truth_destroy (s->truth);
  free (s->given);
  free (s->marker);
  free (s->store);
  free (s->work);
  free (s->start);
  free (s->row);
  free (s->where);
  free (s->out);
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
  for (size_t k = 0; k < DP_FRAME_READER_BER_PIECE; k++)
    s->piece_errors[k] = dp_syncword_max_errors (DP_FRAME_READER_BER_PIECE + k,
                                                 1u, DP_FRAME_READER_BER_PFA);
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
  s->store = dp_mallocn (store_bits (s), 1u);
  if (!s->work || !s->store)
    {
      no = "no memory for the longest frame its length field can say";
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
      no = "conf has to lie in (0, 1)";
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
  dp_frame_truth_destroy (state->truth);
  state->truth = NULL;
  state->at = state->good_end = state->bad_end = state->since = 0;
  state->held = state->n_start = 0;
  state->n_row = state->n_out = 0;
  state->ber_errors = state->ber_bits = 0;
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

/* Compare the bits ahead of a frame that counts, from its marker back. They
   are all known: dp_wfm_frame_desc_marker() takes no marker with a field that
   varies, or that a stage covers, ahead of it.
   Every good frame that ended before it is known by now, and nothing is asked
   of a later one, so how the stream was cut into calls cannot matter. */
static void
count_known (dp_frame_reader_state_t *s, const struct dp_frame_reader_start *p)
{
  /* The furthest end of a good frame at or before the marker. */
  uint64_t end = s->good_end <= p->at ? s->good_end : 0u;
  for (size_t i = 0; i < s->n_start && s->start[i].at < p->at; i++)
    {
      const uint64_t e = s->start[i].at + s->start[i].len;
      if (s->start[i].what == FR_GOOD && e <= p->at && e > end)
        end = e;
    }

  /* The run cannot reach back into that frame or over a break. Where the
     frame ends inside it or right ahead of it, that is where it begins;
     otherwise it may begin anywhere. */
  uint64_t from  = p->at > s->lead ? p->at - s->lead : 0u;
  from           = from > s->since ? from : s->since;
  const int sure = end >= from && end > s->since;
  from           = sure ? end : from;

  size_t left = (size_t)(p->at - from), last = 0, last_wrong = 0;
  size_t bits = 0, wrong = 0;
  while (left >= DP_FRAME_READER_BER_PIECE)
    {
      /* What is too short for a piece of its own joins the outermost. */
      const size_t   n     = left < 2u * DP_FRAME_READER_BER_PIECE
                                 ? left
                                 : DP_FRAME_READER_BER_PIECE;
      const size_t   ahead = (size_t)(p->at - from) - left;
      const uint8_t *got   = bits_at (s, p->at - ahead - n);
      const uint8_t *want  = s->given + s->lead - ahead - n;
      size_t         e     = 0;
      for (size_t k = 0; k < n; k++)
        e += (size_t)((got[k] ^ want[k] ^ (unsigned)p->inverted) & 1u);
      if (e > s->piece_errors[n - DP_FRAME_READER_BER_PIECE])
        break;
      bits += n;
      wrong += e;
      last       = n;
      last_wrong = e;
      left -= n;
    }
  if (left || !sure)
    {
      bits -= last; /* the run may begin inside it */
      wrong -= last_wrong;
    }
  s->ber_bits += bits;
  s->ber_errors += wrong;
}

/* The whole frame of a start, `len` bits from its marker, in the
   description's own layout in `work`, and its stages undone. What stands
   ahead of the marker was not looked at, so it is the description's. */
static int
undo (dp_frame_reader_state_t *s, const dp_wfm_frame_desc_t *d, uint64_t at,
      size_t len, int inverted, dp_wfm_frame_rx_t *rx)
{
  memcpy (s->work, s->given, s->lead);
  const uint8_t *b = bits_at (s, at);
  for (size_t k = 0; k < len; k++)
    s->work[s->lead + k] = (uint8_t)((b[k] ^ (unsigned)inverted) & 1u);
  memset (rx, 0, sizeof *rx);
  return dp_wfm_frame_check (d, &s->ops, s->work, rx);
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

  const int verdict = undo (s, &d, p->at, len, p->inverted, &rx);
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
  count_known (s, p);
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
  s->n_out += l.frame_bits;
}

/* ── what was sent ────────────────────────────────────────────────────── */

/* The description's data field made `bits` long, whatever a length field
   says; 0 if that does not lay out. */
static int
with_data (const dp_frame_reader_state_t *s, size_t bits,
           dp_wfm_frame_desc_t *d, dp_wfm_frame_desc_layout_t *l)
{
  *d                   = s->d;
  dp_wfm_field_t *f    = &d->field[s->data];
  const size_t    reps = f->reps ? f->reps : 1u;
  if (bits % reps)
    return 0;
  f->seq.len = bits / reps;
  return dp_wfm_frame_desc_layout (d, l) == 0 && l->field_bits[s->data] == bits
         && l->frame_bits <= s->lead + s->longest;
}

/* The frame with `want` data bits, or of `want` bits in all: both grow with
   the length field, so it is searched by halves. A value no frame has is
   stepped over. Returns the other of the two; 0 if there is no such frame. */
static size_t
frame_with (const dp_frame_reader_state_t *s, size_t want, int by_total)
{
  dp_wfm_frame_desc_t        d = s->d;
  dp_wfm_frame_desc_layout_t l;
  if (s->count < 0)
    {
      (void)dp_wfm_frame_desc_layout (&d, &l);
      const size_t is[2] = { l.field_bits[s->data], l.frame_bits };
      return is[by_total] == want ? is[!by_total] : 0u;
    }
  uint64_t lo = 0, hi = UINT64_MAX >> (64u - s->d.field[s->count].bits);
  while (lo <= hi)
    {
      const uint64_t mid = lo + (hi - lo) / 2u;
      uint64_t       v   = mid;
      while (v <= hi
             && (dp_wfm_frame_desc_resize (&d, v, NULL) != 0
                 || dp_wfm_frame_desc_layout (&d, &l) != 0))
        v++;
      const size_t is[2] = { v <= hi ? l.field_bits[s->data] : 0u,
                             v <= hi ? l.frame_bits : 0u };
      if (v <= hi && is[by_total] == want)
        return is[!by_total];
      if (v <= hi && is[by_total] < want)
        lo = v + 1u;
      else if (mid == 0)
        return 0;
      else
        hi = mid - 1u;
    }
  return 0;
}

static size_t
truth_total (void *ctx, size_t data_bits)
{
  return frame_with (ctx, data_bits, 0);
}

static size_t
truth_data_in (void *ctx, size_t total)
{
  return frame_with (ctx, total, 1);
}

/* A start's data, its frame decoded at a length of the caller's. */
static int
truth_read (void *ctx, const dp_frame_truth_start_t *p, size_t data_bits,
            uint8_t *out)
{
  dp_frame_reader_state_t   *s = ctx;
  dp_wfm_frame_desc_t        d;
  dp_wfm_frame_desc_layout_t l;
  dp_wfm_frame_rx_t          rx;
  if (!with_data (s, data_bits, &d, &l)
      || p->at + (l.frame_bits - s->lead) > s->at)
    return 0;
  undo (s, &d, p->at, l.frame_bits - s->lead, p->inverted, &rx);
  memcpy (out, s->work + l.field_off[s->data], data_bits);
  return 1;
}

/* Make the part that compares, with the first thing there is to compare. */
static const char *
need_truth (dp_frame_reader_state_t *s)
{
  if (s->truth)
    return NULL;
  if (s->data < 0)
    return "the description has no data field, so there is nothing to "
           "compare";
  dp_wfm_frame_desc_t        d = s->d;
  dp_wfm_frame_desc_layout_t l;
  if (s->count >= 0)
    (void)dp_wfm_frame_desc_resize (
        &d, UINT64_MAX >> (64u - s->d.field[s->count].bits), NULL);
  (void)dp_wfm_frame_desc_layout (&d, &l);
  const dp_frame_truth_geometry_t g = { .ctx     = s,
                                        .total   = truth_total,
                                        .data_in = truth_data_in,
                                        .read    = truth_read,
                                        .ahead   = s->lead,
                                        .marker  = s->n_marker,
                                        .longest = l.field_bits[s->data] };
  s->truth                          = dp_frame_truth_create (&g);
  s->known_missing                  = 0;
  return NULL;
}

int
dp_frame_reader_add_truth (dp_frame_reader_state_t *state, const uint8_t *data,
                           size_t n, const char **why)
{
  const char *no = need_truth (state);
  if (!no)
    no = dp_frame_truth_add (state->truth, data, n);
  if (no && why)
    *why = no;
  return no ? DP_ERR_INVALID : DP_OK;
}

int
dp_frame_reader_set_truth_pn (dp_frame_reader_state_t *state, uint32_t length,
                              uint64_t poly, const char **why)
{
  const char *no = need_truth (state);
  if (!no)
    no = dp_frame_truth_set_pn (state->truth, length, poly);
  if (no && why)
    *why = no;
  return no ? DP_ERR_INVALID : DP_OK;
}

/* Are the known bits there, in the piece right ahead of a start's marker?
   Random bits pass for them once in a million. 1 or 0, or -1 where the
   description has not as many, or the stream not yet. */
static int
known_ahead (const dp_frame_reader_state_t      *s,
             const struct dp_frame_reader_start *p)
{
  const size_t n = DP_FRAME_READER_BER_PIECE;
  if (s->lead < n || p->at < s->since + n)
    return -1;
  const uint8_t *got = bits_at (s, p->at - n), *want = s->given + s->lead - n;
  int            e = 0;
  for (size_t k = 0; k < n; k++)
    e += (int)((got[k] ^ want[k] ^ (unsigned)p->inverted) & 1u);
  return e <= s->piece_errors[0];
}

/* May a start be compared with what was sent? A good frame may. Any other can
   be a false start inside a frame, and then what was sent stands behind it
   too, so it takes the known bits ahead of it. In a stream seen to come
   without them, or a description that has none, there is nothing to tell it
   by. */
static int
is_frame (const dp_frame_reader_state_t      *s,
          const struct dp_frame_reader_start *p)
{
  return p->what == FR_GOOD || known_ahead (s, p) == 1 || s->known_missing
         || s->lead < DP_FRAME_READER_BER_PIECE;
}

/* A start is settled: every frame that began before it is known, and the bits
   of the longest frame it can be are in. */
static void
compare (dp_frame_reader_state_t *s, const struct dp_frame_reader_start *p)
{
  /* That a stream comes without the known bits takes a good frame to show. Any
     start with them ahead shows that it has them. */
  const int there = known_ahead (s, p);
  if (there == 1 || (there == 0 && p->what == FR_GOOD))
    s->known_missing = !there;
  if ((p->what != FR_GOOD && inside_good (s, p->at)) || !is_frame (s, p))
    return;
  uint64_t     later[16];
  const size_t most = sizeof later / sizeof *later;
  size_t       n    = 0;
  for (size_t i = 1; i < s->n_start && n < most; i++)
    if (is_frame (s, &s->start[i]))
      later[n++] = s->start[i].at;

  dp_wfm_frame_desc_t        d;
  dp_wfm_frame_desc_layout_t l;
  size_t                     len;
  dp_frame_truth_start_t     t = { .at = p->at, .inverted = p->inverted };
  if (sized (s, p, &d, &len) && dp_wfm_frame_desc_layout (&d, &l) == 0)
    t.data_bits = l.field_bits[s->data];
  t.verdict = p->what == FR_GOOD ? 1 : p->what == FR_OTHER ? -1 : 0;
  dp_frame_truth_start (s->truth, &t, later, n);
}

/* The oldest start leaves: nothing that could still turn out good covers it,
   so now a bad frame counts, or lies in one that did. */
static void
settle_first (dp_frame_reader_state_t *s)
{
  const struct dp_frame_reader_start p   = s->start[0];
  const uint64_t                     end = p.at + p.len;
  if (s->truth)
    compare (s, &p);
  if (p.what == FR_GOOD && end > s->good_end)
    s->good_end = end;
  if (p.what == FR_BAD && p.at >= s->good_end && p.at >= s->bad_end)
    {
      s->bad_end = end;
      dp_frame_meter_add (s->meter, 1, 0);
      count_known (s, &p);
    }
  s->n_start--;
  memmove (s->start, s->start + 1, s->n_start * sizeof *s->start);
}

/* ── the stream ───────────────────────────────────────────────────────── */

/* Add every start from the stored bit `from` on. */
static void
find_starts (dp_frame_reader_state_t *s, size_t from)
{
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

size_t
dp_frame_reader_push (dp_frame_reader_state_t *state, const uint8_t *bits,
                      size_t n)
{
  state->n_row = state->n_out = 0;
  if (state->truth)
    dp_frame_truth_clear_rows (state->truth);
  while (n)
    {
      /* The store is a longest frame more than what is kept, so it slides
         rarely. */
      if (state->held == store_bits (state))
        {
          const size_t keep = keep_bits (state);
          memmove (state->store, state->store + state->held - keep, keep);
          state->held = keep;
        }
      const size_t room = store_bits (state) - state->held;
      const size_t take = n < room ? n : room;
      for (size_t k = 0; k < take; k++)
        state->store[state->held + k] = bits[k] & 1u;
      state->held += take;
      state->at += take;
      bits += take;
      n -= take;
      /* the markers that end in what came just now */
      const size_t old = state->held - take, tail = state->n_marker - 1u;
      find_starts (state, old > tail ? old - tail : 0u);
      take_events (state, state->at, 0);
    }
  return state->n_row;
}

void
dp_frame_reader_end (dp_frame_reader_state_t *state)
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
      p->what         = known ? FR_BAD : FR_DEAD;
    }
  while (state->n_start)
    settle_first (state);
  /* What comes next does not follow on: no marker is half in the old stream,
     and a frame cut short there covers nothing here. */
  state->held    = 0;
  state->bad_end = state->since = state->at;
  if (state->truth)
    dp_frame_truth_break (state->truth);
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

dp_rate_interval_t
dp_frame_reader_ber (const dp_frame_reader_state_t *state)
{
  return dp_ber_confidence ((size_t)state->ber_errors, (size_t)state->ber_bits,
                            state->meter->conf);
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

/* ── against what was sent ────────────────────────────────────────────── */

size_t
dp_frame_reader_compared_max_out (const dp_frame_reader_state_t *state)
{
  size_t n = 0;
  if (state->truth)
    (void)dp_frame_truth_rows (state->truth, &n);
  return n;
}

size_t
dp_frame_reader_compared (const dp_frame_reader_state_t *state, size_t n,
                          dp_frame_truth_row_t *out, size_t max_out)
{
  (void)n; /* as in dp_frame_reader_frames() */
  size_t rows = 0;
  if (!state->truth)
    return 0;
  const dp_frame_truth_row_t *row = dp_frame_truth_rows (state->truth, &rows);
  rows                            = rows < max_out ? rows : max_out;
  if (out && rows)
    memcpy (out, row, rows * sizeof *out);
  return rows;
}

dp_frame_truth_counts_t
dp_frame_reader_truth_counts (const dp_frame_reader_state_t *state)
{
  const dp_frame_truth_counts_t none = { 0 };
  return state->truth ? dp_frame_truth_counts (state->truth) : none;
}

dp_rate_interval_t
dp_frame_reader_true_ber (const dp_frame_reader_state_t *state)
{
  uint64_t wrong = 0, bits = 0;
  if (state->truth)
    dp_frame_truth_bits (state->truth, &wrong, &bits);
  return dp_ber_confidence ((size_t)wrong, (size_t)bits, state->meter->conf);
}

dp_rate_interval_t
dp_frame_reader_true_fer (const dp_frame_reader_state_t *state)
{
  const dp_frame_truth_counts_t c    = dp_frame_reader_truth_counts (state);
  const size_t                  lost = c.bad + c.wrong + c.missed;
  return dp_ber_confidence (lost, lost + c.good, state->meter->conf);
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
  return sizeof (dp_state_hdr_t) + 8u * sizeof (uint64_t) + keep_bits (state)
         + dp_frame_meter_state_bytes (state->meter);
}

void
dp_frame_reader_get_state (const dp_frame_reader_state_t *state, void *blob)
{
  dp_writer_t  w = dp_writer_init (blob, dp_frame_reader_state_bytes (state));
  const size_t most = keep_bits (state);
  const size_t keep = state->held < most ? state->held : most;
  dp_w_hdr (&w, DP_FRAME_READER_STATE_MAGIC, DP_FRAME_READER_STATE_VERSION,
            dp_frame_reader_state_bytes (state));
  dp_w_u64 (&w, description_id (state));
  dp_w_u64 (&w, state->at);
  dp_w_u64 (&w, state->good_end);
  dp_w_u64 (&w, state->bad_end);
  dp_w_u64 (&w, state->since);
  dp_w_u64 (&w, state->ber_errors);
  dp_w_u64 (&w, state->ber_bits);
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
  dp_reader_t r        = dp_reader_init (blob, total);
  r.off                = sizeof (dp_state_hdr_t);
  const size_t   most  = keep_bits (state);
  const uint64_t id    = dp_r_u64 (&r);
  const uint64_t at    = dp_r_u64 (&r);
  const uint64_t good  = dp_r_u64 (&r);
  const uint64_t bad   = dp_r_u64 (&r);
  const uint64_t since = dp_r_u64 (&r);
  const uint64_t wrong = dp_r_u64 (&r);
  const uint64_t known = dp_r_u64 (&r);
  const uint64_t keep  = dp_r_u64 (&r);
  if (id != description_id (state) || keep > most || keep > at || good > at
      || bad > at || since > at || keep > at - since || wrong > known)
    return DP_ERR_INVALID;
  const void *meter
      = dp_r_reserve (&r, dp_frame_meter_state_bytes (state->meter));
  const uint8_t *bits = dp_r_reserve (&r, most);
  for (size_t k = 0; k < most; k++)
    if (bits[k] > 1u)
      return DP_ERR_INVALID;
  if (dp_frame_meter_set_state (state->meter, meter) != DP_OK)
    return DP_ERR_INVALID; /* it checks before it writes: nothing changed */

  /* What was sent is the caller's, and belongs to the stream they had. */
  dp_frame_truth_destroy (state->truth);
  state->truth = NULL;
  memcpy (state->store, bits, (size_t)keep);
  state->held       = (size_t)keep;
  state->at         = at;
  state->good_end   = good;
  state->bad_end    = bad;
  state->since      = since;
  state->ber_errors = wrong;
  state->ber_bits   = known;
  state->n_start = state->n_row = state->n_out = 0;
  /* The starts and what became of them are in the bits. The oldest are kept
     for what they are ahead of a later start: those among them are settled. */
  find_starts (state, state->held < state->longest
                          ? 0u
                          : state->held - (state->longest - 1u));
  take_events (state, state->at, 1);
  return DP_OK;
}
