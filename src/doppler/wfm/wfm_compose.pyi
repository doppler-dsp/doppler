# wfm_compose.pyi — composer OO types (jm; gh-287).
from __future__ import annotations

from typing import Any, Iterator

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray
from typing_extensions import disjoint_base

from doppler.wfm import FrameDesc

@disjoint_base
class Synth:
    """One additive source within a segment: a `synth` config + its level.

    The nine synth fields mirror `dp_wfm_synth_create()` (minus `fs`, which is
    the segment's — one receiver, one sample rate). `level` is the source's
    average power in dBFS (≤0); the segment sums its sources, each scaled by
    `10^(level/20)`.

    Any of `freq`/`snr`/`level`/`f_end` may be a per-repeat uniform draw: set
    the matching `DP_WFM_RANGE_*` bit in `ranged`, leave the scalar as `lo`,
    and put `hi` in the `*_hi` companion (see the `ranged` enum).

    Parameters
    ----------
    type : str, default ``"tone"``
        Waveform type. tone: complex sinusoid. noise: AWGN. pn: PN sequence
        (LFSR). bpsk/qpsk: PN-driven modulation. chirp: linear-FM sweep. bits:
        a caller's bit pattern, with selectable modulation. symbols: a caller's
        complex constellation stream. dsss: spread spectrum -- a two-code burst
        (repeated preamble + data-code-spread frame) by default, or a
        continuous asynchronous stream when symbol_rate is set.
        One of ``"tone"``, ``"noise"``, ``"pn"``, ``"bpsk"``, ``"qpsk"``,
        ``"chirp"``, ``"bits"``, ``"symbols"``, ``"dsss"``, ``"ofdm"``.
    freq : float | tuple[float, float], default 0.0
        Carrier or offset frequency in Hz; for chirp, the sweep start. With fs
        = 1 it is in normalised cycles per sample. Past half of fs, of either
        sign, it is refused.
    snr : float | tuple[float, float], default 100.0
        Signal-to-noise ratio in dB, interpreted per snr_mode. 100 or more is
        clean: no AWGN is added.
    snr_mode : str, default ``"auto"``
        How snr is interpreted. auto: Es/N0 for bpsk/qpsk/dsss, and relative to
        full scale for tone/noise/pn/chirp/bits/symbols -- bits included,
        because a bits frame has no symbol rate the engine can infer. fs: dB
        relative to full scale. ebno: Eb/N0, per bit. esno: Es/N0, per symbol;
        for a dsss burst the outer data symbol of len(data_code) chips x sps
        samples, for a continuous dsss stream the fs/symbol_rate samples the
        async symbol spans.
        One of ``"auto"``, ``"fs"``, ``"ebno"``, ``"esno"``.
    seed : int, default 0
        PRNG and LFSR seed for the noise and PN streams. Deterministic: vary it
        for run-to-run change. For a PN-sourced type it starts the
        pn_length-bit register, masked: a seed whose low pn_length bits are
        zero starts the register at 1, as seed 0 does.
    sps : int, default 1
        Samples per symbol (PSK) or per chip (PN): the oversampling factor.
        Unused by noise, which records it as 0.
    pn_length : int, default 15
        PN LFSR register length in bits, 2 to 64 for the PN-bearing types; the
        sequence period is 2^pn_length - 1. Unused by noise, which records it
        as 0.
    pn_poly : int, default 0
        PN generator polynomial, in the Galois bit-vector convention; 0 selects
        a maximal-length (MLS) polynomial for pn_length. It must fit the
        pn_length-bit register: a bit at or above it is refused, not masked. A
        polynomial above 2^53 does not survive a JSON number, so a scene file
        needs 0 (auto) for such a register.
    lfsr : str, default ``"galois"``
        PN LFSR realisation. Both give the same period; fibonacci's chips are
        galois's in reverse order.
        One of ``"galois"``, ``"fibonacci"``.
    level : float | tuple[float, float], default 0.0
        Source power in dBFS (<= 0; 0 is unit power). Applies when summed in a
        Segment or Composer, as a gain of 10^(level/20); a standalone
        Synth.steps() ignores it.
    background : int, default 0
        Mark this source as part of the static background field (0/1).
        Plan.prepare() folds a contiguous leading run of background sources
        into ONE pre-summed cache entry instead of caching each separately, so
        a scene of many fixed emitters costs one buffer rather than hundreds.
        The composite is overridable as a unit: it takes a single slot in
        gains/phases/enable and counts as one in n_sources(), so scaling it
        trims the whole field while its members keep their relative levels.
        Background sources must come first in the segment (a non-prefix
        ordering is rejected by prepare, since the fold would no longer
        reproduce compose bit-for-bit). Ignored by compose() and by standalone
        Synth.steps().
    f_end : float | tuple[float, float], default 0.0
        Chirp end frequency in Hz; ignored by other types.
    span : int, default 0
        Chirp sweep length in samples: the frequency ramps from freq to f_end
        over this many samples, then holds at f_end. 0 means the enclosing
        Segment's num_samples. A standalone chirp (f_end != freq) must declare
        it, so step(), steps(N) and any chunking of reads produce the same
        waveform; generating one without it raises. Ignored by non-chirp types.
    doppler : float | tuple[float, float], default 0.0
        Clock Doppler in ppm: the received time base is rescaled by 1 +
        doppler*1e-6, so the symbol and chip rates move with the carrier and a
        timing loop sees the error a carrier-only `freq` offset hides. Accepts
        a (lo, hi) tuple drawn uniformly per repeat, like freq/snr. Zero
        doppler AND zero doppler_rate means no channel is built at all, so a
        source that does not ask for Doppler renders exactly as it always did.
    doppler_rate : float | tuple[float, float], default 0.0
        Linear ramp on `doppler`, in ppm per second of elapsed stream time. The
        channel runs through a segment's gaps as well as its on-time -- an
        emitter does not stop moving because its burst ended -- so this is per
        second, not per second of on-time. Accepts a (lo, hi) tuple drawn
        uniformly per repeat.
    carrier_hz : float, default 0.0
        RF carrier in Hz that the ppm figures are referred to. It gives the
        coherent carrier rotation that accompanies the time-base warp; 0 warps
        the clock alone, with no carrier rotation -- a legitimate scene, not an
        unset field. Independent of doppler/doppler_rate.
    doppler_lifetime : str, default ``"per_instance"``
        How long this source's Doppler channel lives. per_instance: the channel
        dies with each `repeats` instance, so the geometry restarts -- the
        repeated-trial shape, which composes with a ranged doppler re-drawn per
        instance. persist: one continuous pass carries across the segment's
        gaps and repeat instances, keyed by (segment, source) position -- the
        only lifetime under which doppler_rate accumulates across a multi-burst
        scene. compose(), stream() and Plan.prepare() all honour both.
        One of ``"per_instance"``, ``"persist"``.
    modulation : str, default ``"bpsk"``
        Symbol mapping of a bits pattern. none: the pattern shaped and output
        as-is (NRZ). bpsk: +/-1 symbols. qpsk: Gray-coded symbols from pairs of
        bits.
        One of ``"none"``, ``"bpsk"``, ``"qpsk"``.
    pulse : str, default ``"rect"``
        Pulse shape per symbol or chip, for pn/bpsk/qpsk/bits/symbols/dsss.
        rect: rectangular, no ISI filtering. rrc: root-raised cosine; see
        rrc_beta and rrc_span.
        One of ``"rect"``, ``"rrc"``.
    rrc_beta : float, default 0.35
        RRC roll-off factor, in (0, 1], when pulse=rrc.
    rrc_span : int, default 8
        RRC filter support in symbols when pulse=rrc, ONE-SIDED: the filter has
        2*rrc_span*sps + 1 taps, unit energy (sum of h^2 = 1).
    symbols : npt.NDArray[np.complex64] | None, default None
        For type=symbols: a complex constellation stream. Each element is the
        output point itself, oversampled by sps, cycled, and RRC-shaped with
        pulse=rrc, which generalises any modulation (pi/4-QPSK, QAM, ...).
    acq_code : bytes | None, default None
        The preamble code, sent acq_reps times at the head of the frame (a
        Field's *REPS on the command line and in a scene) -- the coherent
        pull-in target BurstDespreader.set_acq and BurstDemod.set_preamble lock
        to. For type=dsss it is unmodulated chips ahead of the spread frame;
        for type=bits it is the head of the bit pattern. Setting it is what
        makes a source FRAMED.
    acq_reps : int, default 1
        Preamble repetitions: periods of acq_code before the sync word. On the
        command line and in a scene it is acq_code's *REPS.
    data_code : bytes | None, default None
        For type=dsss: the payload spreading code, a second code distinct from
        acq_code. Every frame bit (sync, payload, crc) is XOR-spread across its
        full length, so len(data_code) is the spreading factor.
    sync : bytes | None, default None
        RETIRED (doppler#1617): nothing reads it but the refusal. The
        frame-sync word is a field of the frame DESCRIPTION, so sync= is
        refused naming frame=; the CLI's --sync builds that description for
        you, and a scene refuses the "sync" key.
    crc : bytes | None, default None
        RETIRED (doppler#1617): nothing reads it but the refusal. A CRC is a
        stage of the frame DESCRIPTION, so crc= is refused naming frame=,
        whatever its value (crc="none" included); the CLI's --crc builds that
        description for you, and a scene refuses the "crc" key.
    symbol_rate : float, default 0.0
        For type=dsss: > 0 selects CONTINUOUS asynchronous mode. The spreading
        code repeats endlessly and data rides on it at this symbol rate (Hz),
        independent of the code-epoch rate (chips/symbol = fs/sps/symbol_rate,
        non-integer). No preamble/sync/CRC frame of its own: a carried `frame`
        is sent over and over. Data comes from the payload when supplied, else
        a seeded PN a receiver regenerates. Absent/0 = burst.
    dsss_code_only : int, default 0
        Continuous dsss data source: 1 = code-only (the pure spreading code, no
        data modulation); 0 = data-modulated (the payload when supplied, else
        the seeded PN). Ignored for burst dsss and non-dsss types.
    frame : FrameDesc | str | None, default None
        A frame DESCRIPTION, the whole frame: fields in wire order, and stages
        that each name the span they cover (crc16, rs, randomise, interleave,
        conv, or a kind of your own). It is the only way a source says anything
        but the common frame: a coding stage, a field of the caller's own bits
        at a position of their choosing, a stage covering a span they name.
        `wfmgen --frame FILE`, a scene's `frame` key and Python's `frame=` (a
        FrameDesc or a Frame) all land here. When it is set it IS the frame,
        and an unspread acq_code beside it is refused. NULL means the common
        frame, `[preamble x reps | data]`, which `dp_wfm_frame_fixed()` builds
        from acq_code and the data source; a sync word or a CRC is a field or a
        stage of a description, never a flat field. A C caller's description is
        borrowed, exactly as `dp_wfm_seq_t` is borrowed elsewhere here, so it
        must outlive the source. The composer and a Python source hold their
        own copy (`dp_wfm_frame_copy()`), so a later change to the FrameDesc
        does not reach them. On the Python face `frame=` is an input: read it
        back from the composer's JSON (its getter is jm's, pending removal:
        doppler#1694). KERNELS stay in C by design. A description names a
        stage's KIND; the code that runs it is a `dp_wfm_frame_ops_t` entry,
        and a caller adding a genuinely new transform (convolutional
        interleaving, say) writes that kernel in C and hands it to
        `dp_wfm_frame_assemble` directly.
    bits : bytes | None, default None
        RETIRED (doppler#1718): nothing reads it but the refusal. A payload is
        drawn from a data source, so bits=, and its aliases payload= and
        pattern=, are refused naming data=; the CLI and a scene refuse --bits
        and "payload" the same way.
    data : bytes | None, default None
        A frame's payload drawn from a data source: a Field on the command line
        and in a scene, a bit array in Python. The source is split into
        data_len-bit frames, one chunk per frame, and its last chunk is padded
        from fill. For type=bits, bpsk/qpsk/pn framed, a dsss burst (one burst
        per frame), and continuous dsss (one bit per data symbol, or, with a
        carried frame, one frame after another); not with data_from_file. A
        type=ofdm source given neither takes pn:768:15, 96 octets of the PN15
        m-sequence from its default seed, which with the default mac's FCS is a
        100-octet PSDU.
    data_len : int, default 0
        Bits of the data source per frame: the data:LEN field of the common
        frame (preamble x reps, sync, data:LEN, crc). 0 takes a finite source
        whole, as one frame. A carried frame names its own data field, and this
        is then 0 or that field's LEN. Continuous dsss has no common frame, and
        refuses it unless a frame is carried.
    fill : bytes | None, default None
        The bits that pad a data source's last frame when it does not divide
        into data_len-bit frames, tiled from their first bit; stdin on a framed
        source always needs them. Without them such a source is refused before
        the first sample. A Field on the command line and in a scene, a bit
        array in Python. Continuous dsss with no carried frame has none to pad,
        and refuses it.
    code_only_symbols : int, default 0
        Continuous dsss: pure-code symbols opening each frame of frame_symbols
        symbols. The data pauses through them and runs on across frames, so a
        searcher can integrate coherently over the window; once a payload ends,
        no window is sent. At most frame_symbols, and fewer when a data source
        is set; 0 with frame_symbols 0 = no window.
    frame_symbols : int, default 0
        Continuous dsss: the frame, in symbols, that code_only_symbols opens;
        give it with code_only_symbols, or both 0 for no window. The frame runs
        on the stream's own symbol clock, so its edges land at any chip phase.
    wlan : int, default 0
        For type=ofdm: the data rate at 20 MHz in Mb/s, as Table 17-6 prints
        it, one of 6, 9, 12, 18, 24, 36, 48, 54: a second spelling of
        constellation and code_rate (--wlan 36 is --constellation qam16
        --code-rate 3/4). 0 = not given. Refused beside a given constellation
        or code_rate, at any other bandwidth (where a 10 or 5 MHz source is
        spelled by its constellation and code_rate), and on any other type. Set
        on a live ofdm source, it is refused at once beside a given pair (set
        constellation or code_rate to auto first), when no row of the table
        names it, and at a bandwidth other than 20 MHz.
    constellation : str, default ``"auto"``
        For type=ofdm: the subcarrier constellation. For 802.11 (standard
        auto), one of bpsk, qpsk, qam16, qam64; the pair with code_rate must be
        a row of the standard's rate table, and is given whole or not at all.
        auto (the default) is the pair wlan names, or with no wlan the 36 Mb/s
        pair, qam16 and 3/4 (18 or 9 Mb/s at a 10 or 5 MHz bandwidth). For lte
        or nr, one of qpsk, qam16, qam64, qam256, with no code rate; auto is
        qam64. In C the index 0 is bpsk, so a zeroed source given standard lte
        or nr sets constellation, to auto or a name. A Synth reads, and a
        record holds, the resolved value, never auto. Set on a live ofdm
        source, the pair stays whole: with code_rate auto, code_rate is fixed
        at the value it read; auto returns both halves to auto; beside wlan it
        is refused; a pair the table lacks is written and refused when the
        source builds (dp_wfm_source_set_constellation). On any other type it
        reads back what was given, auto unless set.
        One of ``"bpsk"``, ``"qpsk"``, ``"qam16"``, ``"qam64"``, ``"auto"``,
        ``"qam256"``.
    code_rate : str, default ``"auto"``
        For type=ofdm: the convolutional code rate, one of 1/2, 2/3, 3/4, 5/6;
        given with constellation, or neither is. auto (the default) as for
        constellation. Set on a live ofdm source, the pair stays whole by
        constellation's rules, mirrored. On any other type it reads back what
        was given, auto unless set.
        One of ``"1/2"``, ``"2/3"``, ``"3/4"``, ``"5/6"``, ``"auto"``.
    scrambler_init : int, default 0
        For type=ofdm: the 7-bit initial state of the data scrambler, 1 to 127.
        0 draws a fresh state for each PPDU from seed, so a run is reproducible
        and a resume re-renders the same PPDU.
    window : int, default DP_WFM_WINDOW_UNSET
        For type=ofdm: the transition window in samples at the output rate, 0
        for none. For 802.11, at most 80 times fs over bandwidth (the shortest
        OFDM symbol), and unset (DP_WFM_WINDOW_UNSET, 2**64 - 1) is the 100 ns
        default, 2 * fs / bandwidth samples; for lte or nr, at most the shorter
        cyclic prefix, 144 n_fft / 2048 samples, and unset is none. A scene or
        a record written from the source holds the count. A Synth reads that
        count at its fs: an unset 802.11 window reads 2, 4 or 8 at 1, 2 or 4
        times the bandwidth, and at an fs with no oversampling
        DP_WFM_WINDOW_UNSET, 2**64 - 1, which the scene is refused for; an
        unset lte or nr window reads 0. What is stored, set and written is what
        was given.
    mac : str, default ``"auto"``
        For type=ofdm: how the caller's octets become the PSDU. none: as given.
        fcs: an MPDU without its FCS, which the PHY appends. data: a header
        (mac_header) and a body, with the FCS appended. auto (the default) is
        fcs; a Synth reads, and a record holds, fcs. On any other type it reads
        back what was given, auto unless set.
        One of ``"none"``, ``"fcs"``, ``"data"``, ``"auto"``.
    gap : int, default 0
        For type=ofdm: idle samples after each PPDU, at the output rate, filled
        with noise at the source's noise variance.
    bandwidth : float, default 20e6
        For type=ofdm: the channel bandwidth in Hz; 0 is 20e6, the default. For
        802.11a/g/p/j, 20e6, 10e6 or 5e6, and the segment's fs must be an
        integer multiple of it, at most 128 times it; the multiple is the
        oversampling M, done by a larger transform. For lte or nr, a row of the
        standard's table (see standard), and fs is n_fft * 15 kHz: unset, the
        smallest power-of-two n_fft that holds the carrier (30.72 MHz at 20
        MHz). Set on a live ofdm source whose rate wlan spells, a bandwidth
        other than 20 MHz is refused at once.
    standard : str, default ``"auto"``
        For type=ofdm: the layout its frames are. auto (the default) is
        802.11's PPDUs. lte (TS 36.211) and nr (TS 38.211, 15 kHz, normal
        prefix) are a continuous downlink carrier, one frame of the data source
        a 10 ms radio frame of data_bits bits (doppler.cellular.Downlink):
        data_len is that count, and another is refused; constellation is qpsk,
        qam16, qam64 or qam256, auto qam64; bandwidth picks the resource blocks
        from the standard's table, LTE 1.4e6, 3e6, 5e6, 10e6, 15e6 or 20e6 (6
        to 100), NR 5e6, 7e6, 10e6 and every 5e6 to 50e6 (25 to 270); fs is
        n_fft * 15 kHz, n_fft a multiple of 128 holding them, and unset it is
        the smallest power of two that does (30.72 MHz at 20 MHz); window unset
        is none. Refused beside wlan, a code_rate other than 1/2,
        scrambler_init, a mac other than none, mac_header, gap and bpsk:
        code_rate 1/2 and mac none are 0, which a C source that skipped the
        defaults holds, so they read as not given, and a record omits them.
        With no data source it sends one radio frame of the PN15 m-sequence.
        Set on a live ofdm source, moving to lte or nr returns code_rate to
        auto (the carrier is uncoded), and moving back to auto is refused while
        the constellation is given without a code_rate
        (dp_wfm_source_set_standard).
        One of ``"auto"``, ``"lte"``, ``"nr"``.
    cell_id : int, default 0
        For type=ofdm with standard lte or nr: N_ID^cell, LTE 0 to 503, NR 0 to
        1007; it selects the reference signal and the primary sync signal's
        root. Refused on any other source but 0.
    control_symbols : int, default 0
        For type=ofdm with standard lte or nr: OFDM symbols of control region
        at the start of each subframe (LTE) or slot (NR), 1 to 3, or 2 to 4 for
        LTE at 10 resource blocks or fewer (TS 36.211 Table 6.7-1), carried as
        QPSK stand-ins; 0 (the default) is LTE's 2 or NR's 1. A Synth reads,
        and a record holds, the resolved value, never 0. Refused on any other
        source but 0.
    mac_header : bytes | None, default None
        For type=ofdm with mac=data: the MAC header, 24 or 30 octets (a data
        frame's header). A Field of whole octets on the command line and in a
        scene, where a hex Field such as 0x08020000 is the octets it spells; a
        bit array in Python, 8 bits per octet, each octet's first bit the most
        significant (bytes.fromhex is not accepted:
        np.unpackbits(np.frombuffer(octets, np.uint8)) makes the bits). The PHY
        appends the frame's octets (the data source) and the FCS. Refused with
        mac none or fcs, and without it for mac data.
    fs : float, default DP_WFM_SYNTH_FS_DEFAULT
        Sample rate in Hz. The default is 1.0, so `freq` is in cycles per
        sample; pass `fs` to give `freq` in Hz. A `Synth` refuses a frequency
        past half of `fs` when it renders. For type ofdm the default is read as
        unset and becomes the bandwidth, which `fs` then reads back.

    Raises
    ------
    ValueError
        The fields given are not a whole source: ``dp_wfm_source_rate_why``
        refused them, and its sentence is the message.
    """

    def __init__(
        self,
        type: str = ...,
        freq: float | tuple[float, float] = ...,
        snr: float | tuple[float, float] = ...,
        snr_mode: str = ...,
        seed: int = ...,
        sps: int = ...,
        pn_length: int = ...,
        pn_poly: int = ...,
        lfsr: str = ...,
        level: float | tuple[float, float] = ...,
        background: int = ...,
        f_end: float | tuple[float, float] = ...,
        span: int = ...,
        doppler: float | tuple[float, float] = ...,
        doppler_rate: float | tuple[float, float] = ...,
        carrier_hz: float = ...,
        doppler_lifetime: str = ...,
        modulation: str = ...,
        pulse: str = ...,
        rrc_beta: float = ...,
        rrc_span: int = ...,
        symbols: npt.NDArray[np.complex64] | None = ...,
        acq_code: bytes | None = ...,
        acq_reps: int = ...,
        data_code: bytes | None = ...,
        sync: bytes | None = ...,
        crc: bytes | None = ...,
        symbol_rate: float = ...,
        dsss_code_only: int = ...,
        frame: FrameDesc | str | None = ...,
        bits: bytes | None = ...,
        data: bytes | None = ...,
        data_len: int = ...,
        fill: bytes | None = ...,
        code_only_symbols: int = ...,
        frame_symbols: int = ...,
        wlan: int = ...,
        constellation: str = ...,
        code_rate: str = ...,
        scrambler_init: int = ...,
        window: int = ...,
        mac: str = ...,
        gap: int = ...,
        bandwidth: float = ...,
        standard: str = ...,
        cell_id: int = ...,
        control_symbols: int = ...,
        mac_header: bytes | None = ...,
        fs: float = ...,
    ) -> None: ...
    type: str
    freq: float | tuple[float, float]
    snr: float | tuple[float, float]
    snr_mode: str
    seed: int
    sps: int
    pn_length: int
    pn_poly: int
    lfsr: str
    level: float | tuple[float, float]
    background: int
    f_end: float | tuple[float, float]
    span: int
    doppler: float | tuple[float, float]
    doppler_rate: float | tuple[float, float]
    carrier_hz: float
    doppler_lifetime: str
    modulation: str
    pulse: str
    rrc_beta: float
    rrc_span: int
    symbols: npt.NDArray[np.complex64] | None
    acq_code: bytes | None
    acq_reps: int
    data_code: bytes | None
    sync: bytes | None
    crc: bytes | None
    symbol_rate: float
    dsss_code_only: int
    @property
    def frame(self) -> str | None: ...
    @frame.setter
    def frame(self, value: FrameDesc | str | None) -> None: ...
    bits: bytes | None
    data: bytes | None
    data_len: int
    fill: bytes | None
    code_only_symbols: int
    frame_symbols: int
    wlan: int
    constellation: str
    code_rate: str
    scrambler_init: int
    window: int
    mac: str
    gap: int
    bandwidth: float
    standard: str
    cell_id: int
    control_symbols: int
    mac_header: bytes | None
    fs: float
    def steps(self, n: int, /) -> NDArray[np.complex64]:
        """Generate the next *n* samples of this source on its own.

        The first call builds the generator from this configuration, through
        `dp_wfm_source_to_synth`; later calls continue it, until a field or
        `fs` of this source is assigned (gh-2758): that drops it, and the next
        call builds it again from the new value, so the samples restart.
        `reset()` rewinds without rebuilding.

        Parameters
        ----------
        n : int
            How many samples; 0 returns an empty array.

        Returns
        -------
        NDArray[np.complex64]
            The samples, in order.

        Raises
        ------
        ValueError
            If `n` is negative. If `dp_wfm_source_to_synth` refuses this
            configuration; the message is its reason.
        RuntimeError
            If `dp_wfm_source_to_synth` fails and gives no reason.
        """
    def step(self) -> complex:
        """Generate the next sample of this source on its own.

        The first call builds the generator from this configuration, through
        `dp_wfm_source_to_synth`; later calls continue it, until a field or
        `fs` of this source is assigned (gh-2758): that drops it, and the next
        call builds it again from the new value, so the samples restart.
        `reset()` rewinds without rebuilding.

        Returns
        -------
        complex
            The sample.

        Raises
        ------
        ValueError
            If `dp_wfm_source_to_synth` refuses this configuration; the message
            is its reason.
        RuntimeError
            If `dp_wfm_source_to_synth` fails and gives no reason.
        """
    def reset(self) -> None:
        """Rewind the generator to sample 0.

        A no-op before the first `steps()`/`step()`, which starts from sample 0
        anyway.
        """
    def prod(
        self,
        x: npt.NDArray[np.complex64],
        out: npt.NDArray[np.complex64] | None = None,
    ) -> NDArray[np.complex64]:
        """Multiply a block by the synth's next output samples.

        ``out[i] = x[i] * y[i]``, where ``y`` is what ``steps(len(x))`` would
        emit next. The synth advances exactly as ``steps(len(x))`` does, so
        split calls leave the same synth state as one call and an empty ``x``
        does not advance it; the product itself agrees across such call
        sequences to rounding (a few ulp of ``|x| * |y|``), not to the bit,
        because the compiler may contract the multiply differently on different
        paths (arm64 under ``-ffast-math``). ``x`` is not modified.

        ``x`` must be a 1-D C-contiguous complex64 array: a strided,
        non-complex64 or non-1-D block is refused (``ValueError`` /
        ``TypeError``), never copied or cast.

        This is the general waveform-multiplication operator: with a tone synth
        it is a rotation, with a chirp synth a swept rotation, with noise a
        noise multiplier, with PN/BPSK a modulation.

        Parameters
        ----------
        x : npt.NDArray[np.complex64]
            Input block of ``n`` cf32 samples.
        out : npt.NDArray[np.complex64] | None
            Output block of ``n`` cf32 samples (may be the input block itself).

        Returns
        -------
        NDArray[np.complex64]
            Output.

        Raises
        ------
        ValueError
            If `dp_wfm_source_to_synth` refuses this configuration; the message
            is its reason.
        RuntimeError
            If `dp_wfm_source_to_synth` fails and gives no reason.

        Examples
        --------
        >>> from doppler.wfm import Synth
        >>> import numpy as np
        >>> s = Synth(type="tone", fs=1.0, freq=0.25)
        >>> y = s.prod(np.ones(4, np.complex64))
        >>> bool(np.allclose(y, [1, 1j, -1, -1j], atol=1e-5))
        True

        """

