/*
 * test_ccsds_tm_rs_race.c — the CCSDS RS tables are derived exactly once,
 * however many threads ask for them at the same moment.
 *
 * This is a SEPARATE binary from test_ccsds_tm_rs.c, and that is the whole
 * design: the race is on the FIRST call, so a process that has already
 * encoded anything on the main thread cannot reach it. Nothing here touches
 * the code before the worker threads do.
 *
 * `rs.c` used to build its tables behind a plain `ready` flag. Two threads
 * arriving first would both read `ready == 0`, both call `dp_rs_init`, and --
 * the part that makes it undefined behaviour rather than a wasted
 * initialisation -- one could read `ccsds`'s tables while the other was
 * still filling them. `pthread_once` fixed it (gh-817); the guard is
 * dp_once() now, the one every lazily built table uses (doppler#2328).
 *
 * The check has two halves, because the interesting failure is silent:
 *
 *   - every thread must get the SAME generator polynomial, byte for byte.
 *     A torn read gives a g(x) that is neither the right one nor obviously
 *     wrong, and a codeword built on it fails no local check -- it simply
 *     cannot be decoded by any other implementation.
 *   - the parity every thread computes over one shared information block
 *     must agree, and must agree with the parity computed afterwards on the
 *     main thread, once the tables are unambiguously settled.
 *
 * Run under ThreadSanitizer (`make test-tsan`) this also fails on the race
 * ITSELF rather than on its consequences, which is the evidence the fix
 * actually wants: a benign-looking pass here proves the outcome, and TSan
 * proves the mechanism. Reverting rs.c's dp_once() to the old flag is
 * what makes both go red.
 */
#include "doppler/ccsds_tm/ccsds_tm_rs.h"
#include "dp_test.h"

#include "doppler/dp_thread.h"
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#define NTHREADS 8

typedef struct
{
  uint8_t gen[DP_CCSDS_TM_RS_2E + 1];
  uint8_t parity[DP_CCSDS_TM_RS_2E];
} worker_t;

/* The release gate. Every worker spins here and the main thread opens it
   only once the whole set exists, so the first calls land as close to
   simultaneously as the scheduler allows. Without a gate the threads start
   staggered by their own creation cost and the first is usually finished
   before the second begins -- which is how a race like this hides from a
   test that does spawn threads.

   A flag rather than `pthread_barrier_t`, which is an OPTIONAL POSIX
   feature (_POSIX_BARRIERS) that macOS does not implement: the barrier
   version built on Linux and failed the macOS job outright with `unknown
   type name 'pthread_barrier_t'`. `atomic_int` rather than a plain one so
   the gate itself is not a race -- this binary is run under ThreadSanitizer
   by `make test-tsan`, and a harness that trips the tool cannot be evidence
   about the thing it is watching.

   The yield in the spin is not politeness. Eight spinners on a
   two-core runner can keep the main thread off the CPU, and the main
   thread is the one that opens the gate -- a spin with no yield is a
   deadlock on a small box. */
static atomic_int gate;

static void
gate_wait (void)
{
  while (!atomic_load (&gate))
    dp_thread_yield ();
}

/* One shared information block, so every thread encodes the same input and
 * any disagreement in the output is a disagreement about the FIELD. */
static uint8_t info[DP_CCSDS_TM_RS_K];

DP_THREAD_FN (worker, arg)
{
  worker_t *w = (worker_t *)arg;

  gate_wait ();

  memcpy (w->gen, dp_ccsds_tm_rs_generator (), sizeof w->gen);
  dp_ccsds_tm_rs_encode (info, w->parity);
  DP_THREAD_RETURN;
}

int
main (void)
{
  dp_thread_t     th[NTHREADS];
  static worker_t w[NTHREADS];

  for (size_t i = 0; i < sizeof info; i++)
    info[i] = (uint8_t)(i * 7u + 1u);

  atomic_init (&gate, 0);

  for (int i = 0; i < NTHREADS; i++)
    {
      if (dp_thread_create (&th[i], worker, &w[i]) != 0)
        {
          DP_TEST_ERR ("dp_thread_create failed\n");
          return 1;
        }
    }

  /* Open it only now: every worker exists and is spinning. */
  atomic_store (&gate, 1);

  for (int i = 0; i < NTHREADS; i++)
    dp_thread_join (th[i]);

  /* Only now does the main thread touch the code -- after every worker has
     already raced for it. */
  uint8_t settled_gen[DP_CCSDS_TM_RS_2E + 1];
  uint8_t settled_parity[DP_CCSDS_TM_RS_2E];
  memcpy (settled_gen, dp_ccsds_tm_rs_generator (), sizeof settled_gen);
  dp_ccsds_tm_rs_encode (info, settled_parity);

  /* g(x) is degree 2E, so it has 2E+1 coefficients and the leading one is
     1 -- a table that was read while being written typically fails this
     before it fails anything else. */
  DP_CHECK (settled_gen[0] == 1u);

  int gen_agree = 1, parity_agree = 1;
  for (int i = 0; i < NTHREADS; i++)
    {
      if (memcmp (w[i].gen, settled_gen, sizeof settled_gen) != 0)
        gen_agree = 0;
      if (memcmp (w[i].parity, settled_parity, sizeof settled_parity) != 0)
        parity_agree = 0;
    }

  DP_CHECK_MSG (gen_agree,
                "every thread must derive the SAME g(x) -- a thread that "
                "read the field tables mid-write gets a self-consistent "
                "polynomial that no other implementation can decode");
  DP_CHECK_MSG (parity_agree,
                "the same information block must encode to the same parity "
                "on every thread, and afterwards on the main thread");

  DP_TEST_END ("ccsds_tm_rs_race");
}
