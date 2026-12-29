/**
 * @file wfm_names.h
 * @brief The one C home for the waveform enum name tables.
 *
 * One definition per enum: the `[[enum]]` manifest order IS the C int,
 * append-only. Each table carries an `SSOT:` annotation naming the
 * `[[enum]]` in just-makeit.toml that owns its contents, the `DP_N_*` macro
 * that sizes it, and the C enum that pins its indices where one exists.
 * `make lint-wfm-enum-tables` reads those annotations and holds all four to
 * each other, so the single-source-of-truth claim is a gate rather than a
 * comment. A table added here without an annotation FAILS that gate.
 *
 * These existed as per-file copies until the wfm_writer one silently fell
 * behind (8 entries, no "dsss"; a `< 7` label guard that also dropped
 * "symbols"), and wfmgen.c and wfm_json.c kept twelve and seven more
 * (doppler#760) — one of which, the `--data` source list, had already drifted
 * into the reverse order. That is the rot this header ends: list order IS the
 * enum value, so a copy that drifts maps a flag to the wrong waveform rather
 * than failing.
 */
#ifndef DP_WFM_NAMES_H
#define DP_WFM_NAMES_H

/* SSOT: enum=wfm_type, count=DP_N_TYPES */
static const char *const DP_TYPE_NAMES[]
    = { "tone",  "noise", "pn",      "bpsk", "qpsk",
        "chirp", "bits",  "symbols", "dsss",   "ofdm" };
/** Entries in DP_TYPE_NAMES. */
#define DP_N_TYPES 10

/* SSOT: enum=snr_mode, cenum=doppler/wfm/wfm_compose.h:dp_wfm_snr_mode_t */
static const char *const DP_MODE_NAMES[] = { "auto", "fs", "ebno", "esno" };

/* Wire sample types, wavegen order. The complex five first, then the same
   five element encodings in BLUE's scalar mode -- APPEND only, because the
   index IS the manifest [[enum]] value and STYPE_FMT[]/KIND[] are indexed by
   it. wfmgen kept its own copy of the first five until doppler#1032, which
   is the third instance of exactly the rot this header was written to end.
   SSOT: enum=stype, count=DP_N_STYPES */
static const char *const DP_STYPE_NAMES[]
    = { "cf32", "cf64", "ci32", "ci16", "ci8",
        "f32",  "f64",  "i32",  "i16",  "i8" };
/** Entries in DP_STYPE_NAMES. */
#define DP_N_STYPES 10

/* SSOT: enum=crc */
static const char *const DP_CRC_NAMES[] = { "none", "crc16" };

/* SSOT: enum=bitmod, cenum=doppler/wfm/wfm_compose.h:dp_wfm_bitmod_t */
static const char *const DP_BITMOD_NAMES[] = { "none", "bpsk", "qpsk" };

/* SSOT: enum=ftype, cenum=doppler/wfm_writer/wfm_writer_core.h:dp_wfm_filetype_t */
static const char *const DP_FTYPE_NAMES[] = { "raw", "csv", "blue", "sigmf" };

/* SSOT: enum=endian */
static const char *const DP_ENDIAN_NAMES[] = { "le", "be" };

/* SSOT: enum=wfm_lfsr */
static const char *const DP_LFSR_NAMES[] = { "galois", "fibonacci" };

/* The stage kinds doppler names, for the scene JSON. NO `cenum=`, and that
   is deliberate rather than an omission: `dp_wfm_stage_kind_t` ends in
   DP_WFM_STAGE_USER = 0x1000, a sentinel a caller allocates ABOVE, so the enum
   has six enumerators to this table's five and the sixth sits at 4096 rather
   than at index 5. `cenum=` checks both of those and would fail on both, for
   a table that is correct -- it cannot express "names the values, stops
   before the boundary". The indices are pinned instead by a _Static_assert
   in wfm_json.c, where wfm_frame.h is in scope; see there.
   SSOT: enum=stage_kind, count=DP_N_STAGE_KINDS */
static const char *const DP_STAGE_KIND_NAMES[]
    = { "crc16", "rs", "randomise", "conv", "interleave",
        "bch" };
