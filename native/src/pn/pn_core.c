#include "doppler/pn/pn_core.h"

/*
 * Galois LFSR PN-sequence generator.
 *
 * The register holds `length` bits; `poly` is the Galois tap mask. Each step
 * emits the LSB, shifts right, and XORs `poly` when the emitted bit was 1.
 * With a primitive `poly` and length L this produces a maximal sequence of
 * period 2^L - 1. Output chips are 0/1 (uint8); map to ±1 downstream.
 */

dp_pn_state_t *
dp_pn_create (uint64_t poly, uint64_t seed, uint32_t length, int lfsr)
{
  /* All-zero register is a fixed point; register holds up to 64 bits. The
     MASKED seed is what fills it: 128 on 7 bits is non-zero and empties it
     (doppler#1640), so the check is on what the register would hold. */
  if (length == 0 || length > 64 || (seed & dp_pn_register_mask (length)) == 0)
    return NULL;
  dp_pn_state_t *obj = calloc (1, sizeof (*obj));
  if (!obj)
    return NULL;
  obj->mask     = dp_pn_register_mask (length);
  obj->poly     = poly & obj->mask;
  obj->seed     = seed & obj->mask;
  obj->reg      = obj->seed;
  obj->kind     = (lfsr == DP_PN_FIBONACCI) ? DP_PN_FIBONACCI : DP_PN_GALOIS;
  obj->topshift = length - 1u;
  if (obj->kind == DP_PN_FIBONACCI)
    {
      /* Fibonacci feedback taps = the canonical primitive polynomial's
       * x^0..x^{n-1} terms, recovered from the Galois rep: x^0, plus an
       * inner x^{j+1} for each Galois tap bit j (the bit at length-1 is the
       * x^n feedback and is masked off). Same polynomial → same period. */
      uint64_t taps = 1u; /* x^0 */
      for (uint32_t j = 0; j + 1 < length; j++)
        if ((obj->poly >> j) & 1u)
          taps |= (uint64_t)1 << (j + 1);
      obj->fib_taps = taps & obj->mask;
    }
  return obj;
}

dp_pn_state_t *
dp_pn_create_mls (uint64_t poly, uint64_t seed, uint32_t length, int lfsr)
{
  /* poly 0 is "the maximal-length polynomial for this register" (#191), the
     resolution dp_wfm_synth_create() and dp_wfm_seq_pn_create() make before
     they call dp_pn_create(), which takes the mask verbatim. dp_pn_mls_poly()
     is 0 outside 2..64, so a width with no m-sequence keeps poly 0 and is
     built exactly as dp_pn_create() builds it. */
  return dp_pn_create (poly ? poly : dp_pn_mls_poly (length), seed, length,
                       lfsr);
}

void
dp_pn_destroy (dp_pn_state_t *state)
{
  free (state);
}

void
dp_pn_reset (dp_pn_state_t *state)
{
  state->reg = state->seed;
}

/* ── Serializable state — standard envelope (see dp_state.h) ────────────────
 * Only the running LFSR register; poly / seed / mask / kind / fib_taps /
 * topshift are config restored by create(). */

size_t
dp_pn_state_bytes (const dp_pn_state_t *state)
{
  (void)state;
  return sizeof (dp_state_hdr_t) + sizeof (uint64_t);
}

void
dp_pn_get_state (const dp_pn_state_t *state, void *blob)
{
  dp_writer_t w = dp_writer_init (blob, dp_pn_state_bytes (state));
  dp_w_hdr (&w, DP_PN_STATE_MAGIC, DP_PN_STATE_VERSION,
            dp_pn_state_bytes (state));
  dp_w_u64 (&w, state->reg);
}

int
dp_pn_set_state (dp_pn_state_t *state, const void *blob)
{
  int rc = dp_state_validate (blob, dp_pn_state_bytes (state),
                              DP_PN_STATE_MAGIC, DP_PN_STATE_VERSION);
  if (rc != DP_OK)
    return rc;
  dp_reader_t r = dp_reader_init (blob, dp_pn_state_bytes (state));
  r.off         = sizeof (dp_state_hdr_t);
  uint64_t reg  = dp_r_u64 (&r);
  /* A register this configuration cannot hold is refused (doppler#2641): a
     bit above the length would shift into the Fibonacci sequence, whose step
     never masks, and zero is refused where a live register never reaches it.
     That is everywhere but a Galois poly without the x^length term (bit
     length-1): its step is not invertible, so a seed create() accepts can
     still run down to zero -- poly 3 on 4 bits takes 7 there in one step,
     and poly 0 (no feedback, which create() takes verbatim) shifts any seed
     out. Its own blob must restore, so zero is a state it can hold. With
     the x^length term the Galois step is a bijection on the non-zero
     states, and the Fibonacci step always feeds x^0 back, so neither can
     reach zero from the non-zero seed create() requires. */
  const int zero_ok = state->kind == DP_PN_GALOIS
                      && !((state->poly >> state->topshift) & 1u);
  if ((reg == 0 && !zero_ok) || (reg & ~state->mask))
    return DP_ERR_INVALID;
  state->reg = reg;
  return DP_OK;
}

size_t
dp_pn_generate_max_out (dp_pn_state_t *state)
{
  (void)state;
  return 0; /* output length is the caller-requested n */
}

size_t
dp_pn_generate (dp_pn_state_t *state, size_t n, uint8_t *out, size_t max_out)
{
  /* Emission stops at the caller's capacity (jm gh-138). */
  if (n > max_out)
    n = max_out;
  uint64_t       reg  = state->reg;
  const uint64_t poly = state->poly;
  const uint64_t mask = state->mask;
  if (state->kind == DP_PN_FIBONACCI)
    {
      const uint64_t taps = state->fib_taps;
      const uint32_t top  = state->topshift;
      for (size_t i = 0; i < n; i++)
        {
          out[i]      = (uint8_t)(reg & 1u);
          uint64_t fb = (uint64_t)__builtin_parityll (reg & taps);
          reg         = (reg >> 1) | (fb << top);
        }
    }
  else
    {
      for (size_t i = 0; i < n; i++)
        {
          uint8_t bit = (uint8_t)(reg & 1u);
          reg >>= 1;
          if (bit)
            reg ^= poly;
          reg &= mask;
          out[i] = bit;
        }
    }
  state->reg = reg;
  return n;
}
