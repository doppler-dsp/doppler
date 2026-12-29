// main.cpp -- ccsds415: the async DSSS receiver at the CCSDS 415.1-B-1
// point, from C++, against doppler's installed RPM. The batch front end.
//
// One run per carrier (2.2 and 2.8 GHz, the point's band edges), each:
//
//   1. the point's scene built from installed objects: a 1,023-chip Gold
//      code spreading a PN15 payload at 3,000 symbols a second, the chip
//      rate the carrier sets, resampled to the 11 MSa/s capture, a Doppler
//      that ramps at R_env through zero, and noise at the stated Es/N0;
//   2. streamed a chunk at a time into the receiver the library builds at
//      the point (Ccsds415Receiver's C constructor), unpaced;
//   3. every chunk timed, and every telemetry probe the receiver has, plus
//      that timing, captured losslessly to one file;
//   4. checked: the receiver locked within the point's allocation, decoded
//      the payload, dropped no symbol, and the capture is complete.
//
// The loop is run.cpp's, shared with ccsds415-tui; report.cpp prints the
// results. plot.py reads what this writes; it only plots. The point's rates
// and limits are the library's (doppler/ccsds/ccsds_415.h); the code's
// parameters are the standard's, named where run.cpp passes them.
#include "run.hpp"

#include <doppler/timing/timing_core.h>

int
main (int argc, char **argv)
try
{
  ccsds415::Options o;
  ccsds415::parse (argc, argv, o, false);
  ccsds415::Progress progress;
  std::vector<ccsds415::Result> results;
  for (const double fc : o.carriers)
    {
      ccsds415::Run run (o, fc);
      uint64_t shown = 0;
      while (run.step ())
        if (const uint64_t now = dp_mono_ns (); now - shown >= 100000000u)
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
