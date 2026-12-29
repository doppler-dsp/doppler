// report.cpp -- what the programs print: the results as one table with a
// column per carrier, the checks, and the progress line. Every number comes
// from run.cpp; this only lays it out.
#include "run.hpp"

#include <doppler/ccsds/ccsds_415.h>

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

} // namespace

bool
is_terminal (std::FILE *f)
{
#ifdef _WIN32
  // Once: the console reads what follows as UTF-8 and as escape sequences,
  // which Windows Terminal does by itself and the old console only on request.
  static const bool ready = [] {
    SetConsoleOutputCP (CP_UTF8);
    const HANDLE out = GetStdHandle (STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    return GetConsoleMode (out, &mode)
           && SetConsoleMode (out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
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

std::string
colored (const char *code, const std::string &s, std::FILE *to)
{
  // https://no-color.org: set and not empty, it turns color off.
  const char *no = std::getenv ("NO_COLOR");
  const char *term = std::getenv ("TERM");
  const bool on = is_terminal (to) && !(no && *no)
                  && !(term && !std::strcmp (term, "dumb"));
  return on ? std::string ("\x1b[") + code + "m" + s + "\x1b[0m" : s;
}

void
print_row (const std::string &label, const std::vector<std::string> &values)
{
  const size_t LABEL = 15, VALUE = 16;
  std::string line = "  " + label;
  size_t end = 2 + LABEL;
  for (const std::string &v : values)
    {
      end += VALUE;
      const size_t at = columns (line) + columns (v);
      line.append (at < end ? end - at : 1, ' ');
      line += v;
    }
  std::printf ("%s\n", line.c_str ());
}

void
print_verdict (const std::vector<std::string> &failed, const char *passed)
{
  std::printf ("\n");
  if (failed.empty ())
    std::printf ("  %s %s\n", colored ("32", "✓").c_str (), passed);
  // The failures on stderr, after all that stdout has so far, so that the
  // table comes first on a terminal.
  std::fflush (stdout);
  for (const std::string &why : failed)
    {
      // Wrapped at 78 columns, the later lines under the first.
      std::string line = "  " + colored ("31", "✗", stderr);
      size_t at = 3;
      for (size_t i = 0, j; i < why.size (); i = j + 1)
        {
          j = std::min (why.find (' ', i), why.size ());
          const std::string word = why.substr (i, j - i);
          if (at + 1 + columns (word) > 78)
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
  const size_t WIDTH = 40;
  const size_t k = std::min (
      WIDTH, static_cast<size_t> (std::max (0.0, done_s / of_s) * WIDTH));
  std::string bar, rest;
  for (size_t i = 0; i < WIDTH; i++)
    (i < k ? bar : rest) += i < k ? "━" : "─";
  std::printf ("\r  %s  %s%s  %4.1f / %.1f s\x1b[K", what.c_str (),
               colored ("36", bar).c_str (), colored ("2", rest).c_str (),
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

Progress::Progress () : tty_ (is_terminal (stdout)) {}

bool
report (const std::vector<Result> &results, const Options &o)
{
  std::printf ("%s · %s symbols/s · Es/N0 %g dB · %g s\n\n",
               colored ("1", "CCSDS 415 receiver").c_str (),
               grouped (static_cast<size_t> (DP_CCSDS_415_SYM_TEST)).c_str (),
               o.esn0_db, o.seconds);
  // One row: the label, and each carrier's value; "–" where the run did not
  // get far enough to have one.
  const auto row = [&] (const char *label, bool Result::*known, auto value) {
    std::vector<std::string> v;
    for (const Result &r : results)
      v.push_back (r.*known ? value (r) : std::string ("–"));
    print_row (label, v);
  };
  const auto count = [] (size_t n) { return grouped (n); };
  const double ts = sample_period_ns ();

  std::vector<std::string> head;
  for (const Result &r : results)
    head.push_back (ghz (r.fc));
  print_row ("", head);
  row ("Locked after", &Result::locked,
       [] (const Result &r) { return fmt ("%.2f s", r.lock_s); });
  row ("Frames read", &Result::scored, [&] (const Result &r) {
    return count (r.frames_read) + " of " + count (r.frames_sent);
  });
  row ("  passed CRC", &Result::scored,
       [&] (const Result &r) { return count (r.frames_ok); });
  row ("  failed CRC", &Result::scored,
       [&] (const Result &r) { return count (r.frames_failed); });
  row ("Bit errors", &Result::scored, [&] (const Result &r) {
    return count (r.ber.bit_errors) + " in " + count (r.ber.bits);
  });
  row ("Speed", &Result::ran, [&] (const Result &r) {
    return fmt ("%.0f × real time", ts / r.proc_ns);
  });

  if (o.verbose)
    {
      double conf = 0.99; // the meter's, from a run it scored
      for (const Result &r : results)
        if (r.scored)
          conf = r.conf;
      std::printf ("\n");
      row ("Lock allowed", &Result::ran, [] (const Result &) {
        return fmt ("%g s", DP_CCSDS_415_LOCK_S);
      });
      row ("Polarity known after", &Result::declared,
           [] (const Result &r) { return fmt ("%.2f s", r.decl_s); });
      const auto rate = [] (double v) {
        return v > 0.0 ? fmt ("%.1e", v) : std::string ("0");
      };
      // The rate, the meter's exact interval of it, and the most the check
      // allows: theory's at this Es/N0 less the receiver's allowed loss.
      row ("Bit error rate", &Result::scored,
           [&] (const Result &r) { return rate (r.ber.ber); });
      const std::string sure = fmt ("  %.0f%% sure, at ", 100.0 * conf);
      row ((sure + "least").c_str (), &Result::scored,
           [&] (const Result &r) { return rate (r.ber.ber_lo); });
      row ((sure + "most").c_str (), &Result::scored,
           [&] (const Result &r) { return rate (r.ber.ber_hi); });
      row ("  allowed", &Result::scored,
           [] (const Result &r) { return fmt ("%.1e", r.ber_allowed); });
      // With no errors there is no loss to state; with a rate near chance
      // the library reads none either, and says so with a NaN.
      row ("Loss to theory", &Result::scored, [] (const Result &r) {
        return !r.ber.errors ? std::string ("no errors")
               : std::isfinite (r.ber.loss_db)
                   ? fmt ("%.2f dB", r.ber.loss_db)
                   : std::string ("off the curve");
      });
      row ("  allowed loss", &Result::scored,
           [] (const Result &) { return fmt ("%g dB", LOSS_DB); });
      row ("CRC verdicts wrong", &Result::scored,
           [&] (const Result &r) { return count (r.frames_wrong); });
      // A whole-symbol slip in the receiver: the frames after it are read a
      // few symbols from where the meter's one alignment puts them.
      row ("Frames shifted", &Result::scored,
           [&] (const Result &r) { return count (r.frames_shifted); });
      row ("  the first by", &Result::scored, [] (const Result &r) {
        return r.frames_shifted
                   ? fmt ("%+.0f symbols", static_cast<double> (r.shift_by))
                   : std::string ("–");
      });
      row ("  at symbol", &Result::scored, [&] (const Result &r) {
        return r.frames_shifted ? count (r.shift_at) : std::string ("–");
      });
      row ("Slips the reader saw", &Result::scored,
           [&] (const Result &r) { return count (r.reader_slips); });
      row ("Time per sample", &Result::ran,
           [] (const Result &r) { return fmt ("%.1f ns", r.proc_ns); });
      row ("  slowest chunk", &Result::ran,
           [] (const Result &r) { return fmt ("%.1f ns", r.worst_ns); });
      row ("  sample period", &Result::ran,
           [&] (const Result &) { return fmt ("%.1f ns", ts); });
      row ("Chunks", &Result::ran,
           [&] (const Result &r) { return count (r.chunks); });
      row ("  samples each", &Result::ran,
           [&] (const Result &) { return count (o.chunk); });
    }

  std::vector<std::string> failed;
  for (const Result &r : results)
    for (const std::string &why : r.failed)
      failed.push_back (ghz (r.fc) + ": " + why);
  print_verdict (failed, "all checks passed");
  std::printf ("  Captures in %s · make plot draws them\n", o.out.c_str ());
  return failed.empty () && !results.empty ();
}

} // namespace ccsds415
