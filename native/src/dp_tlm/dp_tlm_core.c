/*
 * dp_tlm_core.c — dp_tlm context lifecycle, registry and drain.
 *
 * Everything here is setup- or consumer-side; the producer hot path
 * (dp_tlm_emit / dp_tlm_latch / dp_tlm_set_now) is inline in
 * dp_tlm/dp_tlm_core.h.
 */
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "doppler/dp_tlm/dp_tlm_private.h"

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

/* The samplers with a name of their own, in the order of the bits after
 * DP_TLM_LAST. */
#define DP_TLM_AUX 3
static const char *const aux_name[DP_TLM_AUX] = { "min", "max", "mean" };

struct dp_tlm_window
{
  uint64_t cadence;         /* input samples, >= 1                      */
  uint64_t due;             /* the multiple the open window ends on; for
                               next and change, the last record's sample */
  uint64_t n;               /* its latest event                         */
  uint64_t events;          /* events in it; 0: none is open, or for next
                               and change, no value has been written     */
  double   sum;             /* of their values                          */
  float    last, min, max;  /* of their values                          */
  uint32_t samplers;        /* DP_TLM_LAST | ...                        */
  int32_t  aux[DP_TLM_AUX]; /* the probes of the others, or -1          */
  int      owed;            /* on change: no room for the last record   */
};

/* After its decimation, enable or window changed: which way its emits go. A
 * plain probe of the block pays for none of the rest, so it is told apart by
 * one flag, behind the decimation. The next event emits. */
static void
route (dp_tlm_probe_t *p)
{
  p->routed = p->enable != 0 || p->window != NULL;
  p->every  = p->routed ? 1 : p->decim;
  p->phase  = p->every - 1;
  p->want   = 0;
}

/* What the probes of enable `en` want changed: have it worked out again. */
static void
want_anew (dp_tlm_t *t, int en)
{
  t->enables[en].step = 0;
  t->enables[en].due  = 0;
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
  return t->probes[id].kind == DP_TLM_KIND_SAMPLER
         && dp_tlm_cadence (t, id, NULL) != 0;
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
  want_anew (t, enable);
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
    t->probes[id].kind = 0; /* left behind by a cadence that ended */
  return id;
}

/* Put probe `p` on change, its first value still to be written. */
static void
on_change (dp_tlm_probe_t *p)
{
  if (!p->window)
    p->window = (dp_tlm_window_t *)dp_xcalloc (1, sizeof (dp_tlm_window_t));
  p->window->samplers = DP_TLM_CHANGE;
  p->window->events   = 0;
  p->window->owed     = 0;
  for (int k = 0; k < DP_TLM_AUX; k++)
    p->window->aux[k] = -1;
}

int
dp_tlm_probe_state (dp_tlm_t *t, const char *name, int enable)
{
  const int old = dp_tlm_probe_id (t, name);
  const int was = old >= 0 && t->probes[old].kind == DP_TLM_KIND_STATE;
  const int id  = dp_tlm_probe_on (t, name, 1, enable);
  if (id < 0)
    return id;
  /* Attached again in mid-run it goes on: what it was last is still so, and
     so is how the caller wants it. */
  t->probes[id].kind = DP_TLM_KIND_STATE;
  if (!was)
    on_change (&t->probes[id]);
  route (&t->probes[id]);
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
  if (i == t->n_enables)
    strcpy (t->enables[t->n_enables++].name, name);
  /* Else the count and the latest event stay: a part is attached again on
     every rebuild, in the middle of a run. */
  return (int)i;
}

/* ── an object's events ────────────────────────────────────────────────── */

int
dp_tlm_event_attach (dp_tlm_event_t *ev, dp_tlm_t *t, int enable,
                     const char *prefix, const char *event)
{
  if (!ev || !t)
    return DP_ERR_INVALID;
  dp_tlm_event_t e = { enable, enable == DP_TLM_OWN };
  if (e.own)
    {
      char name[DP_TLM_NAME_MAX];
      if (dp_tlm_name_join (name, prefix, event) != DP_OK
          || (e.enable = dp_tlm_enable (t, name)) < 0)
        return DP_ERR_INVALID;
      dp_tlm_event_restart (t, &e);
    }
  else if (enable < 0 || (uint32_t)enable >= t->n_enables)
    return DP_ERR_INVALID;
  *ev = e;
  return e.enable;
}

