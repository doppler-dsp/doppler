// run.cpp -- the run both front ends drive (run.hpp), from top to bottom:
// what is sent, the receiver, one chunk, the score.
#include "run.hpp"

#include <doppler/ccsds/ccsds_415_frame.h>
#include <doppler/gold/gold_core.h>
#include <doppler/timing/timing_core.h>
#include <doppler/util/util_core.h>

#include <algorithm>

namespace ccsds415
{
namespace
{

constexpr double LEAD_IN_S    = 0.05; // noise alone before the signal arrives
constexpr int    SCENE_SPC    = 2;    // samples a chip the scene is made at
constexpr size_t CHUNK        = 2048; // scene samples a chunk, as made
constexpr size_t FRAME_OCTETS = 256;  // of data in each frame

// std::complex<float> is layout-compatible with float _Complex, so a
// vector's storage crosses to the C API by pointer.
float _Complex *
c_ptr (std::vector<cf32> &v)
{
  return reinterpret_cast<float _Complex *> (v.data ());
}

// The mission's code, a 1,023-chip Gold code. Register A's initial value is
// what makes it your mission's: put yours in.
std::vector<uint8_t>
gold_code ()
{
  const auto gold = DP_OWN (gold, create) (
      DP_CCSDS_415_GOLD_TAPS_A, DP_CCSDS_415_GOLD_SEED_A_TEST,
      DP_CCSDS_415_GOLD_TAPS_B, DP_CCSDS_415_GOLD_SEED_B,
      DP_CCSDS_415_GOLD_STAGES);
  std::vector<uint8_t> code (DP_CCSDS_415_SF);
  dp_gold_generate (gold.get (), code.size (), code.data (), code.size ());
  return code;
}

} // namespace

// The signal in noise, one frame after another, its Doppler drifting through
// zero half-way; then the converter to the capture's rate.
void
Run::build_scene ()
{
  const double               sym   = DP_CCSDS_415_SYM_TEST;
  const dp_ccsds_415_scene_t point = dp_ccsds_415_scene (
      fc, SCENE_SPC, -DP_CCSDS_415_R_ENV_HZ_S * o_.seconds / 2.0,
      DP_CCSDS_415_FS);
  const double         fs  = SCENE_SPC * point.chip_rate;
  const char          *why = nullptr;
  dp_ccsds_415_frame_t frame;
  check (!dp_ccsds_415_frame_desc (&frame, nullptr, FRAME_OCTETS, &why),
         "the frame", why);
  dp_wfm_frame_desc_layout_t layout;
  dp_wfm_frame_desc_layout (&frame.desc, &layout);
  period_ = layout.frame_bits;

  dp_wfm_source_t signal = {};
  signal.type            = DP_WFM_SYNTH_DSSS;
  signal.snr             = o_.esn0_db;
  signal.snr_mode        = DP_WFM_SNR_ESNO;
  signal.seed            = 1;
  signal.sps             = SCENE_SPC;
  signal.symbol_rate     = sym;
  signal.data_code.kind  = DP_WFM_SEQ_LITERAL;
  signal.data_code.bits  = code_.data ();
  signal.data_code.len   = code_.size ();
  signal.frame           = &frame.desc;
  signal.data.kind       = DP_WFM_SEQ_PN;
  signal.data.reg_bits   = 9; // PN9
  // For every frame that starts in the run, and one more: the scene never
  // ends before the run does.
  signal.data.len   = 8 * FRAME_OCTETS
                      * (2 + static_cast<size_t> (o_.seconds * sym) / period_);
  signal.carrier_hz = fc;
  signal.doppler    = point.start_ppm;
  signal.doppler_rate = point.rate_ppm_s;

  dp_wfm_segment_t segment = {};
  segment.sources          = &signal;
  segment.n_sources        = 1;
  segment.fs               = fs;
  segment.delay_samples    = static_cast<size_t> (LEAD_IN_S * fs);
  scene_     = DP_OWN (wfm_compose, create_why) (&segment, 1, 0, 0);
  converter_ = DP_OWN (RateConverter, create) (point.ratio, 0);
  raw_.resize (CHUNK);
  // The most the converter makes of a chunk: the formula in
  // RateConverter_core.h under dp_RateConverter_execute_max_out (), which
  // answers for 65,536.
  const size_t most = static_cast<size_t> (CHUNK * point.ratio) + 2;
  x_.resize (most);
}

// ── The receiver ─────────────────────────────────────────────────────────

Run::Run (const Options &o, double carrier) : fc (carrier), o_ (o)
{
  code_ = gold_code ();
  build_scene ();

  // The receiver the library builds at the point, for Es/N0 4 dB. It reads
  // the point's frames, whose length each header gives, by the library's own
  // limits: -1, 0 and 0.0 ask for those.
  rx_ = DP_OWN (async_dsss_receiver, create_ccsds415) (
      code_.data (), code_.size (), fc, DP_CCSDS_415_FADE_HOLD_S, true,
      DP_CCSDS_415_FS, true, DP_CCSDS_415_SYM_TEST,
      dp_ccsds_415_frame_default (), -1, 0, 0.0);
  // The most symbols one call can return: sized to it, none is held back.
  out_.resize (dp_async_dsss_receiver_steps_max_out (rx_.get (), x_.size ()));

  // Telemetry: every probe the receiver has, under "rx.", and one of this
  // program's own, the chunk's processing time per sample. Probes first: the
  // capture sizes its ring from them.
  tlm = DP_OWN (tlm, create) (1);
  check (dp_async_dsss_receiver_set_telemetry (rx_.get (), tlm.get (), "rx", 1)
             == DP_OK,
         "the receiver attaches its probes");
  proc_id_ = dp_tlm_probe (tlm.get (), "app.proc_ns", 1);
  dp_sample_clock_init (&clock_, DP_CCSDS_415_FS, 0);
  const std::string path
      = o.out + "/ccsds415-" + fmt ("%.1fGHz", fc / 1e9) + ".tlm";
  capture_.reset (
      dp_tlm_capture_open (tlm.get (), x_.size (), path.c_str (), &clock_));
  check (capture_ != nullptr,
         "the capture should open: does the folder of " + path + " exist?");
}

size_t
Run::step ()
{
  if (elapsed_s () >= o_.seconds)
    return 0;
  dp_wfm_compose_execute (scene_.get (), c_ptr (raw_), CHUNK);
  const size_t n = dp_RateConverter_execute (converter_.get (), c_ptr (raw_),
                                             CHUNK, c_ptr (x_), x_.size ());
  // The capture takes the last chunk's records here.
  dp_tlm_set_now (tlm.get (), n_);
  const uint64_t t0 = dp_mono_ns ();
  const size_t got = dp_async_dsss_receiver_steps (rx_.get (), c_ptr (x_), n,
                                                   c_ptr (out_), out_.size ());
  const auto   ns  = static_cast<double> (dp_mono_ns () - t0);
  dp_tlm_emit_checked (tlm.get (), proc_id_, ns / static_cast<double> (n));
  total_ns_ += ns;
  n_ += n;

  status = dp_async_dsss_receiver_status (rx_.get ());
  symbols.insert (symbols.end (), out_.begin (),
                  out_.begin () + static_cast<std::ptrdiff_t> (got));
  // The first lock: a weak signal's can drop and come back.
  if (status.locked && std::isnan (lock_s))
    {
      lock_s      = elapsed_s ();
      locked_from = symbols.size () - got;
    }
  read_frames ();
  return n;
}

// The last good frame that ended in this chunk, for the display.
void
Run::read_frames ()
{
  std::vector<dp_frame_reader_row_t> rows (
      dp_async_dsss_receiver_frames_max_out (rx_.get ()));
  dp_async_dsss_receiver_frames (rx_.get (), 0, rows.data (), rows.size ());
  if (rows.empty ())
    return;
  std::vector<uint8_t> all (rows.back ().n_bits);
  dp_async_dsss_receiver_frame_bits (rx_.get (), rows.size () - 1, all.data (),
                                     all.size (), nullptr);
  const auto header = [&all] (const char *field)
    {
      uint64_t v = 0;
      dp_wfm_frame_desc_field (dp_ccsds_415_frame_default (), all.data (),
                               all.size (), field, &v, nullptr);
      return v;
    };
  last_frame
      = { rows.back ().data_bits / 8, header ("scid"), header ("vcid") };
}

double
Run::elapsed_s () const
{
  return std::max (0.0,
                   static_cast<double> (n_) / DP_CCSDS_415_FS - LEAD_IN_S);
}

// ── The score ────────────────────────────────────────────────────────────

Result
Run::finish (bool stopped)
{
  Result r;
  r.fc      = fc;
  r.proc_ns = mean_proc_ns ();
  if (stopped)
    r.stopped_s = elapsed_s ();
  r.lock_s          = lock_s;
  const auto expect = [&r] (bool ok, const std::string &why)
    {
      if (!ok)
        r.failed.push_back (why);
    };

  expect (
      stopped || r.locked (),
      fmt ("the receiver should lock, and never did in %g s.", o_.seconds));
  dp_tlm_set_now (tlm.get (), n_);
  expect (dp_tlm_capture_close (capture_.get ()) == DP_OK,
          "the capture should hold every record, and lost some.");
  if (!r.locked ())
    return r;

  // The frames sent whole after the first lock.
  const double rate = DP_CCSDS_415_SYM_TEST / static_cast<double> (period_);
  const double end  = stopped ? r.stopped_s : o_.seconds;
  const double sent = std::floor (end * rate) - std::ceil (lock_s * rate);
  r.frames_sent     = static_cast<size_t> (std::max (0.0, sent));
  // Brings out the last frame, and makes the counts final.
  dp_async_dsss_receiver_end (rx_.get ());
  read_frames ();
  r.frames_ok     = good_frames ();
  r.frames_failed = bad_frames ();
  // At another --esn0 the counts are shown and not judged.
  if (!stopped && o_.esn0_db == Options{}.esn0_db)
    expect (r.frames_ok > 0,
            r.frames_sent
                ? "a frame should pass its CRC, and none did."
                : "a whole frame should arrive once locked, and none did: use "
                  "a longer --seconds.");
  return r;
}

} // namespace ccsds415
