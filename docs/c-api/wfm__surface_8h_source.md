

# File wfm\_surface.h

[**File List**](files.md) **>** [**doppler**](dir_c8eead50fa73fbaea26b38d49c33a8a7.md) **>** [**wfm**](dir_d559aca39cc004340b6be1a6e35e20bd.md) **>** [**wfm\_surface.h**](wfm__surface_8h.md)

[Go to the documentation of this file](wfm__surface_8h.md)


```C++

#ifndef DP_WFM_SURFACE_H
#define DP_WFM_SURFACE_H

#include <stddef.h>

#include "doppler/wfm/wfm_compose.h"
#include "doppler/wfm/wfm_names.h"

typedef enum
{
  DP_WFM_SURF_SOURCE,  
  DP_WFM_SURF_SEGMENT, 
} dp_wfm_surf_owner_t;

typedef enum
{
  DP_WFM_SV_DOUBLE,  
  DP_WFM_SV_INT,     
  DP_WFM_SV_SIZE,    
  DP_WFM_SV_U32,     
  DP_WFM_SV_U64,     
  DP_WFM_SV_CHOICE,  
  DP_WFM_SV_SYMBOLS, 
  DP_WFM_SV_FIELD,   
  DP_WFM_SV_BESPOKE, 
} dp_wfm_sv_kind_t;

typedef struct
{
  const char        *name;  
  const char        *cli;   
  dp_wfm_surf_owner_t   owner; 
  dp_wfm_sv_kind_t      kind;  
  size_t             off;       
  unsigned           range_bit; 
  size_t             hi_off;    
  size_t             len_off;   
  size_t             reps_off;  
  const char *const *choices;   
  int                n_choices; 
  int                unit_interval; 
  const char        *json;          
  int                json_required; 
  int                json_omit;     
  int                json_keep_zero; 
  int                json_bool;     
  int                has_when;      
  int                when_row;    
  int                when_value;    
} dp_wfm_surface_row_t;

/* A row's index: DP_WFM_SURFACE_<owner>_<name>. */
enum
{
  DP_WFM_SURFACE_source_type,
  DP_WFM_SURFACE_source_freq,
  DP_WFM_SURFACE_source_snr,
  DP_WFM_SURFACE_source_snr_mode,
  DP_WFM_SURFACE_source_seed,
  DP_WFM_SURFACE_source_sps,
  DP_WFM_SURFACE_source_pn_length,
  DP_WFM_SURFACE_source_pn_poly,
  DP_WFM_SURFACE_source_lfsr,
  DP_WFM_SURFACE_source_level,
  DP_WFM_SURFACE_source_background,
  DP_WFM_SURFACE_source_f_end,
  DP_WFM_SURFACE_source_span,
  DP_WFM_SURFACE_source_doppler,
  DP_WFM_SURFACE_source_doppler_rate,
  DP_WFM_SURFACE_source_carrier_hz,
  DP_WFM_SURFACE_source_doppler_lifetime,
  DP_WFM_SURFACE_source_modulation,
  DP_WFM_SURFACE_source_pulse,
  DP_WFM_SURFACE_source_rrc_beta,
  DP_WFM_SURFACE_source_rrc_span,
  DP_WFM_SURFACE_source_symbols,
  DP_WFM_SURFACE_source_acq_code,
  DP_WFM_SURFACE_source_data_code,
  DP_WFM_SURFACE_source_symbol_rate,
  DP_WFM_SURFACE_source_dsss_code_only,
  DP_WFM_SURFACE_source_frame,
  DP_WFM_SURFACE_source_data_from_file,
  DP_WFM_SURFACE_source_data,
  DP_WFM_SURFACE_source_data_len,
  DP_WFM_SURFACE_source_fill,
  DP_WFM_SURFACE_source_code_only_symbols,
  DP_WFM_SURFACE_source_frame_symbols,
  DP_WFM_SURFACE_source_wlan,
  DP_WFM_SURFACE_source_constellation,
  DP_WFM_SURFACE_source_code_rate,
  DP_WFM_SURFACE_source_scrambler_init,
  DP_WFM_SURFACE_source_window,
  DP_WFM_SURFACE_source_mac,
  DP_WFM_SURFACE_source_gap,
  DP_WFM_SURFACE_source_bandwidth,
  DP_WFM_SURFACE_source_standard,
  DP_WFM_SURFACE_source_cell_id,
  DP_WFM_SURFACE_source_control_symbols,
  DP_WFM_SURFACE_source_mac_header,
  DP_WFM_SURFACE_segment_fs,
  DP_WFM_SURFACE_segment_num_samples,
  DP_WFM_SURFACE_segment_off_samples,
  DP_WFM_SURFACE_segment_repeats,
  DP_WFM_SURFACE_segment_delay_samples,
  DP_WFM_SURFACE_segment_gap_noise,
  DP_WFM_SURFACE_N
};

static const dp_wfm_surface_row_t DP_WFM_SURFACE[DP_WFM_SURFACE_N] = {
  [DP_WFM_SURFACE_source_type] = {
    .name = "type",
    .cli = "--type",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_CHOICE,
    .off = offsetof (dp_wfm_source_t, type),
    .choices = DP_TYPE_NAMES,
    .n_choices = (int)(sizeof DP_TYPE_NAMES / sizeof *DP_TYPE_NAMES),
    .json = "type",
    .json_required = 1,
  },
  [DP_WFM_SURFACE_source_freq] = {
    .name = "freq",
    .cli = "--freq",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_DOUBLE,
    .off = offsetof (dp_wfm_source_t, freq),
    .range_bit = DP_WFM_RANGE_FREQ,
    .hi_off = offsetof (dp_wfm_source_t, freq_hi),
    .json = "freq",
  },
  [DP_WFM_SURFACE_source_snr] = {
    .name = "snr",
    .cli = "--snr",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_DOUBLE,
    .off = offsetof (dp_wfm_source_t, snr),
    .range_bit = DP_WFM_RANGE_SNR,
    .hi_off = offsetof (dp_wfm_source_t, snr_hi),
    .json = "snr",
  },
  [DP_WFM_SURFACE_source_snr_mode] = {
    .name = "snr_mode",
    .cli = "--snr-mode",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_CHOICE,
    .off = offsetof (dp_wfm_source_t, snr_mode),
    .choices = DP_MODE_NAMES,
    .n_choices = (int)(sizeof DP_MODE_NAMES / sizeof *DP_MODE_NAMES),
    .json = "snr_mode",
  },
  [DP_WFM_SURFACE_source_seed] = {
    .name = "seed",
    .cli = "--seed",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_U32,
    .off = offsetof (dp_wfm_source_t, seed),
    .json = "seed",
  },
  [DP_WFM_SURFACE_source_sps] = {
    .name = "sps",
    .cli = "--sps",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_INT,
    .off = offsetof (dp_wfm_source_t, sps),
    .json = "sps",
  },
  [DP_WFM_SURFACE_source_pn_length] = {
    .name = "pn_length",
    .cli = "--pn-length",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_INT,
    .off = offsetof (dp_wfm_source_t, pn_length),
    .json = "pn_length",
  },
  [DP_WFM_SURFACE_source_pn_poly] = {
    .name = "pn_poly",
    .cli = "--pn-poly",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_U64,
    .off = offsetof (dp_wfm_source_t, pn_poly),
    .json = "pn_poly",
  },
  [DP_WFM_SURFACE_source_lfsr] = {
    .name = "lfsr",
    .cli = "--lfsr",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_CHOICE,
    .off = offsetof (dp_wfm_source_t, lfsr),
    .choices = DP_LFSR_NAMES,
    .n_choices = (int)(sizeof DP_LFSR_NAMES / sizeof *DP_LFSR_NAMES),
    .json = "lfsr",
  },
  [DP_WFM_SURFACE_source_level] = {
    .name = "level",
    .cli = "--level",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_DOUBLE,
    .off = offsetof (dp_wfm_source_t, level),
    .range_bit = DP_WFM_RANGE_LEVEL,
    .hi_off = offsetof (dp_wfm_source_t, level_hi),
    .json = "level",
    .json_omit = 1,
  },
  [DP_WFM_SURFACE_source_background] = {
    .name = "background",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_INT,
    .off = offsetof (dp_wfm_source_t, background),
    .json = "background",
    .json_omit = 1,
    .json_bool = 1,
  },
  [DP_WFM_SURFACE_source_f_end] = {
    .name = "f_end",
    .cli = "--f-end",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_DOUBLE,
    .off = offsetof (dp_wfm_source_t, f_end),
    .range_bit = DP_WFM_RANGE_FEND,
    .hi_off = offsetof (dp_wfm_source_t, f_end_hi),
    .json = "f_end",
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 5,
  },
  [DP_WFM_SURFACE_source_span] = {
    .name = "span",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_SIZE,
    .off = offsetof (dp_wfm_source_t, span),
    .json = "span",
    .json_omit = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 5,
  },
  [DP_WFM_SURFACE_source_doppler] = {
    .name = "doppler",
    .cli = "--doppler",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_DOUBLE,
    .off = offsetof (dp_wfm_source_t, doppler),
    .range_bit = DP_WFM_RANGE_DOPPLER,
    .hi_off = offsetof (dp_wfm_source_t, doppler_hi),
    .json = "doppler",
    .json_omit = 1,
  },
  [DP_WFM_SURFACE_source_doppler_rate] = {
    .name = "doppler_rate",
    .cli = "--doppler-rate",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_DOUBLE,
    .off = offsetof (dp_wfm_source_t, doppler_rate),
    .range_bit = DP_WFM_RANGE_DOPPLER_RATE,
    .hi_off = offsetof (dp_wfm_source_t, doppler_rate_hi),
    .json = "doppler_rate",
    .json_omit = 1,
  },
  [DP_WFM_SURFACE_source_carrier_hz] = {
    .name = "carrier_hz",
    .cli = "--carrier-hz",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_DOUBLE,
    .off = offsetof (dp_wfm_source_t, carrier_hz),
    .json = "carrier_hz",
    .json_omit = 1,
  },
  [DP_WFM_SURFACE_source_doppler_lifetime] = {
    .name = "doppler_lifetime",
    .cli = "--doppler-lifetime",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_CHOICE,
    .off = offsetof (dp_wfm_source_t, doppler_lifetime),
    .choices = DP_DOPPLER_LIFETIME_NAMES,
    .n_choices = (int)(sizeof DP_DOPPLER_LIFETIME_NAMES / sizeof *DP_DOPPLER_LIFETIME_NAMES),
    .json = "doppler_lifetime",
    .json_omit = 1,
  },
  [DP_WFM_SURFACE_source_modulation] = {
    .name = "modulation",
    .cli = "--modulation",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_CHOICE,
    .off = offsetof (dp_wfm_source_t, modulation),
    .choices = DP_BITMOD_NAMES,
    .n_choices = (int)(sizeof DP_BITMOD_NAMES / sizeof *DP_BITMOD_NAMES),
    .json = "modulation",
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 6,
  },
  [DP_WFM_SURFACE_source_pulse] = {
    .name = "pulse",
    .cli = "--pulse",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_CHOICE,
    .off = offsetof (dp_wfm_source_t, pulse),
    .choices = DP_PULSE_NAMES,
    .n_choices = (int)(sizeof DP_PULSE_NAMES / sizeof *DP_PULSE_NAMES),
    .json = "pulse",
    .json_omit = 1,
  },
  [DP_WFM_SURFACE_source_rrc_beta] = {
    .name = "rrc_beta",
    .cli = "--rrc-beta",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_DOUBLE,
    .off = offsetof (dp_wfm_source_t, rrc_beta),
    .unit_interval = 1,
    .json = "rrc_beta",
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_pulse,
    .when_value = 1,
  },
  [DP_WFM_SURFACE_source_rrc_span] = {
    .name = "rrc_span",
    .cli = "--rrc-span",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_INT,
    .off = offsetof (dp_wfm_source_t, rrc_span),
    .json = "rrc_span",
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_pulse,
    .when_value = 1,
  },
  [DP_WFM_SURFACE_source_symbols] = {
    .name = "symbols",
    .cli = "--symbols-file",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_SYMBOLS,
    .off = offsetof (dp_wfm_source_t, symbols),
    .len_off = offsetof (dp_wfm_source_t, n_symbols),
  },
  [DP_WFM_SURFACE_source_acq_code] = {
    .name = "acq_code",
    .cli = "--acq-code",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_FIELD,
    .off = offsetof (dp_wfm_source_t, acq_code),
    .reps_off = offsetof (dp_wfm_source_t, acq_reps),
    .json = "acq_code",
  },
  [DP_WFM_SURFACE_source_data_code] = {
    .name = "data_code",
    .cli = "--data-code",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_FIELD,
    .off = offsetof (dp_wfm_source_t, data_code),
    .json = "data_code",
  },
  [DP_WFM_SURFACE_source_symbol_rate] = {
    .name = "symbol_rate",
    .cli = "--symbol-rate",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_DOUBLE,
    .off = offsetof (dp_wfm_source_t, symbol_rate),
    .json = "symbol_rate",
    .json_omit = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 8,
  },
  [DP_WFM_SURFACE_source_dsss_code_only] = {
    .name = "dsss_code_only",
    .cli = "--code-only",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_INT,
    .off = offsetof (dp_wfm_source_t, dsss_code_only),
    .json = "code_only",
    .json_omit = 1,
    .json_bool = 1,
  },
  [DP_WFM_SURFACE_source_frame] = {
    .name = "frame",
    .cli = "--frame",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_BESPOKE,
    .off = offsetof (dp_wfm_source_t, frame),
    .json = "frame",
  },
  [DP_WFM_SURFACE_source_data_from_file] = {
    .name = "data_from_file",
    .cli = "--data-from-file",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_BESPOKE,
    .off = offsetof (dp_wfm_source_t, data_from_file),
    .json = "data_from_file",
  },
  [DP_WFM_SURFACE_source_data] = {
    .name = "data",
    .cli = "--data",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_FIELD,
    .off = offsetof (dp_wfm_source_t, data),
    .json = "data",
  },
  [DP_WFM_SURFACE_source_data_len] = {
    .name = "data_len",
    .cli = "--data-len",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_SIZE,
    .off = offsetof (dp_wfm_source_t, data_len),
    .json = "data_len",
    .json_omit = 1,
  },
  [DP_WFM_SURFACE_source_fill] = {
    .name = "fill",
    .cli = "--fill",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_FIELD,
    .off = offsetof (dp_wfm_source_t, fill),
    .json = "fill",
  },
  [DP_WFM_SURFACE_source_code_only_symbols] = {
    .name = "code_only_symbols",
    .cli = "--code-only-symbols",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_SIZE,
    .off = offsetof (dp_wfm_source_t, code_only_symbols),
    .json = "code_only_symbols",
    .json_omit = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 8,
  },
  [DP_WFM_SURFACE_source_frame_symbols] = {
    .name = "frame_symbols",
    .cli = "--frame-symbols",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_SIZE,
    .off = offsetof (dp_wfm_source_t, frame_symbols),
    .json = "frame_symbols",
    .json_omit = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 8,
  },
  [DP_WFM_SURFACE_source_wlan] = {
    .name = "wlan",
    .cli = "--wlan",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_INT,
    .off = offsetof (dp_wfm_source_t, wlan),
    .json = "wlan",
    .json_omit = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 9,
  },
  [DP_WFM_SURFACE_source_constellation] = {
    .name = "constellation",
    .cli = "--constellation",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_CHOICE,
    .off = offsetof (dp_wfm_source_t, constellation),
    .choices = DP_OFDM_CONSTELLATION_NAMES,
    .n_choices = (int)(sizeof DP_OFDM_CONSTELLATION_NAMES / sizeof *DP_OFDM_CONSTELLATION_NAMES),
    .json = "constellation",
    .json_omit = 1,
    .json_keep_zero = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 9,
  },
  [DP_WFM_SURFACE_source_code_rate] = {
    .name = "code_rate",
    .cli = "--code-rate",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_CHOICE,
    .off = offsetof (dp_wfm_source_t, code_rate),
    .choices = DP_OFDM_CODE_RATE_NAMES,
    .n_choices = (int)(sizeof DP_OFDM_CODE_RATE_NAMES / sizeof *DP_OFDM_CODE_RATE_NAMES),
    .json = "code_rate",
    .json_omit = 1,
    .json_keep_zero = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 9,
  },
  [DP_WFM_SURFACE_source_scrambler_init] = {
    .name = "scrambler_init",
    .cli = "--scrambler-init",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_INT,
    .off = offsetof (dp_wfm_source_t, scrambler_init),
    .json = "scrambler_init",
    .json_omit = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 9,
  },
  [DP_WFM_SURFACE_source_window] = {
    .name = "window",
    .cli = "--window",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_SIZE,
    .off = offsetof (dp_wfm_source_t, window),
    .json = "window",
    .json_omit = 1,
    .json_keep_zero = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 9,
  },
  [DP_WFM_SURFACE_source_mac] = {
    .name = "mac",
    .cli = "--mac",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_CHOICE,
    .off = offsetof (dp_wfm_source_t, mac),
    .choices = DP_OFDM_MAC_NAMES,
    .n_choices = (int)(sizeof DP_OFDM_MAC_NAMES / sizeof *DP_OFDM_MAC_NAMES),
    .json = "mac",
    .json_omit = 1,
    .json_keep_zero = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 9,
  },
  [DP_WFM_SURFACE_source_gap] = {
    .name = "gap",
    .cli = "--gap",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_SIZE,
    .off = offsetof (dp_wfm_source_t, gap),
    .json = "gap",
    .json_omit = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 9,
  },
  [DP_WFM_SURFACE_source_bandwidth] = {
    .name = "bandwidth",
    .cli = "--bandwidth",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_DOUBLE,
    .off = offsetof (dp_wfm_source_t, bandwidth),
    .json = "bandwidth",
    .json_omit = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 9,
  },
  [DP_WFM_SURFACE_source_standard] = {
    .name = "standard",
    .cli = "--standard",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_CHOICE,
    .off = offsetof (dp_wfm_source_t, standard),
    .choices = DP_OFDM_STANDARD_NAMES,
    .n_choices = (int)(sizeof DP_OFDM_STANDARD_NAMES / sizeof *DP_OFDM_STANDARD_NAMES),
    .json = "standard",
    .json_omit = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 9,
  },
  [DP_WFM_SURFACE_source_cell_id] = {
    .name = "cell_id",
    .cli = "--cell-id",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_INT,
    .off = offsetof (dp_wfm_source_t, cell_id),
    .json = "cell_id",
    .json_omit = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 9,
  },
  [DP_WFM_SURFACE_source_control_symbols] = {
    .name = "control_symbols",
    .cli = "--control-symbols",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_INT,
    .off = offsetof (dp_wfm_source_t, control_symbols),
    .json = "control_symbols",
    .json_omit = 1,
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 9,
  },
  [DP_WFM_SURFACE_source_mac_header] = {
    .name = "mac_header",
    .cli = "--mac-header",
    .owner = DP_WFM_SURF_SOURCE,
    .kind = DP_WFM_SV_FIELD,
    .off = offsetof (dp_wfm_source_t, mac_header),
    .json = "mac_header",
    .has_when = 1,
    .when_row = DP_WFM_SURFACE_source_type,
    .when_value = 9,
  },
  [DP_WFM_SURFACE_segment_fs] = {
    .name = "fs",
    .cli = "--fs",
    .owner = DP_WFM_SURF_SEGMENT,
    .kind = DP_WFM_SV_DOUBLE,
    .off = offsetof (dp_wfm_segment_t, fs),
    .json = "fs",
  },
  [DP_WFM_SURFACE_segment_num_samples] = {
    .name = "num_samples",
    .cli = "--count",
    .owner = DP_WFM_SURF_SEGMENT,
    .kind = DP_WFM_SV_SIZE,
    .off = offsetof (dp_wfm_segment_t, num_samples),
    .range_bit = DP_WFM_RANGE_NUM_SAMPLES,
    .hi_off = offsetof (dp_wfm_segment_t, num_samples_hi),
    .json = "num_samples",
  },
  [DP_WFM_SURFACE_segment_off_samples] = {
    .name = "off_samples",
    .cli = "--off",
    .owner = DP_WFM_SURF_SEGMENT,
    .kind = DP_WFM_SV_SIZE,
    .off = offsetof (dp_wfm_segment_t, off_samples),
    .range_bit = DP_WFM_RANGE_OFF_SAMPLES,
    .hi_off = offsetof (dp_wfm_segment_t, off_samples_hi),
    .json = "off_samples",
  },
  [DP_WFM_SURFACE_segment_repeats] = {
    .name = "repeats",
    .cli = "--repeats",
    .owner = DP_WFM_SURF_SEGMENT,
    .kind = DP_WFM_SV_SIZE,
    .off = offsetof (dp_wfm_segment_t, repeats),
    .json = "repeats",
    .json_omit = 1,
  },
  [DP_WFM_SURFACE_segment_delay_samples] = {
    .name = "delay_samples",
    .cli = "--delay",
    .owner = DP_WFM_SURF_SEGMENT,
    .kind = DP_WFM_SV_SIZE,
    .off = offsetof (dp_wfm_segment_t, delay_samples),
    .range_bit = DP_WFM_RANGE_DELAY_SAMPLES,
    .hi_off = offsetof (dp_wfm_segment_t, delay_samples_hi),
    .json = "delay_samples",
    .json_omit = 1,
  },
  [DP_WFM_SURFACE_segment_gap_noise] = {
    .name = "gap_noise",
    .cli = "--gap-noise",
    .owner = DP_WFM_SURF_SEGMENT,
    .kind = DP_WFM_SV_CHOICE,
    .off = offsetof (dp_wfm_segment_t, gap_noise),
    .choices = DP_GAP_NOISE_NAMES,
    .n_choices = (int)(sizeof DP_GAP_NOISE_NAMES / sizeof *DP_GAP_NOISE_NAMES),
    .json = "gap_noise",
    .json_omit = 1,
  },
};

/* Two rows no face takes together, and the reason, spelled for each
   face that can be given both: the CLI (both flags), a scene (both
   keys), the object (both members set). NULL: that face cannot
   carry one of the two, so it has nothing to refuse. */
typedef struct
{
  int         a, b; 
  const char *cli_why;  
  const char *json_why; 
  const char *obj_why;  
} dp_wfm_surface_exclusive_t;
#define DP_WFM_SURFACE_N_EXCLUSIVE 1
static const dp_wfm_surface_exclusive_t
    DP_WFM_SURFACE_EXCLUSIVE[1] = {
  {
    .a = DP_WFM_SURFACE_source_data,
    .b = DP_WFM_SURFACE_source_data_from_file,
    .cli_why = "--data and --data-from-file cannot both be given: a "
        "payload has one data source",
    .json_why = "\"data\" and \"data_from_file\" cannot both be given: a "
        "payload has one data source",
    .obj_why = "a source's data and data_from_file cannot both be set:"
        " a payload has one data source",
  },
};

/* Whether a row's member holds a value: the object face's
   "given". Only the kinds an exclusion may name (the generator
   refuses any other) have an unset value to test for. */
static inline int
dp_wfm_surface_row_is_set (const dp_wfm_surface_row_t *r,
                        const void              *base)
{
  const char *m = (const char *)base + r->off;
  switch (r->kind)
    {
    case DP_WFM_SV_FIELD:
      return ((const dp_wfm_seq_t *)m)->len != 0;
    case DP_WFM_SV_BESPOKE:
      return *(const void *const *)m != NULL;
    case DP_WFM_SV_SYMBOLS:
      return *(const size_t *)((const char *)base + r->len_off)
             != 0;
    default:
      return 0;
    }
}

/* A Field row with no repetition count refuses *REPS: only the
   rows with `field_reps` repeat (a preamble). One reason per face.
*/
#define DP_WFM_SURFACE_REPS_WHY_CLI \
  "only --acq-code repeats (a preamble): drop the *REPS"
#define DP_WFM_SURFACE_REPS_WHY_JSON \
  "only \"acq_code\" repeats (a preamble): drop the *REPS"

/* --help option lines, one string per USAGE section. */
#define DP_WFM_SURFACE_HELP_SIGNAL \
  "  --fs HZ         Sample rate in Hz, one per segment and shared by all its\n" \
  "                  sources. (default 1.0)\n" \
  "  --count N[:N]   Segment on-time in samples, before the trailing gap: 0\n" \
  "                  derives it from the sources, or 1024 when they set none.\n" \
  "                  (default 0)\n" \
  "  --off N[:N]     Trailing gap after the on-time, in samples. (default 0)\n" \
  "  --repeats N     Play the segment this many times back-to-back (each instance\n" \
  "                  = delay + on-time + trailing gap) before advancing.\n" \
  "                  (default 1)\n" \
  "  --delay N[:N]   Leading gap before the on-time, in samples: the burst arrives\n" \
  "                  after this delay, and the gap carries the noise floor like\n" \
  "                  off_samples. (default 0)\n" \
  "  --gap-noise M   Gap policy for this segment's delay and trailing gap. One of:\n" \
  "                  auto | off. (default auto)\n" \
  "  --freq HZ[:HZ]  Carrier or offset frequency in Hz; for chirp, the sweep\n" \
  "                  start. (default 0.0)\n" \
  "  --seed N        PRNG and LFSR seed for the noise and PN streams. (default 0)\n" \
  "  --sps N         Samples per symbol (PSK) or per chip (PN): the oversampling\n" \
  "                  factor. (default 1)\n" \
  "  --f-end HZ[:HZ] Chirp end frequency in Hz; ignored by other types.\n" \
  "                  (default 0.0)\n"

#define DP_WFM_SURFACE_HELP_TYPE \
  "  --type TYPE     Waveform type. One of: tone | noise | pn | bpsk | qpsk |\n" \
  "                  chirp | bits | symbols | dsss | ofdm. (default tone)\n"

#define DP_WFM_SURFACE_HELP_NOISE \
  "  --snr DB[:DB]   Signal-to-noise ratio in dB, interpreted per snr_mode.\n" \
  "                  (default 100.0)\n" \
  "  --snr-mode MODE How snr is interpreted. One of: auto | fs | ebno | esno.\n" \
  "                  (default auto)\n"

#define DP_WFM_SURFACE_HELP_PN \
  "  --pn-length N   PN LFSR register length in bits, 2 to 64 for the PN-bearing\n" \
  "                  types; the sequence period is 2^pn_length - 1. (default 15)\n" \
  "  --pn-poly N     PN generator polynomial, in the Galois bit-vector convention;\n" \
  "                  0 selects a maximal-length (MLS) polynomial for pn_length.\n" \
  "                  (default 0)\n" \
  "  --lfsr TYPE     PN LFSR realisation. One of: galois | fibonacci.\n" \
  "                  (default galois)\n"

#define DP_WFM_SURFACE_HELP_AMPLITUDE \
  "  --level DB[:DB] Source power in dBFS (<= 0; 0 is unit power). (default 0.0)\n"

#define DP_WFM_SURFACE_HELP_DOPPLER \
  "  --doppler PPM[:PPM]\n" \
  "                  Clock Doppler in ppm: the received time base is rescaled by 1\n" \
  "                  + doppler*1e-6, so the symbol and chip rates move with the\n" \
  "                  carrier and a timing loop sees the error a carrier-only\n" \
  "                  `freq` offset hides. (default 0.0)\n" \
  "  --doppler-rate PPM_S[:PPM_S]\n" \
  "                  Linear ramp on `doppler`, in ppm per second of elapsed stream\n" \
  "                  time. (default 0.0)\n" \
  "  --carrier-hz HZ RF carrier in Hz that the ppm figures are referred to.\n" \
  "                  (default 0.0)\n" \
  "  --doppler-lifetime L\n" \
  "                  How long this source's Doppler channel lives. One of:\n" \
  "                  per_instance | persist. (default per_instance)\n"

#define DP_WFM_SURFACE_HELP_BITS \
  "  --modulation M  Symbol mapping of a bits pattern. One of: none | bpsk | qpsk.\n" \
  "                  (default bpsk)\n" \
  "  --data-from-file PATH\n" \
  "                  A data source read from a file of packed octets, MSB first,\n" \
  "                  or `-` for stdin, instead of data. Not with --data.\n" \
  "  --data FIELD    A frame's payload drawn from a data source: a Field on the\n" \
  "                  command line and in a scene, a bit array in Python. Not with\n" \
  "                  --data-from-file.\n" \
  "  --data-len BITS Bits of the data source per frame: the data:LEN field of the\n" \
  "                  common frame (preamble x reps, sync, data:LEN, crc).\n" \
  "                  (default 0)\n" \
  "  --fill FIELD    The bits that pad a data source's last frame when it does not\n" \
  "                  divide into data_len-bit frames, tiled from their first bit;\n" \
  "                  stdin on a framed source always needs them.\n"

#define DP_WFM_SURFACE_HELP_PULSE \
  "  --pulse SHAPE   Pulse shape per symbol or chip, for\n" \
  "                  pn/bpsk/qpsk/bits/symbols/dsss. One of: rect | rrc.\n" \
  "                  (default rect)\n" \
  "  --rrc-beta R    RRC roll-off factor, in (0, 1], when pulse=rrc.\n" \
  "                  (default 0.35)\n" \
  "  --rrc-span N    RRC filter support in symbols when pulse=rrc, ONE-SIDED: the\n" \
  "                  filter has 2*rrc_span*sps + 1 taps, unit energy (sum of h^2 =\n" \
  "                  1). (default 8)\n"

#define DP_WFM_SURFACE_HELP_SYMBOLS \
  "  --symbols-file F\n" \
  "                  For type=symbols: a complex constellation stream.\n"

#define DP_WFM_SURFACE_HELP_DSSS_BURST \
  "  --acq-code FIELD\n" \
  "                  The preamble code, sent acq_reps times at the head of the\n" \
  "                  frame (a Field's *REPS on the command line and in a scene) --\n" \
  "                  the coherent pull-in target BurstDespreader.set_acq and\n" \
  "                  BurstDemod.set_preamble lock to.\n" \
  "  --data-code FIELD\n" \
  "                  For type=dsss: the payload spreading code, a second code\n" \
  "                  distinct from acq_code.\n"

#define DP_WFM_SURFACE_HELP_DSSS_CONT \
  "  --symbol-rate HZ\n" \
  "                  For type=dsss: > 0 selects CONTINUOUS asynchronous mode.\n" \
  "                  (default 0.0)\n" \
  "  --code-only     Continuous dsss data source: 1 = code-only (the pure\n" \
  "                  spreading code, no data modulation); 0 = data-modulated (the\n" \
  "                  payload when supplied, else the seeded PN). (default 0)\n" \
  "  --code-only-symbols N\n" \
  "                  Continuous dsss: pure-code symbols opening each frame of\n" \
  "                  frame_symbols symbols. (default 0)\n" \
  "  --frame-symbols N\n" \
  "                  Continuous dsss: the frame, in symbols, that\n" \
  "                  code_only_symbols opens; give it with code_only_symbols, or\n" \
  "                  both 0 for no window. (default 0)\n"

#define DP_WFM_SURFACE_HELP_CODED \
  "  --frame FILE    A frame DESCRIPTION, the whole frame: fields in wire order,\n" \
  "                  and stages that each name the span they cover (crc16, rs,\n" \
  "                  randomise, interleave, conv, or a kind of your own).\n"

#define DP_WFM_SURFACE_HELP_OFDM \
  "  --wlan N        For type=ofdm: the data rate at 20 MHz in Mb/s, as Table 17-6\n" \
  "                  prints it, one of 6, 9, 12, 18, 24, 36, 48, 54: a second\n" \
  "                  spelling of constellation and code_rate (--wlan 36 is\n" \
  "                  --constellation qam16 --code-rate 3/4). (default 0)\n" \
  "  --constellation C\n" \
  "                  For type=ofdm: the subcarrier constellation. One of: bpsk |\n" \
  "                  qpsk | qam16 | qam64 | auto | qam256. (default auto)\n" \
  "  --code-rate R   For type=ofdm: the convolutional code rate, one of 1/2, 2/3,\n" \
  "                  3/4, 5/6; given with constellation, or neither is. One of:\n" \
  "                  1/2 | 2/3 | 3/4 | 5/6 | auto. (default auto)\n" \
  "  --scrambler-init S\n" \
  "                  For type=ofdm: the 7-bit initial state of the data scrambler,\n" \
  "                  1 to 127. (default 0)\n" \
  "  --window N      For type=ofdm: the transition window in samples at the output\n" \
  "                  rate, 0 for none.\n" \
  "  --mac M         For type=ofdm: how the caller's octets become the PSDU. One\n" \
  "                  of: none | fcs | data | auto. (default auto)\n" \
  "  --gap N         For type=ofdm: idle samples after each PPDU, at the output\n" \
  "                  rate, filled with noise at the source's noise variance.\n" \
  "                  (default 0)\n" \
  "  --bandwidth HZ  For type=ofdm: the channel bandwidth in Hz; 0 is 20e6, the\n" \
  "                  default. (default 20e6)\n" \
  "  --standard S    For type=ofdm: the layout its frames are. One of: auto | lte\n" \
  "                  | nr. (default auto)\n" \
  "  --cell-id N     For type=ofdm with standard lte or nr: N_ID^cell, LTE 0 to\n" \
  "                  503, NR 0 to 1007; it selects the reference signal and the\n" \
  "                  primary sync signal's root. (default 0)\n" \
  "  --control-symbols N\n" \
  "                  For type=ofdm with standard lte or nr: OFDM symbols of\n" \
  "                  control region at the start of each subframe (LTE) or slot\n" \
  "                  (NR), 1 to 3, or 2 to 4 for LTE at 10 resource blocks or\n" \
  "                  fewer (TS 36.211 Table 6.7-1), carried as QPSK stand-ins; 0\n" \
  "                  (the default) is LTE's 2 or NR's 1. (default 0)\n" \
  "  --mac-header FIELD\n" \
  "                  For type=ofdm with mac=data: the MAC header, 24 or 30 octets\n" \
  "                  (a data frame's header).\n"

typedef enum
{
  DP_WFM_JSON_ROOT, 
  DP_WFM_JSON_INLINE_SEGMENT, 
  DP_WFM_JSON_SUM_SEGMENT, 
  DP_WFM_JSON_SOURCE, 
  DP_WFM_JSON_FRAME, 
  DP_WFM_JSON_FIELD, 
  DP_WFM_JSON_STAGE, 
  DP_WFM_JSON_N_LEVELS 
} dp_wfm_json_level_t;

static const char *const DP_WFM_JSON_KEYS_ROOT[] = {
  "continuous",
  "headroom",
  "repeat",
  "seed_advance",
  "segments",
  "version",
  NULL
};

static const char *const DP_WFM_JSON_KEYS_INLINE_SEGMENT[] = {
  "acq_code",
  "background",
  "bandwidth",
  "carrier_hz",
  "cell_id",
  "code_only",
  "code_only_symbols",
  "code_rate",
  "constellation",
  "control_symbols",
  "data",
  "data_code",
  "data_from_file",
  "data_len",
  "data_sent",
  "delay_samples",
  "doppler",
  "doppler_lifetime",
  "doppler_rate",
  "f_end",
  "fill",
  "frame",
  "frame_symbols",
  "freq",
  "fs",
  "gap",
  "gap_noise",
  "level",
  "lfsr",
  "mac",
  "mac_header",
  "modulation",
  "num_samples",
  "off_samples",
  "pn_length",
  "pn_poly",
  "pulse",
  "repeats",
  "rrc_beta",
  "rrc_span",
  "scrambler_init",
  "seed",
  "snr",
  "snr_mode",
  "span",
  "sps",
  "standard",
  "symbol_rate",
  "symbols",
  "type",
  "window",
  "wlan",
  NULL
};

static const char *const DP_WFM_JSON_KEYS_SUM_SEGMENT[] = {
  "delay_samples",
  "fs",
  "gap_noise",
  "num_samples",
  "off_samples",
  "repeats",
  "sum",
  NULL
};

static const char *const DP_WFM_JSON_KEYS_SOURCE[] = {
  "acq_code",
  "background",
  "bandwidth",
  "carrier_hz",
  "cell_id",
  "code_only",
  "code_only_symbols",
  "code_rate",
  "constellation",
  "control_symbols",
  "data",
  "data_code",
  "data_from_file",
  "data_len",
  "data_sent",
  "doppler",
  "doppler_lifetime",
  "doppler_rate",
  "f_end",
  "fill",
  "frame",
  "frame_symbols",
  "freq",
  "gap",
  "level",
  "lfsr",
  "mac",
  "mac_header",
  "modulation",
  "pn_length",
  "pn_poly",
  "pulse",
  "rrc_beta",
  "rrc_span",
  "scrambler_init",
  "seed",
  "snr",
  "snr_mode",
  "span",
  "sps",
  "standard",
  "symbol_rate",
  "symbols",
  "type",
  "window",
  "wlan",
  NULL
};

static const char *const DP_WFM_JSON_KEYS_FRAME[] = {
  "fields",
  "stages",
  NULL
};

static const char *const DP_WFM_JSON_KEYS_FIELD[] = {
  "bits",
  "count_fields",
  "count_first",
  "count_offset",
  "count_unit",
  "derived_by",
  "fixed",
  "marker",
  "name",
  "spec",
  NULL
};

static const char *const DP_WFM_JSON_KEYS_STAGE[] = {
  "depth",
  "emit_den",
  "emit_num",
  "first_field",
  "kind",
  "n_fields",
  "unit_bits",
  NULL
};

static const char *const *const DP_WFM_JSON_KEYS[DP_WFM_JSON_N_LEVELS] = {
  DP_WFM_JSON_KEYS_ROOT,
  DP_WFM_JSON_KEYS_INLINE_SEGMENT,
  DP_WFM_JSON_KEYS_SUM_SEGMENT,
  DP_WFM_JSON_KEYS_SOURCE,
  DP_WFM_JSON_KEYS_FRAME,
  DP_WFM_JSON_KEYS_FIELD,
  DP_WFM_JSON_KEYS_STAGE,
};

#endif /* DP_WFM_SURFACE_H */
```


