// run.hpp -- one run of the async DSSS receiver at the CCSDS 415.1-B-1
// point, a chunk at a time: the loop both front ends drive.
//
// ccsds415 (main.cpp) runs it to the end and prints a table; ccsds415-tui
// (tui.cpp) draws it as it goes. Every number either shows comes from here,
// and everything here comes from the library.
#pragma once

#include <doppler/RateConverter/RateConverter_core.h>
#include <doppler/async_dsss_receiver/async_dsss_receiver_core.h>
#include <doppler/ccsds/ccsds_415.h>
#include <doppler/dp_own.hpp>
#include <doppler/dp_tlm/dp_tlm_core.h>
#include <doppler/dp_tlm_capture/dp_tlm_capture_core.h>
#include <doppler/wfm/wfm_compose.h>

#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <memory>
#include <string>
#include <vector>

namespace ccsds415
{

using cf32 = std::complex<float>;

// std::complex<float> is layout-compatible with float _Complex, so a
// vector's storage crosses to the C API by pointer.
inline float _Complex *
c_ptr (std::vector<cf32> &v)
{
  return reinterpret_cast<float _Complex *> (v.data ());
}

// What a run is. The defaults are the batch binary's.
struct Options
{
  std::vector<double> carriers = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  double              esn0_db  = 10.0;  // 6 dB above the point's 4 dB
  double              seconds  = 10.0;  // of signal, after the lead-in
  std::string         out      = ".";   // directory the captures go to
  bool                paced    = false; // the TUI's: hold the run to real time
  bool snapshot = false; // the TUI's: no terminal, one frame at the end
};

// cli.cpp: the command line.
//
// Parse argv into o, whose fields hold the defaults; exits on --help or a bad
// option. `tui` adds the TUI's own options.
void parse (int argc, char **argv, Options &o, bool tui);

// Throws `what` unless ok, with the library's reason after it where there is
// one. main() catches it, so that what is open is closed first, the TUI's
// display above all, and returns failed ().
void check (bool ok, const std::string &what, const char *why = nullptr);
int  failed (const std::exception &e);

// What a run measured, and the checks it failed.
struct Result
{
  double                   fc = 0.0;     // the carrier, Hz
  std::vector<std::string> failed;       // one sentence a failed check
  double                   lock_s = NAN; // arrival to lock, NAN for never
  bool
  locked () const
  {
    return !std::isnan (lock_s);
  }
  size_t frames_sent = 0;                  // whole after the lock
  size_t frames_ok = 0, frames_failed = 0; // read, by their CRC
  double proc_ns   = 0.0;                  // a sample's time, the mean
  double stopped_s = NAN; // where the user stopped it, NAN for not
};

// report.cpp: what the programs print.
//
// The results as a table, a column per carrier, then the checks; true when
// every check held.
bool report (const std::vector<Result> &results, const Options &o);
// While one of these is there, a Windows console gives Ctrl-C as a key, which
// a display reads itself, as on Linux. As an event it would reach FTXUI's
// handler too, which raises it again when the display ends, and that ends the
// program before its last table. Elsewhere it does nothing.
class CtrlCKey
{
public:
  CtrlCKey ();
  ~CtrlCKey ();
  CtrlCKey (const CtrlCKey &)            = delete;
  CtrlCKey &operator= (const CtrlCKey &) = delete;

private:
  unsigned long mode_ = 0; // the console's, to put back
};

// The checks: `passed` in one line, or on stderr a sentence for each that
// failed.
void        print_verdict (const std::vector<std::string> &failed,
                           const char                     *passed);
bool        is_terminal (std::FILE *f);
std::string fmt (const char *f, double v);
std::string grouped (size_t n); // 25089 as 25,089
std::string ghz (double fc);

// One line, written over as a run goes. Nothing when the output is a file.
class Progress
{
public:
  Progress ();
  void show (const std::string &what, double done_s, double of_s);
  void clear ();

private:
  bool tty_;
};

// The last frame read, for the display.
struct LastFrame
{
  size_t   octets = 0; // 0: none yet
  uint64_t scid = 0, vcid = 0;
};

// scene.cpp: the signal, in place of a radio's.
class Scene
{
public:
  static constexpr double LEAD_IN_S = 0.05; // noise alone before the signal
  // The Doppler is start_hz + rate_hz_s * t, t from the scene's first sample.
  static constexpr double rate_hz_s = DP_CCSDS_415_R_ENV_HZ_S;
  const double            start_hz;

  Scene (const Options &o, double fc, std::vector<uint8_t> &code);
  // Fill x, which holds most () samples, with the next ones: how many.
  size_t next (std::vector<cf32> &x);
  size_t
  most () const
  {
    return most_;
  }
  double frames_a_second () const;

private:
  DP_OWNED (wfm_compose) scene_;
  DP_OWNED (RateConverter) converter_;
  size_t            period_ = 0; // symbols from one frame to the next
  size_t            most_   = 0;
  std::vector<cf32> raw_;
};

// One carrier's run: the scene, the receiver, its telemetry and capture.
class Run
{
public:
  Run (const Options &o, double fc);

  // Process the next chunk: the samples in it, 0 once the scene has ended.
  size_t step ();
  // Close the capture and score the run. A run the user stopped (the TUI's
  // q) may end before a lock or a frame: that is then no failure.
  Result finish (bool stopped = false);

  const double fc; // the carrier, Hz
  // What the receiver says of itself after the last chunk, the symbols it
  // returned, and the time from the signal's arrival to its lock (NAN: none).
  dp_async_dsss_receiver_status_t status{};
  std::vector<cf32>               symbols;
  double                          lock_s = NAN;
  size_t    locked_from = 0; // the first symbol from the lock on
  LastFrame last_frame;
  // Its telemetry: a chunk's records are here until the next step ().
  DP_OWNED (tlm) tlm;

  size_t
  good_frames () const
  {
    return dp_async_dsss_receiver_get_good_frames (rx_.get ());
  }
  size_t
  bad_frames () const
  {
    return dp_async_dsss_receiver_get_bad_frames (rx_.get ());
  }
  // The receiver's time per sample so far, ns.
  double
  mean_proc_ns () const
  {
    return n_ ? total_ns_ / static_cast<double> (n_) : 0.0;
  }
  // Seconds of the signal so far, and its length.
  double elapsed_s () const;
  double
  length_s () const
  {
    return o_.seconds;
  }

private:
  const Options       &o_;
  std::vector<uint8_t> code_;
  Scene                scene_;
  DP_OWNED (async_dsss_receiver) rx_;
  DP_OWNED (tlm_capture) capture_;
  dp_sample_clock_t clock_{};
  int               proc_id_ = -1, lock_id_ = -1;
  std::vector<cf32> x_, out_;
  uint64_t          n_        = 0; // samples received
  double            total_ns_ = 0.0;

  void read_frames ();
};

} // namespace ccsds415
