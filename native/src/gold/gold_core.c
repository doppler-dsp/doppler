#include "doppler/gold/gold_core.h"
#include "doppler/pn/pn_core.h" /* dp_pn_register_mask: one register convention */

/*
 * CCSDS Command Link Gold Code Generator (CCSDS 415.0-G-1 5.2.2.4).
 *
 * Two `length`-bit Fibonacci LFSRs free-run in lock-step; each chip is the
 * XOR of both registers' current top bit (stage `length`). Both shift left
 * by one bit per chip: feedback = parity of the tapped stages (read before
 * the shift), entering at stage 1 (bit 0); the old top bit is discarded
 * after being read. With primitive taps this gives period 2^length - 1 per
 * register, and the CCSDS-fixed (taps_a, taps_b) pair is a genuine
 * "preferred pair" — the XOR family has a strict three-valued
 * autocorrelation/cross-correlation set (verified in
 * native/tests/gold/test_gold_core.c). Output chips are 0/1 (uint8); map to ±1
 * downstream.
 */

dp_gold_state_t *
dp_gold_create (uint64_t taps_a, uint64_t seed_a, uint64_t taps_b,
                uint64_t seed_b, uint32_t length)
{
  /* All-zero register is a fixed point; register holds up to 64 bits. Each
     MASKED seed is what fills its register: a non-zero multiple of 2^length
     empties it, and the code is then the other register alone
     (doppler#1640). */
  if (length == 0 || length > 64
      || (seed_a & dp_pn_register_mask (length)) == 0
      || (seed_b & dp_pn_register_mask (length)) == 0)
    return NULL;
  dp_gold_state_t *obj = calloc (1, sizeof (*obj));
  if (!obj)
    return NULL;
  obj->mask   = dp_pn_register_mask (length);
  obj->taps_a = taps_a & obj->mask;
  obj->taps_b = taps_b & obj->mask;
  obj->seed_a = seed_a & obj->mask;
  obj->seed_b = seed_b & obj->mask;
  obj->reg_a  = obj->seed_a;
  obj->reg_b  = obj->seed_b;
  obj->length = length;
  return obj;
}

void
dp_gold_destroy (dp_gold_state_t *state)
{
  free (state);
}

void
dp_gold_reset (dp_gold_state_t *state)
{
  state->reg_a = state->seed_a;
  state->reg_b = state->seed_b;
}

/* ── Serializable state — standard envelope (see dp_state.h) ────────────────
 * Only the running LFSR registers; taps / seeds / mask / length are config
 * restored by create(). */

size_t
dp_gold_state_bytes (const dp_gold_state_t *state)
{
  (void)state;
  return sizeof (dp_state_hdr_t) + 2 * sizeof (uint64_t);
}

void
dp_gold_get_state (const dp_gold_state_t *state, void *blob)
{
  dp_writer_t w = dp_writer_init (blob, dp_gold_state_bytes (state));
  dp_w_hdr (&w, DP_GOLD_STATE_MAGIC, DP_GOLD_STATE_VERSION,
            dp_gold_state_bytes (state));
  dp_w_u64 (&w, state->reg_a);
  dp_w_u64 (&w, state->reg_b);
}

int
dp_gold_set_state (dp_gold_state_t *state, const void *blob)
{
  int rc = dp_state_validate (blob, dp_gold_state_bytes (state),
                              DP_GOLD_STATE_MAGIC, DP_GOLD_STATE_VERSION);
  if (rc != DP_OK)
    return rc;
  dp_reader_t r = dp_reader_init (blob, dp_gold_state_bytes (state));
  r.off         = sizeof (dp_state_hdr_t);
  uint64_t a    = dp_r_u64 (&r);
  uint64_t b    = dp_r_u64 (&r);
  /* A register this configuration cannot hold is refused (doppler#2641). A
     live register never holds a bit above the length -- the generator masks
     every shift -- so one that does was not made by this configuration. Zero
     is a fixed point that leaves the other register's m-sequence alone (the
     #1640 case). A register whose taps include the top stage (bit length-1)
     steps by a bijection that fixes zero, so it is zero exactly when its
     seed is: create() requires a non-zero seed, and a view's constructor may
     load a zero one (Gold3gpp's x2 at c_init = 0). Taps without the top
     stage are not invertible, and a seed create() accepts can shift down to
     zero (taps 1 on 10 bits from 1 << 9 does in one step), so for that
     register zero is a state its own blob must restore. */
  const uint64_t top = (uint64_t)1 << (state->length - 1u);
  if (((state->taps_a & top) && (a == 0) != (state->seed_a == 0))
      || (a & ~state->mask)
      || ((state->taps_b & top) && (b == 0) != (state->seed_b == 0))
      || (b & ~state->mask))
    return DP_ERR_INVALID;
  state->reg_a = a;
  state->reg_b = b;
  return DP_OK;
}

size_t
dp_gold_generate_max_out (dp_gold_state_t *state)
{
  (void)state;
  return 0; /* output length is the caller-requested n */
}

size_t
dp_gold_generate (dp_gold_state_t *state, size_t n, uint8_t *out,
                  size_t max_out)
{
  /* Emission stops at the caller's capacity (jm gh-138). */
  if (n > max_out)
    n = max_out;
  uint64_t       a      = state->reg_a;
  uint64_t       b      = state->reg_b;
  const uint64_t taps_a = state->taps_a;
  const uint64_t taps_b = state->taps_b;
  const uint64_t mask   = state->mask;
  const uint32_t top    = state->length - 1u;
  for (size_t i = 0; i < n; i++)
    {
      out[i]        = (uint8_t)(((a >> top) ^ (b >> top)) & 1u);
      uint64_t fb_a = (uint64_t)__builtin_parityll (a & taps_a);
      uint64_t fb_b = (uint64_t)__builtin_parityll (b & taps_b);
      a             = ((a << 1) | fb_a) & mask;
      b             = ((b << 1) | fb_b) & mask;
    }
  state->reg_a = a;
  state->reg_b = b;
  return n;
}