@disjoint_base
class Segment:
    """One composer segment: one or more sources summed over the same span,
    then a trailing off-time gap.

    A 1-source segment is byte-identical to driving that source's `synth`
    directly. `num_samples` is the on-time; `off_samples` is a trailing gap of
    zeros. Durations in seconds are `round(duration * fs)` — the caller
    resolves.

    Parameters
    ----------
    type : str, default ``"tone"``
        Waveform type. tone: complex sinusoid. noise: AWGN. pn: PN sequence
        (LFSR). bpsk/qpsk: PN-driven modulation. chirp: linear-FM sweep. bits:
        a caller's bit pattern, with selectable modulation. symbols: a caller's
        complex constellation stream. dsss: spread spectrum -- a two-code burst
        (repeated preamble + data-code-spread frame) by default, or a
        continuous asynchronous stream when symbol_rate is set.
        One of ``"tone"``, ``"noise"``, ``"pn"``, ``"bpsk"``, ``"qpsk"``,
        ``"chirp"``, ``"bits"``, ``"symbols"``, ``"dsss"``, ``"ofdm"``.
    freq : float | tuple[float, float], default 0.0
        Carrier or offset frequency in Hz; for chirp, the sweep start. With fs
        = 1 it is in normalised cycles per sample. Past half of fs, of either
        sign, it is refused.
    snr : float | tuple[float, float], default 100.0
        Signal-to-noise ratio in dB, interpreted per snr_mode. 100 or more is
        clean: no AWGN is added.
    snr_mode : str, default ``"auto"``
        How snr is interpreted. auto: Es/N0 for bpsk/qpsk/dsss, and relative to
        full scale for tone/noise/pn/chirp/bits/symbols -- bits included,
        because a bits frame has no symbol rate the engine can infer. fs: dB
        relative to full scale. ebno: Eb/N0, per bit. esno: Es/N0, per symbol;
        for a dsss burst the outer data symbol of len(data_code) chips x sps
        samples, for a continuous dsss stream the fs/symbol_rate samples the
        async symbol spans.
        One of ``"auto"``, ``"fs"``, ``"ebno"``, ``"esno"``.
    seed : int, default 0
        PRNG and LFSR seed for the noise and PN streams. Deterministic: vary it
        for run-to-run change. For a PN-sourced type it starts the
        pn_length-bit register, masked: a seed whose low pn_length bits are
        zero starts the register at 1, as seed 0 does.
    sps : int, default 1
        Samples per symbol (PSK) or per chip (PN): the oversampling factor.
        Unused by noise, which records it as 0.
    pn_length : int, default 15
        PN LFSR register length in bits, 2 to 64 for the PN-bearing types; the
        sequence period is 2^pn_length - 1. Unused by noise, which records it
        as 0.
    pn_poly : int, default 0
        PN generator polynomial, in the Galois bit-vector convention; 0 selects
        a maximal-length (MLS) polynomial for pn_length. It must fit the
        pn_length-bit register: a bit at or above it is refused, not masked. A
        polynomial above 2^53 does not survive a JSON number, so a scene file
        needs 0 (auto) for such a register.
    lfsr : str, default ``"galois"``
        PN LFSR realisation. Both give the same period; fibonacci's chips are
        galois's in reverse order.
        One of ``"galois"``, ``"fibonacci"``.
    level : float | tuple[float, float], default 0.0
        Source power in dBFS (<= 0; 0 is unit power). Applies when summed in a
        Segment or Composer, as a gain of 10^(level/20); a standalone
        Synth.steps() ignores it.
    background : int, default 0
        Mark this source as part of the static background field (0/1).
        Plan.prepare() folds a contiguous leading run of background sources
        into ONE pre-summed cache entry instead of caching each separately, so
        a scene of many fixed emitters costs one buffer rather than hundreds.
        The composite is overridable as a unit: it takes a single slot in
        gains/phases/enable and counts as one in n_sources(), so scaling it
        trims the whole field while its members keep their relative levels.
        Background sources must come first in the segment (a non-prefix
        ordering is rejected by prepare, since the fold would no longer
        reproduce compose bit-for-bit). Ignored by compose() and by standalone
        Synth.steps().
    f_end : float | tuple[float, float], default 0.0
        Chirp end frequency in Hz; ignored by other types.
    span : int, default 0
        Chirp sweep length in samples: the frequency ramps from freq to f_end
        over this many samples, then holds at f_end. 0 means the enclosing
        Segment's num_samples. A standalone chirp (f_end != freq) must declare
        it, so step(), steps(N) and any chunking of reads produce the same
        waveform; generating one without it raises. Ignored by non-chirp types.
    doppler : float | tuple[float, float], default 0.0
        Clock Doppler in ppm: the received time base is rescaled by 1 +
        doppler*1e-6, so the symbol and chip rates move with the carrier and a
        timing loop sees the error a carrier-only `freq` offset hides. Accepts
        a (lo, hi) tuple drawn uniformly per repeat, like freq/snr. Zero
        doppler AND zero doppler_rate means no channel is built at all, so a
        source that does not ask for Doppler renders exactly as it always did.
    doppler_rate : float | tuple[float, float], default 0.0
        Linear ramp on `doppler`, in ppm per second of elapsed stream time. The
        channel runs through a segment's gaps as well as its on-time -- an
        emitter does not stop moving because its burst ended -- so this is per
        second, not per second of on-time. Accepts a (lo, hi) tuple drawn
        uniformly per repeat.
    carrier_hz : float, default 0.0
        RF carrier in Hz that the ppm figures are referred to. It gives the
        coherent carrier rotation that accompanies the time-base warp; 0 warps
        the clock alone, with no carrier rotation -- a legitimate scene, not an
        unset field. Independent of doppler/doppler_rate.
    doppler_lifetime : str, default ``"per_instance"``
        How long this source's Doppler channel lives. per_instance: the channel
        dies with each `repeats` instance, so the geometry restarts -- the
        repeated-trial shape, which composes with a ranged doppler re-drawn per
        instance. persist: one continuous pass carries across the segment's
        gaps and repeat instances, keyed by (segment, source) position -- the
        only lifetime under which doppler_rate accumulates across a multi-burst
        scene. compose(), stream() and Plan.prepare() all honour both.
        One of ``"per_instance"``, ``"persist"``.
    modulation : str, default ``"bpsk"``
        Symbol mapping of a bits pattern. none: the pattern shaped and output
        as-is (NRZ). bpsk: +/-1 symbols. qpsk: Gray-coded symbols from pairs of
        bits.
        One of ``"none"``, ``"bpsk"``, ``"qpsk"``.
    pulse : str, default ``"rect"``
        Pulse shape per symbol or chip, for pn/bpsk/qpsk/bits/symbols/dsss.
        rect: rectangular, no ISI filtering. rrc: root-raised cosine; see
        rrc_beta and rrc_span.
        One of ``"rect"``, ``"rrc"``.
    rrc_beta : float, default 0.35
        RRC roll-off factor, in (0, 1], when pulse=rrc.
    rrc_span : int, default 8
        RRC filter support in symbols when pulse=rrc, ONE-SIDED: the filter has
        2*rrc_span*sps + 1 taps, unit energy (sum of h^2 = 1).
    symbols : npt.NDArray[np.complex64] | None, default None
        For type=symbols: a complex constellation stream. Each element is the
        output point itself, oversampled by sps, cycled, and RRC-shaped with
        pulse=rrc, which generalises any modulation (pi/4-QPSK, QAM, ...).
    acq_code : bytes | None, default None
        The preamble code, sent acq_reps times at the head of the frame (a
        Field's *REPS on the command line and in a scene) -- the coherent
        pull-in target BurstDespreader.set_acq and BurstDemod.set_preamble lock
        to. For type=dsss it is unmodulated chips ahead of the spread frame;
        for type=bits it is the head of the bit pattern. Setting it is what
        makes a source FRAMED.
    acq_reps : int, default 1
        Preamble repetitions: periods of acq_code before the sync word. On the
        command line and in a scene it is acq_code's *REPS.
    data_code : bytes | None, default None
        For type=dsss: the payload spreading code, a second code distinct from
        acq_code. Every frame bit (sync, payload, crc) is XOR-spread across its
        full length, so len(data_code) is the spreading factor.
    sync : bytes | None, default None
        RETIRED (doppler#1617): nothing reads it but the refusal. The
        frame-sync word is a field of the frame DESCRIPTION, so sync= is
        refused naming frame=; the CLI's --sync builds that description for
        you, and a scene refuses the "sync" key.
    crc : bytes | None, default None
        RETIRED (doppler#1617): nothing reads it but the refusal. A CRC is a
        stage of the frame DESCRIPTION, so crc= is refused naming frame=,
        whatever its value (crc="none" included); the CLI's --crc builds that
        description for you, and a scene refuses the "crc" key.
    symbol_rate : float, default 0.0
        For type=dsss: > 0 selects CONTINUOUS asynchronous mode. The spreading
        code repeats endlessly and data rides on it at this symbol rate (Hz),
        independent of the code-epoch rate (chips/symbol = fs/sps/symbol_rate,
        non-integer). No preamble/sync/CRC frame of its own: a carried `frame`
        is sent over and over. Data comes from the payload when supplied, else
        a seeded PN a receiver regenerates. Absent/0 = burst.
    dsss_code_only : int, default 0
        Continuous dsss data source: 1 = code-only (the pure spreading code, no
        data modulation); 0 = data-modulated (the payload when supplied, else
        the seeded PN). Ignored for burst dsss and non-dsss types.
    frame : FrameDesc | str | None, default None
        A frame DESCRIPTION, the whole frame: fields in wire order, and stages
        that each name the span they cover (crc16, rs, randomise, interleave,
        conv, or a kind of your own). It is the only way a source says anything
        but the common frame: a coding stage, a field of the caller's own bits
        at a position of their choosing, a stage covering a span they name.
        `wfmgen --frame FILE`, a scene's `frame` key and Python's `frame=` (a
        FrameDesc or a Frame) all land here. When it is set it IS the frame,
        and an unspread acq_code beside it is refused. NULL means the common
        frame, `[preamble x reps | data]`, which `dp_wfm_frame_fixed()` builds
        from acq_code and the data source; a sync word or a CRC is a field or a
        stage of a description, never a flat field. A C caller's description is
        borrowed, exactly as `dp_wfm_seq_t` is borrowed elsewhere here, so it
        must outlive the source. The composer and a Python source hold their
        own copy (`dp_wfm_frame_copy()`), so a later change to the FrameDesc
        does not reach them. On the Python face `frame=` is an input: read it
        back from the composer's JSON (its getter is jm's, pending removal:
        doppler#1694). KERNELS stay in C by design. A description names a
        stage's KIND; the code that runs it is a `dp_wfm_frame_ops_t` entry,
        and a caller adding a genuinely new transform (convolutional
        interleaving, say) writes that kernel in C and hands it to
        `dp_wfm_frame_assemble` directly.
    bits : bytes | None, default None
        RETIRED (doppler#1718): nothing reads it but the refusal. A payload is
        drawn from a data source, so bits=, and its aliases payload= and
        pattern=, are refused naming data=; the CLI and a scene refuse --bits
        and "payload" the same way.
    data : bytes | None, default None
        A frame's payload drawn from a data source: a Field on the command line
        and in a scene, a bit array in Python. The source is split into
        data_len-bit frames, one chunk per frame, and its last chunk is padded
        from fill. For type=bits, bpsk/qpsk/pn framed, a dsss burst (one burst
        per frame), and continuous dsss (one bit per data symbol, or, with a
        carried frame, one frame after another); not with data_from_file. A
        type=ofdm source given neither takes pn:768:15, 96 octets of the PN15
        m-sequence from its default seed, which with the default mac's FCS is a
        100-octet PSDU.
    data_len : int, default 0
        Bits of the data source per frame: the data:LEN field of the common
        frame (preamble x reps, sync, data:LEN, crc). 0 takes a finite source
        whole, as one frame. A carried frame names its own data field, and this
        is then 0 or that field's LEN. Continuous dsss has no common frame, and
        refuses it unless a frame is carried.
    fill : bytes | None, default None
        The bits that pad a data source's last frame when it does not divide
        into data_len-bit frames, tiled from their first bit; stdin on a framed
        source always needs them. Without them such a source is refused before
        the first sample. A Field on the command line and in a scene, a bit
        array in Python. Continuous dsss with no carried frame has none to pad,
        and refuses it.
    code_only_symbols : int, default 0
        Continuous dsss: pure-code symbols opening each frame of frame_symbols
        symbols. The data pauses through them and runs on across frames, so a
        searcher can integrate coherently over the window; once a payload ends,
        no window is sent. At most frame_symbols, and fewer when a data source
        is set; 0 with frame_symbols 0 = no window.
    frame_symbols : int, default 0
        Continuous dsss: the frame, in symbols, that code_only_symbols opens;
        give it with code_only_symbols, or both 0 for no window. The frame runs
        on the stream's own symbol clock, so its edges land at any chip phase.
    wlan : int, default 0
        For type=ofdm: the data rate at 20 MHz in Mb/s, as Table 17-6 prints
        it, one of 6, 9, 12, 18, 24, 36, 48, 54: a second spelling of
        constellation and code_rate (--wlan 36 is --constellation qam16
        --code-rate 3/4). 0 = not given. Refused beside a given constellation
        or code_rate, at any other bandwidth (where a 10 or 5 MHz source is
        spelled by its constellation and code_rate), and on any other type. Set
        on a live ofdm source, it is refused at once beside a given pair (set
        constellation or code_rate to auto first), when no row of the table
        names it, and at a bandwidth other than 20 MHz.
    constellation : str, default ``"auto"``
        For type=ofdm: the subcarrier constellation. For 802.11 (standard
        auto), one of bpsk, qpsk, qam16, qam64; the pair with code_rate must be
        a row of the standard's rate table, and is given whole or not at all.
        auto (the default) is the pair wlan names, or with no wlan the 36 Mb/s
        pair, qam16 and 3/4 (18 or 9 Mb/s at a 10 or 5 MHz bandwidth). For lte
        or nr, one of qpsk, qam16, qam64, qam256, with no code rate; auto is
        qam64. In C the index 0 is bpsk, so a zeroed source given standard lte
        or nr sets constellation, to auto or a name. A Synth reads, and a
        record holds, the resolved value, never auto. Set on a live ofdm
        source, the pair stays whole: with code_rate auto, code_rate is fixed
        at the value it read; auto returns both halves to auto; beside wlan it
        is refused; a pair the table lacks is written and refused when the
        source builds (dp_wfm_source_set_constellation). On any other type it
        reads back what was given, auto unless set.
        One of ``"bpsk"``, ``"qpsk"``, ``"qam16"``, ``"qam64"``, ``"auto"``,
        ``"qam256"``.
    code_rate : str, default ``"auto"``
        For type=ofdm: the convolutional code rate, one of 1/2, 2/3, 3/4, 5/6;
        given with constellation, or neither is. auto (the default) as for
        constellation. Set on a live ofdm source, the pair stays whole by
        constellation's rules, mirrored. On any other type it reads back what
        was given, auto unless set.
        One of ``"1/2"``, ``"2/3"``, ``"3/4"``, ``"5/6"``, ``"auto"``.
    scrambler_init : int, default 0
        For type=ofdm: the 7-bit initial state of the data scrambler, 1 to 127.
        0 draws a fresh state for each PPDU from seed, so a run is reproducible
        and a resume re-renders the same PPDU.
    window : int, default DP_WFM_WINDOW_UNSET
        For type=ofdm: the transition window in samples at the output rate, 0
        for none. For 802.11, at most 80 times fs over bandwidth (the shortest
        OFDM symbol), and unset (DP_WFM_WINDOW_UNSET, 2**64 - 1) is the 100 ns
        default, 2 * fs / bandwidth samples; for lte or nr, at most the shorter
        cyclic prefix, 144 n_fft / 2048 samples, and unset is none. A scene or
        a record written from the source holds the count. A Synth reads that
        count at its fs: an unset 802.11 window reads 2, 4 or 8 at 1, 2 or 4
        times the bandwidth, and at an fs with no oversampling
        DP_WFM_WINDOW_UNSET, 2**64 - 1, which the scene is refused for; an
        unset lte or nr window reads 0. What is stored, set and written is what
        was given.
    mac : str, default ``"auto"``
        For type=ofdm: how the caller's octets become the PSDU. none: as given.
        fcs: an MPDU without its FCS, which the PHY appends. data: a header
        (mac_header) and a body, with the FCS appended. auto (the default) is
        fcs; a Synth reads, and a record holds, fcs. On any other type it reads
        back what was given, auto unless set.
        One of ``"none"``, ``"fcs"``, ``"data"``, ``"auto"``.
    gap : int, default 0
        For type=ofdm: idle samples after each PPDU, at the output rate, filled
        with noise at the source's noise variance.
    bandwidth : float, default 20e6
        For type=ofdm: the channel bandwidth in Hz; 0 is 20e6, the default. For
        802.11a/g/p/j, 20e6, 10e6 or 5e6, and the segment's fs must be an
        integer multiple of it, at most 128 times it; the multiple is the
        oversampling M, done by a larger transform. For lte or nr, a row of the
        standard's table (see standard), and fs is n_fft * 15 kHz: unset, the
        smallest power-of-two n_fft that holds the carrier (30.72 MHz at 20
        MHz). Set on a live ofdm source whose rate wlan spells, a bandwidth
        other than 20 MHz is refused at once.
    standard : str, default ``"auto"``
        For type=ofdm: the layout its frames are. auto (the default) is
        802.11's PPDUs. lte (TS 36.211) and nr (TS 38.211, 15 kHz, normal
        prefix) are a continuous downlink carrier, one frame of the data source
        a 10 ms radio frame of data_bits bits (doppler.cellular.Downlink):
        data_len is that count, and another is refused; constellation is qpsk,
        qam16, qam64 or qam256, auto qam64; bandwidth picks the resource blocks
        from the standard's table, LTE 1.4e6, 3e6, 5e6, 10e6, 15e6 or 20e6 (6
        to 100), NR 5e6, 7e6, 10e6 and every 5e6 to 50e6 (25 to 270); fs is
        n_fft * 15 kHz, n_fft a multiple of 128 holding them, and unset it is
        the smallest power of two that does (30.72 MHz at 20 MHz); window unset
        is none. Refused beside wlan, a code_rate other than 1/2,
        scrambler_init, a mac other than none, mac_header, gap and bpsk:
        code_rate 1/2 and mac none are 0, which a C source that skipped the
        defaults holds, so they read as not given, and a record omits them.
        With no data source it sends one radio frame of the PN15 m-sequence.
        Set on a live ofdm source, moving to lte or nr returns code_rate to
        auto (the carrier is uncoded), and moving back to auto is refused while
        the constellation is given without a code_rate
        (dp_wfm_source_set_standard).
        One of ``"auto"``, ``"lte"``, ``"nr"``.
    cell_id : int, default 0
        For type=ofdm with standard lte or nr: N_ID^cell, LTE 0 to 503, NR 0 to
        1007; it selects the reference signal and the primary sync signal's
        root. Refused on any other source but 0.
    control_symbols : int, default 0
        For type=ofdm with standard lte or nr: OFDM symbols of control region
        at the start of each subframe (LTE) or slot (NR), 1 to 3, or 2 to 4 for
        LTE at 10 resource blocks or fewer (TS 36.211 Table 6.7-1), carried as
        QPSK stand-ins; 0 (the default) is LTE's 2 or NR's 1. A Synth reads,
        and a record holds, the resolved value, never 0. Refused on any other
        source but 0.
    mac_header : bytes | None, default None
        For type=ofdm with mac=data: the MAC header, 24 or 30 octets (a data
        frame's header). A Field of whole octets on the command line and in a
        scene, where a hex Field such as 0x08020000 is the octets it spells; a
        bit array in Python, 8 bits per octet, each octet's first bit the most
        significant (bytes.fromhex is not accepted:
        np.unpackbits(np.frombuffer(octets, np.uint8)) makes the bits). The PHY
        appends the frame's octets (the data source) and the FCS. Refused with
        mac none or fcs, and without it for mac data.
    fs : float, default 1.0
        Sample rate in Hz, one per segment and shared by all its sources. At
        the default 1.0 every frequency is normalised (cycles per sample);
        state it whenever a scene is in real Hz. A segment with a type=ofdm
        source reads the default 1.0 as unset and takes that source's bandwidth
        (20e6 unless given), which it then reads back and a record holds; ofdm
        sources that differ in bandwidth leave it no one rate, read back the
        1.0 given and are refused.
    num_samples : int | tuple[int, int], default 0
        Segment on-time in samples, before the trailing gap: 0 derives it from
        the sources, or 1024 when they set none. A finite data source sets its
        frames, a lone dsss burst one burst, and a stream runs to its end. A
        count beside a finite data source or a lone dsss burst is refused
        unless it is the length they set, which is what a Composer's segments
        read back; give repeats for more.
    off_samples : int | tuple[int, int], default 0
        Trailing gap after the on-time, in samples. It carries the noise floor
        or hard zeros, per gap_noise.
    repeats : int, default 1
        Play the segment this many times back-to-back (each instance = delay +
        on-time + trailing gap) before advancing. Ranged fields re-draw and the
        AWGN is fresh per instance; the signal (codes, payload, PN phase) stays
        fixed. 0 and 1 both mean one instance.
    delay_samples : int | tuple[int, int], default 0
        Leading gap before the on-time, in samples: the burst arrives after
        this delay, and the gap carries the noise floor like off_samples.
        Ranged like off_samples and re-drawn per repeats instance, so a (lo,
        hi) delay is per-burst arrival jitter. Use off_samples for inter-burst
        spacing, delay_samples for arrival jitter.
    gap_noise : str, default ``"auto"``
        Gap policy for this segment's delay and trailing gap. auto: gaps carry
        the segment's noise floor -- the sources' AWGN keeps running while the
        signal stops (clean scenes still get exact-zero gaps). off: gaps are
        hard zeros.
        One of ``"auto"``, ``"off"``.

    Raises
    ------
    ValueError
        The fields given are not a whole source: ``dp_wfm_source_rate_why``
        refused them, and its sentence is the message.
    """

    sources: list[Synth]
    fs: float
    num_samples: int | tuple[int, int]
    off_samples: int | tuple[int, int]
    repeats: int
    delay_samples: int | tuple[int, int]
    gap_noise: str
    type: str
    freq: float
    snr: float
    snr_mode: str
    seed: int
    sps: int
    pn_length: int
    pn_poly: int
    lfsr: str
    level: float
    background: int
    f_end: float
    span: int
    doppler: float
    doppler_rate: float
    carrier_hz: float
    doppler_lifetime: str
    modulation: str
    pulse: str
    rrc_beta: float
    rrc_span: int
    symbols: npt.NDArray[np.complex64] | None
    acq_code: bytes | None
    acq_reps: int
    data_code: bytes | None
    sync: bytes | None
    crc: bytes | None
    symbol_rate: float
    dsss_code_only: int
    frame: str | None
    bits: bytes | None
    data: bytes | None
    data_len: int
    fill: bytes | None
    code_only_symbols: int
    frame_symbols: int
    wlan: int
    constellation: str
    code_rate: str
    scrambler_init: int
    window: int
    mac: str
    gap: int
    bandwidth: float
    standard: str
    cell_id: int
    control_symbols: int
    mac_header: bytes | None
    def __init__(
        self,
        type: str = ...,
        freq: float | tuple[float, float] = ...,
        snr: float | tuple[float, float] = ...,
        snr_mode: str = ...,
        seed: int = ...,
        sps: int = ...,
        pn_length: int = ...,
        pn_poly: int = ...,
        lfsr: str = ...,
        level: float | tuple[float, float] = ...,
        background: int = ...,
        f_end: float | tuple[float, float] = ...,
        span: int = ...,
        doppler: float | tuple[float, float] = ...,
        doppler_rate: float | tuple[float, float] = ...,
        carrier_hz: float = ...,
        doppler_lifetime: str = ...,
        modulation: str = ...,
        pulse: str = ...,
        rrc_beta: float = ...,
        rrc_span: int = ...,
        symbols: npt.NDArray[np.complex64] | None = ...,
        acq_code: bytes | None = ...,
        acq_reps: int = ...,
        data_code: bytes | None = ...,
        sync: bytes | None = ...,
        crc: bytes | None = ...,
        symbol_rate: float = ...,
        dsss_code_only: int = ...,
        frame: FrameDesc | str | None = ...,
        bits: bytes | None = ...,
        data: bytes | None = ...,
        data_len: int = ...,
        fill: bytes | None = ...,
        code_only_symbols: int = ...,
        frame_symbols: int = ...,
        wlan: int = ...,
        constellation: str = ...,
        code_rate: str = ...,
        scrambler_init: int = ...,
        window: int = ...,
        mac: str = ...,
        gap: int = ...,
        bandwidth: float = ...,
        standard: str = ...,
        cell_id: int = ...,
        control_symbols: int = ...,
        mac_header: bytes | None = ...,
        fs: float = ...,
        num_samples: int | tuple[int, int] = ...,
        off_samples: int | tuple[int, int] = ...,
        repeats: int = ...,
        delay_samples: int | tuple[int, int] = ...,
        gap_noise: str = ...,
    ) -> None: ...
    @classmethod
    def sum(
        cls,
        *sources: Synth,
        fs: float = ...,
        num_samples: int | tuple[int, int] = ...,
        off_samples: int | tuple[int, int] = ...,
        repeats: int = ...,
        delay_samples: int | tuple[int, int] = ...,
        gap_noise: str = ...,
    ) -> Segment:
        """Combine *sources* into a single Segment."""
    def add(self, *others: Segment) -> Timeline:
        """Append segments; return a Timeline."""

