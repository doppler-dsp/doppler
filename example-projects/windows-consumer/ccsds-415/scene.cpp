// scene.cpp -- the signal the receiver is given, in place of a radio's:
// frames on the 415 link, in noise, with a Doppler that drifts.
#include "run.hpp"

#include <doppler/ccsds/ccsds_415_frame.h>

namespace ccsds415
{
namespace
{

constexpr int    SPC          = 2;    // samples a chip the scene is made at
constexpr size_t CHUNK        = 2048; // samples a chunk, as made
constexpr size_t FRAME_OCTETS = 256;  // of data in each frame
constexpr double HOUR_S       = 3600.0;

} // namespace

// One frame after another, the Doppler drifting through zero half-way; then
// the converter to the capture's rate. Without an end, the Doppler stays what
// it is, for it would drift out of the link's range; and the signal is an hour
// long and comes again, with the lead-in's noise between, because its data is
// kept in memory.
Scene::Scene (const Options &o, double fc, std::vector<uint8_t> &code)
    : rate_hz_s (o.continuous ? 0.0 : DP_CCSDS_415_R_ENV_HZ_S),
      start_hz (-DP_CCSDS_415_R_ENV_HZ_S * o.seconds / 2.0)
{
  const double               length = o.continuous ? HOUR_S : o.seconds;
  const double               sym   = DP_CCSDS_415_SYM_TEST;
  const dp_ccsds_415_scene_t point = dp_ccsds_415_scene (
      fc, SPC, start_hz, DP_CCSDS_415_FS);
  const double         fs  = SPC * point.chip_rate;
  const char          *why = nullptr;
  dp_ccsds_415_frame_t frame;
  check (!dp_ccsds_415_frame_desc (&frame, nullptr, FRAME_OCTETS, &why),
         "the frame", why);
  period_ = dp_ccsds_415_period (nullptr, nullptr, FRAME_OCTETS, nullptr, 0,
                                 nullptr, nullptr);

  dp_wfm_source_t signal = {};
  signal.type            = DP_WFM_SYNTH_DSSS;
  signal.snr             = o.esn0_db;
  signal.snr_mode        = DP_WFM_SNR_ESNO;
  signal.seed            = 1;
  signal.sps             = SPC;
  signal.symbol_rate     = sym;
  signal.data_code.kind  = DP_WFM_SEQ_LITERAL;
  signal.data_code.bits  = code.data ();
  signal.data_code.len   = code.size ();
  signal.frame           = &frame.desc;
  signal.data.kind       = DP_WFM_SEQ_PN;
  signal.data.reg_bits   = 9; // PN9
  // For every frame that starts in the run, and one more: the scene never
  // ends before the run does.
  signal.data.len   = 8 * FRAME_OCTETS
                      * (2 + static_cast<size_t> (length * sym) / period_);
  signal.carrier_hz = fc;
  signal.doppler    = point.start_ppm;
  signal.doppler_rate = o.continuous ? 0.0 : point.rate_ppm_s;

  dp_wfm_segment_t segment = {};
  segment.sources          = &signal;
  segment.n_sources        = 1;
  segment.fs               = fs;
  segment.delay_samples    = static_cast<size_t> (LEAD_IN_S * fs);
  scene_     = DP_OWN (wfm_compose, create_why) (&segment, 1, 0, o.continuous);
  converter_ = DP_OWN (RateConverter, create) (point.ratio, 0);
  raw_.resize (CHUNK);
  most_ = dp_RateConverter_execute_max_out (converter_.get (), CHUNK);
}

size_t
Scene::next (std::vector<cf32> &x)
{
  dp_wfm_compose_execute (scene_.get (), c_ptr (raw_), CHUNK);
  return dp_RateConverter_execute (converter_.get (), c_ptr (raw_), CHUNK,
                                   c_ptr (x), x.size ());
}

double
Scene::frames_a_second () const
{
  return DP_CCSDS_415_SYM_TEST / static_cast<double> (period_);
}

} // namespace ccsds415
