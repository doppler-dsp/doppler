/* dp_round_test.h's own test: the bound's arithmetic, the wrong-arm
   refusal, and identical readings at 0. */
#include "dp_test.h"

#include "dp_round_test.h"

#include "doppler/dp_complex.h"
#include <float.h>
#include <math.h>

int
main (void)
{
  /* two arms of 2 taps: sum|h| is 3 on arm 0 and 0.5 on arm 1 */
  const float    bank[4] = { 1.0f, -2.0f, 0.25f, -0.25f };
  const uint32_t arm[2]  = { 0, 1 };
  float _Complex a[2]    = { 1.0f, 1.0f };
  float _Complex b[2]    = { 1.0f, 1.0f };

  DP_CHECK (dp_round_worst_ratio (a, b, arm, 2, bank, 2, 2, 1.0) == 0.0);

  /* a difference of exactly the bound on arm 0: 2 * eps * 3 * 4 */
  const double tol0 = 2.0 * FLT_EPSILON * 3.0 * 4.0;
  b[0]              = (float _Complex) (1.0 + tol0);
  const double r0   = dp_round_worst_ratio (a, b, arm, 2, bank, 2, 2, 4.0);
  DP_CHECK_NEAR (r0, 1.0, 0.05);

  /* the same absolute difference on arm 1, whose taps sum to a sixth */
  b[0]            = 1.0f;
  b[1]            = (float _Complex) (1.0 + tol0);
  const double r1 = dp_round_worst_ratio (a, b, arm, 2, bank, 2, 2, 4.0);
  DP_CHECK_NEAR (r1, 6.0, 0.3);

  /* an arm outside the bank is never a small difference */
  const uint32_t bad[2] = { 0, 2 };
  DP_CHECK (isinf (dp_round_worst_ratio (a, a, bad, 2, bank, 2, 2, 1.0)));

  DP_TEST_END ("test_dp_round");
}
