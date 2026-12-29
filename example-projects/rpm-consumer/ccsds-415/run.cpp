// run.cpp -- the run both front ends drive (run.hpp), from top to bottom:
// what is sent, the receiver, one chunk, the score, the options.
#include "run.hpp"

#include <doppler/ber/ber_core.h>
#include <doppler/ccsds/ccsds_415_frame.h>
#include <doppler/gold/gold_core.h>
#include <doppler/pn/pn_core.h>
#include <doppler/timing/timing_core.h>
#include <doppler/util/util_core.h>

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace ccsds415
{
namespace
{

constexpr size_t CHUNK = 2048;     // scene samples a chunk, before conversion
constexpr double LEAD_IN_S = 0.05; // noise alone before the signal arrives

// std::complex<float> is layout-compatible with float _Complex, so a
// vector's storage crosses to the C API by pointer.
float _Complex *
c_ptr (std::vector<cf32> &v)
{
  return reinterpret_cast<float _Complex *> (v.data ());
}

dp_wfm_seq_t
literal (const std::vector<uint8_t> &bits, size_t n)
{
  dp_wfm_seq_t q = {};
  q.kind = DP_WFM_SEQ_LITERAL;
  q.bits = bits.data ();
  q.len = n;
  return q;
}

// ── What is sent ─────────────────────────────────────────────────────────

// The mission's code, a 1,023-chip Gold code from the CCSDS command-link
// generator (415.0-G-1 §5.2.2.4, Figure 5-1).
std::vector<uint8_t>
gold_code ()
{
  // Register A's polynomial x^10+x^9+x^8+x^6+x^3+x^2+1: fixed.
  const uint64_t taps_a = 934;
  // Register A's initial value picks the mission's member of the family. 350
  // is Figure 5-2's worked example (PN Code Library Table 1, number 365).
  const uint64_t seed_a = 350;
  // Register B's polynomial and its initial value 1001001000: both fixed.
  const uint64_t taps_b = 567, seed_b = 73;
  const Owned<dp_gold_state_t, dp_gold_destroy> gold (
      dp_gold_create (taps_a, seed_a, taps_b, seed_b, 10));
  check (gold != nullptr, "the Gold generator should open");
  std::vector<uint8_t> code (DP_CCSDS_415_SF);
  dp_gold_generate (gold.get (), code.size (), code.data (), code.size ());
  return code;
}

// At least n bits of the point's stimulus: one period after another, each a
// gap, the acquisition and start sequences and a TC transfer frame, with a
// random length of random data in every frame.
Sent
stimulus (size_t n)
{
  const Owned<dp_pn_state_t, dp_pn_destroy> pn (
      dp_pn_create_mls (0, 1, 15, DP_PN_GALOIS));
  check (pn != nullptr, "the data's PN generator should open");
  const auto period = [] (std::vector<uint8_t> *data, size_t octets,
                          uint8_t *out, size_t room) {
    const char *why = nullptr;
    const size_t bits
        = dp_ccsds_415_period (nullptr, data ? data->data () : nullptr, octets,
                               out, room, nullptr, &why);
    check (bits > 0, "a period of the signal", why);
    return bits;
  };
  // Enough lengths even if every one were the shortest.
  std::vector<int64_t> octets (
      n / period (nullptr, DP_CCSDS_415_DATA_MIN, nullptr, 0) + 1);
  dp_random_ints (octets.size (), DP_CCSDS_415_DATA_MIN, DP_CCSDS_415_DATA_MAX,
                  2, octets.data (), nullptr);
  Sent s;
  for (size_t i = 0; s.bits.size () < n; i++)
    {
      const auto len = static_cast<size_t> (octets[i]);
      Sent::Frame f{ s.bits.size (), 0, std::vector<uint8_t> (8 * len) };
      dp_pn_generate (pn.get (), f.data.size (), f.data.data (),
                      f.data.size ());
      f.end = f.at + period (nullptr, len, nullptr, 0);
      s.bits.resize (f.end);
      period (&f.data, len, &s.bits[f.at], f.end - f.at);
      s.frames.push_back (std::move (f));
    }
  return s;
}

} // namespace

// The point's scene: the signal, clean, with a Doppler ramp that crosses zero
// half-way, and the noise as a source of its own.
void
Run::build_scene ()
{
  const dp_ccsds_415_scene_t s = dp_ccsds_415_scene (
      fc, 2.0, -DP_CCSDS_415_R_ENV_HZ_S * o_.seconds / 2.0, DP_CCSDS_415_FS);
  const double fs = 2.0 * s.chip_rate, sym = DP_CCSDS_415_SYM_TEST;

  dp_wfm_source_t src[2] = {};
  dp_wfm_source_t &signal = src[0], &noise = src[1];
  signal.type = DP_WFM_SYNTH_DSSS;
  signal.snr = DP_WFM_SYNTH_SNR_CLEAN;
  signal.sps = 2;
  signal.level = -40.0; // dBFS: low, so that the noise stays under 0
  signal.symbol_rate = sym;
  signal.data_code = literal (code_, code_.size ());
  signal.data = literal (sent_.bits, static_cast<size_t> (o_.seconds * sym));
  signal.carrier_hz = fc;
  signal.doppler = s.start_ppm;
  signal.doppler_rate = s.rate_ppm_s;
  noise.type = DP_WFM_SYNTH_NOISE;
  noise.snr = DP_WFM_SYNTH_SNR_CLEAN;
  noise.seed = 1;
  // Es/N0 is over one symbol's fs / sym samples.
  noise.level = signal.level + 10.0 * std::log10 (fs / sym) - o_.esn0_db;

  dp_wfm_segment_t segment = {};
  segment.sources = src;
  segment.n_sources = 2;
  segment.fs = fs;
  segment.delay_samples = static_cast<size_t> (LEAD_IN_S * fs);
  const char *why = nullptr;
  scene_.reset (dp_wfm_compose_create_why (&segment, 1, 0, 0, &why));
  check (scene_ != nullptr, "the scene", why);
  converter_.reset (dp_RateConverter_create (s.ratio, 0));
  check (converter_ != nullptr, "the rate converter should open");
  raw_.resize (CHUNK);
  x_.resize (static_cast<size_t> (CHUNK * s.ratio) + 64);
}

// The next chunk of the capture in x_: its length, 0 at the scene's end.
size_t
Run::next_samples ()
{
  const size_t n = dp_wfm_compose_execute (scene_.get (), c_ptr (raw_), CHUNK);
  return n ? dp_RateConverter_execute (converter_.get (), c_ptr (raw_), n,
                                       c_ptr (x_), x_.size ())
           : 0;
}

// ── The receiver ─────────────────────────────────────────────────────────

Run::Run (const Options &o, double carrier) : fc (carrier), o_ (o)
{
  code_ = gold_code ();
  sent_ = stimulus (static_cast<size_t> ((o.seconds + LEAD_IN_S)
                                         * DP_CCSDS_415_SYM_TEST));
  build_scene ();

  // The receiver the library builds at the point, for Es/N0 4 dB. It reads
  // the point's frames, whose length each header gives.
  const char *why = nullptr;
  rx_.reset (dp_async_dsss_receiver_create_ccsds415 (
      code_.data (), code_.size (), fc, 0.0, true, DP_CCSDS_415_FS, true,
      DP_CCSDS_415_SYM_TEST, dp_ccsds_415_frame_default (), -1, 0, 0.0,
      &why));
  check (rx_ != nullptr, "the receiver", why);
  // The most symbols one call can return: sized to it, none is held back.
  out_.resize (dp_async_dsss_receiver_steps_max_out (rx_.get (), x_.size ()));

  // Telemetry: every probe the receiver has, under "rx.", and one of this
  // program's own, the chunk's processing time per sample. Probes first: the
  // capture sizes its ring from them.
  tlm.reset (dp_tlm_create (1 << 12));
  check (tlm != nullptr, "the telemetry context should open");
  check (dp_async_dsss_receiver_set_telemetry (rx_.get (), tlm.get (), "rx", 1)
             == DP_OK,
         "the receiver attaches its probes");
  proc_id_ = dp_tlm_probe (tlm.get (), "app.proc_ns", 1);
  dp_sample_clock_init (&clock_, DP_CCSDS_415_FS, 0);
  const std::string path
      = o.out + "/ccsds415-" + fmt ("%.1fGHz", fc / 1e9) + ".tlm";
  capture_.reset (
      dp_tlm_capture_open (tlm.get (), x_.size (), path.c_str (), &clock_));
  check (capture_ != nullptr, "the capture should open: does the folder of "
                                  + path + " exist?");
}

size_t
Run::step ()
{
  const size_t n = next_samples ();
  if (!n)
    return 0;
  // The capture takes the last chunk's records here.
  dp_tlm_set_now (tlm.get (), n_);
  const uint64_t t0 = dp_mono_ns ();
  const size_t got = dp_async_dsss_receiver_steps (
      rx_.get (), c_ptr (x_), n, c_ptr (out_), out_.size ());
  const auto ns = static_cast<double> (dp_mono_ns () - t0);
  const double per_sample = ns / static_cast<double> (n);
  dp_tlm_emit_checked (tlm.get (), proc_id_, per_sample);
  total_ns_ += ns;
  worst_ns_ = std::max (worst_ns_, per_sample);
  n_ += n;
  chunks_++;

  status = dp_async_dsss_receiver_status (rx_.get ());
  symbols.insert (symbols.end (), out_.begin (),
                  out_.begin () + static_cast<std::ptrdiff_t> (got));
  if (status.locked && got && locked_from == SIZE_MAX)
    locked_from = symbols.size () - got;
  if (status.polarity_known && polarity_from_ == SIZE_MAX)
    polarity_from_ = symbols.size ();
  locked_.resize (symbols.size (), status.locked != 0);
  reached_.resize (symbols.size (), n_);
  read_frames ();
  return n;
}

// The good frames that ended in this chunk, whole and checked.
void
Run::read_frames ()
{
  std::vector<dp_frame_reader_row_t> rows (
      dp_async_dsss_receiver_frames_max_out (rx_.get ()));
  dp_async_dsss_receiver_frames (rx_.get (), 0, rows.data (), rows.size ());
  for (size_t i = 0; i < rows.size (); i++)
    {
      std::vector<uint8_t> data (rows[i].data_bits), all (rows[i].n_bits);
      dp_async_dsss_receiver_frame_data (rx_.get (), i, data.data (),
                                         data.size (), nullptr);
      dp_async_dsss_receiver_frame_bits (rx_.get (), i, all.data (),
                                         all.size (), nullptr);
      const auto header = [&all] (const char *field) {
        uint64_t v = 0;
        dp_wfm_frame_desc_field (dp_ccsds_415_frame_default (), all.data (),
                                 all.size (), field, &v, nullptr);
        return v;
      };
      last_frame = { data.size () / 8, header ("scid"), header ("vcid"),
                     rows[i].inverted != 0 };
      frames_.push_back (std::move (data));
    }
}

double
Run::elapsed_s () const
{
  return std::max (0.0,
                   static_cast<double> (n_) / DP_CCSDS_415_FS - LEAD_IN_S);
}

// ── The score, against what was sent ─────────────────────────────────────

// The time a symbol came out, in seconds from the signal's arrival.
double
Run::arrival_s (size_t symbol) const
{
  return static_cast<double> (reached_[symbol]) / DP_CCSDS_415_FS - LEAD_IN_S;
}

Result
Run::finish ()
{
  Result r;
  r.fc = fc;
  r.proc_ns = mean_proc_ns ();
  r.worst_ns = worst_ns_;
  r.chunks = chunks_;
  const auto expect = [&r] (bool ok, const std::string &why) {
    if (!ok)
      r.failed.push_back (why);
    return ok;
  };

  // The first symbol from which every lock flag stays up.
  const int64_t lock
      = dp_ber_lock_symbol (locked_.data (), locked_.size (), 0, 0.0);
  r.locked = lock >= 0;
  r.lock_s = r.locked ? arrival_s (static_cast<size_t> (lock)) : NAN;
  expect (r.lock_s <= DP_CCSDS_415_LOCK_S,
          "the receiver should lock within "
              + fmt ("%g s", DP_CCSDS_415_LOCK_S)
              + " of the signal's arrival, and "
              + (r.locked ? fmt ("took %.2f s.", r.lock_s)
                          : fmt ("never did in %g s.", o_.seconds)));
  dp_tlm_set_now (tlm.get (), n_);
  expect (dp_tlm_capture_close (capture_.get ()) == DP_OK,
          "the capture should hold every record, and lost some.");
  if (!r.locked)
    return r;
  // Symbols before the polarity is known may be inverted: nothing is scored
  // there.
  r.declared = expect (polarity_from_ < symbols.size (),
                       "the receiver should find the signal's polarity in a "
                       "gap between frames, and never did.");
  if (!r.declared)
    return r;
  r.decl_s = arrival_s (polarity_from_ - 1);
  const size_t from = std::max (static_cast<size_t> (lock), polarity_from_);
  long lag = 0;
  score_bits (r, from, lag);
  if (r.scored)
    score_frames (r, static_cast<long> (from) + lag,
                  static_cast<long> (symbols.size ()) + lag);
  return r;
}

// The bit errors from symbol `from` on. The meter finds `lag`: symbol i
// carries sent bit i + lag.
void
Run::score_bits (Result &r, size_t from, long &lag) const
{
  const Owned<dp_ber_meter_state_t, dp_ber_meter_destroy> meter (
      dp_ber_meter_create (2, 0, 0.0));
  check (meter != nullptr
             && dp_ber_meter_set_truth (meter.get (), sent_.bits.data (),
                                        sent_.bits.size ())
                    == 0,
         "the BER meter should open and take what was sent");
  std::vector<cf32> syms = symbols;
  r.ber = dp_ber_meter_measure (meter.get (), c_ptr (syms), syms.size (),
                                o_.esn0_db, from, 0, 1000, 0.0);
  r.conf = meter->conf;
  lag = dp_ber_meter_get_lag (meter.get ());
  r.scored = r.ber.refused == 0;
  if (!r.scored)
    r.failed.push_back (
        std::string ("the symbols should line up with the bits sent, and do "
                     "not: ")
        + dp_ber_align_why (meter->last.refusal) + " (it needs at least "
        + grouped (r.ber.least) + " symbols, the run gave "
        + grouped (syms.size ()) + ").");
  // The check fails only when the whole interval lies above theory's rate
  // with the allowed loss, so a run too short to tell passes.
  r.ber_allowed = dp_ber_theory_ber (
      2, std::pow (10.0, (o_.esn0_db - LOSS_DB) / 10.0));
  if (r.scored && r.ber.ber_lo > r.ber_allowed)
    r.failed.push_back ("the bit error rate should be at most "
                        + fmt ("%.1e", r.ber_allowed)
                        + ", which is theory's with " + fmt ("%g dB", LOSS_DB)
                        + " of loss, and is " + fmt ("%.1e", r.ber.ber) + ".");
}

// The frames read against those sent, in order. Counted are the frames sent
// whole between bits `first` and `last`.
void
Run::score_frames (Result &r, long first, long last) const
{
  auto next = frames_.begin ();
  for (const Sent::Frame &f : sent_.frames)
    {
      const auto hit = std::find (next, frames_.end (), f.data);
      const bool read = hit != frames_.end ();
      if (read)
        next = hit + 1;
      if (static_cast<long> (f.at) < first || static_cast<long> (f.end) > last)
        continue;
      r.frames_sent++;
      r.frames_ok += read;
    }
  // The receiver counts from its first symbol, so a bad frame from before the
  // lock may be among its own: at most those sent here and not read.
  r.frames_failed = std::min (bad_frames (), r.frames_sent - r.frames_ok);
  if (!r.frames_sent)
    r.failed.push_back ("a whole frame should arrive once locked, and none "
                        "did: use a longer --seconds.");
  if (next != frames_.end ())
    r.failed.push_back ("every frame read should be one that was sent, and "
                        "one was not.");
}

bool
Run::finish_partial ()
{
  dp_tlm_set_now (tlm.get (), n_);
  std::vector<std::string> failed;
  if (dp_tlm_capture_close (capture_.get ()) != DP_OK)
    failed.push_back ("the capture should hold every record, and lost some.");
  const int64_t lock
      = dp_ber_lock_symbol (locked_.data (), locked_.size (), 0, 0.0);
  std::printf ("%s: stopped by the user at %.1f of %.1f s, %s\n",
               ghz (fc).c_str (), elapsed_s (), length_s (),
               lock < 0 ? "not locked yet"
                        : fmt ("locked after %.2f s",
                               arrival_s (static_cast<size_t> (lock)))
                              .c_str ());
  print_verdict (failed, "the capture is complete");
  std::printf ("  Not checked in a stopped run: %sthe bit errors, the "
               "frames\n  Captures in %s · make plot draws them\n",
               lock < 0 ? "the lock, " : "", o_.out.c_str ());
  return failed.empty ();
}

// ── The options, and errors ──────────────────────────────────────────────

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

} // namespace ccsds415
