#include <doppler/doppler.h>
#include <signal.h>
#include <stdio.h>

int
main (void)
{
  static float _Complex samples[1u << 20]; /* yours go here */
  uint8_t code[DP_CCSDS_415_SF];
  dp_interrupt_on_signal (SIGINT);
  dp_gold_state_t *gold = dp_gold_create (
      DP_CCSDS_415_GOLD_TAPS_A, DP_CCSDS_415_GOLD_SEED_A_TEST,
      DP_CCSDS_415_GOLD_TAPS_B, DP_CCSDS_415_GOLD_SEED_B,
      DP_CCSDS_415_GOLD_STAGES);
  dp_gold_generate (gold, sizeof code, code, sizeof code);
  dp_gold_destroy (gold);
  const char                 *why  = NULL;
  dp_async_dsss_pool_state_t *pool = dp_async_dsss_pool_create_ccsds415 (
      code, sizeof code, 10, DP_CCSDS_415_FC_LO, DP_CCSDS_415_FS,
      DP_CCSDS_415_SYM_TEST, 0, &why);
  if (!pool)
    {
      fprintf (stderr, "%s\n", why);
      return 1;
    }
  while (!dp_interrupted ())
    {
      size_t held = dp_async_dsss_pool_push (pool, samples, 1u << 20);
      printf ("%zu signals\n", held);
      fflush (stdout);
    }
  dp_async_dsss_pool_destroy (pool);
  return 0;
}
