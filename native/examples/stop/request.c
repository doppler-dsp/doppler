#include <doppler/doppler.h>
#include <signal.h>
#include <stdio.h>

int
main (void)
{
  static float _Complex question[1024];
  dp_interrupt_on_signal (SIGINT);
  dp_req_t *line = dp_req_create ("nats://127.0.0.1:4222/ask");
  if (!line)
    return 1; /* it has said why */
  dp_req_set_timeout (line, 2000);
  dp_msg_t *msg;
  size_t    size;
  int       rc;
  while ((rc = dp_req_send (line, question, sizeof question)) == DP_OK)
    if ((rc = dp_req_recv (line, &msg, &size)) == DP_OK)
      {
        printf ("%zu\n", size / sizeof *question);
        fflush (stdout);
        dp_msg_free (msg);
      }
    else if (rc != DP_ERR_TIMEOUT) /* nobody there yet, or it died: again */
      break;
  dp_req_destroy (line);
  if (rc == DP_ERR_INTERRUPTED)
    return 0;
  fprintf (stderr, "%s\n", dp_strerror (rc));
  return 1;
}
