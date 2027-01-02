#include <doppler/doppler.h>
#include <signal.h>
#include <stdio.h>

int
main (void)
{
  static float _Complex block[65536];
  dp_interrupt_on_signal (SIGINT);
  dp_wfm_reader_state_t *capture
      = dp_wfm_reader_create_interruptible ("recording.blue", 0, 0);
  if (!capture)
    {
      fprintf (stderr, "recording.blue can't be read.\n");
      return 1;
    }
  size_t n;
  while ((n = dp_wfm_reader_read_follow (capture, 65536, block, 65536)) > 0)
    {
      printf ("%zu\n", n);
      fflush (stdout);
    }
  if (!dp_interrupted ())
    printf ("The recorder has closed the file.\n");
  dp_wfm_reader_destroy (capture);
  return 0;
}