/** Entries in DP_STAGE_KIND_NAMES. */
#define DP_N_STAGE_KINDS 6

/* The `ofdm` source type's choices. No `cenum=`: wlan_core.h is not in
   scope here, so the index is the table position, and what ties each to its
   C value is checked where wlan is in scope: _Static_asserts in
   wfm_synth_bridge.c hold dp_wlan_code_t and dp_wlan_mac_t to 0, 1, 2 (3),
   and test_wfm_ofdm_bridge.c holds each NAME to its enumerator and the
   constellation names to dp_wlan_n_bpsc. A reorder here fails that test.
   `auto`, last in each, is DP_WLAN_CONSTELLATION_AUTO / DP_WLAN_CODE_AUTO /
   DP_WLAN_MAC_AUTO: "not given", read and written as the resolved value.
   qam256, after auto, is the cellular standards' alone (wlan builds none).
   SSOT: enum=ofdm_constellation, count=DP_N_OFDM_CONSTELLATIONS */
static const char *const DP_OFDM_CONSTELLATION_NAMES[]
    = { "bpsk", "qpsk", "qam16", "qam64", "auto", "qam256" };
/** Entries in DP_OFDM_CONSTELLATION_NAMES. */
#define DP_N_OFDM_CONSTELLATIONS 6
/** DP_OFDM_CONSTELLATION_NAMES' "auto", which no record holds. */
#define DP_OFDM_CONSTELLATION_AUTO 4

/* The `ofdm` source's layout. auto is FIRST, 0, so a C source that skipped
   the defaults keeps the 802.11 path; lte and nr are DP_CELLULAR_LTE + 1 and
   DP_CELLULAR_NR + 1, which wfm_synth_bridge.c holds (cellular_core.h is not
   in scope here) and test_wfm_ofdm_bridge.c holds name by name.
   SSOT: enum=ofdm_standard, count=DP_N_OFDM_STANDARDS */
static const char *const DP_OFDM_STANDARD_NAMES[] = { "auto", "lte", "nr" };
/** Entries in DP_OFDM_STANDARD_NAMES. */
#define DP_N_OFDM_STANDARDS 3

/* SSOT: enum=ofdm_code_rate */
static const char *const DP_OFDM_CODE_RATE_NAMES[]
    = { "1/2", "2/3", "3/4", "5/6", "auto" };

/* SSOT: enum=ofdm_mac */
static const char *const DP_OFDM_MAC_NAMES[]
    = { "none", "fcs", "data", "auto" };

/* SSOT: enum=wfm_pulse */
static const char *const DP_PULSE_NAMES[] = { "rect", "rrc" };

/* How long a source's clock-Doppler channel lives. "per_instance" is index 0
   so an undeclared lifetime is the repeated-trial shape -- a channel that
   dies with the renderer -- and "persist" is the scene-owned one that carries
   a pass across a segment's gaps and repeats.
   SSOT: enum=doppler_lifetime, cenum=doppler/wfm/wfm_compose.h:dp_wfm_doppler_lifetime_t
 */
static const char *const DP_DOPPLER_LIFETIME_NAMES[]
    = { "per_instance", "persist" };

/* SSOT: enum=seed_advance, cenum=doppler/wfm/wfm_compose.h:dp_wfm_seed_advance_t */
static const char *const DP_SEED_ADVANCE_NAMES[] = { "none", "noise", "all" };

/* Ordered to match dp_wfm_segment_t.gap_noise, which is a plain int whose
   value IS this index -- there is no enumerator for the gate to cross-check.
   SSOT: enum=gap_noise */
static const char *const DP_GAP_NOISE_NAMES[] = { "auto", "off" };

/* Where a frame field's bits come from.
   SSOT: enum=wfm_seq_kind, cenum=doppler/wfm/wfm_frame.h:dp_wfm_seq_kind_t */
static const char *const DP_SEQ_KIND_NAMES[]
    = { "literal", "pn", "gold", "dotted", "data" };

#endif /* DP_WFM_NAMES_H */
