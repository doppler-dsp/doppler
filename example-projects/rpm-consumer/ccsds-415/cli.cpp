// cli.cpp -- the command line of both front ends: the options, and what an
// error prints.
#include "run.hpp"

#include <cstdlib>
#include <stdexcept>

namespace ccsds415
{

void
parse (int argc, char **argv, Options &o, bool tui)
{
  for (int i = 1; i < argc; i++)
    {
      const std::string a = argv[i];
      const auto value = [&] { // the option's value
        check (i + 1 < argc, a + " needs a value");
        return std::string (argv[++i]);
      };
      const auto number = [&] { // the value as a number, all of it
        const std::string v = value ();
        char *end = nullptr;
        const double x = std::strtod (v.c_str (), &end);
        check (!v.empty () && !*end && std::isfinite (x),
               a + " takes a number, not '" + v + "'");
        return x;
      };
      if (a == "-h" || a == "--help")
        {
          std::printf (
              "usage: %s [options]\n"
              "  --carrier C   lo (2.2 GHz), hi (2.8 GHz) or both (default)\n"
              "  --esn0 DB     Es/N0 at the receiver input (default %g)\n"
              "  --seconds S   how long the signal lasts (default %g)\n"
              "  --out DIR     where the captures go (default .)\n"
              "  --verbose     print every figure, not only the main ones\n%s",
              tui ? "ccsds415-tui" : "ccsds415", o.esn0_db, o.seconds,
              tui ? "  --unpaced     as fast as it goes, not at real time\n"
                    "  --snapshot    no terminal: print the last screen\n"
                    "  q             quit early\n"
                  : "");
          std::exit (0);
        }
      else if (a == "--carrier")
        {
          const std::string v = value ();
          check (v == "lo" || v == "hi" || v == "both",
                 "--carrier is lo, hi or both");
          if (v != "both")
            o.carriers = { v == "lo" ? DP_CCSDS_415_FC_LO
                                     : DP_CCSDS_415_FC_HI };
        }
      else if (a == "--esn0")
        o.esn0_db = number ();
      else if (a == "--seconds")
        o.seconds = number ();
      else if (a == "--out")
        o.out = value ();
      else if (a == "--verbose")
        o.verbose = true;
      else if (tui && a == "--unpaced")
        o.paced = false;
      else if (tui && a == "--snapshot")
        o.snapshot = true;
      else
        check (false, "unknown option " + a);
    }
  check (o.seconds > 0.0, "--seconds is positive");
}

void
check (bool ok, const std::string &what, const char *why)
{
  if (!ok)
    throw std::runtime_error (why ? what + ": " + why : what);
}

int
failed (const std::exception &e)
{
  std::fprintf (stderr, "error: %s\n", e.what ());
  return 1;
}

} // namespace ccsds415
