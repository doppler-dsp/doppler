// run.hpp -- one run of the async DSSS receiver at the CCSDS 415.1-B-1
// point, a chunk at a time: the loop both front ends drive.
//
// ccsds415 (main.cpp) runs it to the end and prints a summary; ccsds415-tui
// (tui.cpp) runs it a chunk at a time and draws it as it goes. Neither
// computes a measurement of its own: every number either shows comes from
// here, and everything here comes from the library.
#pragma once

#include <doppler/RateConverter/RateConverter_core.h>
#include <doppler/async_dsss_receiver/async_dsss_receiver_core.h>
#include <doppler/ber_meter/ber_meter_core.h>
#include <doppler/dp_tlm/dp_tlm_core.h>
#include <doppler/dp_tlm_capture/dp_tlm_capture_core.h>

#include <array>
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

// The smallest chunk a run takes: any. The output is sized from the
// receiver's own bound for the chunk (see the README, "Chunks").
constexpr size_t MIN_CHUNK = 1;
// The sample period, ns: the cost every chunk is held against.
double sample_period_ns ();

// The receiver's allowed implementation loss against the BPSK bound: the
// worst settled loss the certification record measured at this point, 1.13
// dB (2.8 GHz, Es/N0 4 dB; 2.2 and 2.8 GHz from 4 to 7 dB read 0.72 to 1.13
// dB), in src/doppler/dsss/tests/validation/async_dsss_receiver/results.md
// §2.6. Measured there over unslipped bursts at 4 to 7 dB, not chosen
// here; above 7 dB it is carried beyond what the record measured. The
// owner's allowed loss is doppler#3157's to set.
constexpr double LOSS_DB = 1.13;

// The Es/N0 from which every frame sent has to be read, dB. Read, not
// passed: at 10 dB a long frame still loses a bit now and then.
constexpr double ALL_FRAMES_ESN0_DB = 10.0;

// What a run is. The defaults are the batch binary's; the TUI changes the
// scene's length.
struct Options
{
  std::vector<double> carriers;
  double esn0_db = ALL_FRAMES_ESN0_DB; // 6 dB above the point's 4 dB
  double seconds = 10.0; // signal after the lead-in: five whole frames
  size_t chunk = 4096;   // samples a push into the receiver
  std::string out = "."; // directory the captures go to
  bool paced = false;    // the TUI's: hold each chunk to real time
  bool snapshot = false; // the TUI's: no terminal, one frame at the end
  bool errors = false;   // print where in the scored stream errors fall
  bool verbose = false;  // print every figure, not the main ones
  // A forced whole-symbol slip, for testing: the decided symbol at this
  // index dropped, or repeated (SIZE_MAX: none).
  size_t drop_symbol = SIZE_MAX, repeat_symbol = SIZE_MAX;
};

// Parse argv into o (whose fields hold the defaults); exits on --help or a
// bad option. `tui` adds the TUI's own options to the usage.
void parse (int argc, char **argv, Options &o, bool tui);

// A run that cannot go on: throws the reason. main() catches it, so that
// what is open is closed first, the TUI's display above all.
[[noreturn]] void fail (const std::string &why);
void check (bool ok, const std::string &why);
// What main() does with it: the reason on stderr, and the exit status.
int failed (const std::exception &e);

// What the frame reader has read so far, from the receiver's decided
// symbols alone: no truth. Every count is of whole frames.
struct FrameStats
{
  size_t found = 0;      // frames read: a start sequence, then the length
  size_t crc_ok = 0;     // of those, the FECF's CRC held
  size_t crc_failed = 0; // and did not
  size_t missed = 0;     // no start sequence where the last frame put it
  size_t slips = 0;      // frames found a few symbols from where due
  size_t slip_at = 0;    // the last such frame's start sequence, symbol
  long slip_by = 0;      // and its shift, symbols
  bool tracking = false; // the next start sequence's place is known
  // The last frame read.
  bool any = false;
  unsigned octets = 0, scid = 0, vcid = 0, seq = 0, start_errors = 0;
  bool inverted = false; // read from the complemented stream
};

// What a finished run measured, and the checks it failed. A run that fails
// early has only what it got to: the flags say which figures it has.
struct Result
{
  double fc = 0.0;       // the carrier, Hz
  std::vector<std::string> failed; // one sentence a failed check
  bool ran = false;      // chunks went through: the timing
  bool locked = false;   // lock_s
  bool declared = false; // decl_s
  bool scored = false;   // the bit errors and the frames
  double lock_s = NAN;   // arrival to the five lock flags sustained
  double decl_s = NAN;   // arrival to the polarity declaration
  dp_ber_meter_report_t ber{}; // over the locked stream
  double conf = NAN;     // its interval's confidence level
  double ber_allowed = NAN; // the most the check allows
  double proc_ns = 0.0;  // processing time per sample, whole run
  double worst_ns = 0.0; // the slowest chunk's
  size_t chunks = 0;
  // Frames in the locked stream: those sent whole inside it, those read,
  // their CRC verdicts, and the verdicts the truth contradicts.
  size_t frames_sent = 0, frames_read = 0, frames_ok = 0, frames_failed = 0;
  size_t frames_wrong = 0;
  // Frames the truth places a few symbols from the meter's lag: read after
  // a whole-symbol slip. The first's symbol, and its shift.
  size_t frames_shifted = 0, shift_at = 0;
  long shift_by = 0;
  size_t reader_slips = 0; // the slips the reader reported, with no truth
};

