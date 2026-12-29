/**
 * @file sync_finder_demo.c
 * @brief Find a known word in a stream of bits, when there is no frame
 *        description to go with it.
 *
 * With a description, use a frame reader (framed_link_demo.c): it finds and
 * checks the frames too. This is the search alone, for a word you know in a
 * format of your own.
 *
 * What it shows, in order:
 *
 *   dp_syncword_create()          the word to look for
 *   dp_syncword_max_errors_for()  how many wrong bits it can stand, for the
 *                                 length of stream searched
 *   dp_syncword_find()            where it is, and in which sign
 *
 * Every claim is a check; the program exits non-zero if any fails.
 *
 * Build and run (from the repo root, after `make build`):
 *
 *     ./build/native/examples/sync_finder_demo
 */
#include "doppler/pn/pn_core.h"
#include "doppler/syncword/syncword_core.h"

#include <stdio.h>
#include <string.h>

enum
{
  AHEAD  = 1000, /* bits before the word, which the receiver doesn't know */
  WORD   = 32,
  STREAM = AHEAD + WORD + 200
};

static int failures;

static void
check (int ok, const char *what)
{
  printf ("  [%s] %s\n", ok ? "ok" : "FAIL", what);
  failures += !ok;
}

int
main (void)
{
  uint8_t word[WORD], rx[STREAM];
  for (int i = 0; i < WORD; i++)
    word[i] = (0x1ACFFC1Du >> (WORD - 1 - i)) & 1u;

  /* A stream of pseudo-random bits with the word in it, arriving
     complemented, with 2 of the word's bits wrong. */
  dp_pn_state_t *pn = dp_pn_create_mls (0, 1, 15, 0);
  if (!pn)
    return 1;
  dp_pn_generate (pn, STREAM, rx, STREAM);
  dp_pn_destroy (pn);
  memcpy (rx + AHEAD, word, WORD);
  rx[AHEAD + 5] ^= 1u;
  rx[AHEAD + 20] ^= 1u;
  for (int i = 0; i < STREAM; i++)
    rx[i] ^= 1u;

  dp_syncword_state_t *finder = dp_syncword_create (word, WORD);
  if (!finder)
    return 1;

  /* The more stream you search, the fewer errors you can allow: here, as
     many as give a false find in 1 of 100 searches. */
  const int allowed = dp_syncword_max_errors_for (finder, AHEAD, 1e-2);
  check (allowed >= 2, "the word can stand the two wrong bits");
  check (dp_syncword_max_errors_for (finder, 100u * AHEAD, 1e-2) < allowed,
         "a longer search has to allow fewer");

  const dp_syncword_result_t hit
      = dp_syncword_find (finder, rx, STREAM, (uint32_t)allowed);
  check (hit.found && hit.offset == AHEAD, "found where it was put");
  check (hit.inverted == 1, "and the stream is seen to be complemented");
  check (hit.errors == 2, "with its two wrong bits counted");
  printf ("word at bit %zu, inverted %d, %u bits wrong of %d allowed\n",
          hit.offset, hit.inverted, (unsigned)hit.errors, allowed);

  dp_syncword_destroy (finder);
  printf ("%s\n", failures ? "FAILED" : "all checks passed");
  return failures != 0;
}
