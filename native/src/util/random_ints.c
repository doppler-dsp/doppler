/*
 * random_ints.c — util module-level function.
 */
#include "doppler/dp_splitmix64_private.h"
#include "doppler/util/util_core.h"

size_t
dp_random_ints (size_t n, int64_t low, int64_t high, uint64_t seed,
                int64_t *out, const char **why)
{
  const char *no = NULL;
  if (low > high)
    no = "low is above high, so there is no number to draw";
  else if (n == 0)
    no = "n is 0: ask for at least one number";
  if (no)
    {
      if (why)
        *why = no;
      return 0;
    }
  /* Unsigned, so that the widest range does not overflow. */
  const uint64_t span = (uint64_t)high - (uint64_t)low;
  /* As many bits as span has. A draw above span is drawn again, never
     wrapped, so no number comes up more often; at least half are kept. */
  uint64_t mask = span;
  for (int k = 1; k < 64; k *= 2)
    mask |= mask >> k;
  /* The seed is hashed before the walk, as in dp_random_bytes(), which
     starts at the first word from it. This starts at the second: a payload
     and its length drawn with one seed do not depend on each other. */
  (void)dp_splitmix64 (&seed);
  uint64_t state = dp_splitmix64 (&seed);
  for (size_t i = 0; i < n; i++)
    {
      uint64_t v;
      do
        v = dp_splitmix64 (&state) & mask;
      while (v > span);
      out[i] = (int64_t)((uint64_t)low + v);
    }
  return n;
}
