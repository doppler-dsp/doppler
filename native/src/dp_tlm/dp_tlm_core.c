/*
 * dp_tlm_core.c — dp_tlm context lifecycle, registry and drain.
 *
 * Everything here is setup- or consumer-side; the producer hot path
 * (dp_tlm_emit / dp_tlm_latch / dp_tlm_set_now) is inline in
 * dp_tlm/dp_tlm_core.h.
 */
#include "doppler/dp_tlm/dp_tlm_core.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

dp_tlm_t *
dp_tlm_create (size_t ring_records)
{
  dp_tlmr_t *ring = dp_tlmr_create (ring_records);
  if (!ring)
    return NULL;
  dp_tlm_t *t = (dp_tlm_t *)calloc (1, sizeof (dp_tlm_t));
  if (!t)
    {
      dp_tlmr_destroy (ring);
      return NULL;
    }
  t->ring      = ring;
  t->n_enables = 1; /* id 0, the block's; calloc gave it sample 0 */
  strcpy (t->enables[0].name, "block");
  return t;
}

void
dp_tlm_destroy (dp_tlm_t *t)
{
  if (!t)
    return;
  while (t->counts)
    {
      dp_tlm_count_t *c = t->counts;
      t->counts         = c->next;
      free (c);
    }
  for (uint32_t i = 0; i < t->n_probes; i++)
    free (t->probes[i].window);
  dp_tlmr_destroy (t->ring);
  free (t);
}

int
dp_tlm_name_join (char name[DP_TLM_NAME_MAX], const char *prefix,
                  const char *suffix)
{
  if (!name || !prefix || !suffix)
    return DP_ERR_INVALID;
  /* snprintf returns the length it WANTED to write, so n >= cap is the one
     signal that the output was cut. The truncated bytes left in name are
     never registered: the caller sees DP_ERR_INVALID and stops. */
  int n = snprintf (name, DP_TLM_NAME_MAX, "%s.%s", prefix, suffix);
  if (n < 0 || n >= DP_TLM_NAME_MAX)
    return DP_ERR_INVALID;
  return DP_OK;
}

/* After its decimation, enable or window changed: which way its emits go. A
 * plain probe of the block pays for none of the rest, so it is told apart by
 * one flag, behind the decimation. The next event emits. */
static void
route (dp_tlm_probe_t *p)
{
  p->routed = p->enable != 0 || p->window != NULL;
  p->every  = p->routed ? 1 : p->decim;
  p->phase  = p->every - 1;
}

int
dp_tlm_probe (dp_tlm_t *t, const char *name, uint32_t decim)
{
  return dp_tlm_probe_on (t, name, decim, 0);
}

int
dp_tlm_is_sampler_ (const dp_tlm_t *t, int id)
{
  /* Marked, and some cadence still reports under it. */
  return t->probes[id].derived && dp_tlm_cadence (t, id, NULL) != 0;
}

static int
register_probe (dp_tlm_t *t, const char *name, uint32_t decim, int enable)
{
  if (!t || !name || decim == 0 || strlen (name) >= DP_TLM_NAME_MAX
      || enable < 0 || (uint32_t)enable >= t->n_enables)
    return DP_ERR_INVALID;
  int id = dp_tlm_probe_id (t, name);
  if (id < 0)
    {
      if (t->n_probes >= DP_TLM_MAX_PROBES)
        return DP_ERR_INVALID;
      id = (int)t->n_probes++;
      strcpy (t->probes[id].name, name);
      t->probes[id].emitted = 0;
    }
  t->probes[id].decim  = decim;
  t->probes[id].enable = (uint16_t)enable;
  route (&t->probes[id]);
  return id;
}

int
dp_tlm_probe_on (dp_tlm_t *t, const char *name, uint32_t decim, int enable)
{
  const int had = dp_tlm_probe_id (t, name);
  if (had >= 0 && dp_tlm_is_sampler_ (t, had))
    return DP_ERR_INVALID; /* two would write to one probe */
  const int id = register_probe (t, name, decim, enable);
  if (id >= 0)
    t->probes[id].derived = 0; /* left behind by a cadence that ended */
  return id;
}

