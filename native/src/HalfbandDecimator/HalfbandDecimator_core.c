#include "doppler/HalfbandDecimator/HalfbandDecimator_core.h"

dp_HalfbandDecimator_state_t *
dp_HalfbandDecimator_create (const float *h, size_t h_len)
{
  /* hbdecim, the primitive underneath, still takes (len, ptr) -- it and its
     two siblings are the only creates in the tree that do. Swapping here
     rather than there keeps this change to the jm object's own face; the
     types differ, so a call that gets the order wrong does not compile. */
  return dp_hbdecim_create (h_len, h);
}

void
dp_HalfbandDecimator_destroy (dp_HalfbandDecimator_state_t *state)
{
  dp_hbdecim_destroy (state);
}

void
dp_HalfbandDecimator_reset (dp_HalfbandDecimator_state_t *state)
{
  dp_hbdecim_reset (state);
}

/* Serializable state — forwarded to the hbdecim leaf (this type is a typedef
 * alias for dp_hbdecim_state_t), so the blob carries the leaf's HBDC envelope.
 */

size_t
dp_HalfbandDecimator_state_bytes (const dp_HalfbandDecimator_state_t *state)
{
  return dp_hbdecim_state_bytes (state);
}

void
dp_HalfbandDecimator_get_state (const dp_HalfbandDecimator_state_t *state,
                                void                               *blob)
{
  dp_hbdecim_get_state (state, blob);
}

int
dp_HalfbandDecimator_set_state (dp_HalfbandDecimator_state_t *state,
                                const void                   *blob)
{
  return dp_hbdecim_set_state (state, blob);
}

size_t
dp_HalfbandDecimator_execute_max_out (dp_HalfbandDecimator_state_t *state,
                                      size_t                        x_len)
{
  /* One output per input pair, plus at most one sample held from the last
     call: (x_len + held) / 2 <= (x_len + 1) / 2. */
  (void)state;
  return (x_len + 1) / 2;
}

size_t
dp_HalfbandDecimator_execute (dp_HalfbandDecimator_state_t *state,
                              const float _Complex *x, size_t x_len,
                              float _Complex *out, size_t max_out)
{
  /* The leaf already clamps; hand it the caller's real capacity instead
     of the fixed cap (jm gh-138). */
  return dp_hbdecim_execute (state, x, x_len, out, max_out);
}

double
dp_HalfbandDecimator_get_rate (const dp_HalfbandDecimator_state_t *state)
{
  return dp_hbdecim_get_rate (state);
}

size_t
dp_HalfbandDecimator_get_num_taps (const dp_HalfbandDecimator_state_t *state)
{
  return dp_hbdecim_get_num_taps (state);
}
