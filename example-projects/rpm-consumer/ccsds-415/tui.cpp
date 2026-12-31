// tui.cpp -- ccsds415-tui: the same run as ccsds415, drawn as it goes.
//
// A second front end over run.cpp's loop, not a second receiver: the scene,
// the receiver, the capture and the checks are the batch binary's. What it
// adds is a terminal display (FTXUI), redrawn five times a second at most, and
// every figure on it is live and the receiver's own: its status, its "rx.cn0"
// probe, the symbols it returned, and the frames read from them.
//
// One thread. The timed span in run.cpp is the receiver call alone; the
// pacing sleep and the drawing both fall outside it, and the display never
// holds the receiver up: Loop::RunOnce() draws what is pending and returns.
// By default each chunk is held to real time, so the 30 s scene takes
// 30 s and lock can be watched happening; --unpaced runs it as fast as it
// goes. q and Ctrl-C quit early, through the same teardown as the scene's
// end: the terminal is given back, the capture is closed and the checks are
// reported.
//
// --snapshot needs no terminal: it runs the scene unpaced and prints the
// progress line half-way and the last screen, as text, so CI can read every
// panel.
#include "run.hpp"

#include <doppler/awgn/awgn_core.h>
#include <doppler/dp_interrupt.h>
#include <doppler/timing/timing_core.h>

