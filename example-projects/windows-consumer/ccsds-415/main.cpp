// main.cpp -- ccsds415: runs the receiver to the end, once at each end of
// the 415 band, and prints the table. The receiver is in run.cpp.
#include "run.hpp"

#include <doppler/timing/timing_core.h>

constexpr uint64_t PROGRESS_NS = 100000000; // between two updates

int
main (int argc, char **argv)
try
  {
    ccsds415::Options o;
    ccsds415::parse (argc, argv, o, false);
    ccsds415::Progress            progress;
    std::vector<ccsds415::Result> results;
    for (const double fc : o.carriers)
      {
        ccsds415::Run run (o, fc);
        uint64_t      shown = 0;
        while (run.step ())
          if (const uint64_t now = dp_mono_ns (); now - shown >= PROGRESS_NS)
            {
              progress.show (ccsds415::ghz (fc), run.elapsed_s (),
                             run.length_s ());
              shown = now;
            }
        progress.clear ();
        results.push_back (run.finish ());
      }
    return ccsds415::report (results, o) ? 0 : 1;
  }
catch (const std::exception &e)
  {
    return ccsds415::failed (e);
  }
