/* console_only.c — a consumer of the console component: its own target or
   .pc file has to bring the core along, whose live view it shows. Run without
   a terminal it says so, which is all this needs to see that it links and
   that the libraries find each other. */
#include <stdio.h>

#include <doppler/console/console_core.h>

int
main (void)
{
  const char   *why  = "a terminal";
  dp_live_t    *live = dp_live_create ("./console-consumer.live");
  dp_console_t *con  = dp_console_start (live, "preset:ccsds415", &why);
  dp_console_stop (con);
  dp_live_destroy (live);
  remove ("./console-consumer.live");
  printf ("console: %s\n", why);
  return 0;
}
