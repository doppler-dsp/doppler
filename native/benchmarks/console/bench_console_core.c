/* bench_console_core.c — what one drawing of the screen takes: a message
 * read, put into the preset for CCSDS 415 receivers on 40 rows of 100
 * columns, and turned into what the terminal is sent for the rows that
 * changed. The console does this five times a second, in a thread of its own.
 *
 *   draw[k=1]   one receiver, with 256 octets in its last frame
 *   draw[k=10]  a pool of ten, the list and the chosen one's panels
 */
#include "jm_bench.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The console's own functions: its public calls need a terminal. */
#include "../src/console/console_private.h"

#define CALLS 20
#define ITERATIONS 100

/* A receiver's values, which differ with `turn`. */
static size_t
receiver (char *to, size_t room, int k, int turn)
{
  int n = snprintf (
      to, room,
      "\"name\":\"rx.%d\",\"lock\":\"yes\",\"since\":1.5,\"cn0\":%.3f,"
      "\"esn0\":%.3f,\"doppler\":%.3f,\"code_phase\":%.3f,\"passed\":%d,"
      "\"failed\":0,\"frame\":{\"start\":60304,\"version\":0,\"bypass\":0,"
      "\"ctrl_cmd\":0,\"spare\":0,\"scid\":42,\"vcid\":1,\"length\":261,"
      "\"seq\":%d,\"fecf\":%d,\"octets\":262,\"data\":\"",
      k, 44.0 + turn, 9.0 + turn, 1234.5 - 50 * k + turn, 412.7 + turn,
      turn + k, turn, 41459 + turn);
  for (int i = 0; i < 256; i++)
    n += snprintf (to + n, room - (size_t)n, "%02x", (i + turn) & 0xff);
  n += snprintf (to + n, room - (size_t)n, "\"}");
  return (size_t)n;
}

static void
message (char *to, size_t room, int k, int turn)
{
  size_t n = (size_t)snprintf (to, room,
                               "{\"form\":1,\"carrier\":2.2,\"elapsed\":%d.0,"
                               "\"length\":20,\"speed\":480.1,"
                               "\"sample_rate\":11,",
                               turn);
  if (k == 1)
    n += receiver (to + n, room - n, 0, turn);
  else
    for (int i = 0; i < k; i++)
      {
        n += (size_t)snprintf (to + n, room - n, i ? ",{" : "\"items\":[{");
        n += receiver (to + n, room - n, i, turn);
        n += (size_t)snprintf (to + n, room - n, "}");
      }
  (void)snprintf (to + n, room - n, k == 1 ? "}" : "]}");
}

int
main (void)
{
  static char              text[2][16384];
  static double            t[ITERATIONS];
  static const int         K[]     = { 1, 10 };
  static const char *const NAMES[] = { "draw[k=1]", "draw[k=10]" };
  char                     say[DP_VIEW_SAY];
  jm_bench_t               _bench = { 0 };
  dp_view_t               *view   = dp__view_load ("preset:ccsds415", say);
  if (!view)
    return 1;
  printf ("=== console benchmark ===\n");
  for (int b = 0; b < 2; b++)
    {
      dp_view_grid_t  grid[2] = { { 0 } };
      dp_term_bytes_t sent    = { 0 };
      dp_view_hand_t  hand    = { .keys = "q quit" };
      double          best    = 1e9;
      for (int i = 0; i < 2; i++)
        message (text[i], sizeof text[i], K[b], i);
      for (int r = 0; r < ITERATIONS; r++)
        {
          const uint64_t t0 = jm_bench_now_ns ();
          for (int i = 0; i < CALLS; i++)
            {
              cJSON *m = cJSON_Parse (text[i & 1]);
              if (!m)
                return 1;
              const dp_view_source_t from = { .view = view, .message = m };
              dp__view_draw (view, &from, 1, &hand, 40, 100, &grid[i & 1]);
              sent.n = 0;
              dp__term_paint (&grid[i & 1], r || i ? &grid[!(i & 1)] : NULL,
                              &sent);
              cJSON_Delete (m);
            }
          t[r] = jm_bench_elapsed_sec (t0, jm_bench_now_ns ());
          best = t[r] < best ? t[r] : best;
        }
      if (!sent.n) /* the two messages differ, so rows have changed */
        return 1;
      jm_bench_add_unit (&_bench, NAMES[b], t, ITERATIONS, CALLS, "call");
      printf ("  %-12s %8.2f us/call, %zu bytes\n", NAMES[b],
              best / CALLS * 1e6, sent.n);
      free (sent.text);
      free (grid[0].cell);
      free (grid[1].cell);
    }
  dp__view_free (view);
  jm_bench_write_json (&_bench, "console");
  return 0;
}