void
dp_tlm_event_restart (dp_tlm_t *t, const dp_tlm_event_t *ev)
{
  if (!t || !ev->own)
    return;
  dp_tlm_enable_t *e = &t->enables[ev->enable];
  e->events          = 0;
  e->number          = 0;
  e->next            = 0;
  e->due             = 0;
  e->place = e->map = NULL;
}

void
dp_tlm_event_take_ (dp_tlm_t *t, const dp_tlm_event_t *ev, size_t n)
{
  dp_tlm_enable_t *e = &t->enables[ev->enable];
  if (e->seen != t->stamps)
    {
      e->seen = t->stamps;
      e->next = t->enables[0].n;
    }
  e->map   = e->place;
  e->place = NULL;
  if (e->map)
    {
      if (n)
        e->next = e->map[n - 1] + 1;
    }
  else
    {
      e->first = e->next;
      e->next += n;
    }
}

/* ── a cadence ──────────────────────────────────────────────────────────── */

/* Where the events of a block were observed: event i on the input sample
   map[at[i]], or first + at[i] with no map, or every one on `first` where `at`
   is NULL. */
typedef struct
{
  uint64_t        first;
  const size_t   *at;
  const uint64_t *map;
} places_t;

static inline uint64_t
place_of (const places_t *p, size_t i)
{
  return !p->at ? p->first : p->map ? p->map[p->at[i]] : p->first + p->at[i];
}

/* A record's flags inside a lane, 0 again in the ring: the last of its event,
   and the last of those written together, which a full ring stops at. */
#define LANE_EVENT 1u
#define LANE_BATCH 2u
/* And one that was dropped before, tried again: not counted a second time. */
#define LANE_AGAIN 4u

/* Returns whether there was room. */
static int
put (dp_tlm_t *t, int32_t id, uint64_t n, float v)
{
  dp_tlm_rec_t   r    = { n, v, (uint16_t)id, 0 };
  dp_tlm_lane_t *lane = t->probes[id].lane;
  if (lane)
    {
      if (lane->n == lane->cap)
        {
          lane->lost++;
          return 0;
        }
      r.flags            = LANE_EVENT | LANE_BATCH;
      lane->r[lane->n++] = r;
    }
  else if (!dp_tlmr_write (t->ring, (const uint64_t *)&r, 1))
    return 0;
  t->probes[id].emitted++;
  return 1;
}

int
dp_tlm_put_ (dp_tlm_t *t, int32_t id, uint64_t n, float v)
{
  return put (t, id, n, v);
}

/* `n` reports of a probe on next. Its `due` is the multiple it last wrote. */
static void
next_rows (dp_tlm_t *t, dp_tlm_probe_t *p, const places_t *on, const double *v,
           size_t stride, size_t n)
{
  dp_tlm_window_t *w = p->window;
  for (size_t i = 0; i < n; i++)
    {
      const uint64_t here = place_of (on, i);
      /* An index that went back starts afresh. */
      if (!w->events || here < p->at || here - w->due >= w->cadence)
        {
          w->due    = here - here % w->cadence;
          w->events = 1;
          put (t, (int32_t)(p - t->probes), w->due, (float)v[i * stride]);
        }
      p->at = here;
    }
  if (w->events)
    p->want = w->due + w->cadence < w->due ? 0 : w->due + w->cadence;
}

/* The index of enable `en` went back: its probes on next start afresh. Said
   here, because in the events nobody wanted they did not follow it. */
static void
next_afresh (dp_tlm_t *t, int32_t en)
{
  for (uint32_t i = 0; i < t->n_probes; i++)
    if (t->probes[i].enable == en && t->probes[i].window
        && t->probes[i].window->samplers == DP_TLM_NEXT)
      t->probes[i].window->events = t->probes[i].want = 0;
}