int
dp_tlm_enable (dp_tlm_t *t, const char *name)
{
  if (!t || !name || strlen (name) >= DP_TLM_NAME_MAX)
    return DP_ERR_INVALID;
  uint32_t i = 0;
  while (i < t->n_enables && strcmp (t->enables[i].name, name) != 0)
    i++;
  if (i == 0 || i >= DP_TLM_MAX_ENABLES) /* the block's, or no room */
    return DP_ERR_INVALID;
  dp_tlm_enable_t *e = &t->enables[i];
  if (i == t->n_enables)
    {
      t->n_enables++;
      strcpy (e->name, name);
      e->n = DP_TLM_UNPLACED;
    }
  /* The count and the latest event stay: a part is attached again on every
     rebuild, in the middle of a run. */
  e->n_carry = 0;
  e->delay   = 0.0;
  return (int)i;
}

/* An enable a caller may set up: registered, and not the block's. */
static dp_tlm_enable_t *
own_enable (dp_tlm_t *t, int enable)
{
  return t && enable > 0 && (uint32_t)enable < t->n_enables
             ? &t->enables[enable]
             : NULL;
}

int
dp_tlm_enable_carry (dp_tlm_t *t, int enable, dp_tlm_carry_fn fn,
                     const void *owner)
{
  dp_tlm_enable_t *e = own_enable (t, enable);
  if (!e || !fn || e->n_carry >= DP_TLM_MAX_CARRIES)
    return DP_ERR_INVALID;
  e->carry[e->n_carry].fn    = fn;
  e->carry[e->n_carry].owner = owner;
  e->n_carry++;
  return DP_OK;
}

int
dp_tlm_enable_delay (dp_tlm_t *t, int enable, double samples)
{
  dp_tlm_enable_t *e = own_enable (t, enable);
  if (!e || !isfinite (samples))
    return DP_ERR_INVALID;
  e->delay = samples;
  return DP_OK;
}

int
dp_tlm_enable_restart (dp_tlm_t *t, int enable, uint64_t first)
{
  dp_tlm_enable_t *e = own_enable (t, enable);
  if (!e)
    return DP_ERR_INVALID;
  e->events = first;
  e->number = first;
  e->n      = DP_TLM_UNPLACED;
  return DP_OK;
}

/* ── an object's own count ──────────────────────────────────────────────── */

dp_tlm_count_t *
dp_tlm_count (dp_tlm_t *t, const char *prefix, uint64_t start)
{
  if (!t || !prefix || strlen (prefix) >= DP_TLM_NAME_MAX)
    return NULL;
  dp_tlm_count_t *c = t->counts;
  while (c && strcmp (c->name, prefix) != 0)
    c = c->next;
  if (!c)
    {
      c = (dp_tlm_count_t *)dp_xcalloc (1, sizeof *c);
      strcpy (c->name, prefix);
      c->tlm    = t;
      c->next   = t->counts;
      t->counts = c;
    }
  dp_tlm_count_restart (c, start);
  return c;
}

void
dp_tlm_count_restart (dp_tlm_count_t *c, uint64_t start)
{
  if (!c)
    return;
  /* One stretch: the object's own numbering, until an index is given. */
  c->taken   = (int64_t)start;
  c->span[0] = (dp_tlm_span_t){ (int64_t)start, start };
  c->n       = 1;
  c->lost    = 0;
}

