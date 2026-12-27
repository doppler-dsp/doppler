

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

#define DP_TLM_UNPLACED UINT64_MAX

typedef char dp_tlm_rec_fits_slot[sizeof (dp_tlm_rec_t)
                                          == 2 * sizeof (uint64_t)
                                      ? 1
                                      : -1];

#define DP_TLM_REC_DTYPE_JSON                                                 \
  "[[\"n\", \"<u8\"], [\"value\", \"<f4\"], [\"probe\", \"<u2\"], "         \
  "[\"flags\", \"<u2\"]]"

#define DP_TLM_MAX_PROBES 512
#define DP_TLM_NAME_MAX 32
#define DP_TLM_MAX_ENABLES 128
#define DP_TLM_MAX_CARRIES 4

typedef struct
{
  int64_t  n;        
  uint32_t frac;     
  uint32_t unplaced; 
} dp_tlm_at_t;

typedef dp_tlm_at_t (*dp_tlm_carry_fn) (const void *owner, dp_tlm_at_t at);

typedef struct
{
  uint64_t n;        
  uint64_t number;   
  uint64_t events;   
  uint32_t n_carry;  
  struct
  {
    dp_tlm_carry_fn fn;    
    const void     *owner; 
  } carry[DP_TLM_MAX_CARRIES]; 
  double delay;                 
  char   name[DP_TLM_NAME_MAX]; 
} dp_tlm_enable_t;

typedef struct dp_tlm_window dp_tlm_window_t;

typedef struct
{
  char     name[DP_TLM_NAME_MAX]; 
  uint32_t decim;                 
  uint32_t phase;                 
  uint32_t every;                 
  uint16_t enable;                
  uint8_t  derived;               
  uint8_t  routed;                
  uint64_t emitted;               
  dp_tlm_window_t *window;        
} dp_tlm_probe_t;

typedef struct dp_tlm_count dp_tlm_count_t;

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
  dp_tlm_count_t *counts;   
  uint64_t        unplaced; 
} dp_tlm_t;

typedef dp_tlm_t dp_tlm_state_t;

dp_tlm_t *dp_tlm_create (size_t ring_records);

void dp_tlm_destroy (dp_tlm_t *t);

int dp_tlm_probe (dp_tlm_t *t, const char *name, uint32_t decim);

int dp_tlm_enable (dp_tlm_t *t, const char *name);

int dp_tlm_probe_on (dp_tlm_t *t, const char *name, uint32_t decim,
                     int enable);

int dp_tlm_enable_carry (dp_tlm_t *t, int enable, dp_tlm_carry_fn fn,
                         const void *owner);

int dp_tlm_enable_delay (dp_tlm_t *t, int enable, double samples);

int dp_tlm_enable_restart (dp_tlm_t *t, int enable, uint64_t first);

int dp_tlm_name_join (char name[DP_TLM_NAME_MAX], const char *prefix,
                      const char *suffix);

int dp_tlm_probe_id (const dp_tlm_t *t, const char *name);

int dp_tlm_emit_checked (dp_tlm_t *t, int32_t id, double v);

int dp_tlm_set_decim (dp_tlm_t *t, const char *name, uint32_t decim);

enum
{
  DP_TLM_LAST = 1, 
  DP_TLM_MIN  = 2, 
  DP_TLM_MAX  = 4, 
  DP_TLM_MEAN = 8  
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

size_t dp_tlm_placed (const dp_tlm_rec_t *recs, size_t n, dp_tlm_rec_t *out);

size_t dp_tlm_read_placed (dp_tlm_t *t, size_t n, dp_tlm_rec_t *out,
                           size_t max_out);

uint64_t dp_tlm_unplaced (const dp_tlm_t *t);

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
dp_tlm_latch (dp_tlm_t *t, int32_t enable, dp_tlm_at_t at)
{
  if (!t || enable <= 0 || enable >= DP_TLM_MAX_ENABLES)
    return;
  dp_tlm_enable_t *e = &t->enables[enable];
  e->number          = e->events++;
  for (uint16_t i = 0; i < e->n_carry && !at.unplaced; i++)
    at = e->carry[i].fn (e->carry[i].owner, at);
  e->n = !at.unplaced && at.n >= 0 ? (uint64_t)at.n : DP_TLM_UNPLACED;
}

void dp_tlm_sample_ (dp_tlm_t *t, dp_tlm_probe_t *p, uint64_t n, float v);

JM_FORCEINLINE void
dp_tlm_emit (dp_tlm_t *t, int32_t id, double v)
{
  if (!t || (uint32_t) id >= DP_TLM_MAX_PROBES)
    return;
  dp_tlm_probe_t *p = &t->probes[id];
  if (++p->phase < p->every)
    return;
  p->phase   = 0;
  uint64_t n = t->enables[0].n;
  if (JM_UNLIKELY (p->routed))
    {
      const dp_tlm_enable_t *e = &t->enables[p->enable];
      if (p->window)
        {
          dp_tlm_sample_ (t, p, e->n, (float) v);
          return;
        }
      if (p->decim > 1 && e->number % p->decim != 0)
        return;
      n = e->n;
    }
  dp_tlm_rec_t r = { n, (float) v, (uint16_t) id, 0 };
  if (dp_tlmr_write (t->ring, (const uint64_t *) &r, 1))
    p->emitted++;
}

#define DP_TLM_COUNT_SPANS 64

typedef struct
{
  int64_t  own; 
  uint64_t n;   
} dp_tlm_span_t;

struct dp_tlm_count
{
  const dp_tlm_t *tlm;   
  int64_t         taken; 
  uint64_t        seen;  
  size_t          n;     
  int             lost;  
  dp_tlm_count_t *next;  
  char            name[DP_TLM_NAME_MAX];    
  dp_tlm_span_t   span[DP_TLM_COUNT_SPANS]; 
};

dp_tlm_count_t *dp_tlm_count (dp_tlm_t *t, const char *prefix, uint64_t start);

void dp_tlm_count_restart (dp_tlm_count_t *c, uint64_t start);

void dp_tlm_count_renumber_ (dp_tlm_count_t *c);

JM_FORCEINLINE int64_t
dp_tlm_count_take (dp_tlm_count_t *c, size_t n)
{
  if (!c)
    return 0;
  if (c->seen != c->tlm->stamps)
    dp_tlm_count_renumber_ (c);
  const int64_t own = c->taken;
  c->taken += (int64_t)n;
  return own;
}

dp_tlm_at_t dp_tlm_count_carry (const void *count, dp_tlm_at_t at);

#ifndef DP_TLM_DISABLE
#define DP_TLM(ctx, id, v) dp_tlm_emit ((ctx), (id), (v))
#define DP_TLM_LATCH(ctx, enable, ...)                                        \
  dp_tlm_latch ((ctx), (enable), (__VA_ARGS__))
#define DP_TLM_TAKE(count, n) dp_tlm_count_take ((count), (n))
#else
#define DP_TLM(ctx, id, v) ((void) 0)
#define DP_TLM_LATCH(ctx, enable, ...) ((void) 0)
#define DP_TLM_TAKE(count, n) ((int64_t) 0)
#endif

#ifdef __cplusplus
}
#endif

#endif /* DP_TELEMETRY_H */
```


