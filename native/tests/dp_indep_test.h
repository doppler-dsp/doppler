/**
 * @file dp_indep_test.h
 * @brief Independent data and noise for a harness whose seeds are trials.
 *
 * dp_tx_test.h sends one 15-bit MLS, so two seeds are two offsets into the
 * same 32767 symbols, and dp_rng_test.h's noise is a 32-bit xorshift whose
 * streams can overlap too. A run that counts each seed as an independent
 * trial needs neither: here the symbols and the noise both come from
 * dp_awgn (xoshiro256++), and dp_tx_shape() does the shaping.
 *
 * **Seeds can still collide.** dp_awgn expands a seed with SplitMix64, whose
 * state advances by one constant a word. Two seeds k steps of that constant
 * apart, |k| from 1 to 3, share 4 - |k| of their four state words. So a
 * harness checks EVERY seed it uses, all pairs, with dp_indep_seeds_ok()
 * before it runs; `seed ^ constant` is a step apart whenever the two share
 * no set bits.
 *
 * Independence beyond that rests on the random-start assumption: dp_awgn has
 * no jump function.
 *
 * Needs awgn at link only where the generating functions are called.
 */
#ifndef DP_INDEP_TEST_H
#define DP_INDEP_TEST_H

#include "doppler/awgn/awgn_core.h"
#include "dp_tx_test.h"

/** @brief SplitMix64's state step. */
#define DP_INDEP_SPLITMIX_STEP 0x9e3779b97f4a7c15ull

/** @brief 1 when two seeds are equal or 1 to 3 SplitMix64 steps apart. */
static inline int
dp_indep_seeds_collide (uint64_t a, uint64_t b)
{
  for (uint64_t k = 0; k <= 3u; k++)
    if (b - a == k * DP_INDEP_SPLITMIX_STEP
        || a - b == k * DP_INDEP_SPLITMIX_STEP)
      return 1;
  return 0;
}

/** @brief 1 when no two of the @p n seeds collide. */
static inline int
dp_indep_seeds_ok (const uint64_t *seed, size_t n)
{
  for (size_t i = 0; i < n; i++)
    for (size_t j = i + 1; j < n; j++)
      if (dp_indep_seeds_collide (seed[i], seed[j]))
        return 0;
  return 1;
}

/** @brief `n` symbols, each -1 or +1 with equal odds, from @p seed.
 *  @return 0, or -1 when the generator could not be made. */
static inline int
dp_indep_symbols (int8_t *out, size_t n, uint64_t seed)
{
  dp_awgn_state_t *g = dp_awgn_create (seed, 1.0f);
  if (!g)
    return -1;
  float _Complex v[256];
  for (size_t k = 0; k < n;)
    {
      size_t got = dp_awgn_generate (g, 256, v, 256);
      for (size_t i = 0; i < got && k < n; i++)
        out[k++] = crealf (v[i]) < 0.0f ? (int8_t)-1 : (int8_t)1;
    }
  dp_awgn_destroy (g);
  return 0;
}

/** @brief Add complex noise of total power sigma^2 from @p seed.
 *  @return 0, or -1 when the generator could not be made. */
static inline int
dp_indep_noise (float _Complex *x, size_t n, double sigma, uint64_t seed)
{
  /* dp_awgn's amplitude is per component */
  dp_awgn_state_t *g
      = dp_awgn_create (seed, (float)(sigma / 1.41421356237309504880));
  if (!g)
    return -1;
  float _Complex v[256];
  for (size_t i = 0; i < n;)
    {
      size_t want = n - i < 256 ? n - i : 256;
      size_t got  = dp_awgn_generate (g, want, v, 256);
      for (size_t k = 0; k < got; k++)
        x[i++] += v[k];
    }
  dp_awgn_destroy (g);
  return 0;
}

#endif /* DP_INDEP_TEST_H */
