#include <doppler/doppler.h>
#include <signal.h>
#include <stdio.h>

int
main (void)
{
  static float _Complex block[65536];
  dp_sample_clock_t clock;
  dp_interrupt_on_signal (SIGINT);
  FILE                  *f = fopen ("recording.blue", "wb");
  dp_wfm_writer_state_t *capture
      = f ? dp_wfm_writer_open (f, DP_WFM_FT_BLUE, 0, 0, 1e6, 0.0, 0, 0.0)
          : NULL;
  if (!capture)
    {
      perror ("recording.blue");
      return 1;
    }
  dp_sample_clock_init (&clock, 1e6, 0);
  int whole = 1;
  while (whole && !dp_interrupted ())
    {
      whole = dp_wfm_writer_write (capture, block, 65536) == 65536;
      dp_sample_clock_pace (&clock, 65536);
    }
  whole &= dp_wfm_writer_close (capture) == 0; /* completes the header */
  whole &= fclose (f) == 0;
  if (!whole)
    perror ("recording.blue is not complete");
  return !whole;
}
