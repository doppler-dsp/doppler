// cli.cpp -- the command line: the options, and what an error prints.
#include "run.hpp"

#include <cstdlib>
#include <stdexcept>

namespace ccsds415
{

void
parse (int argc, char **argv, Options &o)
{
  for (int i = 1; i < argc; i++)
    {
      const std::string a = argv[i];
      const auto value = [&] { // the option's value
        check (i + 1 < argc, a + " needs a value");
        return std::string (argv[++i]);
      };
      const auto number = [] (const std::string &name, const std::string &v) {
        char *end = nullptr;
        const double x = std::strtod (v.c_str (), &end);
        check (!v.empty () && !*end && std::isfinite (x),
               name + " takes a number, not '" + v + "'");
        return x;
      };
      if (a == "-h" || a == "--help")
        {
          std::printf (
              "usage: ccsds415 [options]\n"
              "  --carrier C   lo (2.2 GHz), hi (2.8 GHz) or both (default)\n"
              "  --esn0 DB     Es/N0 at the receiver input (default %g)\n"
              "  --seconds S   how long the signal lasts (default %g)\n"
              "  --continuous  one carrier, at real time, until Ctrl-C: an\n"
              "                hour of signal, then the same again, which the\n"
              "                receiver loses once and finds anew\n"
              "  --console     show it on a screen, at real time; q quits\n"
              "  --live NAME   let doppler-console show it, under that name\n"
              "  --telemetry   write what the receiver measures to a file,\n"
              "                ten rows a second\n"
              "  --telemetry-rate R\n"
              "                the same, R rows a second, or full for every\n"
              "                value, which make plot draws\n"
              "  --out DIR     where those files go (default .)\n",
              o.esn0_db, o.seconds);
          std::exit (0);
        }
      else if (a == "--carrier")
        {
          const std::string v = value ();
          check (v == "lo" || v == "hi" || v == "both",
                 "--carrier is lo, hi or both");
          if (v != "both")
            o.carriers
                = { v == "lo" ? DP_CCSDS_415_FC_LO : DP_CCSDS_415_FC_HI };
        }
      else if (a == "--esn0")
        o.esn0_db = number (a, value ());
      else if (a == "--seconds")
        o.seconds = number (a, value ());
      else if (a == "--out")
        o.out = value ();
      else if (a == "--continuous")
        o.continuous = true;
      else if (a == "--live")
        o.live = value ();
      else if (a == "--console")
        o.console = true;
      else if (a == "--telemetry")
        o.telemetry = true;
      else if (a == "--telemetry-rate")
        {
          o.telemetry = true;
          const std::string v = value ();
          o.rows_s            = v == "full" ? 0.0 : number (a, v);
          check (v == "full" || o.rows_s > 0.0,
                 a + " is rows a second, or full");
        }
      else
        check (false, "unknown option " + a);
    }
  check (o.seconds > 0.0, "--seconds is positive");
  check (!o.continuous || o.carriers.size () == 1,
         "--continuous is for one carrier: give --carrier lo or hi");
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
