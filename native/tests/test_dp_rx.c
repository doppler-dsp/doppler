/**
 * @file test_dp_rx.c
 * @brief `dp_rx_test.h`'s per-frame scorer, on records whose faults are known.
 *
 * dp_rx_score_frames() confirms each frame's sync word at the place, and in
 * the polarity, the record's alignment gives (doppler#3568). The records here
 * are the named frames' own bits as clean symbols, so every frame's outcome is
 * known before it is scored. Each fault must cost exactly the frames it
 * touches: a frame displaced by a symbol, a frame inverted, one wrong bit in
 * the word, a slip in mid-record.
 *
 * Sabotage: allow one more error -> the one-bit case is confirmed, red;
 * compare the word with itself inverted as well -> the inverted frame and the
 * half-turn slip are confirmed, red.
 */
#include "dp_rx_test.h"

#define N_FRAMES 40u
#define LAG 11u /* rx[i] carries truth[i + LAG] */

typedef enum
{
  F_CLEAN,
  F_WORD_BIT,  /* one bit of frame AT's word */
  F_DISPLACED, /* frame AT, one symbol late */
  F_INVERTED,  /* frame AT, the other polarity */
  F_SLIP_SYM,  /* one symbol late from frame AT on */
  F_SLIP_TURN  /* the other polarity from frame AT on */
} fault_t;

/* Score N_FRAMES of @p name with @p fault from frame @p at. Returns the
   frames confirmed; @p frames is how many were tested. */
static size_t
score (dp_frame_name_t name, fault_t fault, size_t at, size_t *frames)
{
  dp_wfm_frame_desc_t        f = dp_frame_named (name);
  dp_wfm_frame_desc_layout_t l;
  size_t                     soff;
  DP_REQUIRE (dp_wfm_frame_desc_layout (&f, &l) == 0);
  DP_REQUIRE (dp_frame_field (&f, &l, "sync", &soff) > 0);
  const size_t    nb = l.frame_bits, n = nb * N_FRAMES, nrx = n - LAG;
  uint8_t        *bits = malloc (nb), *truth = malloc (n), *rb = malloc (nb);
  float _Complex *rx = malloc (nrx * sizeof *rx);
  DP_REQUIRE (bits && truth && rb && rx);
  DP_REQUIRE (dp_wfm_frame_assemble (&f, NULL, bits, nb) == nb);
  for (size_t i = 0; i < n; i++)
    truth[i] = bits[i % nb];
  for (size_t i = 0; i < nrx; i++)
    {
      const size_t k = i + LAG, fr = k / nb;
      const int    here = fr == at, on = fr >= at;
      const int    late
          = (fault == F_DISPLACED && here) || (fault == F_SLIP_SYM && on);
      const int turn = (fault == F_INVERTED && here)
                       || (fault == F_SLIP_TURN && on)
                       || (fault == F_WORD_BIT && k == at * nb + soff + 4u);
      rx[i]          = ((truth[k - (size_t)late] != 0) != turn) ? -1.0f : 1.0f;
    }
  dp_frame_meter_state_t *fm = dp_frame_meter_create (50, 0.99);
  DP_REQUIRE (fm != NULL);
  dp_rx_score_frames (2, &f, &l, rx, nrx, truth, n, (long)LAG, 0.0, 0, fm, rb);
  *frames             = dp_frame_meter_get_frames (fm);
  const size_t synced = dp_frame_meter_get_sync_detected (fm);
  dp_frame_meter_destroy (fm);
  free (rx);
  free (rb);
  free (truth);
  free (bits);
  return synced;
}

int
main (void)
{
  /* The tolerance, against the closed form it comes from: 2^-13 for an exact
     match of 13 bits, 14 / 2^13 with one wrong. */
  DP_CHECK (dp_rx_word_tolerance (13, 1e-3) == 0);
  DP_CHECK (dp_rx_word_tolerance (13, 14.1 / 8192.0) == 1);
  DP_CHECK (dp_rx_word_tolerance (13, 13.9 / 8192.0) == 0);
  DP_CHECK (dp_rx_word_tolerance (13, 1.1 / 8192.0) == 0);
  DP_CHECK (dp_rx_word_tolerance (13, 0.9 / 8192.0) == -1);

  /* The miss rate from the bit errors, by hand for 3 bits at 1 in 10. */
  DP_CHECK_NEAR (dp_rx_word_miss_pred (3, 0, 0.1), 0.271, 1e-12);
  DP_CHECK_NEAR (dp_rx_word_miss_pred (3, 1, 0.1), 0.028, 1e-12);
  DP_CHECK (dp_rx_word_miss_pred (3, -1, 0.1) == 1.0);

  /* The first frame starts before the record (LAG), so 39 are tested. */
  const size_t at = 20, whole = N_FRAMES - 1u;
  const struct
  {
    dp_frame_name_t name;
    fault_t         fault;
    size_t          missed;
  } rows[] = {
    { RX_FRAME_BURST, F_CLEAN, 0 },
    { RX_FRAME_BURST, F_WORD_BIT, 1 },
    { RX_FRAME_BURST, F_DISPLACED, 1 },
    { RX_FRAME_BURST, F_INVERTED, 1 },
    { RX_FRAME_BURST, F_SLIP_SYM, N_FRAMES - 20u },
    { RX_FRAME_BURST, F_SLIP_TURN, N_FRAMES - 20u },
    /* 127 bits carry a wrong one, and still tell their place and polarity */
    { RX_FRAME_CONT, F_WORD_BIT, 0 },
    { RX_FRAME_CONT, F_DISPLACED, 1 },
    { RX_FRAME_CONT, F_INVERTED, 1 },
    { RX_FRAME_CONT, F_SLIP_SYM, N_FRAMES - 20u },
  };
  for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
    {
      size_t       frames;
      const size_t ok = score (rows[i].name, rows[i].fault, at, &frames);
      printf ("  %s fault %d: %zu of %zu confirmed\n",
              dp_frame_label (rows[i].name), (int)rows[i].fault, ok, frames);
      DP_CHECK (frames == whole);
      DP_CHECK (frames - ok == rows[i].missed);
    }
  DP_TEST_END ("test_dp_rx");
}