#include <ftxui/component/component.hpp>
#include <ftxui/component/loop.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/canvas.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/screen.hpp>
#include <ftxui/screen/terminal.hpp>

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace
{

using namespace ftxui;
using ccsds415::fmt;
using ccsds415::grouped;

constexpr int      WIDTH_FULL = 78, WIDTH_HALF = WIDTH_FULL / 2;
constexpr int      SIGNAL_ROWS   = 7;
const char *const  NONE          = "–"; // a value that does not exist yet
constexpr size_t   SYMBOLS_DRAWN = 400;
constexpr double   CN0_MEAN_S    = 0.2;       // the C/N0 shown is a mean over
constexpr uint64_t REDRAW_NS     = 200000000; // of wall time

// What asks for an end: Ctrl-C, a termination request, a closed terminal
// window, Ctrl-\ and Ctrl-Break. On Windows, SIGTERM is the closed window.
#ifdef _WIN32
constexpr int STOPS[] = { SIGINT, SIGTERM, SIGBREAK };
#else
constexpr int STOPS[] = { SIGINT, SIGTERM, SIGHUP, SIGQUIT };
#endif

// Each sets the library's stop flag, and so does q. Called again once FTXUI
// has installed handlers of its own, this takes their place: those end a
// program that waits in Loop::Run(), and this one steps the Loop itself.
void
take_signals ()
{
  for (const int sig : STOPS)
    {
      dp_restore_signal (sig);
      dp_interrupt_on_signal (sig);
    }
}

// A label at the left, its value at the right.
Element
row (const std::string &label, Element value)
{
  return hbox (
      { text (" " + label), filler (), std::move (value), text (" ") });
}
Element
row (const std::string &label, const std::string &value)
{
  return row (label, text (value));
}

// A panel: a dim rounded border with its title, in bold, on it. The edges
// are drawn piece by piece, so the border's color never reaches the title.
Element
panel (const std::string &title, Element content, int width)
{
  const auto edge = [] (const std::string &s)
    { return text (s) | color (Color::GrayDark); };
  const auto side
      = [] { return separatorCharacter ("│") | color (Color::GrayDark); };
  const auto line = [] (int n)
    {
      std::string s;
      for (int i = 0; i < n; i++)
        s += "─";
      return s;
    };
  return vbox ({
             hbox ({ edge ("╭─"), text (title) | bold,
                     edge (line (width - 3 - static_cast<int> (title.size ()))
                           + "╮") }),
             hbox ({ side (), std::move (content) | flex, side () }),
             edge ("╰" + line (width - 2) + "╯"),
         })
         | size (WIDTH, EQUAL, width);
}

// Locked is all five of the receiver's flags. The word says what the color
// does.
Element
lock_word (const dp_async_dsss_receiver_status_t &st)
{
  const auto dot = [] (Color c, const char *word)
    { return hbox ({ text ("● ") | color (c), text (word) }); };
  switch (st.state)
    {
    case DP_ASYNC_DSSS_RX_SEARCHING:
      return dot (Color::Yellow, "searching");
    case DP_ASYNC_DSSS_RX_REFINING:
      return dot (Color::Yellow, "refining");
    case DP_ASYNC_DSSS_RX_TRACKING:
      return st.locked ? dot (Color::Green, "yes")
                       : dot (Color::Yellow, "tracking");
    case DP_ASYNC_DSSS_RX_LOST:
      return dot (Color::Red, "lost");
    default:
      return dot (Color::Yellow, "idle");
    }
}

// The last symbols the receiver returned, I across and Q up, one scale for
// both: a braille cell is two dots wide and four high, and so is square.
//
// The scale is the largest that shows both clouds out to SIGMAS standard
// deviations of the noise, within the panel's height and ROOM of its
// half-width; about one of the 400 symbols is noisier than that. It is one
// scale for the whole run, so nothing is drawn until it is known: the
// symbols' amplitude is that of the first 400 from the lock on, and the noise
// follows from it and the Es/N0 asked for.
//
// ROOM is for that amplitude, which still moves by a few percent: at 40 dB,
// over 30 s, that of a later 400 was up to 5.4 % more.
constexpr double ROOM = 0.9, SIGMAS = 3.0;

// The symbols' amplitude: the mean of |I| over the first SYMBOLS_DRAWN from
// the lock on. NAN until there are that many.
double
symbol_level (const ccsds415::Run &run)
{
  if (std::isnan (run.lock_s)
      || run.symbols.size () - run.locked_from < SYMBOLS_DRAWN)
    return NAN;
  double sum = 0.0;
  for (size_t i = 0; i < SYMBOLS_DRAWN; i++)
    sum += std::fabs (run.symbols[run.locked_from + i].real ());
  return sum / static_cast<double> (SYMBOLS_DRAWN);
}

Element
constellation (const ccsds415::Run &run, double esn0_db, int cols, int rows)
{
  auto      c = Canvas (2 * cols, 4 * rows);
  const int w = c.width (), h = c.height (), x0 = w / 2, y0 = h / 2;
  for (int x = 0; x < w; x += 4)
    c.DrawPoint (x, y0, true, Color::GrayDark);
  for (int y = 0; y < h; y += 4)
    c.DrawPoint (x0, y, true, Color::GrayDark);
  const double level = symbol_level (run);
  if (!(level > 0.0))
    return canvas (std::move (c));
  // Of the noise in one direction, in amplitudes of the symbol.
  const double spread
      = SIGMAS * dp_awgn_amplitude_for_snr (static_cast<float> (esn0_db), 1);
  const double scale
      = std::min (ROOM * x0 / (1.0 + spread), y0 / spread) / level;
  for (size_t i = run.symbols.size () - SYMBOLS_DRAWN; i < run.symbols.size ();
       i++)
    {
      const ccsds415::cf32 s = run.symbols[i];
      const int x = x0 + static_cast<int> (std::lround (s.real () * scale));
      const int y = y0 - static_cast<int> (std::lround (s.imag () * scale));
      if (x >= 0 && x < w && y >= 0 && y < h)
        c.DrawPoint (x, y, true, Color::Cyan);
    }
  return canvas (std::move (c));
}

// The C/N0 to show: the mean of the receiver's "rx.cn0" readings over the
// last whole CN0_MEAN_S, so that it can be read. NAN until it tracks, and when
// there is no signal to measure.
class Cn0
{
public:
  double now = NAN;

  // The last chunk's readings, which wait in the telemetry ring for the
  // capture to take: looked at here and left there.
  void
  add (const ccsds415::Run &run)
  {
    const bool   tracking = run.status.state == DP_ASYNC_DSSS_RX_TRACKING;
    const int    id       = dp_tlm_probe_id (run.tlm.get (), "rx.cn0");
    const size_t n        = dp_tlm_avail (run.tlm.get ());
    const auto  *recs     = reinterpret_cast<const dp_tlm_rec_t *> (
        dp_tlmr_peek (run.tlm->ring, n));
    for (size_t i = 0; tracking && recs && i < n; i++)
      if (recs[i].probe == id)
        {
          sum_ += recs[i].value > 0.0f ? recs[i].value : NAN; // 0: no signal
          n_++;
        }
    if (tracking && run.elapsed_s () - from_ < CN0_MEAN_S)
      return;
    now   = tracking && n_ ? sum_ / n_ : NAN;
    sum_  = 0.0;
    n_    = 0;
    from_ = run.elapsed_s ();
  }

private:
  double sum_ = 0.0, from_ = 0.0;
  int    n_ = 0;
};

// One thin line for the progress, `full` columns wide, its figures and the
// key at its end. Every part keeps its place from the start to the end.
Element
progress_line (const ccsds415::Run &run, int full, bool held)
{
  const std::string length  = fmt ("%.1f", run.length_s ());
  std::string       elapsed = fmt ("%.1f", run.elapsed_s ());
  elapsed.insert (
      0, length.size () - std::min (length.size (), elapsed.size ()), ' ');
  const std::string time = "  " + elapsed + " / " + length + " s";
  const std::string key  = held ? "   done, q quit" : "         q quit";
  const int         bar
      = std::max (0, full - 2 - static_cast<int> (time.size () + key.size ()));
  const int k = std::min (bar, static_cast<int> (std::lround (
                                   bar * run.elapsed_s () / run.length_s ())));
  std::string done, rest;
  for (int i = 0; i < bar; i++)
    (i < k ? done : rest) += i < k ? "━" : "─";
  return hbox ({ text (" "), text (done) | color (Color::Cyan),
                 text (rest) | color (Color::GrayDark), text (time),
                 text (key) | dim, text (" ") });
}

// The whole display for one run, `width` columns wide: two halves side by
// side, or one above the other where they do not fit.
Element
document (const ccsds415::Run &run, double cn0, double esn0_db, int width,
          bool held)
{
  const bool                             wide = width >= WIDTH_FULL;
  const int                              full = wide ? WIDTH_FULL : width;
  const int                              half = wide ? WIDTH_HALF : width;
  const dp_async_dsss_receiver_status_t &st   = run.status;
  const bool   tracking = st.state == DP_ASYNC_DSSS_RX_TRACKING;
  const double ts = 1e9 / DP_CCSDS_415_FS, mean = run.mean_proc_ns ();
  const auto   db = [] (double v, const char *unit)
    {
      return std::isfinite (v) ? fmt ("%.1f ", v) + unit : std::string (NONE);
    };
  const double sym = DP_CCSDS_415_SYM_TEST;

  const Element signal = panel (
      "Signal",
      vbox ({
          row ("Locked", lock_word (st)),
          row ("C/N0", db (cn0, "dB-Hz")),
          row ("Es/N0", db (cn0 - dp_ccsds_415_cn0 (0.0, sym), "dB")),
          row ("Doppler", tracking ? fmt ("%+.1f Hz", st.doppler_hz) : NONE),
          text (""),
          row ("Speed",
               mean > 0.0 ? fmt ("%.1f × real time", ts / mean) : NONE),
          row ("Time per sample",
               mean > 0.0 ? fmt ("%.1f of ", mean) + fmt ("%.1f ns", ts)
                          : NONE),
      }),
      half);
  const Element symbols = panel (
      "Symbols", constellation (run, esn0_db, half - 2, SIGNAL_ROWS), half);

  // The frames, as the receiver reads them: what a ground station would see.
  const size_t good = run.good_frames (), failed = run.bad_frames ();
  const ccsds415::LastFrame &fr = run.last_frame;
  const auto                 n  = [&] (size_t v)
    { return run.symbols.empty () ? std::string (NONE) : grouped (v); };
  const auto bad = [&] (size_t v)
    { return v ? text (n (v)) | color (Color::Red) : text (n (v)); };
  const auto last = [&] (const std::string &v)
    { return fr.octets ? v : std::string (NONE); };
  // Side by side, two columns stay free between them.
  const int     inside = wide ? (full - 2) / 2 - 1 : full - 2;
  const Element left   = vbox ({
                             row ("Frames", n (good + failed)),
                             row ("  passed CRC", n (good)),
                             row ("  failed CRC", bad (failed)),
                         })
                         | size (WIDTH, EQUAL, inside);
  const Element right
      = vbox ({
            row ("Last frame", last (grouped (fr.octets) + " octets")),
            row ("Spacecraft / channel", last (std::to_string (fr.scid) + " / "
                                               + std::to_string (fr.vcid))),
        })
        | size (WIDTH, EQUAL, inside);
  const Element frames = panel ("Frames",
                                wide ? hbox ({ left, text ("  "), right })
                                     : vbox ({ left, right }),
                                full);

  const std::string what = ccsds415::ghz (run.fc) + " · "
                           + grouped (static_cast<size_t> (sym))
                           + " symbols/s";
  return vbox ({
             hbox ({ text (" CCSDS 415 receiver") | bold, filler (),
                     text (what + " ") }),
             wide ? hbox ({ signal, symbols }) : vbox ({ signal, symbols }),
             frames,
             progress_line (run, full, held),
         })
         | size (WIDTH, EQUAL, full);
}

// An element as text, for --snapshot.
void
print (Element e)
{
  Screen screen
      = Screen::Create (Dimension::Fixed (WIDTH_FULL), Dimension::Fit (e));
  Render (screen, e);
  // FTXUI ends its lines with \r\n, for a terminal; this is text, and on
  // Windows stdout adds a \r of its own.
  std::string shot = screen.ToString ();
  shot.erase (std::remove (shot.begin (), shot.end (), '\r'), shot.end ());
  std::printf ("%s\n\n", shot.c_str ());
}

} // namespace