@disjoint_base
class Timeline:
    """Timeline."""

    segments: list[Segment]
    def __init__(self, segments: list[Segment]) -> None: ...
    def add(self, *segments: Segment) -> Timeline:
        """Append and return self."""
    def __iter__(self) -> Iterator[Segment]: ...
    def __len__(self) -> int: ...
    def __getitem__(self, i: int, /) -> Segment: ...

@disjoint_base
class Composer:
    """Composer.

    Parameters
    ----------
    segments : Segment | Timeline | list[Segment] | None, default None
        Initial segment list.
    repeat : bool, default False
        Loop the sequence after the last segment.
    continuous : bool, default False
        Never finish; execute always returns the requested count.
    """

    segments: list[Segment]
    repeat: bool
    continuous: bool
    def __init__(
        self,
        segments: Segment | Timeline | list[Segment] | None = ...,
        *,
        repeat: bool = ...,
        continuous: bool = ...,
        **segment_kwargs,
    ) -> None: ...
    def execute(self, n: int, /) -> NDArray[np.complex64]:
        """Execute for the next *n* samples.

        Reads the Composer's one cursor, shared with ``compose()`` and
        ``stream()``: it continues where the last read stopped, and a drained
        Composer yields nothing. Build a new Composer to start over. A short or
        empty array means the sequence ended.
        """
    def compose(self, block: int = ...) -> NDArray[np.complex64]:
        """Compose what remains of the sequence into one array.

        On a fresh Composer that is the full sequence; after ``execute(n)`` it
        is the rest. Reads the Composer's one cursor, shared with ``execute()``
        and ``stream()``: it continues where the last read stopped, and a
        drained Composer yields nothing. Build a new Composer to start over.

        Raises
        ------
        ValueError
            On a continuous spec, which never ends; use
            ``execute()`` or ``stream()``.
        """
    def stream(
        self,
        block: int = 65536,
        realtime: float = ...,
    ) -> Iterator[NDArray[np.complex64]]:
        """Hand out the scene in chunks, one after another, for a scene of any
        length.

        It goes on where the last read stopped, and shares that position with
        `execute()` and `compose()`; once the scene is over it gives nothing, and a
        new Composer starts it again. Every chunk has `block` samples, except the
        last, which holds what is left. Leaving the loop early needs nothing, and
        the next `stream()` goes on from there.

        With `realtime`, a stop ends the wait before the next chunk, and that chunk
        is lost. Ctrl-C raises KeyboardInterrupt. After a stop from code,
        `Interrupt.interrupt()`, the loop ends as at the end of the scene, and
        `Interrupt.interrupted()` tells which it was. Call `Interrupt.resume()`
        before the next stream with `realtime`, or it ends at its first chunk.

        Parameters
        ----------
        block : int
            Samples in a chunk, 65,536 by default. Below 1 is refused. If you set
            `realtime` and leave this out, a chunk lasts 0.1 s, and has 65,536
            samples at most.
        realtime : float
            The sample rate, in Hz, at which to hand the chunks out: your `fs`,
            not a factor. 0, the default, hands them out as fast as it can.

        Yields
        ------
        NDArray[np.complex64]
            The next chunk, yours to keep.

        Examples
        --------
        >>> from doppler.wfm import Composer
        >>> with Composer(type="tone", fs=1e6, num_samples=100_000) as scene:
        ...     [len(x) for x in scene.stream()]
        [65536, 34464]

        """
    def to_dict(self) -> dict:
        """Serialise the resolved composition (repeat, continuous, segments) to
        a dict.
        """
    def _draws_json(self) -> str:
        """Serialise as _draws_json."""
    def to_sigmf(
        self,
        sample_type: str = ...,
        endian: str = ...,
        fs: float = ...,
        fc: float = ...,
        t0: float = ...,
    ) -> str:
        """Serialise as to_sigmf.

        Parameters
        ----------
        sample_type : str, default ``"cf32"``
            Input.
        endian : str, default ``"le"``
            Input.
        fs : float, default 0.0
            Input.
        fc : float, default 0.0
            Input.
        t0 : float, default 0.0
            Input.

        Returns
        -------
        str
            Output.
        """
    @property
    def _capsule(self) -> Any:
        """Borrowed `doppler.wfm.composer` capsule for this composer.

        Pass it (or this object) wherever a `doppler.wfm.composer`
        capsule is accepted. It never frees the composer, and
        it keeps this object alive; it is valid until the
        composer is closed."""
    def close(self) -> None:
        """Release native resources."""
    def __enter__(self) -> Composer:
        """Enter a context manager, returning this object.

        Lets a Composer be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Composer
            This same object, not a copy.
        """
    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Composer.

        Equivalent to calling `close()`. Returns ``None``, so an exception
        raised inside the `with` body propagates normally; this never
        suppresses one.

        Parameters
        ----------
        exc_type : object | None
            Exception class, or None. Ignored.
        exc : object | None
            Exception instance, or None. Ignored.
        tb : object | None
            Traceback object, or None. Ignored.
        """
    @classmethod
    def from_json(cls, json: str, /) -> Composer:
        """Build a Composer from a JSON spec."""
    @classmethod
    def from_file(cls, path: str, /) -> Composer:
        """Build a Composer from a JSON spec file."""
    def to_json(self) -> str:
        """Serialise the spec as JSON."""

def tone(**kw: Any) -> Synth:
    """Return a Synth configured as a *tone* source.

    Parameters
    ----------
    **kw : Any
        Any keyword Synth takes with ``type="tone"``; ``help(Synth)`` lists
        them.

    Returns
    -------
    Synth
        The configured Synth.
    """
def noise(**kw: Any) -> Synth:
    """Return a Synth configured as a *noise* source.

    Parameters
    ----------
    **kw : Any
        Any keyword Synth takes with ``type="noise"``; ``help(Synth)``
        lists them.

    Returns
    -------
    Synth
        The configured Synth.
    """
def pn(**kw: Any) -> Synth:
    """Return a Synth configured as a *pn* source.

    Parameters
    ----------
    **kw : Any
        Any keyword Synth takes with ``type="pn"``; ``help(Synth)`` lists
        them.

    Returns
    -------
    Synth
        The configured Synth.
    """
def bpsk(**kw: Any) -> Synth:
    """Return a Synth configured as a *bpsk* source.

    Parameters
    ----------
    **kw : Any
        Any keyword Synth takes with ``type="bpsk"``; ``help(Synth)`` lists
        them.

    Returns
    -------
    Synth
        The configured Synth.
    """
def qpsk(**kw: Any) -> Synth:
    """Return a Synth configured as a *qpsk* source.

    Parameters
    ----------
    **kw : Any
        Any keyword Synth takes with ``type="qpsk"``; ``help(Synth)`` lists
        them.

    Returns
    -------
    Synth
        The configured Synth.
    """
def chirp(**kw: Any) -> Synth:
    """Return a Synth configured as a *chirp* source.

    Parameters
    ----------
    **kw : Any
        Any keyword Synth takes with ``type="chirp"``; ``help(Synth)``
        lists them.

    Returns
    -------
    Synth
        The configured Synth.
    """
def bits(**kw: Any) -> Synth:
    """Return a Synth configured as a *bits* source.

    Parameters
    ----------
    **kw : Any
        Any keyword Synth takes with ``type="bits"``; ``help(Synth)`` lists
        them.

    Returns
    -------
    Synth
        The configured Synth.
    """