void
dp_tlm_count_renumber_ (dp_tlm_count_t *c)
{
  c->seen                   = c->tlm->stamps;
  const uint64_t       now  = c->tlm->enables[0].n;
  const dp_tlm_span_t *last = &c->span[c->n - 1];
  if (now - last->n == (uint64_t)(c->taken - last->own))
    return;
  /* An index given twice with no sample between: the later one holds. */
  if (last->own == c->taken)
    c->n--;
  else if (c->n == DP_TLM_COUNT_SPANS)
    {
      memmove (c->span, c->span + 1, --c->n * sizeof *c->span);
      c->lost = 1;
    }
  c->span[c->n++] = (dp_tlm_span_t){ c->taken, now };
}

dp_tlm_at_t
dp_tlm_count_carry (const void *count, dp_tlm_at_t at)
{
  const dp_tlm_count_t *c = (const dp_tlm_count_t *)count;
  /* From the newest: that is where nearly every event lies. */
  size_t i = c->n - 1;
  while (i > 0 && at.n < c->span[i].own)
    i--;
  /* The first stretch of all reaches back before its first sample, to what
     the object held when it was attached. The oldest kept does not, once one
     before it was forgotten. */
  if (at.n < c->span[i].own && c->lost)
    at.unplaced = 1;
  else
    at.n = (int64_t)((uint64_t)at.n - (uint64_t)c->span[i].own + c->span[i].n);
  return at;
}

int
dp_tlm_probe_id (const dp_tlm_t *t, const char *name)
{
  if (!t || !name)
    return DP_ERR_INVALID;
  for (uint32_t i = 0; i < t->n_probes; i++)
    if (strcmp (t->probes[i].name, name) == 0)
      return (int)i;
  return DP_ERR_INVALID;
}

int
dp_tlm_emit_checked (dp_tlm_t *t, int32_t id, double v)
{
  /* The registry bound, which the inline emit deliberately does not pay for.
     Unsigned compare, so a negative id fails it too. */
  if (!t || (uint32_t)id >= t->n_probes)
    return DP_ERR_INVALID;
  dp_tlm_emit (t, id, v);
  return DP_OK;
}

int
dp_tlm_set_decim (dp_tlm_t *t, const char *name, uint32_t decim)
{
  /* Retune only. dp_tlm_probe() would register a new probe on a miss, so a
     mistyped name there silently creates a probe no emit site references and
     the caller sees success. Here a miss is an error. */
  int id = dp_tlm_probe_id (t, name);
  if (id < 0 || decim == 0 || t->probes[id].derived)
    return DP_ERR_INVALID;
  t->probes[id].decim = decim;
  free (t->probes[id].window);
  t->probes[id].window = NULL;
  route (&t->probes[id]);
  return DP_OK;
}

/* ── a cadence ──────────────────────────────────────────────────────────── */

/* The samplers with a name of their own, in the order of the bits after
 * DP_TLM_LAST. */
#define DP_TLM_AUX 3
static const char *const aux_name[DP_TLM_AUX] = { "min", "max", "mean" };

struct dp_tlm_window
{
  uint64_t cadence;         /* input samples, >= 1                      */
  uint64_t due;             /* the multiple the open window ends on     */
  uint64_t n;               /* its latest event                         */
  uint64_t events;          /* events in it; 0: none is open            */
  double   sum;             /* of their values                          */
  float    last, min, max;  /* of their values                          */
  uint32_t samplers;        /* DP_TLM_LAST | ...                        */
  int32_t  aux[DP_TLM_AUX]; /* the probes of the others, or -1          */
};

static void
put (dp_tlm_t *t, int32_t id, uint64_t n, float v)
{
  const dp_tlm_rec_t r = { n, v, (uint16_t)id, 0 };
  if (dp_tlmr_write (t->ring, (const uint64_t *)&r, 1))
    t->probes[id].emitted++;
}

/* Write the open window and close it. */
static void
close_window (dp_tlm_t *t, dp_tlm_probe_t *p)
{
  dp_tlm_window_t *w = p->window;
  const float      v[DP_TLM_AUX]
      = { w->min, w->max, (float)(w->sum / (double)w->events) };
  if (w->samplers & DP_TLM_LAST)
    put (t, (int32_t)(p - t->probes), w->due, w->last);
  for (int i = 0; i < DP_TLM_AUX; i++)
    if (w->aux[i] >= 0)
      put (t, w->aux[i], w->due, v[i]);
  w->events = 0;
}

