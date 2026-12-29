// run.cpp -- the run both front ends drive (run.hpp).
#include "run.hpp"

#include <doppler/ber/ber_core.h>
#include <doppler/ccsds/ccsds_415.h>
#include <doppler/ccsds/ccsds_415_frame.h>
#include <doppler/gold/gold_core.h>
#include <doppler/pn/pn_core.h>
#include <doppler/syncword/syncword_core.h>
#include <doppler/timing/timing_core.h>
#include <doppler/wfm/wfm_compose.h>
#include <doppler/wfm/wfm_core.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace ccsds415
{
namespace
{

// std::complex<float> is layout-compatible with float _Complex, so a
// vector's storage crosses to the C API by pointer.
float _Complex *
c_ptr (std::vector<cf32> &v)
{
  return reinterpret_cast<float _Complex *> (v.data ());
}

constexpr double LEAD_IN_S = 0.05; // noise alone before the signal arrives
constexpr double CN0_EVERY_S = 0.2; // the display's, five a second
constexpr double SIGNAL_DBFS = -40.0;
constexpr unsigned PAYLOAD_SEED = 1, PAYLOAD_PN = 15;
// The data lengths' own PN, apart from the data's.
constexpr unsigned LENGTH_SEED = 2;
// The largest shift, in symbols, the frame reader and the truth check read
// as a receiver slip rather than a frame elsewhere. Below 8: a frame-length
// field received with its lowest bit wrong moves where the next frame is
// due by one octet, 8 symbols, and that is not a slip.
constexpr size_t SLIP_MAX = 4;
// What "sustained" means for each lock flag is dp_ber_lock_symbol()'s
// own: 0 and 0.0 select its defaults, so this file does not restate them.
constexpr size_t LOCK_SUSTAIN = 0;
constexpr double LOCK_MIN_FRAC = 0.0;
constexpr int LAG_SPAN = 1000; // symbols the stream may start into the data

// The mission's code, a 1,023-chip Gold code from the CCSDS command-link
// generator (415.0-G-1 §5.2.2.4, Figure 5-1). The library leaves the code
// to the caller (ccsds_415.h: "the mission's, so it is an argument"), and
// its C face has no names for the standard's registers yet (#3348), so
// each argument is named here.
std::vector<uint8_t>
gold_code ()
{
  // Register A's polynomial x^10+x^9+x^8+x^6+x^3+x^2+1: fixed.
  const uint64_t taps_a = 934;
  // Register A's initial value: user dependent, so it picks the mission's
  // member of the family. 350 is Figure 5-2's worked example (PN Code
  // Library Table 1, code number 365).
  const uint64_t seed_a = 350;
  // Register B's polynomial and its initial value 1001001000: both fixed.
  const uint64_t taps_b = 567, seed_b = 73;
  // Ten-stage registers: a period of 2^10 - 1 = 1,023 chips.
  const uint32_t length = 10;
  std::vector<uint8_t> code (DP_CCSDS_415_SF);
  dp_gold_state_t *g = dp_gold_create (taps_a, seed_a, taps_b, seed_b, length);
  check (g != nullptr, "the Gold generator should open");
  dp_gold_generate (g, code.size (), code.data (), code.size ());
  dp_gold_destroy (g);
  return code;
}

// One period of the 415.1-B-1 stimulus (§1.4) with a frame of `octets`
// data octets: the library's description of it and the description's
// layout. The description points into `f`, so a Period is never copied.
struct Period
{
  dp_ccsds_415_frame_t f;
  dp_wfm_frame_desc_layout_t lay;

  explicit Period (unsigned octets)
  {
    const char *why = nullptr;
    check (dp_ccsds_415_frame_desc (&f, nullptr, octets, &why) == 0,
           std::string ("the frame description: ") + (why ? why : "?"));
    check (dp_wfm_frame_desc_layout (&f.desc, &lay) == 0,
           "the frame description lays out");
  }
  Period (const Period &) = delete;
  Period &operator= (const Period &) = delete;

  // A field's first bit in the period, by its name in the description.
  size_t
  off (const char *field) const
  {
    const int i = dp_wfm_frame_field_index (&f.desc, field);
    check (i >= 0, std::string ("the description has a field ") + field);
    return lay.field_off[i];
  }
};

// A data length, 1 to 1,017 octets with every value equally likely: ten
// bits of the length PN at a time, a draw outside the range rejected. A PN
// rather than <random>'s distributions, whose output differs between
// standard libraries, so every build sends the same stimulus.
unsigned
draw_octets (dp_pn_state_t *pn)
{
  for (;;)
    {
      uint8_t b[10];
      dp_pn_generate (pn, sizeof b, b, sizeof b);
      unsigned v = 0;
      for (const uint8_t bit : b)
        v = (v << 1) | bit;
      if (v >= DP_CCSDS_415_DATA_MIN && v <= DP_CCSDS_415_DATA_MAX)
        return v;
    }
}

// At least n bits of the stimulus, whole periods of it: the gap, the
// acquisition and start sequences, and one TC transfer frame, each frame
// with a data field of a length drawn per frame and filled from doppler's
// PN15. The library assembles every period from its description; this
// only draws the lengths and the data, and keeps where each period sits.
Stimulus
stimulus (size_t n)
{
  Owned<dp_pn_state_t, dp_pn_destroy> data (
      dp_pn_create_mls (0, PAYLOAD_SEED, PAYLOAD_PN, DP_PN_GALOIS));
  Owned<dp_pn_state_t, dp_pn_destroy> lengths (
      dp_pn_create_mls (0, LENGTH_SEED, PAYLOAD_PN, DP_PN_GALOIS));
  check (data && lengths, "the stimulus PNs should open");
  Stimulus s;
  std::vector<uint8_t> chunk (8 * DP_CCSDS_415_DATA_MAX), period;
  while (s.bits.size () < n)
    {
      const unsigned octets = draw_octets (lengths.get ());
      dp_pn_generate (data.get (), 8 * octets, chunk.data (), chunk.size ());
      // The library sizes and assembles the period (§1.4) from its
      // description; NULL out asks for its length.
      period.resize (dp_ccsds_415_period (nullptr, nullptr, octets, nullptr,
                                          0, nullptr, nullptr));
      size_t      data_off = 0;
      const char *why      = nullptr;
      check (!period.empty ()
                 && dp_ccsds_415_period (nullptr, chunk.data (), octets,
                                         period.data (), period.size (),
                                         &data_off, &why)
                        == period.size (),
             std::string ("a period assembles: ") + (why ? why : "?"));
      s.at.push_back (s.bits.size ());
      s.len.push_back (period.size ());
      s.data_at.push_back (s.bits.size () + data_off);
      s.data_len.push_back (8 * octets);
      s.bits.insert (s.bits.end (), period.begin (), period.end ());
    }
  return s;
}

} // namespace

// Reads the stimulus's frames from the receiver's decided symbols, a chunk
// at a time, with no truth: the receiver's side of the link. Each symbol
// is decided by its sign, a bit 1 for a negative real part (bit 0 is sent
// as +1); the stream's polarity is whatever the carrier loop settled on,
// and the start sequence says which.
//
// It finds a period by what §1.4 puts there for the purpose: the 128-bit
// acquisition sequence and the 16-bit start sequence after it, one 144-bit
// marker, searched in either polarity. The tolerance is the most errors
// whose false-frame probability over the bits searched is at most 1e-6
// (dp_syncword_max_errors_for()), so a noisy marker is found and data that
// happens to resemble one is not. It then reads the header's length through
// the library's description and checks the CRC; every frame found counts,
// whatever its CRC says. Once a frame's CRC holds, its length is trusted
// and the reader tracks: the next marker is one period on, where one place
// is tried, and a marker not there is a miss. After a frame whose CRC
// failed, whose length field may itself be wrong, the search resumes.
class FrameReader
{
public:
  // Where a frame was read: its period's first bit in the decided stream,
  // its bits, the polarity, and the CRC's verdict.
  struct Seen
  {
    size_t at, len;
    bool inverted, crc_ok;
  };

  FrameReader () : hdr_ (DP_CCSDS_415_DATA_MIN)
  {
    // Every period's fields up to the data sit at the same offsets, so the
    // shortest description reads any frame's header.
    start_ = hdr_.off ("start");
    acq_ = hdr_.off ("acq");
    header_end_ = hdr_.off ("data");
    // The marker's bits, as the library assembles them: the acquisition
    // and start sequences of a period (its data is irrelevant here).
    std::vector<uint8_t> data (8 * DP_CCSDS_415_DATA_MIN, 0),
        period (hdr_.lay.frame_bits);
    check (dp_wfm_frame_assemble_data (&hdr_.f.desc, nullptr, data.data (),
                                       period.data (), period.size ())
               == period.size (),
           "the marker's period assembles");
    marker_len_ = start_ + DP_CCSDS_415_START_BITS - acq_;
    sw_.reset (dp_syncword_create (&period[acq_], marker_len_));
    check (sw_ != nullptr, "the marker search should open");
    // One offset is tried while tracking.
    track_errors_ = tolerance (1);
  }

  void
  feed (const cf32 *syms, size_t n)
  {
    for (size_t i = 0; i < n; i++)
      bits_.push_back (syms[i].real () < 0.0f ? 1 : 0);
    if (bits_.size () >= need_)
      process ();
  }

  const FrameStats &
  stats () const
  {
    return st_;
  }
  const std::vector<Seen> &
  seen () const
  {
    return seen_;
  }
  const std::vector<uint8_t> &
  bits () const
  {
    return bits_;
  }

private:
  enum Outcome
  {
    NEED,   // not enough bits yet
    MISS,   // tracking: no start sequence where it should be
    REJECT, // searching: not a frame
    READ    // a frame was read and counted
  };

  // The most marker errors whose false-frame probability over `window`
  // offsets is at most 1e-6.
  uint32_t
  tolerance (size_t window) const
  {
    const int t = dp_syncword_max_errors_for (sw_.get (), window, 1e-6);
    return t > 0 ? static_cast<uint32_t> (t) : 0u;
  }

  // The frame whose start sequence begins at bit h, its marker found
  // with `errors` errors in polarity `inverted`. While tracking, the
  // marker is checked here first.
  Outcome
  read_at (size_t h, bool tracking, uint32_t errors = 0, bool inverted = false)
  {
    if (h < start_ + SLIP_MAX)
      return tracking ? MISS : REJECT;
    if (bits_.size () < h - start_ + header_end_ + SLIP_MAX)
      {
        need_ = h - start_ + header_end_ + SLIP_MAX;
        return NEED;
      }
    dp_syncword_result_t hit{ 1, 0, inverted ? 1 : 0, errors };
    if (tracking)
      {
        // The marker where the last frame puts the next, or within
        // SLIP_MAX symbols of it, where it has the fewest errors: a
        // receiver that slipped whole symbols puts it a few off, and the
        // shift is reported as a slip (the nearest of a tie).
        long best_d = 0;
        hit.found = 0;
        for (long d = 0; d <= static_cast<long> (SLIP_MAX); d++)
          for (const long sd : { d, -d })
            {
              const dp_syncword_result_t c = dp_syncword_find (
                  sw_.get (), &bits_[h + sd - start_ + acq_], marker_len_,
                  track_errors_);
              if (c.found && c.offset == 0
                  && (!hit.found || c.errors < hit.errors))
                {
                  hit = c;
                  best_d = sd;
                }
              if (d == 0)
                break;
            }
        if (!hit.found)
          return MISS;
        h = static_cast<size_t> (static_cast<long> (h) + best_d);
      }
    const size_t at = h - start_;
    const uint8_t flip = hit.inverted ? 1 : 0;

    // The header, through the shortest description: the frame-length field
    // holds the frame's octets less one (232.0-B-4 §4.1.2.7.2).
    buf_.assign (hdr_.lay.frame_bits, 0);
    for (size_t i = 0; i < header_end_; i++)
      buf_[i] = bits_[at + i] ^ flip;
    uint64_t length = 0;
    const char *why = nullptr;
    check (dp_wfm_frame_desc_field (&hdr_.f.desc, buf_.data (), buf_.size (),
                                    "length", &length, &why)
               == 0,
           std::string ("the length field reads: ") + (why ? why : "?"));
    const uint64_t octets = length + 1 - DP_CCSDS_415_HEADER_BITS / 8 - 2;
    if (length + 1 < DP_CCSDS_415_HEADER_BITS / 8 + 2 + DP_CCSDS_415_DATA_MIN
        || octets > DP_CCSDS_415_DATA_MAX)
      {
        if (!tracking)
          return REJECT;
        // Tracked, but no frame has this length: a frame whose header was
        // received wrong, so its end is unknown and the search resumes.
        count (h, at, 0, flip, false, hit.errors);
        st_.tracking = false;
        scan_ = h + 1;
        return READ;
      }

    const Period p (static_cast<unsigned> (octets));
    if (bits_.size () < at + p.lay.frame_bits)
      {
        need_ = at + p.lay.frame_bits;
        return NEED;
      }
    buf_.resize (p.lay.frame_bits);
    for (size_t i = 0; i < p.lay.frame_bits; i++)
      buf_[i] = bits_[at + i] ^ flip;
    const bool ok = dp_wfm_frame_desc_crc_ok (&p.f.desc, buf_.data ()) == 1;
    count (h, at, p.lay.frame_bits, flip, ok, hit.errors);
    // The header's fields as received, read back by name.
    uint64_t v = 0;
    if (dp_wfm_frame_desc_field (&p.f.desc, buf_.data (), buf_.size (),
                                 "scid", &v, nullptr)
        == 0)
      st_.scid = static_cast<unsigned> (v);
    if (dp_wfm_frame_desc_field (&p.f.desc, buf_.data (), buf_.size (),
                                 "vcid", &v, nullptr)
        == 0)
      st_.vcid = static_cast<unsigned> (v);
    if (dp_wfm_frame_desc_field (&p.f.desc, buf_.data (), buf_.size (),
                                 "seq", &v, nullptr)
        == 0)
      st_.seq = static_cast<unsigned> (v);
    st_.octets = static_cast<unsigned> (octets);
    // The next period's start sequence is one period on, if this frame's
    // length can be trusted: only when its CRC held. A failed frame's
    // length field may be wrong itself, so the search resumes after its
    // start instead.
    if (ok)
      {
        next_ = h + p.lay.frame_bits;
        st_.tracking = true;
      }
    else
      {
        st_.tracking = false;
        scan_ = h + 1;
      }
    return READ;
  }

  void
  count (size_t h, size_t at, size_t len, uint8_t flip, bool ok,
         uint32_t errors)
  {
    // A frame a few symbols from where the last one, read at its own
    // length, ended: the stream slipped whole symbols between them. Further
    // off is a length field received wrong, not a slip, and is not
    // counted.
    if (expect_)
      {
        const long by = static_cast<long> (h) - static_cast<long> (expect_);
        if (by != 0 && std::labs (by) <= static_cast<long> (SLIP_MAX))
          {
            st_.slips++;
            st_.slip_at = h;
            st_.slip_by = by;
          }
      }
    expect_ = len ? h + len : 0;
    st_.found++;
    (ok ? st_.crc_ok : st_.crc_failed)++;
    st_.any = true;
    st_.inverted = flip != 0;
    st_.start_errors = errors;
    seen_.push_back ({ at, len, flip != 0, ok });
    last_h_ = h;
  }

  void
  process ()
  {
    need_ = 0;
    for (;;)
      {
        if (st_.tracking)
          {
            const Outcome o = read_at (next_, true);
            if (o == NEED)
              return;
            if (o == MISS)
              {
                st_.missed++;
                st_.tracking = false;
                scan_ = last_h_ + 1;
              }
            continue;
          }
        if (bits_.size () < scan_ + marker_len_)
          return;
        const size_t window = bits_.size () - scan_ - marker_len_ + 1;
        const dp_syncword_result_t hit
            = dp_syncword_find (sw_.get (), &bits_[scan_],
                                bits_.size () - scan_, tolerance (window));
        if (!hit.found)
          {
            // The last bits may be a marker's first: keep them.
            scan_ = bits_.size () - (marker_len_ - 1);
            return;
          }
        // The search answers with the FIRST offset within the tolerance,
        // and the acquisition sequence alternates, so a marker shifted by
        // two bits still matches all of it and the first answer can come a
        // few bits early. The marker sits where its errors are fewest, so
        // the offsets the marker's length on are compared and the fewest
        // taken (the earliest of a tie).
        size_t m = scan_ + hit.offset;
        dp_syncword_result_t best = hit;
        if (bits_.size () < m + 2 * marker_len_)
          {
            scan_ = m;
            need_ = m + 2 * marker_len_;
            return;
          }
        for (size_t k = 1; k < marker_len_; k++)
          {
            const dp_syncword_result_t c
                = dp_syncword_find (sw_.get (), &bits_[scan_ + hit.offset + k],
                                    marker_len_, best.errors);
            if (c.found && c.offset == 0 && c.errors < best.errors)
              {
                best = c;
                m = scan_ + hit.offset + k;
              }
          }
        // The marker starts at the acquisition sequence; h is the start
        // sequence's first bit.
        const size_t h = m + (start_ - acq_);
        const Outcome o
            = read_at (h, false, best.errors, best.inverted != 0);
        if (o == NEED)
          {
            // Search again from this marker once the frame's bits are in.
            scan_ = h - (start_ - acq_);
            return;
          }
        if (o == REJECT)
          scan_ = h + 1;
      }
  }

  const Period hdr_;
  size_t start_ = 0, acq_ = 0, header_end_ = 0, marker_len_ = 0;
  Owned<dp_syncword_state_t, dp_syncword_destroy> sw_;
  uint32_t track_errors_ = 0;
  std::vector<uint8_t> bits_, buf_;
  size_t scan_ = 0, next_ = 0, last_h_ = 0, need_ = 0;
  size_t expect_ = 0; // where the next start sequence is due, or 0
  FrameStats st_;
  std::vector<Seen> seen_;
};

double
sample_period_ns ()
{
  return 1e9 / DP_CCSDS_415_FS;
}

[[noreturn]] void
fail (const std::string &why)
{
  throw std::runtime_error (why);
}

int
failed (const std::exception &e)
{
  std::fprintf (stderr, "error: %s\n", e.what ());
  return 1;
}

void
check (bool ok, const std::string &why)
{
  if (!ok)
    fail (why);
}

// A whole option value as a number, or a failed check naming the option:
// strtod and strtoul read "abc" as 0 and "6x" as 6 without complaint.
static double
number (const std::string &opt, const std::string &v)
{
  char *end = nullptr;
  errno = 0;
  const double x = std::strtod (v.c_str (), &end);
  check (!v.empty () && end == v.c_str () + v.size () && errno == 0
             && std::isfinite (x),
         opt + " takes a number, not '" + v + "'");
  return x;
}

static size_t
count (const std::string &opt, const std::string &v)
{
  char *end = nullptr;
  errno = 0;
  const unsigned long long x = std::strtoull (v.c_str (), &end, 10);
  check (!v.empty () && v[0] != '-' && end == v.c_str () + v.size ()
             && errno == 0,
         opt + " takes a whole number, not '" + v + "'");
  return static_cast<size_t> (x);
}

void
parse (int argc, char **argv, Options &o, bool tui)
{
  o.carriers = { DP_CCSDS_415_FC_LO, DP_CCSDS_415_FC_HI };
  for (int i = 1; i < argc; i++)
    {
      const std::string a = argv[i];
      if (a == "-h" || a == "--help")
        {
          std::printf (
              "usage: %s [--carrier lo|hi|both] [--esn0 DB] [--seconds S]\n"
              "       [--chunk N] [--out DIR]%s\n"
              "  --carrier   2.2 GHz (lo), 2.8 GHz (hi) or both (default)\n"
              "  --esn0      Es/N0 at the receiver input, dB (default %g)\n"
              "  --seconds   signal duration after the lead-in (default %g)\n"
              "  --chunk     samples a push, at least %zu (default %zu)\n"
              "  --out       directory for the captures (default .)\n"
              "  --verbose   print every figure, not only the main ones\n"
              "  --errors    print where the bit errors fall in the scored "
              "stream\n"
              "  --drop-symbol N, --repeat-symbol N\n"
              "              force a whole-symbol slip: drop or repeat the "
              "decided\n"
              "              symbol at index N (a test of the frame reader)\n",
              tui ? "ccsds415-tui" : "ccsds415",
              tui ? " [--unpaced] [--snapshot]" : "", o.esn0_db, o.seconds,
              MIN_CHUNK, o.chunk);
          if (tui)
            std::printf (
                "  --unpaced  run as fast as it goes, not at real time\n"
                "  --snapshot no terminal: run unpaced, print the last "
                "frame\n"
                "  q          quit early, through the same checks\n");
          std::exit (0);
        }
      if (a == "--drop-symbol" || a == "--repeat-symbol")
        {
          check (i + 1 < argc, a + " needs a value");
          const size_t k = count (a, argv[++i]);
          (a == "--drop-symbol" ? o.drop_symbol : o.repeat_symbol) = k;
          continue;
        }
      if (a == "--verbose")
        {
          o.verbose = true;
          continue;
        }
      if (a == "--errors")
        {
          o.errors = true;
          continue;
        }
      if (tui && a == "--unpaced")
        {
          o.paced = false;
          continue;
        }
      if (tui && a == "--snapshot")
        {
          o.snapshot = true;
          o.paced = false;
          continue;
        }
      check (i + 1 < argc, a + " needs a value");
      const std::string v = argv[++i];
      if (a == "--carrier")
        {
          if (v == "lo")
            o.carriers = { DP_CCSDS_415_FC_LO };
          else if (v == "hi")
            o.carriers = { DP_CCSDS_415_FC_HI };
          else
            check (v == "both", "--carrier is lo, hi or both");
        }
      else if (a == "--esn0")
        o.esn0_db = number (a, v);
      else if (a == "--seconds")
        o.seconds = number (a, v);
      else if (a == "--chunk")
        o.chunk = count (a, v);
      else if (a == "--out")
        o.out = v;
      else
        fail ("unknown option " + a);
    }
  check (o.chunk >= MIN_CHUNK,
         "--chunk is at least " + std::to_string (MIN_CHUNK));
  check (o.seconds > 0.0 && std::isfinite (o.seconds),
         "--seconds is positive");
}

// The capture, streamed: one composed scene at two samples a chip, then one
// rate converter to the capture rate.
class Scene
{
public:
  Scene (std::vector<uint8_t> &code, std::vector<uint8_t> &payload, double fc,
         double esn0_db, double seconds, size_t chunk)
      : chunk_ (chunk), raw_ (chunk)
  {
    // The point's rates and its Doppler ramp, in ppm of the carrier. The
    // ramp crosses zero at mid-run.
    const double start_hz = -DP_CCSDS_415_R_ENV_HZ_S * seconds / 2.0;
    const dp_ccsds_415_scene_t s
        = dp_ccsds_415_scene (fc, 2.0, start_hz, DP_CCSDS_415_FS);
    const double fs = 2.0 * s.chip_rate;

    // The signal, clean, and the noise as a source of its own. The signal
    // is low enough to keep the noise under 0 dBFS, a level's limit.
    dp_wfm_source_t src[2] = {};
    dp_wfm_source_t &sig = src[0], &noise = src[1];
    sig.type = DP_WFM_SYNTH_DSSS;
    sig.snr = DP_WFM_SYNTH_SNR_CLEAN;
    sig.sps = 2;
    sig.level = SIGNAL_DBFS;
    sig.symbol_rate = DP_CCSDS_415_SYM_TEST;
    sig.data_code = literal (code, code.size ());
    sig.data = literal (payload,
                        static_cast<size_t> (seconds * DP_CCSDS_415_SYM_TEST));
    sig.carrier_hz = fc;
    sig.doppler = s.start_ppm;
    sig.doppler_rate = s.rate_ppm_s;
    // Es/N0 over one symbol's fs / SYM samples.
    noise.type = DP_WFM_SYNTH_NOISE;
    noise.snr = DP_WFM_SYNTH_SNR_CLEAN;
    noise.seed = 1;
    noise.level
        = sig.level + 10.0 * std::log10 (fs / DP_CCSDS_415_SYM_TEST) - esn0_db;

    // The noise runs through the lead-in, before the signal arrives. The
    // segment's length is the signal's: its data's end.
    dp_wfm_segment_t seg = {};
    seg.sources = src;
    seg.n_sources = 2;
    seg.fs = fs;
    seg.delay_samples = static_cast<size_t> (LEAD_IN_S * fs);
    const char *why = nullptr;
    scene_.reset (dp_wfm_compose_create_why (&seg, 1, 0, 0, &why));
    check (scene_ != nullptr, std::string ("the scene: ") + (why ? why : "?"));
    rc_.reset (dp_RateConverter_create (s.ratio, 0));
    check (rc_ != nullptr, "the rate converter should open");
    conv_.resize (2 * chunk + 64);
  }

  // Fill x with the next chunk; false once the signal ends inside it. The
  // converter's output length varies by a sample from call to call, so what
  // a chunk does not take waits for the next.
  bool
  next (std::vector<cf32> &x)
  {
    while (held_.size () < chunk_)
      {
        const size_t n = dp_wfm_compose_execute (scene_.get (), c_ptr (raw_),
                                                 raw_.size ());
        if (!n)
          return false;
        const size_t m = dp_RateConverter_execute (
            rc_.get (), c_ptr (raw_), n, c_ptr (conv_), conv_.size ());
        held_.insert (held_.end (), conv_.begin (), conv_.begin () + m);
      }
    std::copy_n (held_.begin (), chunk_, x.begin ());
    held_.erase (held_.begin (), held_.begin () + chunk_);
    return true;
  }

  static size_t
  lead_in ()
  {
    return static_cast<size_t> (LEAD_IN_S * DP_CCSDS_415_FS);
  }

private:
  static dp_wfm_seq_t
  literal (std::vector<uint8_t> &bits, size_t n)
  {
    dp_wfm_seq_t q = {};
    q.kind = DP_WFM_SEQ_LITERAL;
    q.bits = bits.data ();
    q.len = n;
    return q;
  }

  size_t chunk_;
  Owned<dp_wfm_compose_state_t, dp_wfm_compose_destroy> scene_;
  Owned<dp_RateConverter_state_t, dp_RateConverter_destroy> rc_;
  std::vector<cf32> raw_, conv_, held_;
};

// The noise is the scene less the same scene all but noiseless, both through
// equal converters. Over each symbol's worth of samples it is correlated
// with the clean signal: Es is the clean energy, N0 the correlation's
// variance over it.
double
scene_esn0_db (double fc, double esn0_db, double seconds, size_t &symbols)
{
  const size_t chunk = 4096;
  const double clean_db = 200.0; // Es/N0 with no noise to speak of
  std::vector<uint8_t> code = gold_code ();
  Stimulus stim = stimulus (static_cast<size_t> (seconds * DP_CCSDS_415_SYM_TEST));
  Scene noisy (code, stim.bits, fc, esn0_db, seconds, chunk);
  Scene clean (code, stim.bits, fc, clean_db, seconds, chunk);
  std::vector<cf32> x (chunk), s (chunk);
  const size_t span
      = static_cast<size_t> (DP_CCSDS_415_FS / DP_CCSDS_415_SYM_TEST);
  std::complex<double> corr = 0.0;
  double energy = 0.0, es = 0.0, n0 = 0.0;
  size_t skip = 2 * Scene::lead_in (), k = 0; // past the signal's arrival
  symbols = 0;
  while (noisy.next (x) && clean.next (s))
    for (size_t i = 0; i < chunk; i++)
      {
        if (skip)
          {
            skip--;
            continue;
          }
        const std::complex<double> c = s[i];
        corr += (std::complex<double> (x[i]) - c) * std::conj (c);
        energy += std::norm (c);
        if (++k < span)
          continue;
        es += energy;
        n0 += std::norm (corr) / energy;
        symbols++;
        corr = 0.0;
        energy = 0.0;
        k = 0;
      }
  check (symbols > 0, "the scene should have symbols to measure");
  return 10.0 * std::log10 (es / n0);
}

Run::Run (const Options &o, double fc) : o_ (o), fc_ (fc)
{
  char name[32];
  std::snprintf (name, sizeof name, "ccsds415-%.1fGHz", fc / 1e9);
  name_ = name;
  code_ = gold_code ();
  // One longest period past the scene's end, so a scene too short for a
  // whole frame can say when the first one ends.
  stim_ = stimulus (
      static_cast<size_t> ((o.seconds + LEAD_IN_S) * DP_CCSDS_415_SYM_TEST)
      + Period (DP_CCSDS_415_DATA_MAX).lay.frame_bits);
  reader_ = std::make_unique<FrameReader> ();

  // The receiver the library builds at the point, for Es/N0 4 dB.
  const char *why = nullptr;
  rx_.reset (dp_async_dsss_receiver_create_ccsds415 (
      code_.data (), code_.size (), fc, 0.0, true, DP_CCSDS_415_FS, true,
      DP_CCSDS_415_SYM_TEST, dp_ccsds_415_frame_default (), -1, 0, 0.0,
      &why));
  check (rx_ != nullptr, std::string ("the receiver: ") + (why ? why : "?"));

  // Telemetry: every probe the receiver has, under "rx.", and one of this
  // program's own, the chunk's processing time per sample. Probes first:
  // the capture sizes its ring from them.
  tlm_.reset (dp_tlm_create (1 << 12));
  check (tlm_ != nullptr, "the telemetry context should open");
  check (dp_async_dsss_receiver_set_telemetry (rx_.get (), tlm_.get (), "rx",
                                               1)
             == DP_OK,
         "the receiver attaches its probes");
  proc_id_ = dp_tlm_probe (tlm_.get (), "app.proc_ns", 1);
  check (proc_id_ >= 0, "the timing probe should register");
  cn0_id_ = dp_tlm_probe_id (tlm_.get (), "rx.cn0");
  check (cn0_id_ >= 0, "the receiver should have a C/N0 probe");

  // The capture: lossless by construction when every boundary is at most
  // one chunk apart, with the sample clock as its time base.
  dp_sample_clock_init (&clock_, DP_CCSDS_415_FS, 0);
  const std::string path = o.out + "/" + name_ + ".tlm";
  cap_.reset (
      dp_tlm_capture_open (tlm_.get (), o.chunk, path.c_str (), &clock_));
  check (cap_ != nullptr, "the capture should open: does the folder of "
                              + path + " exist?");

  scene_ = std::make_unique<Scene> (code_, stim_.bits, fc, o.esn0_db,
                                    o.seconds, o.chunk);
  x_.resize (o.chunk);
  // The most one call of a chunk can deliver: sized to it, no call holds
  // symbols back or refuses its input (dp_async_dsss_receiver_steps()).
  out_.resize (dp_async_dsss_receiver_steps_max_out (rx_.get (), o.chunk));
}

Run::~Run () = default;

double
Run::elapsed_s () const
{
  return std::max (0.0, static_cast<double> (n_) / DP_CCSDS_415_FS
                            - LEAD_IN_S);
}

double
Run::length_s () const
{
  return o_.seconds;
}

std::vector<cf32>
Run::last_symbols (size_t n) const
{
  return { syms_.end () - std::min (n, syms_.size ()), syms_.end () };
}

double
Run::symbol_level (size_t n) const
{
  const std::vector<uint8_t> &locked = flags_[0]; // of each symbol
  const auto from = static_cast<size_t> (
      std::find (locked.begin (), locked.end (), 1) - locked.begin ());
  if (syms_.size () < from + n)
    return NAN;
  double sum = 0.0;
  for (size_t i = from; i < from + n; i++)
    sum += std::fabs (syms_[i].real ());
  return sum / static_cast<double> (n);
}

// The chunk's records wait in the telemetry ring until the capture takes
// them at the next chunk's start. This looks at them there and leaves them,
// so the capture still gets every one. It is not the way to read telemetry in
// general: that is dp_tlm_read(), which takes the records away, and here the
// capture needs them too.
void
Run::read_cn0 ()
{
  if (st_.state != DP_ASYNC_DSSS_RX_TRACKING)
    {
      cn0_ = NAN;
      cn0_sum_ = 0.0;
      cn0_n_ = 0;
      cn0_from_ = n_;
      return;
    }
  const size_t n = dp_tlm_avail (tlm_.get ());
  const auto *recs = reinterpret_cast<const dp_tlm_rec_t *> (
      dp_tlmr_peek (tlm_->ring, n));
  for (size_t i = 0; recs && i < n; i++)
    if (recs[i].probe == cn0_id_)
      {
        cn0_sum_ += recs[i].value > 0.0f ? recs[i].value : NAN; // 0: no signal
        cn0_n_++;
      }
  if (static_cast<double> (n_ - cn0_from_) < CN0_EVERY_S * DP_CCSDS_415_FS)
    return;
  cn0_ = cn0_n_ ? cn0_sum_ / static_cast<double> (cn0_n_) : NAN;
  cn0_sum_ = 0.0;
  cn0_n_ = 0;
  cn0_from_ = n_;
}

bool
Run::step ()
{
  if (!scene_->next (x_))
    return false;
  // The boundary: the capture drains the chunk just finished.
  dp_tlm_set_now (tlm_.get (), n_);
  // The timed span is the receiver call and nothing else.
  const uint64_t t0 = dp_mono_ns ();
  const size_t got = dp_async_dsss_receiver_steps (
      rx_.get (), c_ptr (x_), o_.chunk, c_ptr (out_), out_.size ());
  const uint64_t dt = dp_mono_ns () - t0;
  // Sized from the bound, every call takes its chunk; one that did not
  // would mean the bound is wrong. Recorded, not exited on: the TUI must
  // restore the terminal before a check reports, so the finish reports it
  // and the run stops here.
  if (dp_async_dsss_receiver_get_consumed (rx_.get ()) != o_.chunk)
    {
      refused_ = true;
      return false;
    }
  last_ns_ = static_cast<double> (dt) / static_cast<double> (o_.chunk);
  dp_tlm_emit_checked (tlm_.get (), proc_id_, last_ns_);
  total_ns_ += dt;
  worst_ns_ = std::max (worst_ns_, last_ns_);
  st_ = dp_async_dsss_receiver_status (rx_.get ());
  read_cn0 ();
  // A forced whole-symbol slip (--drop-symbol, --repeat-symbol): the
  // symbol at that index is dropped, or sent twice, before anything here
  // reads it, as a receiver that slipped would. A test of what the reader
  // and the report do across a slip, not a model of one.
  const size_t from = syms_.size ();
  for (size_t i = 0; i < got; i++)
    {
      // Indexed by the receiver's own symbols, which a drop does not stop.
      const size_t k = rx_syms_++;
      const int copies
          = k == o_.drop_symbol ? 0 : k == o_.repeat_symbol ? 2 : 1;
      // The flags of a receiver searching or refining are not its link's.
      const bool tr = st_.state == DP_ASYNC_DSSS_RX_TRACKING;
      const int up[N_LOCK_FLAGS]
          = { st_.locked, st_.code_locked, st_.carrier_locked,
              st_.demod_carrier_locked, st_.sync_locked };
      for (int c = 0; c < copies; c++)
        {
          syms_.push_back (out_[i]);
          for (size_t q = 0; q < N_LOCK_FLAGS; q++)
            flags_[q].push_back (static_cast<uint8_t> (tr && up[q]));
        }
    }
  emitted_.push_back (syms_.size ());
  if (decl_from_ == SIZE_MAX
      && dp_async_dsss_receiver_get_polarity_known (rx_.get ()) == 1)
    {
      decl_from_ = from;
      decl_to_   = syms_.size ();
    }
  // The frames, read from what this chunk decided: outside the timed span.
  reader_->feed (syms_.data () + from, syms_.size () - from);
  n_ += o_.chunk;
  return true;
}

// Where the scored window opens: the latest of the five lock flags'
// sustained symbols, or -1 if any never sustained. The design's rule
// (async-dsss-receiver.md §4.12, "The error-rate window"), through the one
// primitive the certification record opens its window with.
int64_t
Run::window_start () const
{
  const uint8_t *fl[N_LOCK_FLAGS];
  for (size_t q = 0; q < N_LOCK_FLAGS; q++)
    fl[q] = flags_[q].data ();
  const size_t n = flags_[0].size ();
  return dp_ber_lock_all (fl, N_LOCK_FLAGS, n, LOCK_SUSTAIN, LOCK_MIN_FRAC,
                          n, nullptr);
}

// The time a symbol index is reached, in seconds from the arrival: the
// chunk that emitted it, less the lead-in before the signal.
double
Run::arrival_s (size_t index) const
{
  size_t c = 0;
  while (emitted_[c] <= index)
    c++;
  return (static_cast<double> (c + 1) * o_.chunk
          - static_cast<double> (Scene::lead_in ()))
         / DP_CCSDS_415_FS;
}

Result
Run::finish ()
{
  dp_tlm_set_now (tlm_.get (), n_);
  Result r;
  r.fc = fc_;
  r.chunks = emitted_.size ();
  r.proc_ns = mean_proc_ns ();
  r.worst_ns = worst_ns_;
  r.ran = r.chunks > 0;
  const auto expect = [&r] (bool ok, const std::string &why) {
    if (!ok)
      r.failed.push_back (why);
    return ok;
  };
  expect (!refused_, "the receiver should take every chunk whole, and refused "
                     "one: the bound its output is sized from is wrong.");

  // Score: the window opens where the lock is sustained (window_start()),
  // and the meter finds where the stream sits in the payload.
  const int64_t lock_lo = window_start ();
  r.locked = expect (
      lock_lo >= 0,
      "the receiver should lock within " + fmt ("%g s", DP_CCSDS_415_LOCK_S)
          + " of the signal's arrival, and never did in "
          + fmt ("%g s.", o_.seconds));

  // Complete, or the capture has a hole: close says which.
  expect (dp_tlm_capture_close (cap_.get ()) == DP_OK,
          "the capture should hold every record, and lost some.");
  // Every probe the receiver has, and ours, reached the file: a run that
  // searched, handed over, refined and tracked exercises all of them. One
  // that never locked leaves most of them silent, so after the lock's own
  // check, and in one sentence.
  std::vector<std::string> silent;
  const size_t probes = dp_tlm_probe_count (tlm_.get ());
  for (size_t i = 0; i < probes; i++)
    {
      const int id = dp_tlm_probe_id_at (tlm_.get (), i);
      if (!dp_tlm_emitted (tlm_.get (), id))
        silent.push_back (dp_tlm_probe_name (tlm_.get (), id));
    }
  std::string names;
  for (size_t i = 0; o_.verbose && i < silent.size (); i++)
    names += (i ? ", " : ": ") + silent[i];
  expect (silent.empty (),
          "every telemetry probe should record: " + grouped (silent.size ())
              + " did not"
              + (o_.verbose ? names + "."
                 : silent.empty ()
                     ? std::string ()
                     : ", the first " + silent[0]
                           + " (--verbose names them all)."));
  if (!r.locked)
    return r;
  r.lock_s = arrival_s (static_cast<size_t> (lock_lo));
  expect (r.lock_s <= DP_CCSDS_415_LOCK_S,
          "the receiver should lock within "
              + fmt ("%g s", DP_CCSDS_415_LOCK_S)
              + " of the signal's arrival, and took "
              + fmt ("%.2f s.", r.lock_s));
  // The polarity is unknown until the receiver declares it, from the first
  // code-only window after lock. Outputs before the declaration are raw, so
  // scoring and the frame verdicts open at its end, never before it.
  r.declared = expect (decl_from_ != SIZE_MAX,
                       "the receiver should find the signal's polarity in a "
                       "gap between frames, and never did.");
  if (!r.declared)
    return r;
  const int64_t lo = std::max<int64_t> (lock_lo,
                                        static_cast<int64_t> (decl_to_));
  // The declaration's last symbol: decl_to_ is one past it, and one past the
  // last emitted symbol would be past every chunk.
  r.decl_s = arrival_s (decl_to_ - 1);
  Owned<dp_ber_meter_state_t, dp_ber_meter_destroy> meter (
      dp_ber_meter_create (2, 0, 0.0));
  check (meter != nullptr, "the BER meter should open");
  check (dp_ber_meter_set_truth (meter.get (), stim_.bits.data (),
                                 stim_.bits.size ())
             == 0,
         "the meter should take the stimulus");
  // The meter finds a stretch of data to align on, a lag span into the
  // window, and scores from its end.
  r.ber = dp_ber_meter_measure (meter.get (), c_ptr (syms_), syms_.size (),
                                o_.esn0_db, static_cast<size_t> (lo), 0,
                                LAG_SPAN, 0.0);
  r.scored = expect (
      r.ber.refused == 0,
      std::string ("the symbols should line up with the bits sent, and do "
                   "not: ")
          + dp_ber_align_why (meter->last.refusal) + " (it needs at least "
          + grouped (r.ber.least) + " symbols, the run gave "
          + grouped (syms_.size ()) + ").");
  if (!r.scored)
    return r;
  r.conf = meter->conf;
  if (o_.errors)
    print_errors (meter.get (), r.ber.lo);
  // The most errors allowed: theory's rate at the Es/N0 run less the
  // allowed loss. The check fails only when the meter's exact interval lies
  // wholly above it, so a run too short to tell passes, and a receiver
  // worse than theory by more than the loss fails once the bits scored show
  // it. No bits scored has an interval from 0, which no bound refuses: it
  // fails on its own.
  r.ber_allowed = dp_ber_theory_ber (
      2, std::pow (10.0, (r.ber.esn0_db - LOSS_DB) / 10.0));
  expect (r.ber.bits > 0, "bits should be scored, and none were.");
  expect (r.ber.ber_lo <= r.ber_allowed,
          "the bit error rate should be at most "
              + fmt ("%.1e", r.ber_allowed) + ", which is theory's with "
              + fmt ("%g dB", LOSS_DB) + " of loss, and is "
              + fmt ("%.1e", r.ber.ber) + " (at least "
              + fmt ("%.1e", r.ber.ber_lo) + ", with "
              + fmt ("%.0f%% confidence).", 100.0 * r.conf));

  // The frames, against the truth, at the lag the meter detected
  // (symbol i carries stimulus bit i + lag): every period sent whole
  // inside the locked stream must have been read, and each CRC verdict must
  // be what comparing the frame with what was sent says. A frame read
  // where no period begins is a wrong verdict too.
  const long lag = dp_ber_meter_get_lag (meter.get ());
  // The declaration must land in a code-only gap of the stimulus: the gap
  // is the only stretch before a frame that carries no data, so an edge
  // inside a frame means the detector declared on data. The failing case is
  // that, and the check names the period and the offset.
  {
    const long d0 = static_cast<long> (decl_from_) + lag;
    const long d1 = static_cast<long> (decl_to_) - 1 + lag;
    size_t hit = stim_.at.size ();
    for (size_t i = 0; i < stim_.at.size (); i++)
      if (static_cast<long> (stim_.at[i]) <= d0
          && d0 < static_cast<long> (stim_.at[i] + stim_.len[i]))
        {
          hit = i;
          break;
        }
    const std::string where = "the polarity should be found in a gap between "
                              "frames, and was found ";
    if (expect (hit < stim_.at.size (), where + "where nothing was sent."))
      {
        const size_t gap
            = Period (static_cast<unsigned> (stim_.data_len[hit] / 8))
                  .off ("acq");
        const size_t gap_end = stim_.at[hit] + gap;
        expect (d1 < static_cast<long> (gap_end),
                where + "in a frame, at bit "
                    + grouped (static_cast<size_t> (d1))
                    + ": the gap there ends at bit " + grouped (gap_end)
                    + ".");
      }
  }
  const auto in_window = [&] (long at, size_t len) {
    return at >= lo && at + static_cast<long> (len) <= static_cast<long> (syms_.size ());
  };
  for (size_t i = 0; i < stim_.at.size (); i++)
    if (in_window (static_cast<long> (stim_.at[i]) - lag, stim_.len[i]))
      r.frames_sent++;
  // With none, the --seconds that would end with the first period that
  // starts in the window: the scene's symbols, less the lead-in's.
  std::string first_end;
  for (size_t i = 0; !r.frames_sent && i < stim_.at.size (); i++)
    if (static_cast<long> (stim_.at[i]) - lag >= lo)
      {
        const double need = static_cast<double> (stim_.at[i] + stim_.len[i])
                            / DP_CCSDS_415_SYM_TEST;
        first_end = " The first ends " + fmt ("%.1f s", need)
                    + " into the signal: use --seconds "
                    + fmt ("%.1f", std::ceil (need * 10.0) / 10.0)
                    + " or more.";
        break;
      }
  expect (r.frames_sent > 0,
          "a whole frame should arrive once locked, and none did."
              + first_end);
  const std::vector<uint8_t> &rx = reader_->bits ();
  for (const FrameReader::Seen &f : reader_->seen ())
    {
      if (!in_window (static_cast<long> (f.at), f.len))
        continue;
      r.frames_read++;
      (f.crc_ok ? r.frames_ok : r.frames_failed)++;
      // The period this frame is: the nearest period start within
      // SLIP_MAX symbols of where the meter's one lag puts it. A receiver
      // that slipped whole symbols moves every later frame by the slip,
      // and the reader follows it, so the shift is a slip to report, not a
      // frame read where none was sent.
      const long t = static_cast<long> (f.at) + lag;
      const long slip = static_cast<long> (SLIP_MAX);
      auto p = std::lower_bound (stim_.at.begin (), stim_.at.end (),
                                 static_cast<size_t> (std::max (t - slip, 0L)));
      auto best = stim_.at.end ();
      for (; p != stim_.at.end () && static_cast<long> (*p) <= t + slip; ++p)
        if (best == stim_.at.end ()
            || std::labs (static_cast<long> (*p) - t)
                   < std::labs (static_cast<long> (*best) - t))
          best = p;
      // A frame read where no period begins is wrong whatever its CRC
      // says: nothing was sent there.
      if (best == stim_.at.end ())
        {
          r.frames_wrong++;
          continue;
        }
      const size_t i = static_cast<size_t> (best - stim_.at.begin ());
      const long shift = static_cast<long> (*best) - t;
      if (shift != 0)
        {
          if (!r.frames_shifted)
            {
              r.shift_at = f.at;
              r.shift_by = shift;
            }
          r.frames_shifted++;
        }
      const size_t tp = *best;
      // Read at a period's start with another length: its length field
      // arrived wrong, and only a CRC that passed it is wrong.
      if (stim_.len[i] != f.len)
        {
          if (f.crc_ok)
            r.frames_wrong++;
          continue;
        }
      // Over what the CRC covers, the transfer frame: it says nothing of a
      // bit error in the gap or the sequences before it.
      const size_t covered
          = Period (static_cast<unsigned> (stim_.data_len[i] / 8))
                .off ("start")
            + DP_CCSDS_415_START_BITS;
      bool same = true;
      for (size_t k = covered; same && k < f.len; k++)
        same = (rx[f.at + k] ^ (f.inverted ? 1 : 0)) == stim_.bits[tp + k];
      if (same != f.crc_ok)
        r.frames_wrong++;
    }
  r.reader_slips = reader_->stats ().slips;
  // Below that Es/N0 a start sequence is missed now and then by a good
  // receiver, so there the count is only printed.
  expect (o_.esn0_db < ALL_FRAMES_ESN0_DB || r.frames_read == r.frames_sent,
          "all " + grouped (r.frames_sent) + " frames sent should be read, "
              + "and " + grouped (r.frames_read) + " were.");
  expect (r.frames_wrong == 0,
          "every CRC verdict should be what was sent says, and "
              + grouped (r.frames_wrong) + " are not.");
  return r;
}

const FrameStats &
Run::frames () const
{
  return reader_->stats ();
}

// Where the scored stream's bit errors fall, at the meter's own detected lag
// and phase (symbol i carries stimulus bit i + lag): the first and the last
// error, the longest run of consecutive errors, and the error rate from the
// first error on. Random errors are scattered with short runs; a slip or an
// inverted stream shows as everything after one point at a rate near 0.5
// or 1. A diagnosis aid, printed, never a check.
void
Run::print_errors (const dp_ber_meter_state_t *meter, size_t lo) const
{
  const long lag = dp_ber_meter_get_lag (meter);
  const cf32 rot = std::polar (1.0f,
                               -static_cast<float> (dp_ber_meter_get_phase (meter)));
  size_t n = 0, errs = 0, first = 0, last = 0, run = 0, longest = 0;
  for (size_t i = lo; i < syms_.size (); i++)
    {
      const long t = static_cast<long> (i) + lag;
      if (t < 0 || static_cast<size_t> (t) >= stim_.bits.size ())
        continue;
      n++;
      const uint8_t bit = (syms_[i] * rot).real () < 0.0f ? 1 : 0;
      if (bit != stim_.bits[static_cast<size_t> (t)])
        {
          if (!errs)
            first = i;
          last = i;
          errs++;
          longest = std::max (longest, ++run);
        }
      else
        run = 0;
    }
  // The rate from the first error on is over the scored symbols from there,
  // the same set n counts.
  size_t after = 0;
  for (size_t i = first; errs && i < syms_.size (); i++)
    {
      const long t = static_cast<long> (i) + lag;
      if (t >= 0 && static_cast<size_t> (t) < stim_.bits.size ())
        after++;
    }
  // The errors in each tenth of the window, to show a rate that moves.
  size_t tenth[10] = {};
  const size_t span = syms_.size () > lo ? syms_.size () - lo : 0;
  for (size_t i = lo; span && i < syms_.size (); i++)
    {
      const long t = static_cast<long> (i) + lag;
      if (t < 0 || static_cast<size_t> (t) >= stim_.bits.size ())
        continue;
      const uint8_t bit = (syms_[i] * rot).real () < 0.0f ? 1 : 0;
      if (bit != stim_.bits[static_cast<size_t> (t)])
        tenth[std::min<size_t> (9, (i - lo) * 10 / span)]++;
    }
  std::printf ("Bit errors at %s: %s in %s symbols, from symbol %s on\n"
               "  symbol i is sent bit i %+ld, at a phase of %.3f rad\n",
               ghz (fc_).c_str (), grouped (errs).c_str (),
               grouped (n).c_str (), grouped (lo).c_str (), lag,
               dp_ber_meter_get_phase (meter));
  if (errs)
    std::printf ("  first at symbol %s, last at %s, longest run %s\n"
                 "  from the first on, %.1f%% of the symbols are errors\n",
                 grouped (first).c_str (), grouped (last).c_str (),
                 grouped (longest).c_str (),
                 100.0 * static_cast<double> (errs)
                     / static_cast<double> (after));
  std::printf ("  in each tenth of them, %s symbols:",
               grouped (span / 10).c_str ());
  for (const size_t c : tenth)
    std::printf (" %zu", c);
  std::printf ("\n\n");
}

bool
Run::finish_partial ()
{
  dp_tlm_set_now (tlm_.get (), n_);
  std::vector<std::string> failed;
  if (refused_)
    failed.push_back ("the receiver should take every chunk whole, and "
                      "refused one: the bound its output is sized from is "
                      "wrong.");
  if (dp_tlm_capture_close (cap_.get ()) != DP_OK)
    failed.push_back ("the capture should hold every record, and lost some.");
  uint64_t emitted = 0;
  const size_t probes = dp_tlm_probe_count (tlm_.get ());
  for (size_t i = 0; i < probes; i++)
    emitted += dp_tlm_emitted (tlm_.get (), dp_tlm_probe_id_at (tlm_.get (), i));
  const size_t held = dp_tlm_capture_count (cap_.get ());
  if (held != emitted)
    failed.push_back ("the capture should hold " + grouped (emitted)
                      + " records, and holds " + grouped (held) + ".");
  // Lock time, if it was reached: the window is the same as finish()'s.
  const int64_t lo = window_start ();
  std::printf ("%s: stopped by the user at %.1f of %.1f s, %s\n",
               ghz (fc_).c_str (), elapsed_s (), length_s (),
               lo >= 0 ? ("locked after "
                          + fmt ("%.2f s",
                                 arrival_s (static_cast<size_t> (lo))))
                             .c_str ()
                       : "not locked yet");
  print_verdict (failed, "the capture is complete and no symbol was dropped");
  std::printf ("  Not checked in a stopped run: %sthe bit errors, the "
               "frames\n  Captures in %s · make plot draws them\n",
               lo >= 0 ? "" : "the lock, ", o_.out.c_str ());
  return failed.empty ();
}

} // namespace ccsds415
