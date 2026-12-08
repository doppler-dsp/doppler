/*
 * zadoff_chu.c — wfm module-level function.
 *
 * The Python door to the Zadoff-Chu sequence, and nothing else: the
 * sequence is built once, by dp_wfm_zadoff_chu in wfm_dsp.c. The binding
 * sizes `out` with the same call and NULL, so the capacity here is that
 * size.
 */
#include "doppler/wfm/wfm_core.h"

size_t
dp_zadoff_chu (uint32_t u, uint32_t n_zc, float _Complex *out,
               const char **why)
{
  /* 0 on a refusal; the binding raises on 0 (check_return), with *why's
     sentence. */
  return dp_wfm_zadoff_chu (u, n_zc, out,
                            dp_wfm_zadoff_chu (u, n_zc, NULL, 0, NULL), why);
}
