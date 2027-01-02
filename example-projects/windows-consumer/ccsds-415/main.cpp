// main.cpp -- ccsds415: runs the receiver at each end of the 415 band, or at
// one, shows it on a screen when asked to, and prints the table. The receiver
// is in run.cpp.
#include "run.hpp"

#include <doppler/console/console_core.h>
#include <doppler/dp_interrupt.h>
#include <doppler/timing/timing_core.h>

#include <csignal>

constexpr uint64_t PROGRESS_NS = 100000000; // between two updates

// Gives the terminal back, whatever ends the program.
struct StopConsole
{
  void
  operator() (dp_console_t *console) const
  {
    dp_console_stop (console);
  }
};

int
main (int argc, char **argv)
try
  {
    ccsds415::Options o;
    ccsds415::parse (argc, argv, o);
    // Ctrl-C and SIGTERM end the loops below, and the files are closed.
    dp_interrupt_on_signal (SIGINT);
    dp_interrupt_on_signal (SIGTERM);
#ifdef SIGBREAK
    dp_interrupt_on_signal (SIGBREAK); // doppler-console asks with it
#endif

    // The values for a screen, in this program or in doppler-console.
    DP_OWNED (live) live;
    if (o.console || !o.live.empty ())
      {
        live = DP_OWN (live, create) (o.live.empty () ? nullptr
                                                      : o.live.c_str ());
        ccsds415::check (live != nullptr, "--live takes a name or a path");
      }
    // The screen: the library's own for this receiver.
    std::unique_ptr<dp_console_t, StopConsole> console;
    if (o.console)
      {
        const char *why = nullptr;
        console.reset (
            dp_console_start (live.get (), "preset:ccsds415", &why));
        ccsds415::check (console != nullptr, "--console", why);
      }

    ccsds415::Progress            progress (!o.console);
    std::vector<ccsds415::Result> results;
    for (const double fc : o.carriers)
      {
        if (dp_interrupted ())
          break;
        ccsds415::Run     run (o, fc, live.get ());
        dp_sample_clock_t pace;
        dp_sample_clock_init (&pace, DP_CCSDS_415_FS, 0);
        uint64_t shown = 0;
        size_t   n     = 1; // samples in the last chunk, 0 at the end
        while (!dp_interrupted () && (n = run.step ()))
          {
            if (o.paced ())
              dp_sample_clock_pace (&pace, n);
            if (const uint64_t now = dp_mono_ns (); now - shown >= PROGRESS_NS)
              {
                progress.show (ccsds415::ghz (fc), run.elapsed_s (),
                               o.continuous ? 0.0 : o.seconds);
                shown = now;
              }
          }
        progress.clear ();
        results.push_back (run.finish (n != 0));
      }
    dp_console_wait (console.get ()); // the last values stay until q
    console.reset ();
    return results.empty () || ccsds415::report (results, o) ? 0 : 1;
  }
catch (const std::exception &e)
  {
    return ccsds415::failed (e);
  }
