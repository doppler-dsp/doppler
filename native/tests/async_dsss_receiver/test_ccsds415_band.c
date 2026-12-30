/* The CCSDS 415.1-B-1 receiver builds at every carrier across its band
 * (doppler#3601).
 *
 * dp_async_dsss_receiver_create_ccsds415() once never returned at 15 of
 * these 61 carriers (2.22 and 2.60 GHz among them) while their neighbors
 * built in under a second: the refine design walked its dwell up to 100,000
 * blocks, building a window as long as the dwell at each step. The 2.2 and
 * 2.8 GHz edges, which every other test uses, were never among them.
 *
 * A create that hangs prints its carrier first and is ended by this test's
 * TIMEOUT, set where it is registered; it is its own program so that bound
 * is about these creates alone.
 */
#include "doppler/async_dsss_receiver/async_dsss_receiver_core.h"
#include "doppler/ccsds/ccsds_415.h"
#include "doppler/ccsds/ccsds_415_frame.h"
#include "dp_dsss_test.h"
#include "dp_s415_test.h"
#include "dp_test.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

int
main (void)
{
  uint8_t code[DP_CCSDS_415_SF];
  dp_dsss_gold_1023 (code);
  for (int k = 220; k <= 280; k++)
    {
      printf ("%d.%02d GHz\n", k / 100, k % 100);
      fflush (stdout);
      const char                     *why = NULL;
      dp_async_dsss_receiver_state_t *rx
          = dp_async_dsss_receiver_create_ccsds415 (
              code, DP_CCSDS_415_SF, (double)k * 1e7, DP_CCSDS_415_FS,
              DP_CCSDS_415_SYM_TEST, true, &why);
      if (!rx)
        printf ("  refused: %s\n", why ? why : "(no reason)");
      DP_CHECK (rx != NULL);
      dp_async_dsss_receiver_destroy (rx);
    }
  /* The symbol rates the help gives, at both ends of the band: both limits
     build, and 100 symbols a second past either is refused with a reason.
     So is the least one without the refine, or without pre-compensation. */
  static const struct
  {
    double fc, least, most;
  } RATE[] = { { DP_CCSDS_415_FC_LO, 300.0, 3100.0 },
               { DP_CCSDS_415_FC_HI, 350.0, 3950.0 } };
  for (size_t i = 0; i < 2; i++)
    for (int k = 0; k < 6; k++)
      {
        const double sym = (k < 4 && k & 1 ? RATE[i].most : RATE[i].least)
                           + (k < 2 || k > 3 ? 0.0
                              : k & 1        ? 100.0
                                             : -100.0);
        const char  *why = NULL;
        dp_async_dsss_receiver_state_t *rx
            = k != 4
                  ? dp_async_dsss_receiver_create_ccsds415 (
                        code, DP_CCSDS_415_SF, RATE[i].fc, DP_CCSDS_415_FS,
                        sym, k != 5, &why)
                  : dp_s415_build (code, RATE[i].fc, DP_CCSDS_415_FADE_HOLD_S,
                                   false, DP_CCSDS_415_FS, sym, true,
                                   dp_ccsds_415_frame_default (), &why);
        DP_CHECK ((rx != NULL) == (k < 2));
        DP_CHECK (rx || why);
        dp_async_dsss_receiver_destroy (rx);
      }
  DP_TEST_END ("test_ccsds415_band");
}