/* Whether `v` is what probe `p`, on change, last wrote. By its bits, so that a
   NaN that stays is no change. */
static inline int
stands (const dp_tlm_probe_t *p, float v)
{
  const dp_tlm_window_t *w = p->window;
  return w->events && !w->owed && memcmp (&v, &w->last, sizeof v) == 0;
}

/* Write what probe `p`, on change, is on sample `n`. Without room it is owed:
   a reader would hold the value before for as long as this one stays, so the
   next event is asked for, and writes what it then is. `again`: it was owed
   already, and as long as there is no room it stays one drop. */
static void
put_change (dp_tlm_t *t, dp_tlm_probe_t *p, uint64_t n, int again)
{
  p->window->due = n;
  if (again && !p->lane && dp_tlm_avail (t) == t->ring->capacity)
    p->window->owed = 1;
  else
    p->window->owed = !put (t, (int32_t)(p - t->probes), n, p->window->last);
  if (again && p->lane && !p->window->owed)
    p->lane->r[p->lane->n - 1].flags |= LANE_AGAIN;
  if (p->window->owed)
    t->enables[p->enable].due = 0;
}

/* `n` reports of a probe on change. Its `due` is its last record's sample. */
static void
change_rows (dp_tlm_t *t, dp_tlm_probe_t *p, const places_t *on,
             const double *v, size_t stride, size_t n)
{
  dp_tlm_window_t *w = p->window;
  for (size_t i = 0; i < n; i++)
    {
      const float a = (float)v[i * stride];
      if (stands (p, a))
        continue;
      const int again = w->events && memcmp (&a, &w->last, sizeof a) == 0;
      w->last         = a;
      w->events       = 1;
      put_change (t, p, place_of (on, i), again);
    }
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

/* Start a window with the event on sample `n`; the open one is written if its
   end was passed, once, however far the index went. An index that went back
   never reached the end: that window is dropped. */
static void
open_window (dp_tlm_t *t, dp_tlm_probe_t *p, uint64_t n, float v)
{
  dp_tlm_window_t *w = p->window;
  if (w->events != 0 && n > w->due)
    close_window (t, p);
  const uint64_t into = n % w->cadence;
  const uint64_t step = into ? w->cadence - into : 0;
  if (n > UINT64_MAX - step)
    return; /* its multiple is past the last sample a record can hold */
  w->events = 1;
  w->due    = n + step;
  w->n      = n;
  w->last = w->min = w->max = v;
  w->sum                    = v;
}

/* `n` reports of a probe on a cadence, `stride` values apart. */
static void
sample_rows (dp_tlm_t *t, dp_tlm_probe_t *p, const places_t *on,
             const double *v, size_t stride, size_t n)
{
#define ON(i) (place_of (on, (i)))
  dp_tlm_window_t *w = p->window;
  if (w->samplers == DP_TLM_NEXT)
    {
      next_rows (t, p, on, v, stride, n);
      return;
    }
  if (w->samplers == DP_TLM_CHANGE)
    {
      change_rows (t, p, on, v, stride, n);
      return;
    }
  for (size_t i = 0; i < n;)
    {
      if (w->events == 0 || ON (i) < w->n || ON (i) > w->due)
        {
          open_window (t, p, ON (i), (float)v[i * stride]);
          i++;
          continue;
        }
      /* The rows of the open window: mostly all that are left. */
      size_t end = n;
      if (ON (n - 1) > w->due)
        for (end = i + 1; ON (end) <= w->due;)
          end++;
      w->events += end - i;
      w->n    = ON (end - 1);
      w->last = (float)v[(end - 1) * stride];
      if (w->samplers != DP_TLM_LAST)
        for (; i < end; i++)
          {
            const float a = (float)v[i * stride];
            w->sum += a;
            /* As fmin() and fmax(): a NaN gives way to a number. */
            if (a < w->min || isnan (w->min))
              w->min = a;
            if (a > w->max || isnan (w->max))
              w->max = a;
          }
      i = end;
    }
#undef ON
}

void
dp_tlm_sample_ (dp_tlm_t *t, dp_tlm_probe_t *p, uint64_t n, float v)
{
  const double   wide = v;
  const places_t on   = { n, NULL, NULL };
  sample_rows (t, p, &on, &wide, 1, 1);
}

/* Write the records of `n` events, event i's ending at end[i]: all of them,
   or as many whole events as the ring has room for. They are counted as
   written already; what is not is taken off again. */
static void
write_events (dp_tlm_t *t, const dp_tlm_rec_t *r, const uint16_t *end,
              size_t n)
{
  dp_tlm_lane_t *lane = t->probes[r[0].probe].lane;
  const size_t   all  = end[n - 1];
  const size_t   room
      = lane ? lane->cap - lane->n : t->ring->capacity - dp_tlm_avail (t);
  while (n && end[n - 1] > room)
    n--;
  const size_t k = n ? end[n - 1] : 0;
  if (k && lane)
    {
      dp_tlm_rec_t *to = lane->r + lane->n;
      memcpy (to, r, k * sizeof *r);
      for (size_t i = 0; i < n; i++)
        to[end[i] - 1].flags = LANE_EVENT;
      to[k - 1].flags |= LANE_BATCH;
      lane->n += k;
    }
  else if (k)
    (void)dp_tlmr_write (t->ring, (const uint64_t *)r, k);
  if (k == all)
    return;
  if (lane)
    lane->lost += all - k;
  else
    __atomic_fetch_add (&t->ring->dropped, all - k, __ATOMIC_RELAXED);
  for (size_t i = k; i < all; i++)
    t->probes[r[i].probe].emitted--;
}

/* `r` was brought over, or found no room there. Its probe counted it as
   written; on change, it owes its last one until an event finds room. */
static void
brought (dp_tlm_t *t, const dp_tlm_rec_t *r, int room)
{
  dp_tlm_probe_t *p = &t->probes[r->probe];
  if (!room)
    p->emitted--;
  if (p->window && p->window->samplers == DP_TLM_CHANGE)
    {
      p->window->owed = !room;
      if (!room)
        t->enables[p->enable].due = 0;
    }
}

void
dp__tlm_bring (dp_tlm_t *t, dp_tlm_lane_t *lane, size_t to)
{
  dp_tlm_rec_t *r = lane->r;
  size_t        i = lane->from;
  if (to - i <= t->ring->capacity - dp_tlm_avail (t))
    {
      for (size_t k = i; k < to; k++)
        r[k].flags = 0;
      if (to > i)
        (void)dp_tlmr_write (t->ring, (const uint64_t *)(r + i), to - i);
      i = to;
    }
  /* Too little room: event by event, as the object would have written them. */
  while (i < to)
    {
      size_t end = i;
      while (!(r[end].flags & LANE_EVENT))
        end++;
      end++;
      const int room = end - i <= t->ring->capacity - dp_tlm_avail (t);
      if (!room) /* nor for the rest of what was written with it */
        while (!(r[end - 1].flags & LANE_BATCH))
          end++;
      uint64_t lost = 0;
      for (size_t k = i; k < end; k++)
        {
          lost += !(r[k].flags & LANE_AGAIN);
          r[k].flags = 0;
          brought (t, &r[k], room);
        }
      if (room)
        (void)dp_tlmr_write (t->ring, (const uint64_t *)(r + i), end - i);
      else
        __atomic_fetch_add (&t->ring->dropped, lost, __ATOMIC_RELAXED);
      i = end;
    }
  lane->from = to;
}

void
dp__tlm_empty (dp_tlm_t *t, dp_tlm_lane_t *lane)
{
  dp__tlm_bring (t, lane, lane->n);
  if (lane->lost)
    __atomic_fetch_add (&t->ring->dropped, lane->lost, __ATOMIC_RELAXED);
  lane->n = lane->from = lane->lost = 0;
}

/* How often an event of enable `en` is wanted: at the multiples of the
   greatest number all its cadences divide by, if they are all next's. Notes
   in `states` whether it has a state on change, if they are: its object looks
   at those itself, at every event. At a value on change it does not, so that
   one needs each event worked out. */
static uint64_t
step_of (dp_tlm_t *t, int32_t en)
{
  uint64_t step         = UINT64_MAX;
  t->enables[en].states = 0;
  for (uint32_t i = 0; i < t->n_probes; i++)
    {
      const dp_tlm_probe_t *p = &t->probes[i];
      if (p->enable != en || p->kind == DP_TLM_KIND_SAMPLER)
        continue;
      if (p->kind == DP_TLM_KIND_STATE && p->window
          && p->window->samplers == DP_TLM_CHANGE)
        {
          t->enables[en].states = 1;
          continue;
        }
      if (!p->window || p->window->samplers != DP_TLM_NEXT)
        return 1;
      uint64_t a = p->window->cadence, b = step == UINT64_MAX ? 0 : step;
      while (b)
        {
          const uint64_t r = a % b;
          a                = b;
          b                = r;
        }
      step = a;
    }
  return step;
}

/* A column of the block that keeps every `decim`-th event. */
typedef struct
{
  size_t   next; /* the row it keeps next */
  size_t   decim;
  uint16_t col, id;
} kept_t;

/* One stretch that nobody but a state wants (dp_tlm_rows_due()), of an
   object's own event: counted, and its states looked at. What the event is
   due at stays ahead. 0 if it is not one, with nothing done. */
static int
quiet_stretch (dp_tlm_t *t, const dp_tlm_event_t *ev, const int32_t *id,
               size_t n_id, const size_t *at, const double *row, size_t n)
{
  dp_tlm_enable_t *e  = &t->enables[ev->enable];
  const places_t   on = { e->first, at, e->map };
  /* A first row before the latest event: the index went back. */
  if (dp_tlm_rows_due (t, ev, at[n - 1]) || place_of (&on, 0) < e->n)
    return 0;
  e->events += n;
  e->number = e->events - 1;
  e->n      = place_of (&on, n - 1);
  if (e->states)
    for (size_t c = 0; c < n_id; c++)
      if ((uint32_t)id[c] < DP_TLM_MAX_PROBES)
        {
          dp_tlm_probe_t        *p = &t->probes[id[c]];
          const dp_tlm_window_t *w = p->window;
          if (!w || w->samplers != DP_TLM_CHANGE)
            continue;
          /* One row that says what the last record does: the usual case. */
          if (n > 1 || !stands (p, (float)row[c]))
            change_rows (t, p, &on, row + c, n_id, n);
        }
  return 1;
}

/* One stretch of dp_tlm_events(), n >= 1 rows, that somebody wants. */
static void
stretch (dp_tlm_t *t, const dp_tlm_event_t *ev, const int32_t *id, size_t n_id,
         const size_t *at, const double *row, size_t n)
{
  enum
  {
    ROOM = 1024 /* records; no fewer than one event can have */
  };
  typedef char one_event_fits[DP_TLM_MAX_COLUMNS <= ROOM ? 1 : -1];
  (void)sizeof (one_event_fits);
  dp_tlm_rec_t     r[ROOM];
  uint16_t         end[DP_TLM_ROWS];
  kept_t           kept[DP_TLM_MAX_COLUMNS];
  dp_tlm_enable_t *e = &t->enables[ev->enable];
  /* An enable somebody else latches: the rows are all of its latest event. */
  const int      theirs = !ev->own && ev->enable > 0;
  const uint64_t number = theirs ? e->number : e->events;
  /* A part's reports are all on that event's sample, or the block's index. */
  places_t on = { theirs && e->events ? e->n : t->enables[0].n, NULL, NULL };
  if (ev->own)
    {
      on        = (places_t){ e->first, at, e->map };
      e->events = number + n;
      e->number = number + n - 1;
      if (number && place_of (&on, 0) < e->n)
        next_afresh (t, ev->enable);
      e->n = place_of (&on, n - 1);
      if (!e->step)
        e->step = step_of (t, ev->enable);
      /* Every event: also a second one on this sample. */
      const uint64_t to = e->step - e->n % e->step;
      e->due            = e->step == 1             ? 0
                          : e->n > UINT64_MAX - to ? UINT64_MAX
                                                   : e->n + to;
    }

  size_t n_kept = 0, i = n;
  for (size_t c = 0; c < n_id; c++)
    {
      if ((uint32_t)id[c] >= DP_TLM_MAX_PROBES)
        continue;
      dp_tlm_probe_t *p = &t->probes[id[c]];
      if (p->window)
        {
          sample_rows (t, p, &on, row + c, n_id, n);
          continue;
        }
      /* By the event's number, or on the block's enable by its own count. */
      size_t next, step = p->decim;
      if (theirs)
        {
          next = number % p->decim ? n : 0;
          step = 1;
        }
      else if (p->routed)
        next = (size_t)((p->decim - number % p->decim) % p->decim);
      else
        {
          next     = p->every - 1 - p->phase;
          p->phase = (uint32_t)((p->phase + n) % p->every);
        }
      if (next >= n)
        continue;
      kept[n_kept++] = (kept_t){ next, step, (uint16_t)c, (uint16_t)id[c] };
      p->emitted += (n - 1 - next) / step + 1;
      i = next < i ? next : i;
    }

  size_t k = 0, m = 0;
  while (i < n)
    {
      if (k + n_kept > ROOM)
        {
          write_events (t, r, end, m);
          k = m = 0;
        }
      const uint64_t here = place_of (&on, i);
      size_t         to   = n;
      for (size_t c = 0; c < n_kept; c++)
        {
          kept_t *q = &kept[c];
          if (q->next == i)
            {
              r[k++] = (dp_tlm_rec_t){ here, (float)row[i * n_id + q->col],
                                       q->id, 0 };
              q->next += q->decim;
            }
          to = q->next < to ? q->next : to;
        }
      end[m++] = (uint16_t)k;
      i        = to;
    }
  if (m)
    write_events (t, r, end, m);
}

void
dp_tlm_events (dp_tlm_t *t, const dp_tlm_event_t *ev, const int32_t *id,
               size_t n_id, const size_t *at, const double *row, size_t n)
{
  if (!t || n_id > DP_TLM_MAX_COLUMNS)
    return;
  for (size_t i = 0; i < n; i += DP_TLM_ROWS)
    {
      const size_t m = n - i < DP_TLM_ROWS ? n - i : DP_TLM_ROWS;
      if (!quiet_stretch (t, ev, id, n_id, at + i, row + i * n_id, m))
        stretch (t, ev, id, n_id, at + i, row + i * n_id, m);
    }
}

dp_tlm_want_t
dp_tlm_want_ (const dp_tlm_t *t, const dp_tlm_event_t *ev, size_t at, size_t n,
              const int32_t *id, size_t n_id, unsigned now)
{
  const dp_tlm_enable_t *e = &t->enables[ev->enable];
  dp_tlm_want_t          w = { at, DP_TLM_ROWS, now, 0, 0 };
  /* Each event; also where the index went back. */
  if (at >= n || !ev->own || !e->due
      || (e->map ? e->map[at] : e->first + at) < e->n)
    return w;
  w.rows = 1;
  if (e->map)
    while (w.from < n && e->map[w.from] < e->due)
      w.from++;
  else if (e->due > e->first + at)
    w.from = e->due - e->first < n ? (size_t)(e->due - e->first) : n;
  for (size_t i = 0; i < n_id; i++)
    if ((uint32_t)id[i] < DP_TLM_MAX_PROBES && t->probes[id[i]].window)
      {
        const unsigned bit = 1u << i;
        w.flags = t->probes[id[i]].window->last != 0.0f ? w.flags | bit
                                                        : w.flags & ~bit;
      }
  return w;
}

/* The furthest sample known to be taken, for the events of enable `on`: the
 * latest block's first, or the last one its object has taken since. The
 * block's own events are anyone's, so there every object's count answers. */
static uint64_t
reached (const dp_tlm_t *t, uint32_t on)
{
  uint64_t end = t->enables[0].n;
  for (uint32_t i = 1; i < t->n_enables; i++)
    {
      const dp_tlm_enable_t *e = &t->enables[i];
      if ((on == 0 || on == i) && e->seen == t->stamps && e->next > end)
        end = e->next - 1;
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
      if (!p->window || p->window->events == 0
          || p->window->samplers == DP_TLM_NEXT)
        continue;
      if (p->window->samplers == DP_TLM_CHANGE)
        {
          /* Any object's count: its own event may not have come for long. */
          const uint64_t end = reached (t, 0);
          if (end > p->window->due)
            put_change (t, p, end, p->window->owed);
          else if (p->window->owed)
            put_change (t, p, p->window->due, 1);
        }
      else if (p->window->due <= reached (t, p->enable))
        close_window (t, p);
    }
}

void
dp_tlm_restate (dp_tlm_t *t)
{
  if (!t)
    return;
  for (uint32_t i = 0; i < t->n_probes; i++)
    if (t->probes[i].window && t->probes[i].window->samplers == DP_TLM_CHANGE)
      t->probes[i].window->events = 0;
  for (uint32_t i = 0; i < t->n_enables; i++)
    t->enables[i].due = 0;
}

/* The DP_TLM_LAST | ... of a list like "min,max"; 0 if it is not one. Next and
   change stand alone: each writes under the probe's own name, as last does. */
static uint32_t
parse_samplers (const char *s)
{
  if (!s)
    return DP_TLM_LAST;
  if (strcmp (s, "next") == 0)
    return DP_TLM_NEXT;
  if (strcmp (s, "change") == 0)
    return DP_TLM_CHANGE;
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
  uint32_t       hits = 0, extra = 0, states = 0;
  for (uint32_t i = 0; i < n_probes; i++)
    {
      hit[i] = dp_tlm_name_under (t->probes[i].name, name)
               && t->probes[i].kind != DP_TLM_KIND_SAMPLER
               && (t->probes[i].kind != DP_TLM_KIND_STATE
                   || strcmp (t->probes[i].name, name) == 0);
      /* A state under the prefix is there, and stays on change. */
      if (!hit[i] && t->probes[i].kind == DP_TLM_KIND_STATE
          && dp_tlm_name_under (t->probes[i].name, name))
        states++;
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
          if (id >= 0 && t->probes[id].kind != DP_TLM_KIND_SAMPLER)
            return DP_ERR_INVALID; /* an object has a probe of that name */
          extra += id < 0;
        }
    }
  if (hits + states == 0 || extra > DP_TLM_MAX_PROBES - n_probes)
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
      want_anew (t, (int)p->enable);
      if (samples == 0 && p->kind != DP_TLM_KIND_STATE)
        {
          free (p->window);
          p->window = NULL;
          route (p);
          continue;
        }
      if (samples == 0 || want == DP_TLM_CHANGE)
        {
          on_change (p);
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
          t->probes[p->window->aux[k]].kind = DP_TLM_KIND_SAMPLER;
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
  uint32_t               s
      = w ? w->samplers & (DP_TLM_LAST | DP_TLM_NEXT | DP_TLM_CHANGE) : 0;
  uint64_t n = s && s != DP_TLM_CHANGE ? w->cadence : 0;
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
  if (id < 0 || decim == 0 || t->probes[id].kind == DP_TLM_KIND_SAMPLER)
    return DP_ERR_INVALID;
  t->probes[id].decim = decim;
  free (t->probes[id].window);
  t->probes[id].window = NULL;
  route (&t->probes[id]);
  want_anew (t, (int)t->probes[id].enable);
  return DP_OK;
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
  if (!recs || !caps || nbuf == 0)
    return;
  if (nbuf > DP_TLM_MAX_PROBES)
    nbuf = DP_TLM_MAX_PROBES;
  /* On the heap: a reader's thread may have a small stack. */
  size_t *written = (size_t *)dp_xcalloc (nbuf, sizeof *written);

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
  free (written);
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
      if (at < index[0])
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
