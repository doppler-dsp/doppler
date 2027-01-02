

# File dp\_tlm\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**dp\_tlm**](dir_6b0129a28aff69bb09c5c8857f722994.md) **>** [**dp\_tlm\_core.h**](dp__tlm__core_8h.md)

[Go to the documentation of this file](dp__tlm__core_8h.md)


```C++

#ifndef DP_TELEMETRY_H
#define DP_TELEMETRY_H

#include "doppler/buffer/buffer.h"
#include "doppler/clib_common.h" /* DP_OK, DP_ERR_INVALID */
#include "doppler/jm_perf.h"      /* JM_FORCEINLINE */

#include <string.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* 16-byte ring slots: sizeof(uint64_t)*2 per "complex sample" — exactly one
 * telemetry record each, buying the VM-mirrored contiguity, acquire/release
 * correctness and the dropped counter for free. */
DP_DECLARE_BUFFER (tlmr, uint64_t)


typedef struct
{
  uint64_t n;     
  float    value; 
  uint16_t probe; 
  uint16_t flags; 
} dp_tlm_rec_t;

typedef char dp_tlm_rec_fits_slot[sizeof (dp_tlm_rec_t)
                                          == 2 * sizeof (uint64_t)
                                      ? 1
                                      : -1];

#define DP_TLM_REC_DTYPE_JSON                                                 \
  "[[\"n\", \"<u8\"], [\"value\", \"<f4\"], [\"probe\", \"<u2\"], "         \
  "[\"flags\", \"<u2\"]]"

#define DP_TLM_MAX_PROBES 2048
#define DP_TLM_MAX_COLUMNS 512
#define DP_TLM_NAME_MAX 32
#define DP_TLM_MAX_ENABLES 512

typedef struct dp_tlm_lane dp_tlm_lane_t;

typedef struct
{
  uint64_t n;      
  uint64_t number; 
  uint64_t events; 
  uint64_t first;  
  uint64_t next;   
  uint64_t seen;   
  char     name[DP_TLM_NAME_MAX]; 
  const uint64_t *place; 
  const uint64_t *map;   
  uint64_t due;  
  uint64_t step; 
  int states;    
} dp_tlm_enable_t;

#define DP_TLM_KIND_SAMPLER 1
#define DP_TLM_KIND_STATE 2

typedef struct dp_tlm_window dp_tlm_window_t;

typedef struct
{
  char     name[DP_TLM_NAME_MAX]; 
  uint32_t decim;                 
  uint32_t phase;                 
  uint32_t every;                 
  uint16_t enable;                
  uint8_t  kind;                  
  uint8_t  routed;                
  uint64_t emitted;               
  dp_tlm_window_t *window;        
  uint64_t at;   
  uint64_t want; 
  dp_tlm_lane_t *lane; 
} dp_tlm_probe_t;

typedef struct dp_tlm_capture dp_tlm_capture_t;

typedef struct dp_tlm
{
  dp_tlmr_t     *ring;    
  uint64_t       stamps;  
  size_t         held;    
  uint32_t       n_probes; 
  uint32_t       n_enables; 
  dp_tlm_probe_t probes[DP_TLM_MAX_PROBES]; 
  dp_tlm_enable_t enables[DP_TLM_MAX_ENABLES]; 
  dp_tlm_capture_t *capture;
  int (*capture_drain) (dp_tlm_capture_t *);
} dp_tlm_t;

typedef dp_tlm_t dp_tlm_state_t;

dp_tlm_t *dp_tlm_create (size_t ring_records);

void dp_tlm_destroy (dp_tlm_t *t);

int dp_tlm_probe (dp_tlm_t *t, const char *name, uint32_t decim);

int dp_tlm_enable (dp_tlm_t *t, const char *name);

int dp_tlm_probe_on (dp_tlm_t *t, const char *name, uint32_t decim,
                     int enable);

int dp_tlm_probe_state (dp_tlm_t *t, const char *name, int enable);

int dp_tlm_name_join (char name[DP_TLM_NAME_MAX], const char *prefix,
                      const char *suffix);

int dp_tlm_probe_id (const dp_tlm_t *t, const char *name);

int dp_tlm_emit_checked (dp_tlm_t *t, int32_t id, double v);

int dp_tlm_set_decim (dp_tlm_t *t, const char *name, uint32_t decim);

enum
{
  DP_TLM_LAST   = 1,  
  DP_TLM_MIN    = 2,  
  DP_TLM_MAX    = 4,  
  DP_TLM_MEAN   = 8,  
  DP_TLM_NEXT   = 16, 
  DP_TLM_CHANGE = 32 
};

int dp_tlm_set_cadence (dp_tlm_t *t, const char *name, uint64_t samples,
                        const char *sampler);

uint64_t dp_tlm_cadence (const dp_tlm_t *t, int id, uint32_t *sampler);

int dp_tlm_name_under (const char *name, const char *prefix);

void dp_tlm_flush (dp_tlm_t *t);

const char *dp_tlm_probe_name (const dp_tlm_t *t, int id);

size_t dp_tlm_probe_count (const dp_tlm_t *t);

size_t dp_tlm_capacity (const dp_tlm_t *t);

int dp_tlm_probe_id_at (const dp_tlm_t *t, size_t i);

int dp_tlm_is_sampler_ (const dp_tlm_t *t, int id);

static inline int
dp_tlm_has_room_for (const dp_tlm_t *t, const dp_tlm_t *want)
{
  size_t       missing = 0;
  const size_t n       = dp_tlm_probe_count (want);
  for (size_t i = 0; i < n; i++)
    {
      const int id = dp_tlm_probe_id (t, dp_tlm_probe_name (want, (int)i));
      if (id < 0)
        missing++;
      else if (dp_tlm_is_sampler_ (t, id))
        return 0; /* the name is a cadence's sampler's: refused there too */
    }
  if (dp_tlm_probe_count (t) + missing > DP_TLM_MAX_PROBES)
    return 0;
  missing = 0;
  for (uint32_t i = 0; i < want->n_enables; i++)
    {
      uint32_t j = 0;
      while (j < t->n_enables
             && strcmp (t->enables[j].name, want->enables[i].name) != 0)
        j++;
      missing += j == t->n_enables;
    }
  return t->n_enables + missing <= DP_TLM_MAX_ENABLES;
}

size_t dp_tlm_block_bound (const dp_tlm_t *t, size_t block_samples);

void dp_tlm_hold (dp_tlm_t *t, size_t samples);

size_t dp_tlm_avail (const dp_tlm_t *t);

int dp_tlm_resize (dp_tlm_t *t, size_t records);

typedef struct
{
  uint64_t dropped;  
  uint64_t emitted;  
  size_t   capacity; 
  size_t   probes;   
} dp_tlm_stats_t;

dp_tlm_stats_t dp_tlm_stats (const dp_tlm_t *t);

size_t dp_tlm_read_max_out (dp_tlm_t *t);

size_t dp_tlm_read (dp_tlm_t *t, size_t n, dp_tlm_rec_t *out,
                    size_t max_out);

void dp_tlm_demux_counts (const dp_tlm_rec_t *recs, size_t n, size_t *counts,
                          size_t ncounts);

void dp_tlm_demux (const dp_tlm_rec_t *recs, size_t n, float *const *values,
                   uint64_t *const *index, const size_t *caps, size_t nbuf);

#define DP_TLM_NO_STAMP INT64_MIN

int dp_tlm_stamps (const dp_tlm_rec_t *recs, size_t n, const uint64_t *index,
                   const int64_t *ns, size_t n_blocks, double fs,
                   int64_t *out);

uint64_t dp_tlm_dropped (const dp_tlm_t *t);

uint64_t dp_tlm_emitted (const dp_tlm_t *t, int id);

static inline void
dp_tlm_set_now (dp_tlm_t *t, uint64_t n)
{
  if (!t)
    return;
  if (t->capture_drain)
    t->capture_drain (t->capture);
  t->enables[0].n = n;
  t->stamps++;
}

JM_FORCEINLINE void
dp_tlm_latch (dp_tlm_t *t, int32_t enable, uint64_t n)
{
  if (!t || enable <= 0 || enable >= DP_TLM_MAX_ENABLES)
    return;
  dp_tlm_enable_t *e = &t->enables[enable];
  e->number          = e->events++;
  e->n               = n;
}

void dp_tlm_sample_ (dp_tlm_t *t, dp_tlm_probe_t *p, uint64_t n, float v);

int dp_tlm_put_ (dp_tlm_t *t, int32_t id, uint64_t n, float v);

JM_FORCEINLINE int
dp_tlm_due_ (dp_tlm_t *t, int32_t id, float v, dp_tlm_rec_t *r)
{
  if ((uint32_t) id >= DP_TLM_MAX_PROBES)
    return 0;
  dp_tlm_probe_t *p = &t->probes[id];
  if (++p->phase < p->every)
    return 0;
  p->phase   = 0;
  uint64_t n = t->enables[0].n;
  if (JM_UNLIKELY (p->routed))
    {
      const dp_tlm_enable_t *e = &t->enables[p->enable];
      if (e->events)
        n = e->n;
      if (p->window)
        {
          /* Most reports of a probe on next end here. */
          if (n < p->want && n >= p->at)
            p->at = n;
          else
            dp_tlm_sample_ (t, p, n, v);
          return 0;
        }
      if (p->decim > 1 && e->number % p->decim != 0)
        return 0;
    }
  if (JM_UNLIKELY (p->lane != NULL))
    {
      (void) dp_tlm_put_ (t, id, n, v);
      return 0;
    }
  *r = (dp_tlm_rec_t){ n, v, (uint16_t) id, 0 };
  return 1;
}

JM_FORCEINLINE void
dp_tlm_emit (dp_tlm_t *t, int32_t id, double v)
{
  dp_tlm_rec_t r;
  if (t && dp_tlm_due_ (t, id, (float) v, &r)
      && dp_tlmr_write (t->ring, (const uint64_t *) &r, 1))
    t->probes[id].emitted++;
}

#ifndef DP_TLM_DISABLE
#define DP_TLM(ctx, id, v) dp_tlm_emit ((ctx), (id), (v))
#define DP_TLM_LATCH(ctx, enable, n) dp_tlm_latch ((ctx), (enable), (n))
#else
#define DP_TLM(ctx, id, v) ((void) 0)
#define DP_TLM_LATCH(ctx, enable, n) ((void) 0)
#endif

#define DP_TLM_OWN (-1)

typedef struct
{
  int32_t enable; 
  int32_t own;    
} dp_tlm_event_t;

int dp_tlm_event_attach (dp_tlm_event_t *ev, dp_tlm_t *t, int enable,
                         const char *prefix, const char *event);

void dp_tlm_event_restart (dp_tlm_t *t, const dp_tlm_event_t *ev);

JM_FORCEINLINE void
dp_tlm_event_block (dp_tlm_t *t, const dp_tlm_event_t *ev, uint64_t first,
                    const uint64_t *place)
{
#ifndef DP_TLM_DISABLE
  if (!t || !ev->own)
    return;
  dp_tlm_enable_t *e = &t->enables[ev->enable];
  e->seen  = t->stamps;
  e->next  = first;
  e->place = place;
#else
  (void) t;
  (void) ev;
  (void) first;
  (void) place;
#endif
}

void dp_tlm_event_take_ (dp_tlm_t *t, const dp_tlm_event_t *ev, size_t n);

JM_FORCEINLINE void
dp_tlm_event_take (dp_tlm_t *t, const dp_tlm_event_t *ev, size_t n)
{
#ifndef DP_TLM_DISABLE
  if (!t || !ev->own)
    return;
  dp_tlm_event_take_ (t, ev, n);
#else
  (void) t;
  (void) ev;
  (void) n;
#endif
}

JM_FORCEINLINE int
dp_tlm_event_due (const dp_tlm_t *t, const dp_tlm_event_t *ev, uint64_t last)
{
  const dp_tlm_enable_t *e = &t->enables[ev->enable];
  /* Before the latest event: the index went back, as in a recording that is
     played again. */
  return last >= e->due || last < e->n;
}

JM_FORCEINLINE int
dp_tlm_rows_due (const dp_tlm_t *t, const dp_tlm_event_t *ev, size_t at)
{
  const dp_tlm_enable_t *e = &t->enables[ev->enable];
  return !ev->own
         || dp_tlm_event_due (t, ev, e->map ? e->map[at] : e->first + at);
}

JM_FORCEINLINE void
dp_tlm_event_ask (dp_tlm_t *t, const dp_tlm_event_t *ev)
{
  if (t)
    t->enables[ev->enable].due = 0;
}

JM_FORCEINLINE void
dp_tlm_event_pass (dp_tlm_t *t, const dp_tlm_event_t *ev, size_t k, uint64_t n)
{
#ifndef DP_TLM_DISABLE
  if (!t || !ev->own)
    return;
  dp_tlm_enable_t *e = &t->enables[ev->enable];
  e->events += k;
  e->number = e->events - 1;
  e->n      = n > e->n ? n : e->n;
  if (e->seen != t->stamps || n >= e->next)
    e->next = n + 1;
  e->seen = t->stamps;
#else
  (void) t;
  (void) ev;
  (void) k;
  (void) n;
#endif
}

#define DP_TLM_ROWS 64

typedef struct
{
  size_t   from;  
  size_t   rows;  
  unsigned flags; 
  size_t   left;  
  size_t   last;  
} dp_tlm_want_t;

dp_tlm_want_t dp_tlm_want_ (const dp_tlm_t *t, const dp_tlm_event_t *ev,
                            size_t at, size_t n, const int32_t *id,
                            size_t n_id, unsigned now);

JM_FORCEINLINE dp_tlm_want_t
dp_tlm_want (const dp_tlm_t *t, const dp_tlm_event_t *ev, size_t at, size_t n,
             const int32_t *id, size_t n_id, unsigned now)
{
#ifndef DP_TLM_DISABLE
  if (t)
    return dp_tlm_want_ (t, ev, at, n, id, n_id, now);
#endif
  (void) t;
  (void) ev;
  (void) at;
  (void) id;
  (void) n_id;
  {
    dp_tlm_want_t w = { n, DP_TLM_ROWS, now, 0, 0 };
    return w;
  }
}

JM_FORCEINLINE int
dp_tlm_wanted (dp_tlm_want_t *w, size_t at, unsigned flags)
{
  if (at >= w->from || flags != w->flags)
    return 1;
  w->left++;
  w->last = at;
  return 0;
}

JM_FORCEINLINE void
dp_tlm_left (dp_tlm_t *t, const dp_tlm_event_t *ev, dp_tlm_want_t *w)
{
  if (t && w->left)
    {
      const dp_tlm_enable_t *e = &t->enables[ev->enable];
      dp_tlm_event_pass (t, ev, w->left,
                         e->map ? e->map[w->last] : e->first + w->last);
    }
  w->left = 0;
}

void dp_tlm_restate (dp_tlm_t *t);

void dp_tlm_events (dp_tlm_t *t, const dp_tlm_event_t *ev, const int32_t *id,
                    size_t n_id, const size_t *at, const double *row,
                    size_t n);

#ifdef __cplusplus
}
#endif

#endif /* DP_TELEMETRY_H */
```