void
dp_tlm_sample_ (dp_tlm_t *t, dp_tlm_probe_t *p, uint64_t n, float v)
{
  dp_tlm_window_t *w = p->window;
  if (n == DP_TLM_UNPLACED)
    return;
  if (w->events != 0 && n >= w->n && n <= w->due)
    {
      w->events++;
      w->n    = n;
      w->last = v;
      w->sum += v;
      /* As fmin() and fmax(): a NaN gives way to a number. */
      if (v < w->min || isnan (w->min))
        w->min = v;
      if (v > w->max || isnan (w->max))
        w->max = v;
      return;
    }
  /* Past the window's end it is written, once, however far the index went.
     An index that went back never reached the end: the window is dropped. */
  if (w->events != 0 && n > w->due)
    close_window (t, p);
  const uint64_t into = n % w->cadence;
  const uint64_t step = into ? w->cadence - into : 0;
  if (n > DP_TLM_UNPLACED - 1 - step)
    return; /* its multiple is past the last sample a record can hold */
  w->events = 1;
  w->due    = n + step;
  w->n      = n;
  w->last = w->min = w->max = v;
  w->sum                    = v;
}

/* The furthest sample known to be taken, for the events of one enable: the
 * latest block's first, or the last one counted since. An enable that is
 * placed on an object's count goes by that one, and any other by all of them.
 * A count that has taken nothing since the latest index stands on the one
 * before, wherever that was: its object may be gone. */
static uint64_t
reached (const dp_tlm_t *t, const dp_tlm_enable_t *e)
{
  const void *own = NULL;
  if (e->n_carry && e->carry[e->n_carry - 1].fn == dp_tlm_count_carry)
    own = e->carry[e->n_carry - 1].owner;
  uint64_t end = t->enables[0].n;
  for (const dp_tlm_count_t *c = t->counts; c; c = c->next)
    {
      const dp_tlm_span_t *s = &c->span[c->n - 1];
      if ((own && own != c) || c->seen != t->stamps || c->taken <= s->own)
        continue;
      const uint64_t last = s->n + (uint64_t)(c->taken - s->own) - 1;
      end                 = last > end ? last : end;
    }
  return end;
}

void
dp_tlm_flush (dp_tlm_t *t)
{
  if (!t)
    return;
  for (uint32_t i = 0; i < t->n_probes; i++)
    {
      dp_tlm_probe_t *p = &t->probes[i];
      if (p->window && p->window->events != 0
          && p->window->due <= reached (t, &t->enables[p->enable]))
        close_window (t, p);
    }
}

/* The DP_TLM_LAST | ... of a list like "min,max"; 0 if it is not one. */
static uint32_t
parse_samplers (const char *s)
{
  if (!s)
    return DP_TLM_LAST;
  uint32_t mask = 0;
  for (;;)
    {
      const size_t n   = strcspn (s, ",");
      uint32_t     bit = 0;
      if (n == 4 && memcmp (s, "last", 4) == 0)
        bit = DP_TLM_LAST;
      for (int i = 0; i < DP_TLM_AUX; i++)
        if (n == strlen (aux_name[i]) && memcmp (s, aux_name[i], n) == 0)
          bit = DP_TLM_MIN << i;
      if (!bit)
        return 0;
      mask |= bit;
      if (s[n] == '\0')
        return mask;
      s += n + 1;
    }
}

int
dp_tlm_name_under (const char *name, const char *prefix)
{
  const size_t n = strlen (prefix);
  return strncmp (name, prefix, n) == 0 && (name[n] == '\0' || name[n] == '.');
}

