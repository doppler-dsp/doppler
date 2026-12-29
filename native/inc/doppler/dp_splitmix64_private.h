/**
 * @file dp_splitmix64_private.h
 * @brief SplitMix64: the library's one step from a counter to 64 random bits.
 *
 * Three things draw with it: `awgn` fills its generator's state from a seed,
 * the composer draws a ranged field from a key (native/src/wfm/wfm_draw.c),
 * and dp_random_bytes() and dp_random_ints() make test data. Each had, or
 * would have had, its own copy.
 *
 * The state is a counter: a call adds a fixed odd number to it and returns a
 * hash of the sum. So any 64-bit value is a good start, and the sequence
 * repeats only after 2^64 calls. Two starts that differ by a multiple of
 * that number give the same sequence, shifted: hash a seed once before you
 * walk from it, where two seeds must not meet.
 *
 * Changing one bit of this changes the noise and the scenes of every seed.
 *
 * Steele, Lea and Flood, "Fast Splittable Pseudorandom Number Generators",
 * OOPSLA 2014. Not for keys or passwords.
 */
#ifndef DP_SPLITMIX64_PRIVATE_H
#define DP_SPLITMIX64_PRIVATE_H

#include <stdint.h>

/**
 * @brief Advance the counter and return the next 64 random bits.
 * @param state  the counter; any value is a good start.
 * @return the hash of the counter's new value.
 */
static inline uint64_t
dp_splitmix64 (uint64_t *state)
{
  uint64_t z = (*state += UINT64_C (0x9e3779b97f4a7c15));
  z          = (z ^ (z >> 30)) * UINT64_C (0xbf58476d1ce4e5b9);
  z          = (z ^ (z >> 27)) * UINT64_C (0x94d049bb133111eb);
  return z ^ (z >> 31);
}

#endif /* DP_SPLITMIX64_PRIVATE_H */
