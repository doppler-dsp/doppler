// report.cpp -- what the program prints: the results as one table with a
// column per carrier, the checks, and the progress line. Every number comes
// from run.cpp; this only lays it out.
#include "run.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace ccsds415
{
namespace
{

// The columns a text takes: its characters, not its UTF-8 bytes.
size_t
columns (const std::string &s)
{
  size_t n = 0;
  for (const char c : s)
    n += (static_cast<unsigned char> (c) & 0xC0) != 0x80;
  return n;
}

// ANSI colors, as the escape sequence spells them.
constexpr const char *BOLD = "1", *DIM = "2", *RED = "31", *GREEN = "32",
                     *CYAN = "36";
constexpr size_t PAGE      = 78; // columns a sentence is wrapped at

// Color only when `to` is a terminal, and never with NO_COLOR.
std::string
colored (const char *code, const std::string &s, std::FILE *to = stdout)
{
  // https://no-color.org: set and not empty, it turns color off.
  const char *no   = std::getenv ("NO_COLOR");
  const char *term = std::getenv ("TERM");
  const bool  on   = is_terminal (to) && !(no && *no)
                     && !(term && !std::strcmp (term, "dumb"));
  return on ? std::string ("\x1b[") + code + "m" + s + "\x1b[0m" : s;
}

// One row of a table: a label, and a value per column, right-aligned.
void
print_row (const std::string &label, const std::vector<std::string> &values)
{
  const size_t LABEL = 15, VALUE = 16;
  std::string  line = "  " + label;
  size_t       end  = 2 + LABEL;
  for (const std::string &v : values)
    {
      end += VALUE;
      const size_t at = columns (line) + columns (v);
      line.append (at < end ? end - at : 1, ' ');
      line += v;
    }
  std::printf ("%s\n", line.c_str ());
}

} // namespace

bool
is_terminal (std::FILE *f)
{
#ifdef _WIN32
  // Once: the console reads what follows as UTF-8 and as escape sequences,
  // which Windows Terminal does by itself and the old console only on request.
  static const bool ready = []
    {
      SetConsoleOutputCP (CP_UTF8);
      const HANDLE out  = GetStdHandle (STD_OUTPUT_HANDLE);
      DWORD        mode = 0;
      return GetConsoleMode (out, &mode)
             && SetConsoleMode (out,
                                mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }();
  (void)ready;
  return _isatty (_fileno (f)) != 0;
#else
  return isatty (fileno (f)) != 0;
#endif
}

std::string
fmt (const char *f, double v)
{
  char b[64];
  std::snprintf (b, sizeof b, f, v);
  return b;
}

std::string
grouped (size_t n)
{
  std::string s = std::to_string (n);
  for (size_t i = s.size (); i > 3; i -= 3)
    s.insert (i - 3, ",");
  return s;
}

std::string
ghz (double fc)
{
  return fmt ("%.1f GHz", fc / 1e9);
}

void
print_verdict (const std::vector<std::string> &failed, const char *passed)
{
  std::printf ("\n");
  if (failed.empty ())
    std::printf ("  %s %s\n", colored (GREEN, "✓").c_str (), passed);
  // The failures on stderr, after all that stdout has so far, so that the
  // table comes first on a terminal.
  std::fflush (stdout);
  for (const std::string &why : failed)
    {
      // Wrapped at PAGE columns, the later lines under the first.
      std::string line = "  " + colored (RED, "✗", stderr);
      size_t      at   = 3;
      for (size_t i = 0, j; i < why.size (); i = j + 1)
        {
          j                      = std::min (why.find (' ', i), why.size ());
          const std::string word = why.substr (i, j - i);
          if (at + 1 + columns (word) > PAGE)
            {
              line += "\n   ";
              at = 3;
            }
          line += " " + word;
          at += 1 + columns (word);
        }
      std::fprintf (stderr, "%s\n", line.c_str ());
    }
}

void
Progress::show (const std::string &what, double done_s, double of_s)
{
  if (!tty_)
    return;
  if (!(of_s > 0.0))
    {
      std::printf ("\r  %s  %.1f s\x1b[K", what.c_str (), done_s);
      std::fflush (stdout);
      return;
    }
  const size_t WIDTH = 40;
  const size_t k     = std::min (
      WIDTH, static_cast<size_t> (std::max (0.0, done_s / of_s) * WIDTH));
  std::string bar, rest;
  for (size_t i = 0; i < WIDTH; i++)
    (i < k ? bar : rest) += i < k ? "━" : "─";
  std::printf ("\r  %s  %s%s  %4.1f / %.1f s\x1b[K", what.c_str (),
               colored (CYAN, bar).c_str (), colored (DIM, rest).c_str (),
               done_s, of_s);
  std::fflush (stdout);
}

void
Progress::clear ()
{
  if (tty_)
    std::printf ("\r\x1b[K");
  std::fflush (stdout);
}

Progress::Progress (bool on) : tty_ (on && is_terminal (stdout)) {}

bool
report (const std::vector<Result> &results, const Options &o)
{
  std::printf ("%s · %s symbols/s · Es/N0 %g dB · %s\n\n",
               colored (BOLD, "CCSDS 415 receiver").c_str (),
               grouped (static_cast<size_t> (DP_CCSDS_415_SYM_TEST)).c_str (),
               o.esn0_db,
               o.continuous ? "until stopped" : fmt ("%g s", o.seconds).c_str ());
  const double ts = 1e9 / DP_CCSDS_415_FS; // the sample period, ns

  // One row: the label, and each carrier's value; "–" where the receiver
  // never locked, which leaves nothing to say but its speed.
  const auto every = [&] (const std::string &label, auto value)
    {
      std::vector<std::string> v;
      for (const Result &r : results)
        v.push_back (value (r));
      print_row (label, v);
    };
  const auto row = [&] (const std::string &label, auto value)
    {
      every (label, [&] (const Result &r)
               { return r.locked () ? value (r) : std::string ("–"); });
    };

  every ("", [] (const Result &r) { return ghz (r.fc); });
  if (std::any_of (results.begin (), results.end (),
                   [] (const Result &r) { return !std::isnan (r.stopped_s); }))
    every ("Stopped after",
           [] (const Result &r)
             {
               return std::isnan (r.stopped_s) ? std::string ("–")
                                               : fmt ("%.2f s", r.stopped_s);
             });
  row ("Locked after",
       [] (const Result &r) { return fmt ("%.2f s", r.lock_s); });
  row ("Frames read",
       [] (const Result &r)
         {
           return grouped (r.frames_ok + r.frames_failed) + " of "
                  + grouped (r.frames_sent);
         });
  row ("  passed CRC", [] (const Result &r) { return grouped (r.frames_ok); });
  row ("  failed CRC",
       [] (const Result &r) { return grouped (r.frames_failed); });
  row ("Data received", [] (const Result &r)
         { return grouped (r.data_octets) + " octets"; });
  every ("Speed", [&] (const Result &r)
           { return fmt ("%.0f × real time", ts / r.proc_ns); });

  std::vector<std::string> failed;
  for (const Result &r : results)
    for (const std::string &why : r.failed)
      failed.push_back (ghz (r.fc) + ": " + why);
  print_verdict (failed, "all checks passed");
  if (o.telemetry)
    std::printf ("  Telemetry in %s\n", o.out.c_str ());
  return failed.empty () && !results.empty ();
}

} // namespace ccsds415
