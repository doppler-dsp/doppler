/* bench_frame_reader_core.c -- finding, decoding and checking frames.
 *
 * What a caller pays for a bit pushed, on CCSDS 415.1-B-1 frames of 64
 * octets, in calls of 1,024 bits:
 *
 *   frames          one frame behind the other, their run ahead of each
 *   random          random bits: the marker search alone, with the false
 *                   starts it brings (one in 1,928 bits)
 *   marker in data  the marker every 16 bits of the frames' data, so tens of
 *                   starts are followed at once
 *   against PN9     the first row's frames with a PN9 for data, each compared
 *                   with it (dp_frame_reader_set_truth_pn())
 *   against a list  the first row's frames, each compared with its own data
 *                   (dp_frame_reader_add_truth(), whose calls are not timed)
 *
 * Every pass checks how many frames came out, so a reader that stopped
 * finding them cannot read as a faster one. Timing is per pass, and the
 * report takes the minimum.
 */
#include "doppler/ccsds/ccsds_415_frame.h"
#include "doppler/frame_reader/frame_reader_core.h"
#include "doppler/pn/pn_core.h"
#include "jm_bench.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OCTETS 64u
#define FRAMES 100u
#define CALL 1024u
#define ITERATIONS 50

static uint32_t rng = 1u;

static uint8_t
bit (void)
{
  rng ^= rng << 13;
  rng ^= rng >> 17;
  rng ^= rng << 5;
  return (uint8_t)(rng >> 31);
}

static size_t
pass (dp_frame_reader_state_t *r, const uint8_t *s, size_t n)
{
  size_t got = 0;
  for (size_t i = 0; i < n; i += CALL)
    got += dp_frame_reader_push (r, s + i, n - i < CALL ? n - i : CALL);
  return got;
}

int
main (void)
{
  static const char *const name[] = { "frames", "random", "marker in data",
                                      "against PN9", "against a list" };
  jm_bench_t               bench  = { 0 };
  dp_ccsds_415_frame_t     f;
  size_t                   n = 0;
  if (dp_ccsds_415_frame_desc (&f, NULL, OCTETS, NULL) != 0)
    return 1;
  dp_frame_reader_state_t *r
      = dp_frame_reader_create (&f.desc, -1, 0, 0.0, NULL);
  const size_t   cap = FRAMES * 1024u;
  uint8_t *const s   = malloc (cap);
  uint8_t *const all = malloc (FRAMES * 8u * OCTETS);
  dp_pn_state_t *pn
      = dp_pn_create (dp_pn_mls_poly (9), 1u, 9u, DP_PN_FIBONACCI);
  if (!r || !s || !all || !pn)
    return 1;

  printf ("=== frame_reader benchmark ===\n");
  for (int k = 0; k < 5; k++)
    {
      n = 0;
      for (size_t i = 0; i < FRAMES; i++)
        {
          uint8_t *const data = all + i * 8u * OCTETS;
          for (size_t b = 0; b < 8u * OCTETS; b++)
            data[b]
                = k == 2
                      ? (uint8_t)((DP_CCSDS_415_START_SEQ >> (15u - b % 16u))
                                  & 1u)
                  : k == 3 ? dp_pn_step (pn)
                           : bit ();
          n += dp_ccsds_415_period (NULL, data, OCTETS, s + n, cap - n, NULL,
                                    NULL);
        }
      for (size_t b = 0; k == 1 && b < n; b++)
        s[b] = bit ();

      double times[ITERATIONS];
      for (int i = 0; i < ITERATIONS; i++)
        {
          dp_frame_reader_reset (r);
          if (k == 3 && dp_frame_reader_set_truth_pn (r, 9u, 0u, NULL))
            return 1;
          for (size_t j = 0; k == 4 && j < FRAMES; j++)
            if (dp_frame_reader_add_truth (r, all + j * 8u * OCTETS,
                                           8u * OCTETS, NULL))
              return 1;
          const uint64_t t0  = jm_bench_now_ns ();
          const size_t   got = pass (r, s, n);
          times[i]           = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
          if (got != (k == 1 ? 0u : FRAMES))
            {
              fprintf (stderr, "%s: %zu frames came out\n", name[k], got);
              return 1;
            }
          dp_frame_reader_end (r);
          if (k > 2 && dp_frame_reader_truth_counts (r).good != FRAMES)
            {
              fprintf (stderr, "%s: not all were compared\n", name[k]);
              return 1;
            }
        }
      jm_bench_add_unit (&bench, name[k], times, ITERATIONS, n, "bit");
    }
  jm_bench_write_json (&bench, "frame_reader");
  free (s);
  free (all);
  dp_pn_destroy (pn);
  dp_frame_reader_destroy (r);
  return 0;
}