int
dp_tlm_set_cadence (dp_tlm_t *t, const char *name, uint64_t samples,
                    const char *sampler)
{
  const uint32_t want = parse_samplers (sampler);
  if (!t || !name || !want)
    return DP_ERR_INVALID;

  /* Ask everything that can refuse before anything changes. */
  const uint32_t n_probes = t->n_probes;
  uint8_t        hit[DP_TLM_MAX_PROBES];
  uint32_t       hits = 0, extra = 0;
  for (uint32_t i = 0; i < n_probes; i++)
    {
      hit[i] = dp_tlm_name_under (t->probes[i].name, name)
               && !t->probes[i].derived;
      if (!hit[i])
        continue;
      hits++;
      for (int k = 0; samples && k < DP_TLM_AUX; k++)
        {
          char aux[DP_TLM_NAME_MAX];
          if (!(want & (DP_TLM_MIN << k)))
            continue;
          if (dp_tlm_name_join (aux, t->probes[i].name, aux_name[k]) != DP_OK)
            return DP_ERR_INVALID;
          const int id = dp_tlm_probe_id (t, aux);
          if (id >= 0 && !t->probes[id].derived)
            return DP_ERR_INVALID; /* an object has a probe of that name */
          extra += id < 0;
        }
    }
  if (hits == 0 || extra > DP_TLM_MAX_PROBES - n_probes)
    return DP_ERR_INVALID;
  for (uint32_t i = 0; samples && i < n_probes; i++)
    if (hit[i] && !t->probes[i].window)
      t->probes[i].window
          = (dp_tlm_window_t *)dp_xcalloc (1, sizeof (dp_tlm_window_t));

  for (uint32_t i = 0; i < n_probes; i++)
    {
      dp_tlm_probe_t *p = &t->probes[i];
      if (!hit[i])
        continue;
      if (samples == 0)
        {
          free (p->window);
          p->window = NULL;
          route (p);
          continue;
        }
      p->window->cadence  = samples;
      p->window->events   = 0;
      p->window->samplers = want;
      route (p);
      for (int k = 0; k < DP_TLM_AUX; k++)
        {
          char aux[DP_TLM_NAME_MAX];
          p->window->aux[k] = -1;
          if (!(want & (DP_TLM_MIN << k)))
            continue;
          (void)dp_tlm_name_join (aux, p->name, aux_name[k]);
          p->window->aux[k] = register_probe (t, aux, 1, (int)p->enable);
          t->probes[p->window->aux[k]].derived = 1;
        }
    }
  return DP_OK;
}

uint64_t
dp_tlm_cadence (const dp_tlm_t *t, int id, uint32_t *sampler)
{
  if (!t || id < 0 || (uint32_t)id >= t->n_probes)
    return 0;
  const dp_tlm_window_t *w = t->probes[id].window;
  uint32_t s = w && (w->samplers & DP_TLM_LAST) ? DP_TLM_LAST : 0;
  uint64_t n = s ? w->cadence : 0;
  for (uint32_t i = 0; !w && i < t->n_probes; i++)
    for (int k = 0; t->probes[i].window && k < DP_TLM_AUX; k++)
      if (t->probes[i].window->aux[k] == id)
        {
          s = (uint32_t)DP_TLM_MIN << k;
          n = t->probes[i].window->cadence;
        }
  if (sampler)
    *sampler = s;
  return n;
}

const char *
dp_tlm_probe_name (const dp_tlm_t *t, int id)
{
  if (!t || id < 0 || (uint32_t)id >= t->n_probes)
    return NULL;
  return t->probes[id].name;
}

size_t
dp_tlm_probe_count (const dp_tlm_t *t)
{
  return t ? t->n_probes : 0;
}

size_t
dp_tlm_capacity (const dp_tlm_t *t)
{
  return t ? t->ring->capacity : 0;
}

int
dp_tlm_probe_id_at (const dp_tlm_t *t, size_t i)
{
  if (!t || i >= t->n_probes)
    return DP_ERR_INVALID;
  return (int)i;
}

