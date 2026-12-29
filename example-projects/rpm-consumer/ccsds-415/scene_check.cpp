// scene_check.cpp -- the scene has the Es/N0 it was asked for, at both
// carriers, measured where the receiver takes it: after the rate converter.
#include "run.hpp"

#include <doppler/ccsds/ccsds_415.h>

#include <cstdio>

int
main ()
try
{
  using namespace ccsds415;
  const double seconds = 3.0; // 0.05 dB of scatter
  const std::vector<double> carriers
      = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  std::vector<std::string> failed, head;
  for (const double fc : carriers)
    head.push_back (ghz (fc));
  std::printf ("%s · Es/N0 after the rate converter\n\n",
               colored ("1", "CCSDS 415 scene").c_str ());
  print_row ("", head);
  double tol = 0.0;
  for (const double asked : { DP_CCSDS_415_FLOOR_ESN0_DB, 10.0 })
    {
      std::vector<std::string> got_db;
      for (const double fc : carriers)
        {
          size_t n = 0;
          const double got = scene_esn0_db (fc, asked, seconds, n);
          // The noise power is a mean of n exponential draws, so its
          // standard error is 1 / sqrt (n) of it; five of them, in dB.
          tol = 5.0 * 10.0 / std::log (10.0)
                / std::sqrt (static_cast<double> (n));
          got_db.push_back (fmt ("%.2f dB", got));
          if (!(std::fabs (got - asked) <= tol))
            failed.push_back (ghz (fc) + ": Es/N0 should be "
                              + fmt ("%.2f dB", asked) + ", give or take "
                              + fmt ("%.2f", tol) + ", and is "
                              + fmt ("%.2f dB", got) + ".");
        }
      print_row (fmt ("Asked for %.1f dB", asked), got_db);
    }
  print_verdict (failed, ("all within " + fmt ("%.2f dB", tol)).c_str ());
  return failed.empty () ? 0 : 1;
}
catch (const std::exception &e)
{
  return ccsds415::failed (e);
}
