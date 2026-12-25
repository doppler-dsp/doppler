

# File viterbi\_core.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**viterbi**](dir_63cd492a1a551091390943fc51915433.md) **>** [**viterbi\_core.h**](viterbi__core_8h.md)

[Go to the documentation of this file](viterbi__core_8h.md)


```C++

#ifndef DP_VITERBI_CORE_H
#define DP_VITERBI_CORE_H

#include "doppler/clib_common.h"
#include "doppler/jm_perf.h"
#include "doppler/conv/conv_core.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
  dp_conv_code_t code;   
  size_t      depth;  
  uint32_t    nstate; 
  float   *pm;   
  float   *pm2;  
  uint8_t *dec;  
  size_t   head; 
  size_t   fill; 
  unsigned phase; 
  /* Derived once: for each state, its two predecessors and their output
     words. The butterfly -- predecessors (ns << 1) & mask and | 1, both on
     the same input bit ns >> (k-2) -- holds for every k. */
  uint32_t *pred0; 
  uint32_t *pred1; 
  unsigned *out0;  
  unsigned *out1;  
  unsigned *inbit; 
/*<<property_struct_fields>>*/
} dp_viterbi_state_t;

dp_viterbi_state_t *dp_viterbi_create(const uint32_t *poly, size_t poly_len, uint32_t k, uint32_t invert, size_t depth, uint32_t punct_period, uint32_t punct_mask);

void dp_viterbi_destroy(dp_viterbi_state_t *state);

void dp_viterbi_reset(dp_viterbi_state_t *state);

size_t dp_viterbi_decode_max_out (const dp_viterbi_state_t *state, size_t n_in);

size_t dp_viterbi_decode(dp_viterbi_state_t *state, const float *in, size_t n_in, uint8_t *out, size_t max_out);

/* ── hand-owned: the surface jm does not declare ───────────────────────────
 *
 * jm declares the lifecycle and `decode` from objects/viterbi.toml. What
 * follows is this component's own C API — the dp_conv_code_t constructor its
 * internal callers use, node synchronization, and the state triplet (which
 * is hand-written per docs/design/state-serialization.md; the manifest's
 * `serializable` flag generates the PYTHON side over it).
 */

dp_viterbi_state_t *dp_viterbi_create_code (const dp_conv_code_t *c, size_t depth);

const dp_conv_code_t *dp_viterbi_code (const dp_viterbi_state_t *s);

size_t dp_viterbi_depth (const dp_viterbi_state_t *s);

/* ── node synchronization ────────────────────────────────────────────── */

typedef struct
{
  unsigned phase;   
  size_t   errors;  
  size_t   next;    
  size_t   symbols; 
  size_t   margin;  
} dp_node_sync_t;

size_t dp_node_sync_score (dp_viterbi_state_t *v, const float *llr, size_t n_llr);

size_t dp_node_sync_scored_symbols (const dp_viterbi_state_t *v, size_t n_llr);

int dp_node_sync_scan (dp_viterbi_state_t *v, const float *llr, size_t n_llr,
                    dp_node_sync_t *out);

/* ── the state bytes interface ───────────────────────────────────────────
 *
 * The decoder carries running state across calls — a path metric per state,
 * the traceback ring, and where the ring is — so it speaks the standard
 * bytes interface like every other stateful object in the tree. A decoder
 * sits inside a chain (behind the receiver, in front of the R-S decoder),
 * and one link that cannot be checkpointed is enough to make the chain
 * un-resumable. See docs/design/state-serialization.md.
 */

#define DP_VITERBI_STATE_MAGIC DP_FOURCC ('V', 'T', 'R', 'B')
#define DP_VITERBI_STATE_VERSION 2u

size_t dp_viterbi_state_bytes (const dp_viterbi_state_t *s);

void dp_viterbi_get_state (const dp_viterbi_state_t *s, void *blob);

int dp_viterbi_set_state (dp_viterbi_state_t *s, const void *blob);

#ifdef __cplusplus
}
#endif

#endif /* VITERBI_CORE_H */
```