size_t
dp_tlm_block_bound (const dp_tlm_t *t, size_t block_samples)
{
  if (!t || block_samples == 0 || t->n_probes == 0)
    return 0;
  /* Saturate rather than wrap: a wrapped bound would size the ring SMALL,
   * which is the one failure mode this function exists to make impossible. */
  size_t samples = block_samples > SIZE_MAX - t->held
                       ? SIZE_MAX
                       : block_samples + t->held;
  return dp_size_mul_sat (t->n_probes, samples);
}

void
dp_tlm_hold (dp_tlm_t *t, size_t samples)
{
  if (t && samples > t->held)
    t->held = samples;
}

size_t
dp_tlm_avail (const dp_tlm_t *t)
{
  if (!t)
    return 0;
  /* Acquire on head pairs with the producer's release; the tail is
   * consumer-owned so a relaxed load is enough.  Racing with the producer
   * can only make the true count larger, never smaller. */
  return DP_LOAD_ACQ (&t->ring->head) - DP_LOAD_RLX (&t->ring->tail);
}

int
dp_tlm_resize (dp_tlm_t *t, size_t records)
{
  if (!t)
    return DP_ERR_INVALID;
  if (records <= t->ring->capacity)
    return DP_OK; /* already big enough — the common boundary re-check */

  /* Exactly what was asked: the ring takes any size and rounds its own
   * MAPPING. This used to round up to a power of two here, a private copy
   * of a rule buffer.h no longer has. */
  dp_tlmr_t *fresh = dp_tlmr_create (records);
  if (!fresh)
    return DP_ERR_INVALID; /* old ring still intact and still attached */
  /* The drop count is the context's, not the ring's: carry it over, or a
     resize restarts dp_tlm_dropped() at 0 and a capture that latched the
     count at open reports a wrapped 2^64 or hides the drops before the
     resize (#2649). The fresh ring is not shared yet, so a plain store. */
  fresh->dropped = DP_LOAD_RLX (&t->ring->dropped);
  dp_tlmr_destroy (t->ring);
  t->ring = fresh;
  return DP_OK;
}

dp_tlm_stats_t
dp_tlm_stats (const dp_tlm_t *t)
{
  dp_tlm_stats_t s = { 0, 0, 0, 0 };
  if (!t)
    return s;
  for (uint32_t i = 0; i < t->n_probes; i++)
    s.emitted += t->probes[i].emitted;
  s.dropped  = dp_tlm_dropped (t);
  s.capacity = t->ring->capacity;
  s.probes   = t->n_probes;
  return s;
}

size_t
dp_tlm_read_max_out (dp_tlm_t *t)
{
  return dp_tlm_avail (t);
}

size_t
dp_tlm_read (dp_tlm_t *t, size_t n, dp_tlm_rec_t *out, size_t max_out)
{
  /* Consumer side of the SPSC ring, non-blocking: acquire the head once,
   * copy what's there (contiguous thanks to the VM double-mapping), and
   * release the tail.  Deliberately NOT dp_tlmr_wait — that spins. */
  if (!t || !out)
    return 0;
  dp_tlmr_t *ring = t->ring;
  size_t     head = DP_LOAD_ACQ (&ring->head);
  size_t     tail = DP_LOAD_RLX (&ring->tail);
  size_t     have = head - tail;
  /* Clamp to BOTH: n == 0 means "everything", so the two cannot collapse. */
  if (n != 0 && have > n)
    have = n;
  if (have > max_out)
    have = max_out;
  if (have == 0)
    return 0;
  memcpy (out, &ring->data[(tail & ring->mask) * 2],
          have * sizeof (dp_tlm_rec_t));
  dp_tlmr_consume (ring, have);
  return have;
}

