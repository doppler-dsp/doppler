#include <doppler/doppler.h>
#include <signal.h>
#include <stdio.h>

int
main (void)
{
  dp_interrupt_on_signal (SIGINT);
  dp_sub_t *source = dp_sub_create ("nats://127.0.0.1:4222/samples");
  if (!source)
    return 1; /* it has said why */
  dp_msg_t   *msg;
  dp_header_t header;
  int         rc;
  while ((rc = dp_sub_recv (source, &msg, &header)) == DP_OK)
    {
      printf ("%zu\n", dp_msg_num_samples (msg));
      fflush (stdout);
      dp_msg_free (msg);
    }
  dp_sub_destroy (source);
  if (rc == DP_ERR_EOF)
    printf ("The sender has ended.\n");
  else if (rc != DP_ERR_INTERRUPTED)
    fprintf (stderr, "%s\n", dp_strerror (rc));
  return rc != DP_ERR_EOF && rc != DP_ERR_INTERRUPTED;
}
