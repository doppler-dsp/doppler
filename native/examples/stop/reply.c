#include <doppler/doppler.h>
#include <signal.h>
#include <stdio.h>

int
main (void)
{
  dp_interrupt_on_signal (SIGINT);
  dp_rep_t *line = dp_rep_create ("nats://127.0.0.1:4222/ask");
  if (!line)
    return 1; /* it has said why */
  dp_msg_t *msg;
  size_t    size;
  int       rc;
  while ((rc = dp_rep_recv (line, &msg, &size)) == DP_OK)
    {
      rc = dp_rep_send (line, dp_msg_data (msg), size);
      dp_msg_free (msg);
      if (rc != DP_OK)
        break;
    }
  dp_rep_destroy (line);
  if (rc == DP_ERR_INTERRUPTED)
    return 0;
  fprintf (stderr, "%s\n", dp_strerror (rc));
  return 1;
}