int
main (int argc, char **argv)
try
  {
    ccsds415::Options o;
    o.seconds = 30.0; // long enough to watch: lock, then the Doppler ramp
    o.paced   = true;
    ccsds415::parse (argc, argv, o, true);

    std::vector<ccsds415::Result> results;
    if (o.snapshot)
      {
        for (const double fc : o.carriers)
          {
            ccsds415::Run run (o, fc);
            Cn0           cn0;
            bool          half = false;
            for (; run.step (); cn0.add (run))
              if (!half && run.elapsed_s () >= run.length_s () / 2.0)
                {
                  half = true;
                  print (progress_line (run, WIDTH_FULL, false));
                }
            results.push_back (run.finish ()); // it brings out the last frame
            print (document (run, cn0.now, o.esn0_db, WIDTH_FULL, true));
          }
        return ccsds415::report (results, o) ? 0 : 1;
      }

    // The last run outlives its scene, for the screen that stays up.
    std::unique_ptr<ccsds415::Run> last;
    auto                           screen = ScreenInteractive::Fullscreen ();
    // Hidden while the display is up, and shown again by the Loop's end.
    // FTXUI 5 leaves this unset, and then shows one.
    screen.SetCursor ({ 0, 0, Screen::Cursor::Hidden });
    ccsds415::Run *cur = nullptr;
    Cn0            cn0;
    bool           held = false; // every scene ended: the last screen stays up
    auto           view = Renderer (
        [&]
          {
            return cur ? document (*cur, cn0.now, o.esn0_db,
                                   Terminal::Size ().dimx, held)
                             | center
                       : text ("");
          });
    auto app
        = CatchEvent (view,
                      [&] (Event e)
                        {
                          // Ctrl-C and Ctrl-\ come as keys where FTXUI reads
                          // the terminal raw (6 and later), else as signals.
                          if (e == Event::Character ('q')
                              || e.input () == "\x03" || e.input () == "\x1c")
                            {
                              dp_interrupt ();
                              return true;
                            }
                          return false;
                        });
    // Before the Loop, for what FTXUI puts back and raises again at its end,
    // and after it, in place of the handlers it installs.
    take_signals ();
    {
      const ccsds415::CtrlCKey key;
#ifdef _WIN32
      screen.ForceHandleCtrlC (false); // the q above is all it does
#endif
      Loop loop (&screen, app);
      take_signals ();
      for (const double fc : o.carriers)
        {
          if (dp_interrupted ())
            break;
          cur                = nullptr;
          last               = std::make_unique<ccsds415::Run> (o, fc);
          ccsds415::Run &run = *last;
          cur                = &run;
          cn0                = {};
          dp_sample_clock_t pace;
          dp_sample_clock_init (&pace, DP_CCSDS_415_FS, 0);
          uint64_t last_draw = 0;
          size_t   n = 1; // samples in the last chunk, 0 at the scene's end
          while ((n = run.step ()) && !dp_interrupted ())
            {
              cn0.add (run);
              // Pacing and drawing are outside the receiver's timed span.
              if (o.paced)
                dp_sample_clock_pace (&pace, n);
              const uint64_t now = dp_mono_ns ();
              if (now - last_draw >= REDRAW_NS)
                {
                  screen.PostEvent (Event::Custom); // same thread: a redraw
                  loop.RunOnce ();
                  last_draw = now;
                }
            }
          results.push_back (run.finish (n != 0));
        }
      // Every scene ended: keep the last screen up until q. Only on a
      // terminal: with stdin not one, nothing can send the q.
      if (!dp_interrupted () && cur && ccsds415::is_terminal (stdin))
        {
          held = true;
          screen.PostEvent (Event::Custom);
          while (!dp_interrupted ())
            {
              loop.RunOnce ();
              std::this_thread::sleep_for (std::chrono::milliseconds (50));
            }
        }
      cur = nullptr;
    } // the Loop restores the terminal here, before anything is printed

    // Printed once the terminal is no longer in the display's mode.
    return results.empty () || ccsds415::report (results, o) ? 0 : 1;
  }
catch (const std::exception &e)
  {
    return ccsds415::failed (e);
  }
