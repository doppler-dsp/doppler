// run.cpp -- what a user of the 415 link writes: the mission's code, the
// receiver with its telemetry, one chunk at a time, and what came of it.
// The signal, in place of a radio's, is made in scene.cpp.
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

// ── The receiver ─────────────────────────────────────────────────────────

Run::Run (const Options &o, double carrier)
    : fc (carrier), o_ (o), code_ (gold_code ()), scene_ (o, fc, code_)
{
  // The receiver set up for the CCSDS 415 link. For another link, use the
  // general async_dsss_receiver: the same one with every setting open.
  rx_ = DP_OWN (async_dsss_receiver, create_ccsds415) (
      code_.data (), code_.size (), fc, DP_CCSDS_415_FS,
      DP_CCSDS_415_SYM_TEST, true); // the sender takes out most of the Doppler
  x_.resize (scene_.most ());
  // The most symbols one call can return: sized to it, none is held back.
  out_.resize (dp_async_dsss_receiver_steps_max_out (rx_.get (), x_.size ()));

  // Telemetry: every probe the receiver has, under "rx.", and this
  // program's own: the chunk's processing time per sample, the time to lock,
  // and once each what plot.py has to know of the run. Probes first: the
  // capture sizes its ring from them.
  tlm = DP_OWN (tlm, create) (1);
  check (dp_async_dsss_receiver_set_telemetry (rx_.get (), tlm.get (), "rx", 1)
             == DP_OK,
         "the receiver attaches its probes");
  proc_id_ = dp_tlm_probe (tlm.get (), "app.proc_ns", 1);
  lock_id_ = dp_tlm_probe (tlm.get (), "app.lock_s", 1);
  const std::pair<int, double> facts[] = {
    { dp_tlm_probe (tlm.get (), "app.arrival_s", 1), Scene::LEAD_IN_S },
    { dp_tlm_probe (tlm.get (), "app.symbol_rate", 1),
      DP_CCSDS_415_SYM_TEST },
    { dp_tlm_probe (tlm.get (), "app.esn0_db", 1), o.esn0_db },
    { dp_tlm_probe (tlm.get (), "app.weakest_esn0_db", 1),
      DP_CCSDS_415_FLOOR_ESN0_DB },
    { dp_tlm_probe (tlm.get (), "app.doppler_start_hz", 1), scene_.start_hz },
    { dp_tlm_probe (tlm.get (), "app.doppler_rate_hz_s", 1),
      Scene::rate_hz_s },
  };
  dp_sample_clock_init (&clock_, DP_CCSDS_415_FS, 0);
  const std::string path
      = o.out + "/ccsds415-" + fmt ("%.1fGHz", fc / 1e9) + ".tlm";
  capture_.reset (
      dp_tlm_capture_open (tlm.get (), x_.size (), path.c_str (), &clock_));
  check (capture_ != nullptr,
         "the capture should open: does the folder of " + path + " exist?");
  for (const auto &fact : facts)
    dp_tlm_emit_checked (tlm.get (), fact.first, fact.second);
}

size_t
Run::step ()
{
  if (elapsed_s () >= o_.seconds)
    return 0;
  const size_t n = scene_.next (x_);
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
      dp_tlm_emit_checked (tlm.get (), lock_id_, lock_s);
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
  const double all_s = static_cast<double> (n_) / DP_CCSDS_415_FS;
  return std::max (0.0, all_s - Scene::LEAD_IN_S);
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
  const double rate = scene_.frames_a_second ();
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
