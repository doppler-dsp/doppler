#include "doppler/lockdet/lockdet_core.h"
#include "dp_state_test.h"
#include "dp_test.h"
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Byte offsets of fields in the blob's payload, after the envelope: the
 * payload is two doubles then 32-bit fields in declaration order. */
#define LKD_BLOB_LOCKED (2 * sizeof (double) + 3 * sizeof (uint32_t))
#define LKD_BLOB_HOLD_I (2 * sizeof (double) + 6 * sizeof (uint32_t))
#define LKD_BLOB_HOLD_FLIPS (2 * sizeof (double) + 7 * sizeof (uint32_t))

int
main (void)
{

  /* create stores config; counts of 0 clamp to 1. */
  dp_lockdet_state_t *d = dp_lockdet_create (1.5, 1.2, 3, 2);
  DP_CHECK (d != NULL);
  if (!d)
    return 1;
  DP_CHECK (d->up_thresh == 1.5 && d->down_thresh == 1.2);
  DP_CHECK (d->n_up == 3 && d->n_down == 2);
  DP_CHECK (d->cnt == 0 && d->locked == 0);

  /* The rule reads back the configuration, every field to its own field:
     four distinct values, so a swapped pair cannot pass. */
  {
    dp_lockdet_rule_t r = dp_lockdet_rule (d);
    DP_CHECK (r.up_thresh == 1.5 && r.down_thresh == 1.2);
    DP_CHECK (r.n_up == 3 && r.n_down == 2);
  }

  dp_lockdet_state_t z;
  memset (&z, 0, sizeof z);
  dp_lockdet_init (&z, 1.0, 1.0, 0, 0);
  DP_CHECK (z.n_up == 1 && z.n_down == 1);

  /* Declare exactly at n_up consecutive hits — not one look sooner. */
  DP_CHECK (dp_lockdet_step (d, 2.0) == 0);
  DP_CHECK (dp_lockdet_step (d, 2.0) == 0);
  DP_CHECK (d->cnt == 2);
  DP_CHECK (dp_lockdet_step (d, 2.0) == 1);
  DP_CHECK (d->cnt == 0); /* run consumed by the declare */

  /* Locked: a metric in the [down, up] hysteresis band is sticky, and any
   * hit resets an in-flight drop run. */
  DP_CHECK (dp_lockdet_step (d, 1.3) == 1); /* band: no drop progress   */
  DP_CHECK (dp_lockdet_step (d, 1.0) == 1); /* miss 1 of 2              */
  DP_CHECK (d->cnt == 1);
  DP_CHECK (dp_lockdet_step (d, 1.3) == 1); /* hit resets the drop run  */
  DP_CHECK (d->cnt == 0);
  DP_CHECK (dp_lockdet_step (d, 1.0) == 1); /* miss 1 of 2 (fresh run)  */
  DP_CHECK (dp_lockdet_step (d, 1.0) == 0); /* miss 2 of 2 -> dropped   */
  DP_CHECK (d->cnt == 0);

  /* Unlocked: a single miss resets the declare run (consecutive, not
   * cumulative); a band metric is a miss on the way up. */
  DP_CHECK (dp_lockdet_step (d, 2.0) == 0);
  DP_CHECK (dp_lockdet_step (d, 2.0) == 0);
  DP_CHECK (dp_lockdet_step (d, 1.3) == 0); /* band = miss while unlocked */
  DP_CHECK (d->cnt == 0);
  DP_CHECK (dp_lockdet_step (d, 2.0) == 0);
  DP_CHECK (dp_lockdet_step (d, 2.0) == 0);
  DP_CHECK (dp_lockdet_step (d, 2.0) == 1);

  /* Threshold edges are exclusive: x == up_thresh is not a hit;
   * x == down_thresh is not a miss. */
  dp_lockdet_reset (d);
  DP_CHECK (d->locked == 0 && d->cnt == 0);
  DP_CHECK (dp_lockdet_step (d, 1.5) == 0);
  DP_CHECK (d->cnt == 0);
  d->locked = 1;
  DP_CHECK (dp_lockdet_step (d, 1.2) == 1);
  DP_CHECK (d->cnt == 0);

  /* configure preserves a live lock but restarts the verify run. */
  DP_CHECK (dp_lockdet_step (d, 1.0) == 1); /* miss 1 of 2 in flight */
  DP_CHECK (d->cnt == 1);
  dp_lockdet_configure (d, 2.0, 1.6, 4, 4);
  DP_CHECK (d->locked == 1 && d->cnt == 0);
  DP_CHECK (d->up_thresh == 2.0 && d->n_up == 4 && d->n_down == 4);

  /* reset drops the lock and clears the run; config survives. */
  dp_lockdet_reset (d);
  DP_CHECK (d->locked == 0 && d->cnt == 0);
  DP_CHECK (d->up_thresh == 2.0 && d->n_down == 4);

  dp_lockdet_destroy (d);

  /* n_up = n_down = 1: no time hysteresis — first hit declares, first
   * miss drops. */
  {
    dp_lockdet_state_t e;
    memset (&e, 0, sizeof e);
    dp_lockdet_init (&e, 0.5, 0.5, 1, 1);
    DP_CHECK (dp_lockdet_step (&e, 0.6) == 1);
    DP_CHECK (dp_lockdet_step (&e, 0.4) == 0);
  }

  /* steps() block path matches per-step. */
  {
    dp_lockdet_state_t a, b;
    memset (&a, 0, sizeof a);
    memset (&b, 0, sizeof b);
    dp_lockdet_init (&a, 1.5, 1.2, 2, 2);
    dp_lockdet_init (&b, 1.5, 1.2, 2, 2);
    double seq[]  = { 2.0, 2.0, 1.3, 1.0, 1.0, 2.0, 2.0, 1.0 };
    size_t n      = sizeof seq / sizeof seq[0];
    int    got[8] = { 0 };
    dp_lockdet_steps (&a, seq, got, n);
    for (size_t i = 0; i < n; i++)
      DP_CHECK (got[i] == dp_lockdet_step (&b, seq[i]));
  }

  /* serializable state — mid-run whole-struct snapshot resumes exactly
   * (in-flight verify run included), and the envelope rejects a clobber. */
  {
    dp_lockdet_state_t *a = dp_lockdet_create (1.5, 1.2, 3, 2);
    DP_CHECK (dp_lockdet_step (a, 2.0) == 0); /* cnt = 1 of 3, mid-declare */
    unsigned char blob[256];
    DP_CHECK (dp_lockdet_state_bytes (a) <= sizeof blob);
    dp_lockdet_get_state (a, blob);
    int ref1 = dp_lockdet_step (a, 2.0);
    int ref2 = dp_lockdet_step (a, 2.0);
    dp_lockdet_destroy (a);

    dp_lockdet_state_t *b = dp_lockdet_create (1.5, 1.2, 3, 2);
    DP_CHECK (dp_lockdet_set_state (b, blob) == DP_OK);
    DP_CHECK (b->cnt == 1 && b->locked == 0);
    blob[0] ^= (unsigned char)0xFF;
    DP_CHECK (dp_lockdet_set_state (b, blob) == DP_ERR_INVALID);
    DP_CHECK (dp_lockdet_step (b, 2.0) == ref1);
    DP_CHECK (dp_lockdet_step (b, 2.0) == ref2);
    DP_CHECK (b->locked == 1); /* the resumed run declared on schedule */
    dp_lockdet_destroy (b);
  }

  /* init() "doubles as a reconfigure that preserves the current decision"
   * (header) -- and it differs from configure() in exactly one way, which
   * nothing pinned: init leaves the in-flight verify RUN alone, while
   * configure clears it. Tested on a LIVE detector; the check above runs
   * init on a zeroed struct, where "preserves" is vacuously true. */
  {
    dp_lockdet_state_t r;
    memset (&r, 0, sizeof r);
    dp_lockdet_init (&r, 1.5, 1.2, 3, 3);
    DP_CHECK (dp_lockdet_step (&r, 2.0) == 0); /* cnt = 1 of 3, mid-declare */
    DP_CHECK (r.cnt == 1);
    r.locked = 1; /* a live decision to preserve */
    dp_lockdet_init (&r, 9.0, 8.0, 5, 6);
    DP_CHECK (r.locked == 1); /* decision survives  */
    DP_CHECK (r.cnt == 1);    /* run survives too — unlike configure() */
    DP_CHECK (r.up_thresh == 9.0 && r.n_up == 5 && r.n_down == 6);
    /* The contrast, on the same state: configure() clears the run. */
    dp_lockdet_configure (&r, 9.0, 8.0, 5, 6);
    DP_CHECK (r.locked == 1 && r.cnt == 0);
  }

  /* destroy(NULL) is documented as safe ("May be NULL") and was tested by
   * nothing. */
  dp_lockdet_destroy (NULL);

  /* An INVERTED band (up_thresh < down_thresh) is documented only as advice
   * -- "choose <= up_thresh for level hysteresis" -- and is not refused. Pin
   * what it actually does, because it is the misconfiguration a caller can
   * reach and the behaviour is the opposite of hysteresis: a look between
   * the thresholds is a hit while unlocked AND a miss while locked, so with
   * unit verify counts the flag chatters every look. */
  {
    dp_lockdet_state_t inv;
    memset (&inv, 0, sizeof inv);
    dp_lockdet_init (&inv, 1.0, 2.0, 1, 1);      /* up < down: inverted */
    DP_CHECK (dp_lockdet_step (&inv, 1.5) == 1); /* mid-band declares   */
    DP_CHECK (dp_lockdet_step (&inv, 1.5) == 0); /* ...and immediately drops */
    DP_CHECK (dp_lockdet_step (&inv, 1.5) == 1); /* chatter, every look */
  }

  /* A NON-FINITE look is a miss in BOTH states — an unknown lock is not a
   * lock (util_core.h:71). NaN fails every comparison, so which way it falls
   * is decided by how the predicate is spelled, not by the arithmetic: the
   * drop side reads `!(x >= down_thresh)` for exactly this reason. Before
   * that, a locked detector fed NaN treated it as a HIT, reset the drop run
   * every look, and held the lock lit forever on a dead metric. */
  {
    dp_lockdet_state_t nand;
    memset (&nand, 0, sizeof nand);
    dp_lockdet_init (&nand, 1.5, 1.2, 2, 3);

    /* Unlocked: never declares, however many looks arrive. */
    for (int i = 0; i < 10; i++)
      DP_CHECK (dp_lockdet_step (&nand, NAN) == 0);
    DP_CHECK (nand.cnt == 0);

    /* Locked: drops after exactly n_down, like any other miss. */
    DP_CHECK (dp_lockdet_step (&nand, 2.0) == 0);
    DP_CHECK (dp_lockdet_step (&nand, 2.0) == 1); /* declared */
    DP_CHECK (dp_lockdet_step (&nand, NAN) == 1); /* miss 1 of 3 */
    DP_CHECK (dp_lockdet_step (&nand, NAN) == 1); /* miss 2 of 3 */
    DP_CHECK (dp_lockdet_step (&nand, NAN) == 0); /* miss 3 of 3 -> dropped */

    /* Infinities are ordinary looks, not a special case: +inf is a hit,
       -inf a miss. Only NaN is unordered. */
    dp_lockdet_reset (&nand);
    DP_CHECK (dp_lockdet_step (&nand, INFINITY) == 0);
    DP_CHECK (dp_lockdet_step (&nand, INFINITY) == 1);
    DP_CHECK (dp_lockdet_step (&nand, -INFINITY) == 1);
    DP_CHECK (dp_lockdet_step (&nand, -INFINITY) == 1);
    DP_CHECK (dp_lockdet_step (&nand, -INFINITY) == 0);

    /* The finite edge is UNCHANGED by the new spelling: x == down_thresh is
       still not a miss. This is what makes the rewrite safe. */
    dp_lockdet_reset (&nand);
    (void)dp_lockdet_step (&nand, 2.0);
    DP_CHECK (dp_lockdet_step (&nand, 2.0) == 1);
    DP_CHECK (dp_lockdet_step (&nand, 1.2) == 1); /* exactly at down_thresh */
    DP_CHECK (nand.cnt == 0);                     /* no drop progress */
  }

  /* steps() carries the decision AND the in-flight run ACROSS calls — the
   * header's "frames of any size with no seam". The block above runs one
   * call only, which cannot see a seam. */
  {
    dp_lockdet_state_t one, split;
    memset (&one, 0, sizeof one);
    memset (&split, 0, sizeof split);
    dp_lockdet_init (&one, 1.5, 1.2, 2, 2);
    dp_lockdet_init (&split, 1.5, 1.2, 2, 2);

    double seq[] = { 2.0, 2.0, 1.3, 1.0, 1.0, 2.0, 2.0, 1.0, 1.0, 2.0 };
    size_t n     = sizeof seq / sizeof seq[0];
    int    a[10] = { 0 }, b[10] = { 0 };

    dp_lockdet_steps (&one, seq, a, n);
    /* Split at 3 — mid-run on purpose, so a dropped carry shows up. */
    dp_lockdet_steps (&split, seq, b, 3);
    dp_lockdet_steps (&split, seq + 3, b + 3, n - 3);
    for (size_t i = 0; i < n; i++)
      DP_CHECK (a[i] == b[i]);
    DP_CHECK (one.cnt == split.cnt && one.locked == split.locked);

    /* n == 0 is a no-op, not a read of x. */
    uint32_t cnt_before = split.cnt;
    dp_lockdet_steps (&split, NULL, NULL, 0);
    DP_CHECK (split.cnt == cnt_before);
  }

  /* create() clamps the verify counts too — only init()'s clamp was pinned,
   * and they are separate entry points. */
  {
    dp_lockdet_state_t *c0 = dp_lockdet_create (1.5, 1.2, 0, 0);
    DP_CHECK (c0 != NULL);
    DP_CHECK (c0->n_up == 1 && c0->n_down == 1);
    dp_lockdet_destroy (c0);
  }

  /* A restore carries CONFIGURATION, not just the decision: the snapshot is
   * the whole struct, so set_state into a differently-tuned detector
   * silently re-tunes it. Documented for an identically-built instance;
   * pinned here because a caller can reach the other case. */
  {
    dp_lockdet_state_t *src = dp_lockdet_create (1.5, 1.2, 3, 2);
    (void)dp_lockdet_step (src, 2.0);
    unsigned char *blob = malloc (dp_lockdet_state_bytes (src));
    DP_CHECK (blob != NULL);
    dp_lockdet_get_state (src, blob);

    dp_lockdet_state_t *dst = dp_lockdet_create (99.0, 98.0, 7, 9);
    DP_CHECK (dp_lockdet_set_state (dst, blob) == DP_OK);
    DP_CHECK (dst->up_thresh == 1.5 && dst->down_thresh == 1.2);
    DP_CHECK (dst->n_up == 3 && dst->n_down == 2);
    dp_lockdet_destroy (src);
    dp_lockdet_destroy (dst);
    free (blob);
  }

  /* ---------------------------------------------------------------- *
   * #2142: a forged verdict is refused, the object untouched *
   * ---------------------------------------------------------------- */
  {
    /* step() stores only 0 or 1. */
    dp_lockdet_state_t *d = dp_lockdet_create (1.5, 1.2, 2, 3);
    DP_CHECK (d != NULL);
    const size_t lk           = sizeof (dp_state_hdr_t) + LKD_BLOB_LOCKED;
    const int    bad_locked[] = { 7, -1, 2 };
    for (size_t i = 0; i < sizeof bad_locked / sizeof *bad_locked; i++)
      DP_STATE_FORGE_TEST (dp_lockdet, d, LOCKDET_STATE_MAGIC,
                           LOCKDET_STATE_VERSION, lk, &bad_locked[i],
                           sizeof bad_locked[i]);

    /* The all-zero state is a state: an embedding holds it until its init
       runs (counts 0, which step as 1). It must round-trip. */
    dp_lockdet_state_t zero;
    memset (&zero, 0, sizeof zero);
    unsigned char blob[sizeof (dp_state_hdr_t) + sizeof zero];
    DP_CHECK (dp_lockdet_state_bytes (&zero) == sizeof blob);
    dp_lockdet_get_state (&zero, blob);
    DP_CHECK (dp_lockdet_set_state (d, blob) == DP_OK);
    dp_lockdet_destroy (d);
  }

  /* ---------------------------------------------------------------- *
   * The hold: off by default, and a block that flips too often drops a
   * live lock. Thresholds 1.5 / 1.2, one look declares and one drops, so a
   * metric alternating 2, 0 flips the decision on every look.
   * ---------------------------------------------------------------- */
  {
    /* init() leaves the hold off, even over a state that carried one. */
    dp_lockdet_state_t h;
    memset (&h, 0, sizeof h);
    h.hold_n = 9;
    h.hold_k = 9;
    dp_lockdet_init (&h, 1.5, 1.2, 1, 1);
    DP_CHECK (h.hold_n == 0 && h.hold_k == 0);

    /* Off (the default): 2, 0, 2, 2 ends locked. */
    dp_lockdet_init (&h, 1.5, 1.2, 1, 1);
    double seq[] = { 2.0, 0.0, 2.0, 2.0 };
    DP_CHECK (dp_lockdet_step (&h, seq[0]) == 1);
    DP_CHECK (dp_lockdet_step (&h, seq[1]) == 0);
    DP_CHECK (dp_lockdet_step (&h, seq[2]) == 1);
    DP_CHECK (dp_lockdet_step (&h, seq[3]) == 1);

    /* A block of 4 with 2 flips: the same 2, 0, 2, 2 drops at the block's
       end, when the decision has been 1, 0, 1, 1 with two flips. */
    memset (&h, 0, sizeof h);
    dp_lockdet_init (&h, 1.5, 1.2, 1, 1);
    dp_lockdet_configure_hold (&h, 4, 2);
    DP_CHECK (dp_lockdet_step (&h, seq[0]) == 1);
    DP_CHECK (dp_lockdet_step (&h, seq[1]) == 0);
    DP_CHECK (dp_lockdet_step (&h, seq[2]) == 1);
    DP_CHECK (h.hold_flips == 2 && h.hold_i == 3);
    DP_CHECK (dp_lockdet_step (&h, seq[3]) == 0); /* dropped at block end */
    DP_CHECK (h.locked == 0 && h.hold_i == 0 && h.hold_flips == 0);

    /* The same look sequence with k = 3: two flips are too few. */
    memset (&h, 0, sizeof h);
    dp_lockdet_init (&h, 1.5, 1.2, 1, 1);
    dp_lockdet_configure_hold (&h, 4, 3);
    for (int i = 0; i < 3; i++)
      (void)dp_lockdet_step (&h, seq[i]);
    DP_CHECK (dp_lockdet_step (&h, seq[3]) == 1); /* kept */

    /* A block that ends unlocked is not dropped; its counters restart. */
    memset (&h, 0, sizeof h);
    dp_lockdet_init (&h, 1.5, 1.2, 1, 1);
    dp_lockdet_configure_hold (&h, 4, 1);
    (void)dp_lockdet_step (&h, 2.0); /* locked */
    (void)dp_lockdet_step (&h, 0.0); /* unlocked */
    (void)dp_lockdet_step (&h, 2.0); /* locked */
    (void)dp_lockdet_step (&h, 0.0); /* unlocked at the block's end */
    DP_CHECK (h.locked == 0 && h.hold_i == 0 && h.hold_flips == 0);

    /* Flips are counted within a block only: the first look of a block
       reads no flip against the last decision of the one before it. */
    memset (&h, 0, sizeof h);
    dp_lockdet_init (&h, 1.5, 1.2, 1, 1);
    dp_lockdet_configure_hold (&h, 2, 1);
    (void)dp_lockdet_step (&h, 2.0);
    (void)dp_lockdet_step (&h, 2.0); /* block ends locked, no flips */
    DP_CHECK (h.locked == 1 && h.hold_i == 0);
    DP_CHECK (dp_lockdet_step (&h, 0.0) == 0); /* the flip crosses blocks */
    DP_CHECK (h.hold_i == 1 && h.hold_flips == 0);

    /* Resume mid-block: the hold's counters travel with the state, so a
       split run equals one run, decision for decision. */
    {
      double long_seq[12]
          = { 2.0, 0.0, 2.0, 2.0, 0.0, 2.0, 2.0, 0.0, 0.0, 2.0, 0.0, 2.0 };
      dp_lockdet_state_t one, split;
      int                a[12] = { 0 }, b[12] = { 0 };
      memset (&one, 0, sizeof one);
      dp_lockdet_init (&one, 1.5, 1.2, 1, 1);
      memset (&split, 0, sizeof split);
      dp_lockdet_init (&split, 1.5, 1.2, 1, 1);
      dp_lockdet_configure_hold (&one, 3, 2);
      dp_lockdet_configure_hold (&split, 3, 2);
      dp_lockdet_steps (&one, long_seq, a, 12);
      dp_lockdet_steps (&split, long_seq, b, 4); /* split mid-block */
      unsigned char *blob = malloc (dp_lockdet_state_bytes (&split));
      DP_CHECK (blob != NULL);
      dp_lockdet_get_state (&split, blob);
      dp_lockdet_state_t resumed;
      dp_lockdet_init (&resumed, 0.0, 0.0, 1, 1);
      DP_CHECK (dp_lockdet_set_state (&resumed, blob) == DP_OK);
      dp_lockdet_steps (&resumed, long_seq + 4, b + 4, 8);
      for (size_t i = 0; i < 12; i++)
        DP_CHECK (a[i] == b[i]);
      DP_CHECK (one.hold_flips == resumed.hold_flips
                && one.hold_i == resumed.hold_i);
      free (blob);
    }

    /* A re-tune keeps the hold; configure_hold(0) switches it off. */
    memset (&h, 0, sizeof h);
    dp_lockdet_init (&h, 1.5, 1.2, 1, 1);
    dp_lockdet_configure_hold (&h, 4, 2);
    dp_lockdet_configure (&h, 2.5, 2.0, 2, 2);
    DP_CHECK (h.hold_n == 4 && h.hold_k == 2);
    dp_lockdet_configure_hold (&h, 0, 2);
    DP_CHECK (h.hold_n == 0 && h.hold_k == 0);

    /* k = 0 is clamped to 1: a block with no flip keeps its lock. */
    dp_lockdet_configure_hold (&h, 2, 0);
    DP_CHECK (h.hold_k == 1);

    /* A forged hold is refused: flips beyond the block so far, a block
       that is already full, and a previous decision that is not 0 or 1. */
    {
      dp_lockdet_state_t *f = dp_lockdet_create (1.5, 1.2, 1, 1);
      dp_lockdet_configure_hold (f, 4, 2);
      /* hold_i 4 closes a block of 4, so a live block is never that full. */
      const int two = 2, four = 4;
      DP_STATE_FORGE_TEST (
          dp_lockdet, f, LOCKDET_STATE_MAGIC, LOCKDET_STATE_VERSION,
          sizeof (dp_state_hdr_t) + LKD_BLOB_HOLD_FLIPS, &two, sizeof two);
      DP_STATE_FORGE_TEST (
          dp_lockdet, f, LOCKDET_STATE_MAGIC, LOCKDET_STATE_VERSION,
          sizeof (dp_state_hdr_t) + LKD_BLOB_HOLD_I, &four, sizeof four);
      dp_lockdet_destroy (f);
    }
  }

  /* A blob is a function of the detector, not of its memory. Two states
   * built equal but over different filler bytes (their padding, if any,
   * differs) must give the same blob. A whole-struct snapshot fails this as
   * soon as the struct has a hole. */
  {
    dp_lockdet_state_t a, b;
    memset (&a, 0xAA, sizeof a);
    memset (&b, 0x55, sizeof b);
    dp_lockdet_init (&a, 1.5, 1.2, 2, 3);
    dp_lockdet_init (&b, 1.5, 1.2, 2, 3);
    /* init() leaves cnt and locked alone: reset() sets them, so the two
       states are equal in every field before any byte is compared. */
    dp_lockdet_reset (&a);
    dp_lockdet_reset (&b);
    dp_lockdet_configure_hold (&a, 4, 2);
    dp_lockdet_configure_hold (&b, 4, 2);
    unsigned char *ba = malloc (dp_lockdet_state_bytes (&a));
    unsigned char *bb = malloc (dp_lockdet_state_bytes (&b));
    DP_CHECK (ba != NULL && bb != NULL);
    memset (ba, 0xCC, dp_lockdet_state_bytes (&a));
    memset (bb, 0x33, dp_lockdet_state_bytes (&b));
    dp_lockdet_get_state (&a, ba);
    dp_lockdet_get_state (&b, bb);
    DP_CHECK (memcmp (ba, bb, dp_lockdet_state_bytes (&a)) == 0);
    free (ba);
    free (bb);
  }

  DP_TEST_END ("test_lockdet_core");
}
