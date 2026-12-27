/*
 * test_dp_tlm_disabled.c — with DP_TLM_DISABLE a probe site is nothing.
 *
 * Built with -DDP_TLM_DISABLE and NOT linked with doppler, so a site that
 * still calls the library does not link. Every pointer given to a site is a
 * bad one, so a site that is still inlined there does not survive the run.
 * And no argument may be evaluated: that is work too.
 */
#include "doppler/dp_tlm/dp_tlm_core.h"
#include "dp_test.h"

#ifndef DP_TLM_DISABLE
#error "this test is about a consumer built with DP_TLM_DISABLE"
#endif

int
main (void)
{
  int work = 0;
  /* Not known to the compiler, which could otherwise see through a site. */
  dp_tlm_t *volatile bad         = (dp_tlm_t *)(uintptr_t)8;
  dp_tlm_count_t *volatile count = (dp_tlm_count_t *)(uintptr_t)8;

  const int64_t own = DP_TLM_TAKE (count, (size_t)++work);
  DP_TLM_LATCH (bad, ++work, (dp_tlm_at_t){ ++work, 0, 0 });
  DP_TLM (bad, ++work, (double)++work);
  (void)bad;
  (void)count;

  DP_CHECK (own == 0);
  DP_CHECK (work == 0);
  DP_TEST_END ("test_dp_tlm_disabled");
}