size_t
dp_tlm_placed (const dp_tlm_rec_t *recs, size_t n, dp_tlm_rec_t *out)
{
  size_t kept = 0;
  for (size_t i = 0; recs && i < n; i++)
    if (recs[i].n != DP_TLM_UNPLACED)
      {
        if (out)
          out[kept] = recs[i];
        kept++;
      }
  return kept;
}

size_t
dp_tlm_read_placed (dp_tlm_t *t, size_t n, dp_tlm_rec_t *out, size_t max_out)
{
  const size_t got = dp_tlm_read (t, n, out, max_out);
  if (got == 0)
    return 0;
  const size_t kept = dp_tlm_placed (out, got, out);
  t->unplaced += got - kept;
  return kept;
}

uint64_t
dp_tlm_unplaced (const dp_tlm_t *t)
{
  return t ? t->unplaced : 0;
}

void
dp_tlm_demux_counts (const dp_tlm_rec_t *recs, size_t n, size_t *counts,
                     size_t ncounts)
{
  if (!counts || ncounts == 0)
    return;
  memset (counts, 0, ncounts * sizeof *counts);
  if (!recs)
    return;
  for (size_t i = 0; i < n; i++)
    {
      /* Ids ARE registry slots, so this indexes rather than searches. An id
       * past the caller's table is another context's probe, not an error. */
      size_t id = recs[i].probe;
      if (id < ncounts)
        counts[id]++;
    }
}

void
dp_tlm_demux (const dp_tlm_rec_t *recs, size_t n, float *const *values,
              uint64_t *const *index, const size_t *caps, size_t nbuf)
{
  size_t written[DP_TLM_MAX_PROBES];

  if (!recs || !caps || nbuf == 0)
    return;
  if (nbuf > DP_TLM_MAX_PROBES)
    nbuf = DP_TLM_MAX_PROBES;
  memset (written, 0, nbuf * sizeof *written);

  /* One pass over the records, not one pass per probe: each record is placed
   * where it belongs as it is read, so the split is O(n). */
  for (size_t i = 0; i < n; i++)
    {
      size_t id = recs[i].probe;
      if (id >= nbuf)
        continue;
      size_t w = written[id];
      /* A buffer sized from a stale count truncates; it never overruns. */
      if (w >= caps[id])
        continue;
      if (values && values[id])
        values[id][w] = recs[i].value;
      if (index && index[id])
        index[id][w] = recs[i].n;
      written[id] = w + 1;
    }
}

int
dp_tlm_stamps (const dp_tlm_rec_t *recs, size_t n, const uint64_t *index,
               const int64_t *ns, size_t n_blocks, double fs, int64_t *out)
{
  if ((!recs && n) || !index || !ns || !out || n_blocks == 0
      || !(fs > 0.0 && isfinite (fs)))
    return DP_ERR_INVALID;
  for (size_t k = 1; k < n_blocks; k++)
    if (index[k] <= index[k - 1])
      return DP_ERR_INVALID;
  for (size_t i = 0; i < n; i++)
    {
      const uint64_t at = recs[i].n;
      out[i]            = DP_TLM_NO_STAMP;
      if (at == DP_TLM_UNPLACED || at < index[0])
        continue;
      size_t lo = 0, hi = n_blocks; /* index[lo] <= at < index[hi] */
      while (hi - lo > 1)
        {
          const size_t mid = lo + (hi - lo) / 2;
          if (index[mid] <= at)
            lo = mid;
          else
            hi = mid;
        }
      if (ns[lo] != DP_TLM_NO_STAMP)
        out[i] = ns[lo] + llround ((double)(at - index[lo]) * (1e9 / fs));
    }
  return DP_OK;
}

uint64_t
dp_tlm_dropped (const dp_tlm_t *t)
{
  return t ? (uint64_t)DP_LOAD_RLX (&t->ring->dropped) : 0;
}

uint64_t
dp_tlm_emitted (const dp_tlm_t *t, int id)
{
  if (!t || id < 0 || (uint32_t)id >= t->n_probes)
    return 0;
  return t->probes[id].emitted;
}
