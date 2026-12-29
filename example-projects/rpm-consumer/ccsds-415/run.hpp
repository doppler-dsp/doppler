// run.hpp -- one run of the async DSSS receiver at the CCSDS 415.1-B-1
// point, a chunk at a time: the loop both front ends drive.
//
// ccsds415 (main.cpp) runs it to the end and prints a table; ccsds415-tui
// (tui.cpp) draws it as it goes. Every number either shows comes from here,
// and everything here comes from the library.
#pragma once

#include <doppler/RateConverter/RateConverter_core.h>
#include <doppler/async_dsss_receiver/async_dsss_receiver_core.h>
#include <doppler/ber_meter/ber_meter_core.h>
#include <doppler/ccsds/ccsds_415.h>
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

// Every doppler object is created by a function and freed by its destroy
// function; a unique_ptr with that function as its deleter owns it.
template <auto Destroy> struct Deleter
{
  template <class T>
  void
  operator() (T *p) const
  {
    Destroy (p);
  }
};
template <class T, auto Destroy>
using Owned = std::unique_ptr<T, Deleter<Destroy> >;

// The receiver's allowed loss against the BPSK bound: the worst settled loss
// its certification record measured at this point, at Es/N0 4 to 7 dB
// (src/doppler/dsss/tests/validation/async_dsss_receiver/results.md §2.6).
constexpr double LOSS_DB = 1.13;

// What a run is. The defaults are the batch binary's.
struct Options
{
  std::vector<double> carriers = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  double esn0_db = 10.0;       // 6 dB above the point's 4 dB
  double seconds = 10.0;       // of signal, after the lead-in
  std::string out = ".";       // directory the captures go to
  bool verbose = false;        // print every figure, not the main ones
  bool paced = false;          // the TUI's: hold the run to real time
  bool snapshot = false;       // the TUI's: no terminal, one frame at the end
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
int failed (const std::exception &e);

// What a finished run measured, and the checks it failed. The flags say
// which figures a run that failed early got to.
struct Result
{
  double fc = 0.0;                 // the carrier, Hz
  std::vector<std::string> failed; // one sentence a failed check
  bool locked = false;             // lock_s
  bool declared = false;           // decl_s
  bool scored = false;             // the bit errors and the frames
  double lock_s = NAN;             // arrival to lock
  double decl_s = NAN;             // arrival to the polarity being known
  dp_ber_meter_report_t ber{};     // over the locked stream
  double conf = NAN;               // its interval's confidence
  double ber_allowed = NAN;        // the most the check allows
  size_t frames_sent = 0;          // whole inside the locked stream
  size_t frames_ok = 0, frames_failed = 0; // read, by their CRC
  double proc_ns = 0.0, worst_ns = 0.0; // a sample's time: mean, worst chunk
  size_t chunks = 0;
};

// report.cpp: what the programs print.
//
// The results as a table, a column per carrier, then the checks; true when
// every check held.
bool report (const std::vector<Result> &results, const Options &o);
// The checks: `passed` in one line, or on stderr a sentence for each that
// failed.
void print_verdict (const std::vector<std::string> &failed,
                    const char *passed);
bool is_terminal (std::FILE *f);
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

// What is sent, a bit a symbol: periods of one length, a frame in each.
struct Sent
{
  std::vector<uint8_t> bits;
  size_t period = 0;  // bits from one frame to the next
  size_t data_at = 0; // where a frame's data starts in its period
};

// The last frame read, for the display.
struct LastFrame
{
  size_t octets = 0; // 0: none yet
  uint64_t scid = 0, vcid = 0;
};

// One carrier's run: the scene, the receiver, its telemetry and capture.
class Run
{
public:
  Run (const Options &o, double fc);

  // Process the next chunk: the samples in it, 0 once the scene has ended.
  size_t step ();
  // Close the capture and score the run.
  Result finish ();
  // The same for a run stopped before its scene ended (the TUI's q): checks
  // the capture and prints how far it came. True when the capture is whole.
  bool finish_partial ();

  const double fc;
  // What the receiver says of itself after the last chunk, the symbols it
  // returned, and the first of them with every lock flag up (SIZE_MAX: none).
  dp_async_dsss_receiver_status_t status{};
  std::vector<cf32> symbols;
  size_t locked_from = SIZE_MAX;
  LastFrame last_frame;
  // Its telemetry: a chunk's records are here until the next step ().
  Owned<dp_tlm_t, dp_tlm_destroy> tlm;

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
  // Frames sent and not read at all, as far as the receiver has settled.
  size_t missed_frames () const;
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
  const Options &o_;
  std::vector<uint8_t> code_;
  Sent sent_;
  // The scene, at two samples a chip, and its converter to the capture rate.
  Owned<dp_wfm_compose_state_t, dp_wfm_compose_destroy> scene_;
  Owned<dp_RateConverter_state_t, dp_RateConverter_destroy> converter_;
  Owned<dp_async_dsss_receiver_state_t, dp_async_dsss_receiver_destroy> rx_;
  Owned<dp_tlm_capture_t, dp_tlm_capture_destroy> capture_;
  dp_sample_clock_t clock_{};
  int proc_id_ = -1;
  std::vector<cf32> raw_, x_, out_;
  std::vector<uint8_t> locked_;                // of each symbol
  std::vector<uint64_t> reached_;              // and the sample it came by
  std::vector<std::vector<uint8_t> > frames_;  // the data of each good frame
  std::vector<double> frames_at_; // and the sample each began on
  size_t bad_before_ = 0;         // bad frames before the first good one
  size_t polarity_from_ = SIZE_MAX; // the first symbol with a known sign
  uint64_t n_ = 0;                  // samples received
  size_t chunks_ = 0;
  double total_ns_ = 0.0, worst_ns_ = 0.0;

  void build_scene ();
  size_t next_samples ();
  void read_frames ();
  size_t frames_due () const;
  double
  frame_samples () const // from one frame to the next
  {
    return static_cast<double> (sent_.period) * DP_CCSDS_415_FS
           / DP_CCSDS_415_SYM_TEST;
  }
  double arrival_s (size_t symbol) const;
  void score_bits (Result &r, size_t from, long &lag) const;
  void score_frames (Result &r, long first, long last) const;
};

} // namespace ccsds415
