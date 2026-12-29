// scene_check.cpp -- the scene has the Es/N0 it was asked for, at both
// carriers, measured where the receiver takes it: after the rate converter.
#include "run.hpp"

#include <doppler/ccsds/ccsds_415.h>

#include <cstdio>

int
main ()
{
  const double seconds = 3.0; // 0.05 dB of scatter
  bool ok = true;
  for (const double fc : { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI })
    for (const double asked : { DP_CCSDS_415_FLOOR_ESN0_DB, 10.0 })
      {
        size_t n = 0;
        const double got = ccsds415::scene_esn0_db (fc, asked, seconds, n);
        // The noise power is a mean of n exponential draws, so its standard
        // error is 1 / sqrt (n) of it; five of them, in dB.
        const double tol
            = 5.0 * 10.0 / std::log (10.0)
              / std::sqrt (static_cast<double> (n));
        const bool in = std::fabs (got - asked) <= tol;
        std::printf ("%s: %.1f GHz: Es/N0 %.2f dB, asked %.2f, limit +-%.2f "
                     "(%zu symbols)\n",
                     in ? "ok" : "FAIL", fc / 1e9, got, asked, tol, n);
        ok = ok && in;
      }
  return ok ? 0 : 1;
}
