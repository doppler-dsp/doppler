#include <doppler/doppler.h>
#include <signal.h>
#include <stdio.h>

int
main (void)
{
  static float _Complex block[4096];
  dp_sample_clock_t clock;
  dp_interrupt_on_signal (SIGINT);
  dp_pub_t *out = dp_pub_create ("nats://127.0.0.1:4222/samples", DP_CF32);
  if (!out)
    return 1; /* it has said why */
  dp_sample_clock_init (&clock, 1e6, 0);
  int rc = DP_OK;
  while (rc == DP_OK && !dp_interrupted ())
    {
      rc = dp_pub_send_cf32 (out, block, 4096, 1e6, 0.0);
      dp_sample_clock_pace (&clock, 4096);
    }
  int eos    = dp_pub_send_eos (out); /* tells the receivers: that was all */
  int closed = dp_pub_destroy (out);  /* waits until the server has it */
  if (rc == DP_ERR_INTERRUPTED)
    rc = DP_OK;
  rc = rc ? rc : eos ? eos : closed;
  if (rc)
    fprintf (stderr, "%s\n", dp_strerror (rc));
  return rc != DP_OK;
}
