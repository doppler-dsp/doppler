/*
 * ber_lock_window.c — ber module-level function: dp_ber_lock_all() and
 * dp_ber_lock_transitions() over one table of flags. The contract is on the
 * declaration in ber/ber_core.h.
 */
#include "doppler/ber/ber_core.h"

dp_ber_lock_window_t
dp_ber_lock_window (const uint8_t *flags, size_t flags_len, size_t n_flags,
                    size_t limit, size_t sustain, double min_frac)
{
  dp_ber_lock_window_t w = { 0, 0, 0, -1 };
  if (n_flags == 0)
    n_flags = 1;
  const size_t n = flags_len / n_flags;
  if (!flags || n == 0 || n * n_flags != flags_len)
    {
      w.at = -1;
      return w;
    }
  if (limit == 0)
    limit = n;
  /* One flag at a time through dp_ber_lock_all(), so its rule for a flag
     that is late or never sustains is the only one. */
  for (size_t k = 0; k < n_flags; k++)
    {
      const uint8_t *row = flags + k * n;
      const int64_t  at
          = dp_ber_lock_all (&row, 1, n, sustain, min_frac, limit, NULL);
      if (at < 0)
        {
          w.at    = -1;
          w.which = k;
          return w;
        }
      if (at >= w.at)
        {
          w.at    = at;
          w.which = k;
        }
    }
  for (size_t k = 0; k < n_flags; k++)
    {
      int64_t first;
      w.changes += dp_ber_lock_transitions (flags + k * n, NULL, n,
                                            (size_t)w.at, &first);
      if (first >= 0 && (w.first_change < 0 || first < w.first_change))
        w.first_change = first;
    }
  return w;
}