// report.cpp: what the programs print.
//
// The results as a table, a column per carrier, then the checks; true when
// every check held.
bool report (const std::vector<Result> &results, const Options &o);
// One row of a table: a label, and a value per column, right-aligned.
void print_row (const std::string &label,
                const std::vector<std::string> &values);
// The checks: `passed` in one line, or on stderr a sentence for each that
// failed.
void print_verdict (const std::vector<std::string> &failed,
                    const char *passed);
bool is_terminal (std::FILE *f);
// Color only when `to` is a terminal, and never with NO_COLOR; `code` is
// the SGR's.
std::string colored (const char *code, const std::string &s,
                     std::FILE *to = stdout);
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

// The Es/N0 of the scene as the receiver is given it, after the rate
// converter, measured over `symbols` symbols of a scene `seconds` long.
double scene_esn0_db (double fc, double esn0_db, double seconds,
                      size_t &symbols);

class Scene;
class FrameReader;

// The stimulus, every period of it, as the bits sent and where each period
// sits in them.
struct Stimulus
{
  std::vector<uint8_t> bits;
  std::vector<size_t> at, len;   // a period's first bit, and its bits
  std::vector<size_t> data_at, data_len; // its data field's
};

// One carrier's run: the scene, the receiver, its telemetry and capture.
class Run
{
public:
  Run (const Options &o, double fc);
  ~Run ();
  Run (const Run &) = delete;
  Run &operator= (const Run &) = delete;

  // Process the next chunk; false once the scene has ended.
  bool step ();
  // Close the capture and score the run: the self-checks (a complete
  // capture, every probe emitted, a sustained lock, the payload found, and
  // every frame sent in the locked stream read, with CRC verdicts the
  // truth agrees with).
  Result finish ();
  // A run stopped before its scene ended (the TUI's q): close the capture
  // and check only what a partial run can answer. The capture closes
  // complete and holds every record emitted so far; no call filled its
  // capacity (step() checks that as it goes). Prints those checks and which
  // ones were not made. True when they hold.
  bool finish_partial ();

  const std::string &
  name () const
  {
    return name_;
  }
  double
  carrier_hz () const
  {
    return fc_;
  }
  // The receiver as status() reports it after the last chunk.
  const dp_async_dsss_receiver_status_t &
  status () const
  {
    return st_;
  }
  // The C/N0 now, dB-Hz: the mean of the receiver's "rx.cn0" readings over
  // the last whole 0.2 s, so that it can be read. NAN until it tracks, and
  // when there is no signal to measure.
  double
  cn0_dbhz () const
  {
    return cn0_;
  }
  // The last `n` symbols the receiver returned, or as many as there are.
  std::vector<cf32> last_symbols (size_t n) const;
  // The symbols' amplitude: the mean of |I| over the first `n` from the lock
  // on, so it is one figure for the whole run. NAN until there are that many.
  double symbol_level (size_t n) const;
  // The processing time per sample over the run so far, ns: the receiver
  // call alone.
  double
  mean_proc_ns () const
  {
    return n_ ? static_cast<double> (total_ns_) / n_ : 0.0;
  }
  // Seconds of the signal processed, and its length.
  double
  elapsed_s () const;
  double
  length_s () const;
  size_t
  symbols () const
  {
    return syms_.size ();
  }
  // The frames read so far.
  const FrameStats &frames () const;

private:
  const Options &o_;
  double fc_;
  std::string name_;
  std::vector<uint8_t> code_;
  Stimulus stim_;
  std::unique_ptr<FrameReader> reader_;
  Owned<dp_async_dsss_receiver_state_t, dp_async_dsss_receiver_destroy> rx_;
  Owned<dp_tlm_t, dp_tlm_destroy> tlm_;
  Owned<dp_tlm_capture_t, dp_tlm_capture_destroy> cap_;
  dp_sample_clock_t clock_{};
  int proc_id_ = -1, cn0_id_ = -1;
  double cn0_ = NAN, cn0_sum_ = 0.0;
  size_t cn0_n_ = 0; // readings in cn0_sum_, over the samples from cn0_from_
  uint64_t cn0_from_ = 0;
  std::unique_ptr<Scene> scene_;
  std::vector<cf32> x_, out_, syms_;
  size_t rx_syms_ = 0; // symbols the receiver has emitted
  // Per symbol, the status record's five lock flags, each up only while
  // tracking: symbol, code, carrier, demodulator carrier, sync.
  static constexpr size_t N_LOCK_FLAGS = 5;
  std::array<std::vector<uint8_t>, N_LOCK_FLAGS> flags_;
  std::vector<size_t> emitted_;
  // The outputs of the step in which the receiver first reports its polarity
  // known: the declaration lies in [decl_from_, decl_to_). Unset until then.
  size_t decl_from_ = SIZE_MAX, decl_to_ = 0;
  dp_async_dsss_receiver_status_t st_{};
  uint64_t n_ = 0, total_ns_ = 0;
  double last_ns_ = 0.0, worst_ns_ = 0.0;
  bool refused_ = false; // a call did not take its chunk: the run stopped there
  void print_errors (const dp_ber_meter_state_t *meter, size_t lo) const;
  int64_t window_start () const;
  double arrival_s (size_t index) const;
  void read_cn0 ();
};

} // namespace ccsds415
