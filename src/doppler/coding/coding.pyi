# coding/coding.pyi — type stubs for the coding C extension.
from typing import final

import numpy as np
import numpy.typing as npt
from numpy.typing import NDArray

@final
class ConvEncoder:
    """Build an encoder for the code the polynomials describe.

    The array IS the code: its length gives the number of outputs per input
    bit, so `[0o171, 0o133]` is a rate-1/2 code and a three-element array is
    rate 1/3. k is the constraint length, which fixes the register width at `k
    - 1`.

    invert is a mask over the outputs, and it is not decoration: CCSDS
    complements G2 and most codes complement nothing. An encoder built without
    it round-trips perfectly against a decoder built without it, and
    interoperates with nothing — which is why it is a parameter here rather
    than a property of any one standard's configuration.

    **Puncturing is part of the encoder, and it is fixed at create.** The
    pattern deletes mother-code symbols to raise the rate; the encoder's output
    shortens accordingly and its phase in the pattern is running state that
    survives between calls. The pattern is a constructor argument and not a
    setter because it sizes what a blob means: a blob from an encoder with
    another pattern is refused.

    Parameters
    ----------
    poly : NDArray[np.uint32]
        Generator polynomials, one per output. The array IS the code;
        `poly_len` gives `n`.
    k : int, default 7
        Constraint length, 2 to `DP_CONV_K_MAX`.
    invert : int, default 0
        Bit `j` complements output `j`.
    punct_period : int, default 0
        Input bits per puncturing pattern, 0 for none (default: 0). See
        dp_conv_code_t for the pattern.
    punct_mask : int, default 0
        Bit `i * n + j` transmits output `j` of input `i` of the period
        (default: 0). Both zero is the unpunctured code; one without the other
        is refused.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``ConvEncoder: not a
        usable code (need 1 to 6 non-zero polynomials, each under 2**k, 2 <= k
        <= 9, and punct_period and punct_mask either both 0 or a pattern that
        fits)``.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.coding import ConvEncoder
    >>> e = ConvEncoder([0o171, 0o133], k=7, invert=0x2)
    >>> e.encode(np.zeros(8, dtype=np.uint8)).size
    16
    >>> p = ConvEncoder([0o171, 0o133], k=7, punct_period=3,
    ...                 punct_mask=0b100111)
    >>> p.encode(np.zeros(6, dtype=np.uint8)).size
    8

    """

    def __init__(
        self,
        poly: npt.NDArray[np.uint32],
        k: int = 7,
        invert: int = 0,
        punct_period: int = 0,
        punct_mask: int = 0,
    ) -> None: ...
    def reset(self) -> None:
        """Return the register to all-zero, keeping the code.

        The boundary between two independent records, not a reconfiguration.
        The next encode starts from the same state a freshly created encoder is
        in, which is what makes a reset stream byte-identical to a fresh one.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import ConvEncoder
        >>> e = ConvEncoder([0o171, 0o133], k=7)
        >>> e.reset()

        """

    def encode(
        self,
        x: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """Encode information bits into channel symbols.

        The register carries across calls, so a long record may be fed in
        blocks and the symbol sequence is identical to one call — which is the
        property a standard fixes and a chunked encoder silently breaks.

        Outputs are emitted in polynomial order per input bit: for `[G1, G2]`,
        `out[2i]` is `G1`'s symbol for input bit `i` and `out[2i+1]` is `G2`'s.
        A punctured encoder omits the symbols its pattern deletes, so the
        indexing above holds only for the unpunctured code; the pattern
        position carries across calls like the register does.

        Parameters
        ----------
        x : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            n_in unpacked input bits, one per byte.
        out : npt.NDArray[np.uint8] | None
            Receives `n_in * n` unpacked symbols, one per byte.

        Returns
        -------
        NDArray[np.uint8]
            Symbols written, or 0 if max_out is too small — in which case out
            is untouched.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import ConvEncoder, Viterbi
        >>> bits = np.array([1, 0, 1, 1, 0, 0, 1, 0] * 40, dtype=np.uint8)
        >>> sym = ConvEncoder([0o171, 0o133], k=7).encode(bits)
        >>> llr = np.where(sym, -8.0, 8.0).astype(np.float32)
        >>> out = Viterbi([0o171, 0o133], k=7, depth=35).decode(llr)
        >>> bool(np.array_equal(out, bits[: out.size]))
        True

        """

    def encode_max_out(self, n_in: int, /) -> int:
        """Symbols dp_conv_enc_encode writes for n_in input bits.

        Exactly `n_in * n` unpunctured — a convolutional code has no fill and
        no latency on the encode side, which is the asymmetry with
        dp_viterbi_decode_max_out, where the traceback still owes bits at the
        start of a stream. Punctured, it is dp_conv_coded_len from the
        encoder's current place in the pattern, so it depends on what has been
        encoded already.

        Parameters
        ----------
        n_in : int
            Number of input bits.

        Returns
        -------
        int
            Symbols that call will write.
        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the ConvEncoder has already been destroyed.

        Returns
        -------
        int
            Byte length of one serialized state blob.
        """

    def get_state(self) -> bytes:
        """Serialize this object's mutable state to bytes.

        Captures the state that evolves as the object runs, including any value
        a setter changed after construction, so a blob taken now and restored
        later resumes from this point. Construction parameters are not
        restored: restore into an object built the same way. A core may check
        some of them and refuse a blob built differently.

        The blob is opaque and always `state_bytes()` long. Its layout is an
        implementation detail of the C core and is not a stable format across
        builds.

        Raises ``RuntimeError`` if the ConvEncoder has already been destroyed.

        Returns
        -------
        bytes
            Opaque snapshot, `state_bytes()` bytes long.
        """

    def set_state(self, blob: bytes, /) -> None:
        """Restore mutable state from a `get_state()` blob.

        Overwrites the live state in place, including any value a setter
        changed after construction. Construction parameters are not restored:
        restore into an object built the same way. Length is validated against
        `state_bytes()` before the blob is handed to the C core, which may
        reject it too: a core may check some construction parameters and refuse
        a blob built differently.

        Raises ``TypeError`` if *blob* is not bytes, ``ValueError`` if its
        length differs from `state_bytes()` or the core rejects it, and
        ``RuntimeError`` if the ConvEncoder has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "ConvEncoder":
        """Enter a context manager, returning this object.

        Lets a ConvEncoder be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        ConvEncoder
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the ConvEncoder.

        Equivalent to calling `destroy()`. Returns ``None``, so an exception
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

@final
class Viterbi:
    """Build a decoder for the code the polynomials describe.

    The array IS the code: its length gives the number of outputs per input
    bit, so `[0o171, 0o133]` is a rate-1/2 code and a three-element array is
    rate 1/3. k is the constraint length, which sets the trellis to `2^(k-1)`
    states — the dominant term in what a decode costs.

    depth is the traceback depth in information bits. The conventional rule of
    thumb is `5*(k-1)` or more; a longer depth is safer at low Es/N0 and costs
    only the traceback walk, not the add-compare-selects (measured in
    `native/benchmarks/viterbi/bench_viterbi_core.c`).

    **A punctured code is decoded by putting the deleted symbols back as
    erasures.** Given the puncturing pattern the encoder used, the decoder
    reads only the transmitted symbols from its input and supplies an LLR of
    exactly zero for each deleted one, so the branch metric ignores it. It is
    the same trellis and the same add-compare-selects; what changes is how many
    input values one step consumes, and the decoder's place in the pattern is
    running state that survives between calls.

    Parameters
    ----------
    poly : NDArray[np.uint32]
        Generator polynomials, one per output. The array IS the code;
        `poly_len` gives `n`.
    k : int, default 7
        Constraint length, 2 to `DP_CONV_K_MAX` (default: 7); every polynomial
        must fit in k bits and be non-zero.
    invert : int, default 0
        Bitmask over outputs: bit j set means output j is transmitted inverted
        (default: 0; CCSDS sets bit 1).
    depth : int, default 35
        Traceback depth in information bits, >= 1 (default: 35).
    punct_period : int, default 0
        Input bits per puncturing pattern, 0 for none (default: 0). Must be the
        encoder's.
    punct_mask : int, default 0
        Bit `i * n + j` marks output `j` of input `i` of the period as
        transmitted (default: 0). Must be the encoder's; see dp_conv_code_t.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``Viterbi: not a usable
        code (need 1 to 6 non-zero polynomials, each under 2**k, 2 <= k <= 9,
        depth >= 1, and punct_period and punct_mask either both 0 or a pattern
        that fits)``.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.coding import Viterbi
    >>> v = Viterbi([0o171, 0o133], k=7, depth=35)
    >>> v.decode(np.zeros(8, dtype=np.float32)).dtype
    dtype('uint8')

    """

    def __init__(
        self,
        poly: npt.NDArray[np.uint32],
        k: int = 7,
        invert: int = 0,
        depth: int = 35,
        punct_period: int = 0,
        punct_mask: int = 0,
    ) -> None: ...
    def reset(self) -> None:
        """Return to the all-zero start state, discarding the traceback.

        The code and the depth are unchanged — this is the boundary between two
        independent captures, not a reconfiguration. The next decode refills
        the traceback before it emits, exactly as after create, and the
        all-zero state is given the winning metric, matching an encoder that
        starts from a reset register.

        Examples
        --------
        >>> from doppler.coding import Viterbi
        >>> v = Viterbi([0o171, 0o133], k=7, depth=35)
        >>> v.reset()

        """

    def decode(
        self,
        x: npt.NDArray[np.float32],
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """Decode soft channel symbols into information bits.

        The input carries one value per channel symbol, in the convention
        `mpsk_soft_demap` produces: `L = log(P(0)/P(1))`, so **positive means
        symbol 0**. The branch metric for an expected symbol e is `+L` when `e
        == 0` and `-L` otherwise, and the survivor maximises the sum — which
        makes the decoder agree with `mpsk_demap` on hard decisions by
        construction rather than by a second convention.

        A maximum-likelihood path cannot move when every metric is scaled by a
        positive constant, so **the LLRs need no accurate scaling** — a caller
        with no SNR estimate may pass unscaled values.

        Streaming: state carries across calls, so a long capture may be fed in
        blocks and the bits come out continuously. The first `depth - 1`
        branches of a stream produce no output — the traceback walks `depth -
        1` steps back, so a decision needs that many branches BEHIND it — and
        thereafter one bit is emitted per `n` symbols consumed.
        dp_viterbi_decode_max_out is the same statement as arithmetic, and is
        what a caller should size a buffer with rather than repeating this
        sentence: they disagreed by one until a test asserted the count against
        a literal.

        Parameters
        ----------
        x : npt.NDArray[np.float32]
            Log-likelihood ratios, one per TRANSMITTED channel symbol. n_in
            must end on a whole input bit's symbols: a multiple of `n`
            unpunctured, and for a punctured code exactly what
            dp_conv_steps_for accepts from the decoder's current place in the
            pattern. Any other length is refused.
        out : npt.NDArray[np.uint8] | None
            Receives the decoded information bits, one per byte.

        Returns
        -------
        NDArray[np.uint8]
            Bits written, which may be 0 while the traceback fills.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import Viterbi
        >>> v = Viterbi([0o171, 0o133], k=7, depth=35)
        >>> llr = np.array([2.0, -2.0] * 128, dtype=np.float32)
        >>> bits = v.decode(llr)
        >>> set(np.unique(bits)) <= {0, 1}
        True

        """

    def decode_max_out(self, n_in: int, /) -> int:
        """Bits dp_viterbi_decode will emit for n_in soft symbols.

        Accounts for the fill still owed at the start of a stream, so a caller
        can size a buffer exactly rather than conservatively. For a punctured
        code the step count comes from the pattern, not from `n_in / n`, so it
        depends on where in the pattern the decoder is. A length that ends
        mid-bit gives 0, which is also what decode will return for it.

        Parameters
        ----------
        n_in : int
            Number of soft symbols the next call would be given.

        Returns
        -------
        int
            Bits that call would write.
        """

    def state_bytes(self) -> int:
        """Size in bytes of this object's serialized state.

        The exact length `get_state` returns and `set_state` requires. It
        depends on how the object was constructed (state arrays are sized at
        construction), so read it from the instance rather than assuming a
        constant.

        Raises ``RuntimeError`` if the Viterbi has already been destroyed.

        Returns
        -------
        int
            Byte length of one serialized state blob.
        """

    def get_state(self) -> bytes:
        """Serialize this object's mutable state to bytes.

        Captures the state that evolves as the object runs, including any value
        a setter changed after construction, so a blob taken now and restored
        later resumes from this point. Construction parameters are not
        restored: restore into an object built the same way. A core may check
        some of them and refuse a blob built differently.

        The blob is opaque and always `state_bytes()` long. Its layout is an
        implementation detail of the C core and is not a stable format across
        builds.

        Raises ``RuntimeError`` if the Viterbi has already been destroyed.

        Returns
        -------
        bytes
            Opaque snapshot, `state_bytes()` bytes long.
        """

    def set_state(self, blob: bytes, /) -> None:
        """Restore mutable state from a `get_state()` blob.

        Overwrites the live state in place, including any value a setter
        changed after construction. Construction parameters are not restored:
        restore into an object built the same way. Length is validated against
        `state_bytes()` before the blob is handed to the C core, which may
        reject it too: a core may check some construction parameters and refuse
        a blob built differently.

        Raises ``TypeError`` if *blob* is not bytes, ``ValueError`` if its
        length differs from `state_bytes()` or the core rejects it, and
        ``RuntimeError`` if the Viterbi has already been destroyed.

        Parameters
        ----------
        blob : bytes
            A `get_state()` blob from this type, exactly `state_bytes()` long.
        """

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "Viterbi":
        """Enter a context manager, returning this object.

        Lets a Viterbi be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Viterbi
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Viterbi.

        Equivalent to calling `destroy()`. Returns ``None``, so an exception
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

@final
class ReedSolomon:
    """Create a codec for the code named by the five arguments.

    Two of them are VALIDATED rather than trusted, because both produce
    arithmetic that is entirely self-consistent — a round trip against a
    matching encoder cannot see either: field_poly must be primitive, and
    root_stride must be coprime with `n`, or the `nroots` roots are not
    distinct and the code corrects fewer errors than its parity count claims.

    Parameters
    ----------
    nroots : int
        Parity symbols per codeword, `2E` — even, at least 2, and small enough
        to leave one information symbol. The code corrects `E = nroots / 2`
        symbol errors.
    symbol_bits : int, default 8
        `J`, the symbol width in bits, 2..8. A codeword is `n = 2**J - 1`
        symbols, one per byte, so `J = 8` gives the familiar 255.
    field_poly : int, default 29
        `F(x)`, low `J` bits, with `x**J` implicit. Must be PRIMITIVE — a
        polynomial that generates a subgroup instead of the field produces
        perfectly self-consistent arithmetic that interoperates with nothing,
        so the constructor checks rather than trusts. The default 29 is `x**8 +
        x**4 + x**3 + x**2 + 1`.
    first_root : int, default 1
        `j0`: the generator's first root is `a**(root_stride * j0)`.
    root_stride : int, default 1
        `s`: the roots are powers of `a**s`. Must be coprime with `n`, or the
        `nroots` roots are not distinct and the code corrects fewer errors than
        its parity count claims (CCSDS 4.3.4 states this as a note about
        `a**11`; for a general code it is a condition, and the constructor
        checks it).

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``ReedSolomon: not a
        usable code — need an even nroots in 2..64 leaving at least one
        information symbol, 2 <= symbol_bits <= 8, a PRIMITIVE field_poly, and
        a root_stride coprime with 2**symbol_bits - 1``.

    Examples
    --------
    >>> from doppler.coding import ReedSolomon
    >>> rs = ReedSolomon(nroots=32)      # RS(255,223) over the usual GF(256)
    >>> rs.n, rs.k, rs.e
    (255, 223, 16)
    >>> ReedSolomon(nroots=4, symbol_bits=4, field_poly=0b0011).n
    15

    """

    def __init__(
        self,
        nroots: int,
        symbol_bits: int = 8,
        field_poly: int = 29,
        first_root: int = 1,
        root_stride: int = 1,
    ) -> None: ...
    def encode(
        self,
        x: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """Encode `k` information symbols into a whole `n`-symbol codeword.

        Systematic: the information symbols are copied through untouched and
        the `nroots` parity symbols follow them, which is the order they are
        transmitted in. `dp_rs_encode` computes the parity; this places it.

        The WHOLE codeword rather than the parity alone, because that is the
        unit every other method here takes — dp_rs_codec_decode,
        dp_rs_codec_syndromes and dp_rs_codec_codeword_ok all read `n` symbols,
        and a caller who wants the parity by itself can take the last `nroots`
        of the answer. (`dp_rs_encode` is the other split, and is still there
        for a frame assembler that has already placed the information.)

        out may alias in — `dp_rs_codec_encode (rs, buf, k, buf, n)` appends
        the parity to a buffer that already holds the information, which is the
        call a frame assembler makes and the one `dp_rs_encode` exists for.

        Parameters
        ----------
        x : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            Exactly `k` information symbols.
        out : npt.NDArray[np.uint8] | None
            Receives `n` symbols; may be in.

        Returns
        -------
        NDArray[np.uint8]
            `n` on success, or 0 if n_in is not exactly `k` or out is too small
            — refusing rather than truncating, since a short codeword is not a
            codeword.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import ReedSolomon
        >>> rs = ReedSolomon(nroots=32)
        >>> info = np.arange(rs.k, dtype=np.uint8)
        >>> word = rs.encode(info)
        >>> word.size, bool(np.array_equal(word[: rs.k], info))
        (255, True)
        >>> rs.codeword_ok(word)
        1

        """

    def encode_max_out(self, n_in: int, /) -> int:
        """Symbols dp_rs_codec_encode writes for n_in information symbols: a
        whole codeword, `n`.

        Parameters
        ----------
        n_in : int
            Ignored: a codeword is `n` symbols whatever it encodes.

        Returns
        -------
        int
            `n` symbols.
        """

    def decode(self, codeword: npt.NDArray[np.uint8]) -> int:
        """Correct up to `E` symbol errors, IN PLACE.

        `dp_rs_decode`, over the caller's own buffer: the corrected symbols
        land in codeword itself, which is why the binding demands a writable
        array rather than quietly working on a copy the caller would then
        discard.

        **It either refuses or leaves a codeword.** On success the key equation
        has zeroed every syndrome by construction, so the result passes
        dp_rs_codec_codeword_ok. On refusal codeword is untouched.

        A refusal is not the same claim as "more than `E` errors". Beyond `E` a
        bounded-distance decoder can land inside another codeword's sphere and
        miscorrect — a property of the code, not of this implementation — which
        is why this reports a COUNT rather than a verdict, and why frame-level
        accounting is the protection.

        Parameters
        ----------
        codeword : npt.NDArray[np.uint8]
            `n` symbols, corrected in place.

        Returns
        -------
        int
            Symbols corrected, 0 for an already-valid codeword, **-1** when the
            word is too far from every codeword to name one, or **-2** when
            codeword_len is not `n`. Two negative codes rather than one because
            they are different kinds of fact: -1 is the channel's answer and -2
            is the caller's mistake.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import ReedSolomon
        >>> rs = ReedSolomon(nroots=32)
        >>> word = rs.encode(np.arange(rs.k, dtype=np.uint8))
        >>> word[3] ^= 0xFF          # one symbol, however many bits it moved
        >>> word[40] ^= 0x01
        >>> rs.decode(word)          # corrected in place
        2
        >>> bool(np.array_equal(word[: rs.k], np.arange(rs.k, dtype=np.uint8)))
        True

        """

    def syndromes(
        self,
        x: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """The `nroots` syndromes of an `n`-symbol word.

        All zero is the DEFINING property of the code: it needs no encoder and
        no decoder to check, which is what makes it usable both as a test
        oracle and as a receiver's error detector. dp_rs_codec_codeword_ok is
        this reduced to the one bit most callers want.

        Parameters
        ----------
        x : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            `n` symbols.
        out : npt.NDArray[np.uint8] | None
            Receives `nroots` syndromes.

        Returns
        -------
        NDArray[np.uint8]
            `nroots`, or 0 if n_in is not `n` or out is too small.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import ReedSolomon
        >>> rs = ReedSolomon(nroots=32)
        >>> word = rs.encode(np.zeros(rs.k, dtype=np.uint8))
        >>> bool(rs.syndromes(word).any())      # a codeword has none
        False
        >>> word[7] ^= 0x20
        >>> bool(rs.syndromes(word).any())
        True

        """

    def syndromes_max_out(self, n_in: int, /) -> int:
        """Syndromes dp_rs_codec_syndromes writes: `nroots`.

        Parameters
        ----------
        n_in : int
            Ignored: the syndrome count does not depend on it.

        Returns
        -------
        int
            `nroots` symbols.
        """

    def codeword_ok(
        self,
        codeword: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
    ) -> int:
        """Is this a valid codeword? — every syndrome zero.

        Parameters
        ----------
        codeword : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            `n` symbols.

        Returns
        -------
        int
            1 when every syndrome is zero, 0 otherwise — including when
            codeword_len is not `n`, since a word of the wrong length is not a
            codeword of this code.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import ReedSolomon
        >>> rs = ReedSolomon(nroots=32)
        >>> rs.codeword_ok(np.zeros(rs.n, np.uint8))   # all-zero IS a codeword
        1
        >>> rs.codeword_ok(np.zeros(rs.n - 1, np.uint8))   # at the right size
        0

        """

    def generator(self, out: npt.NDArray[np.uint8]) -> int:
        """The `nroots + 1` coefficients of `g(x)`, `out[i]` for `x^i`.

        Exposed because standards PUBLISH them — CCSDS 131.0-B Annex G prints
        all 33 for `E = 16` — so a caller who has just configured a code from a
        document can check that they read the five numbers correctly, against
        the document rather than against this implementation.

        The caller supplies the buffer rather than being handed one, because
        the length is a property of the CODE and not of the call: `g(x)` has
        exactly `nroots + 1` coefficients and there is no other number a caller
        could ask for. A self-sizing method would carry a `count` parameter
        that means nothing, which is a worse trade than one line of allocation.

        Parameters
        ----------
        out : npt.NDArray[np.uint8]
            Receives `nroots + 1` coefficients; `out[i]` is the coefficient of
            `x^i`, so `out[nroots]` is 1.

        Returns
        -------
        int
            `nroots + 1`, or 0 if out is too small.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import ReedSolomon
        >>> rs = ReedSolomon(nroots=32, field_poly=0x87, first_root=112,
        ...                  root_stride=11)          # CCSDS 131.0-B 4.3
        >>> g = np.empty(rs.nroots + 1, np.uint8)
        >>> rs.generator(g)                  # Annex G prints all 33
        33
        >>> int(g[0]), int(g[-1])
        (1, 1)

        """

    @property
    def n(self) -> int:
        """Symbols per codeword, `2^J - 1`."""

    @property
    def k(self) -> int:
        """Information symbols per codeword, `n - nroots`."""

    @property
    def e(self) -> int:
        """Correctable symbols per codeword, `nroots / 2`."""

    @property
    def nroots(self) -> int:
        """Parity symbols per codeword, `2E`."""

    @property
    def symbol_bits(self) -> int:
        """Symbol width `J`, in bits."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "ReedSolomon":
        """Enter a context manager, returning this object.

        Lets a ReedSolomon be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        ReedSolomon
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the ReedSolomon.

        Equivalent to calling `destroy()`. Returns ``None``, so an exception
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

@final
class Bch:
    """A BCH code that corrects a single bit error, or only detects errors.

    Other BCH codes correct two errors or more. This is not a decoder for
    those.

    With no arguments it is the (63,56) code of CCSDS 231.0-B-4, sent as 64
    bits, and it corrects. The four numbers describe one code together: for
    another code, give all four.

    Parameters
    ----------
    n : int, default 63
        Bits in a codeword, without the filler. Fewer than the polynomial
        allows is a shortened code.
    poly : int, default 197
        The generator polynomial: bit `i` is `x**i`, with the top bit included.
        Its degree is the number of parity bits. The default 197 is `x**7 +
        x**6 + x**2 + 1`.
    invert : int, default 127
        Which parity bits are sent inverted: bit `i` is the parity bit of
        `x**i`. The default inverts all seven of the default code's.
    filler : int, default 1
        Zeros sent after the parity. The decoder does not read them.
    correct : bool, default True
        True corrects one error in a codeword. False refuses every word that is
        not a codeword.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``Bch: not a usable
        code — poly needs its x**0 term, n must be more than the degree of poly
        and at most the order of x modulo poly, and invert must fit in the
        parity bits. The defaults describe one code together: for another one
        give n, poly, invert and filler``.

    Examples
    --------
    >>> from doppler.coding import Bch
    >>> code = Bch()                       # CCSDS 231.0-B-4
    >>> code.n, code.k, code.length
    (63, 56, 64)
    >>> even = Bch(n=15, poly=0x35, invert=0, filler=0)    # Hamming is simpler
    >>> even.n, even.k, even.length
    (15, 10, 15)

    """

    def __init__(
        self,
        n: int = 63,
        poly: int = 197,
        invert: int = 127,
        filler: int = 1,
        correct: bool = True,
    ) -> None: ...
    def encode(
        self,
        x: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """Encode `k` information bits into the `length` bits that are sent.

        The information bits come first and unchanged, then the parity, then
        the filler.

        Parameters
        ----------
        x : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            Exactly `k` bits, one per element, first sent first.
        out : npt.NDArray[np.uint8] | None
            Receives `length` bits; may be in.

        Returns
        -------
        NDArray[np.uint8]
            `length`, or 0 if n_in is not `k` or out is too small.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import Bch
        >>> code = Bch()
        >>> bits = np.ones(code.k, np.uint8)
        >>> word = code.encode(bits)
        >>> word.size, code.decode(word)
        (64, 0)

        """

    def encode_max_out(self, n_in: int, /) -> int:
        """Bits dp_bch_codec_encode() writes: a whole codeword, `length`.

        Parameters
        ----------
        n_in : int
            Ignored: a codeword has one length.

        Returns
        -------
        int
            `length`, in bits.
        """

    def decode(self, codeword: npt.NDArray[np.uint8]) -> int:
        """Decode one received codeword, IN PLACE.

        The information is the first `k` bits of the word afterwards. A word
        with three or more errors can be corrected to a wrong codeword, so
        check a CRC over the whole message as well.

        Parameters
        ----------
        codeword : npt.NDArray[np.uint8]
            `length` bits, as received. Changed only when a bit is corrected.

        Returns
        -------
        int
            0 for a codeword, 1 when one bit was corrected, -1 when the word is
            refused, -2 when codeword_len is not `length`.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import Bch
        >>> code = Bch()
        >>> sent = code.encode(np.ones(code.k, np.uint8))
        >>> word = sent.copy()
        >>> word[7] ^= 1                       # one error: corrected
        >>> code.decode(word), bool((word == sent).all())
        (1, True)
        >>> word[[7, 30]] ^= 1                 # two: refused, bits left alone
        >>> code.decode(word)
        -1
        >>> word[30] ^= 1
        >>> Bch(correct=False).decode(word)    # detecting only, one is refused
        -1

        """

    def syndrome(
        self,
        codeword: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
    ) -> int:
        """The syndrome of one received codeword: zero for a codeword.

        Parameters
        ----------
        codeword : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            `length` bits, as received.

        Returns
        -------
        int
            The remainder by `g(x)`, bit `i` for `x**i`, or -2 when
            codeword_len is not `length`.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import Bch
        >>> code = Bch()
        >>> word = code.encode(np.zeros(code.k, np.uint8))
        >>> code.syndrome(word)
        0
        >>> word[code.n - 1] ^= 1              # the parity bit of x**0
        >>> code.syndrome(word)
        1

        """

    @property
    def n(self) -> int:
        """Bits in a codeword, without the filler."""

    @property
    def k(self) -> int:
        """Information bits in a codeword."""

    @property
    def length(self) -> int:
        """Bits sent for one codeword, the filler included."""

    @property
    def correct(self) -> bool:
        """Whether the decoder corrects one error or only detects."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "Bch":
        """Enter a context manager, returning this object.

        Lets a Bch be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Bch
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Bch.

        Equivalent to calling `destroy()`. Returns ``None``, so an exception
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

@final
class Hamming:
    """A Hamming code, from its number of parity bits.

    With no arguments it is the (7,4) code; 4 parity bits make (15,11). It is
    dp_bch_codec_create() with a primitive polynomial of degree parity
    (`dp_pn_mls_poly (parity) << 1 | 1`), no inverted bits and no filler.

    The information bits come first and unchanged, then the parity.

    It corrects one error. It cannot tell two errors from one: at the full
    length, two are always corrected to a wrong codeword, and no word is ever
    refused. With correct false it detects both one and two. The default code
    of dp_bch_codec_create() corrects one and still refuses two.

    Parameters
    ----------
    parity : int, default 3
        Parity bits in a codeword, 3 to 31.
    n : int, default 0
        Bits in a codeword. 0 is the full length, `2**parity - 1`. Fewer is a
        shortened code.
    correct : bool, default True
        True corrects one error in a codeword, and takes two for one. False
        refuses every word that is not a codeword, so it detects one and two.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``Hamming: parity must
        be 3 to 31, and n must be 0 for the full length or from parity + 1 to
        2**parity - 1``.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.coding import Hamming
    >>> code = Hamming()
    >>> code.n, code.k
    (7, 4)
    >>> word = code.encode(np.array([1, 0, 1, 1], np.uint8))
    >>> word[2] ^= 1
    >>> code.decode(word), word[:4].tolist()
    (1, [1, 0, 1, 1])
    >>> Hamming(parity=4).k, Hamming(parity=5, n=21).k      # 21: shortened
    (11, 16)

    """

    def __init__(
        self,
        parity: int = 3,
        n: int = 0,
        correct: bool = True,
    ) -> None: ...
    def encode(
        self,
        x: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """Encode `k` information bits into the `length` bits that are sent.

        The information bits come first and unchanged, then the parity, then
        the filler.

        Parameters
        ----------
        x : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            Exactly `k` bits, one per element, first sent first.
        out : npt.NDArray[np.uint8] | None
            Receives `length` bits; may be in.

        Returns
        -------
        NDArray[np.uint8]
            `length`, or 0 if n_in is not `k` or out is too small.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import Bch
        >>> code = Bch()
        >>> bits = np.ones(code.k, np.uint8)
        >>> word = code.encode(bits)
        >>> word.size, code.decode(word)
        (64, 0)

        """

    def encode_max_out(self, n_in: int, /) -> int:
        """Bits dp_bch_codec_encode() writes: a whole codeword, `length`.

        Parameters
        ----------
        n_in : int
            Ignored: a codeword has one length.

        Returns
        -------
        int
            `length`, in bits.
        """

    def decode(self, codeword: npt.NDArray[np.uint8]) -> int:
        """Decode one received codeword, IN PLACE.

        The information is the first `k` bits of the word afterwards. A word
        with three or more errors can be corrected to a wrong codeword, so
        check a CRC over the whole message as well.

        Parameters
        ----------
        codeword : npt.NDArray[np.uint8]
            `length` bits, as received. Changed only when a bit is corrected.

        Returns
        -------
        int
            0 for a codeword, 1 when one bit was corrected, -1 when the word is
            refused, -2 when codeword_len is not `length`.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import Bch
        >>> code = Bch()
        >>> sent = code.encode(np.ones(code.k, np.uint8))
        >>> word = sent.copy()
        >>> word[7] ^= 1                       # one error: corrected
        >>> code.decode(word), bool((word == sent).all())
        (1, True)
        >>> word[[7, 30]] ^= 1                 # two: refused, bits left alone
        >>> code.decode(word)
        -1
        >>> word[30] ^= 1
        >>> Bch(correct=False).decode(word)    # detecting only, one is refused
        -1

        """

    def syndrome(
        self,
        codeword: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
    ) -> int:
        """The syndrome of one received codeword: zero for a codeword.

        Parameters
        ----------
        codeword : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            `length` bits, as received.

        Returns
        -------
        int
            The remainder by `g(x)`, bit `i` for `x**i`, or -2 when
            codeword_len is not `length`.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import Bch
        >>> code = Bch()
        >>> word = code.encode(np.zeros(code.k, np.uint8))
        >>> code.syndrome(word)
        0
        >>> word[code.n - 1] ^= 1              # the parity bit of x**0
        >>> code.syndrome(word)
        1

        """

    @property
    def n(self) -> int:
        """Bits in a codeword, without the filler."""

    @property
    def k(self) -> int:
        """Information bits in a codeword."""

    @property
    def length(self) -> int:
        """Bits sent for one codeword, the filler included."""

    @property
    def correct(self) -> bool:
        """Whether the decoder corrects one error or only detects."""

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "Hamming":
        """Enter a context manager, returning this object.

        Lets a Hamming be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Hamming
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Hamming.

        Equivalent to calling `destroy()`. Returns ``None``, so an exception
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

@final
class Interleaver:
    """Build an interleaver over a rows x cols block of unit_bits units.

    Parameters
    ----------
    rows : int
        Interleaving depth; the longest burst fully spread. Must be non-zero.
    cols : int
        Units per codeword. Must be non-zero.
    unit_bits : int, default 1
        Bits per interleaved unit. 1 interleaves bits; 8 interleaves octets,
        which is what spreads a burst across the codewords of a symbol-oriented
        code such as Reed-Solomon over GF(256). Must be non-zero.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``Interleaver: rows,
        cols and unit_bits must all be non-zero, and their product must fit a
        size_t``.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.coding import Interleaver
    >>> il = Interleaver(rows=3, cols=4)
    >>> il.block_bits, il.burst_len, il.separation
    (12, 3, 4)

    """

    def __init__(
        self,
        rows: int = ...,
        cols: int = ...,
        unit_bits: int = 1,
    ) -> None: ...
    def reset(self) -> None:
        """No-op; an interleaver carries nothing between calls.

        Present because the object surface has it, and honest about why it does
        nothing: a reset that pretended to clear something would suggest there
        was something to clear. The geometry is configuration, not state, so it
        survives — a reset that cleared THAT would leave every later call
        refusing.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import Interleaver
        >>> il = Interleaver(rows=2, cols=3)
        >>> il.reset()
        >>> il.block_bits
        6

        """

    def interleave(
        self,
        x: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """Interleave a whole number of blocks: write the input by rows into a
        `rows` x `cols` matrix and read it back by columns. Length-preserving.
        A length that is not a whole multiple of `block_bits` is REFUSED rather
        than padded -- padding changes the length, and a receiver
        de-interleaving the padded block recovers different bits.

        Parameters
        ----------
        x : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            n_in bits, one bit per byte.
        out : npt.NDArray[np.uint8] | None
            Where to write n_in bits; must not overlap in.

        Returns
        -------
        NDArray[np.uint8]
            n_in on success, 0 if the length is not a whole number of blocks or
            out is too small. A partial block is REFUSED rather than padded:
            padding changes the length, and a receiver that de-interleaved the
            padded block would recover different bits.

        Raises
        ------
        ValueError
            If the C call writes no output. Its return value is a count, so a
            zero-length result is a REFUSAL rather than an empty answer. The
            exception message is ``interleave: the length is not a whole number
            of blocks. A partial block is refused, not padded; one block is
            this object's block_bits``.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import Interleaver
        >>> il = Interleaver(rows=3, cols=4)
        >>> x = np.arange(12, dtype=np.uint8)
        >>> np.asarray(il.interleave(x)).tolist()
        [0, 4, 8, 1, 5, 9, 2, 6, 10, 3, 7, 11]

        """

    def interleave_max_out(self, n_in: int, /) -> int:
        """Output bits for n_in input bits — the same number.

        A permutation moves bits and does not add or remove any, so this is the
        identity. It exists because the binding asks a method how much room its
        output needs, and answering "the same" is not something a caller should
        have to know.

        Parameters
        ----------
        n_in : int
            Input length in bits.

        Returns
        -------
        int
            n_in.

        Examples
        --------
        >>> from doppler.coding import Interleaver
        >>> Interleaver(rows=4, cols=8).interleave_max_out(32)
        32

        """

    def deinterleave(
        self,
        x: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """Undo `interleave()` over the same geometry. De-interleaving a `rows`
        x `cols` block is interleaving a `cols` x `rows` one, so this is the
        same kernel with two arguments exchanged -- which is also why a SQUARE
        block is its own inverse.

        Parameters
        ----------
        x : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            n_in interleaved bits, one bit per byte.
        out : npt.NDArray[np.uint8] | None
            Where to write n_in bits; must not overlap in.

        Returns
        -------
        NDArray[np.uint8]
            n_in, or 0 on a refusal.

        Raises
        ------
        ValueError
            If the C call writes no output. Its return value is a count, so a
            zero-length result is a REFUSAL rather than an empty answer. The
            exception message is ``deinterleave: the length is not a whole
            number of blocks. A partial block is refused, not padded; one block
            is this object's block_bits``.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import Interleaver
        >>> il = Interleaver(rows=3, cols=4)
        >>> x = np.arange(12, dtype=np.uint8)
        >>> y = np.asarray(il.interleave(x))
        >>> np.array_equal(np.asarray(il.deinterleave(y)), x)
        True

        """

    def deinterleave_max_out(self, n_in: int, /) -> int:
        """Output bits for n_in input bits — the same number.

        Identical to dp_interleaver_interleave_max_out, and for the same
        reason: the inverse of a permutation is a permutation.

        Parameters
        ----------
        n_in : int
            Input length in bits.

        Returns
        -------
        int
            n_in.

        Examples
        --------
        >>> from doppler.coding import Interleaver
        >>> Interleaver(rows=4, cols=8).deinterleave_max_out(32)
        32

        """

    def deinterleave_soft(
        self,
        x: npt.NDArray[np.float32],
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32]:
        """Undo an interleave over SOFT values -- the receive path that
        matters. `DsssBurstReceiver.llrs` span the whole frame, and an outer
        decoder wants them de-interleaved BEFORE it runs; slicing to hard bits
        first throws away the confidence the soft output exists to carry. There
        is no `interleave_soft`, because a transmitter has bits, not LLRs.

        `dsss_burst_receiver`'s `llrs` span the whole frame, and an outer
        decoder wants them de-interleaved BEFORE it runs. Slicing to hard bits
        first and de-interleaving those throws away the confidence the soft
        output exists to carry, which is most of what an outer code is for.

        There is no `interleave_soft`: a transmitter has bits, not LLRs.

        Parameters
        ----------
        x : npt.NDArray[np.float32]
            n_in soft values, one per interleaved unit-bit.
        out : npt.NDArray[np.float32] | None
            Where to write n_in values; must not overlap in.

        Returns
        -------
        NDArray[np.float32]
            n_in, or 0 on a refusal.

        Raises
        ------
        ValueError
            If the C call writes no output. Its return value is a count, so a
            zero-length result is a REFUSAL rather than an empty answer. The
            exception message is ``deinterleave_soft: the length is not a whole
            number of blocks. A partial block is refused, not padded; one block
            is this object's block_bits``.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import Interleaver
        >>> il = Interleaver(rows=2, cols=3)
        >>> llr = np.array([1., 2., 3., 4., 5., 6.], dtype=np.float32)
        >>> np.asarray(il.deinterleave_soft(llr)).tolist()
        [1.0, 3.0, 5.0, 2.0, 4.0, 6.0]

        """

    def deinterleave_soft_max_out(self, n_in: int, /) -> int:
        """Output values for n_in soft input values — the same number.

        Parameters
        ----------
        n_in : int
            Input length in values.

        Returns
        -------
        int
            n_in.

        Examples
        --------
        >>> from doppler.coding import Interleaver
        >>> Interleaver(rows=4, cols=8).deinterleave_soft_max_out(32)
        32

        """

    @property
    def rows(self) -> int:
        """Interleaving depth -- codewords interleaved."""

    @property
    def cols(self) -> int:
        """Units per codeword."""

    @property
    def unit_bits(self) -> int:
        """Bits per interleaved unit; 1 interleaves bits, 8 octets."""

    @property
    def block_bits(self) -> int:
        """Bits in one block -- `rows * cols * unit_bits`. Every call takes a
        whole multiple of this.
        """

    @property
    def burst_len(self) -> int:
        """The longest burst this geometry fully spreads: a burst of up to this
        many consecutive units on the wire touches each codeword at most once.
        An outer code correcting `t` units per codeword survives a burst of `t
        * burst_len`.
        """

    @property
    def separation(self) -> int:
        """The other half of the link budget -- what `burst_len` spreads a
        burst ACROSS. Equal to `cols`, and named for what it buys rather than
        for the matrix it comes from.
        """

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "Interleaver":
        """Enter a context manager, returning this object.

        Lets a Interleaver be used in a `with` statement so its C resources are
        released deterministically on exit rather than at collection time.

        Returns
        -------
        Interleaver
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Interleaver.

        Equivalent to calling `destroy()`. Returns ``None``, so an exception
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

@final
class Deinterleaver:
    """The RECEIVE face of the same interleaver.

    Identical construction — it delegates to dp_interleaver_create — and it
    exists because the two ends of a link are written by different people.
    Someone working the receive side reaches for a `Deinterleaver`, and a class
    that is only findable under the transmit name is a class they do not find.

    The GEOMETRY is why this is a view over one core rather than a second
    object: `rows`, `cols` and `unit_bits` are exactly what the two ends must
    agree on, and a mismatch is not an error but a receiver de-interleaving
    into a different permutation and handing the decoder plausible garbage. One
    core means one definition of the geometry to get right.

    Parameters
    ----------
    rows : int
        Interleaving depth, as the transmitter used.
    cols : int
        Units per codeword, as the transmitter used.
    unit_bits : int, default 1
        Bits per interleaved unit, as the transmitter used.

    Raises
    ------
    ValueError
        If construction fails. The exception message is ``Interleaver: rows,
        cols and unit_bits must all be non-zero, and their product must fit a
        size_t``.

    Examples
    --------
    >>> import numpy as np
    >>> from doppler.coding import Interleaver, Deinterleaver
    >>> tx = Interleaver(rows=3, cols=4)
    >>> rx = Deinterleaver(rows=3, cols=4)
    >>> bits = np.arange(12, dtype=np.uint8)
    >>> wire = np.asarray(tx.interleave(bits))
    >>> np.array_equal(np.asarray(rx.deinterleave(wire)), bits)
    True

    """

    def __init__(
        self,
        rows: int = ...,
        cols: int = ...,
        unit_bits: int = 1,
    ) -> None: ...
    def reset(self) -> None:
        """No-op; an interleaver carries nothing between calls.

        Present because the object surface has it, and honest about why it does
        nothing: a reset that pretended to clear something would suggest there
        was something to clear. The geometry is configuration, not state, so it
        survives — a reset that cleared THAT would leave every later call
        refusing.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import Interleaver
        >>> il = Interleaver(rows=2, cols=3)
        >>> il.reset()
        >>> il.block_bits
        6

        """

    def deinterleave(
        self,
        x: npt.NDArray[np.uint8] | bytes | bytearray | memoryview,
        out: npt.NDArray[np.uint8] | None = None,
    ) -> NDArray[np.uint8]:
        """Undo `interleave()` over the same geometry. De-interleaving a `rows`
        x `cols` block is interleaving a `cols` x `rows` one, so this is the
        same kernel with two arguments exchanged -- which is also why a SQUARE
        block is its own inverse.

        Parameters
        ----------
        x : npt.NDArray[np.uint8] | bytes | bytearray | memoryview
            n_in interleaved bits, one bit per byte.
        out : npt.NDArray[np.uint8] | None
            Where to write n_in bits; must not overlap in.

        Returns
        -------
        NDArray[np.uint8]
            n_in, or 0 on a refusal.

        Raises
        ------
        ValueError
            If the C call writes no output. Its return value is a count, so a
            zero-length result is a REFUSAL rather than an empty answer. The
            exception message is ``deinterleave: the length is not a whole
            number of blocks. A partial block is refused, not padded; one block
            is this object's block_bits``.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import Interleaver
        >>> il = Interleaver(rows=3, cols=4)
        >>> x = np.arange(12, dtype=np.uint8)
        >>> y = np.asarray(il.interleave(x))
        >>> np.array_equal(np.asarray(il.deinterleave(y)), x)
        True

        """

    def deinterleave_max_out(self, n_in: int, /) -> int:
        """Output bits for n_in input bits — the same number.

        Identical to dp_interleaver_interleave_max_out, and for the same
        reason: the inverse of a permutation is a permutation.

        Parameters
        ----------
        n_in : int
            Input length in bits.

        Returns
        -------
        int
            n_in.

        Examples
        --------
        >>> from doppler.coding import Interleaver
        >>> Interleaver(rows=4, cols=8).deinterleave_max_out(32)
        32

        """

    def deinterleave_soft(
        self,
        x: npt.NDArray[np.float32],
        out: npt.NDArray[np.float32] | None = None,
    ) -> NDArray[np.float32]:
        """Undo an interleave over SOFT values -- the receive path that
        matters. `DsssBurstReceiver.llrs` span the whole frame, and an outer
        decoder wants them de-interleaved BEFORE it runs; slicing to hard bits
        first throws away the confidence the soft output exists to carry. There
        is no `interleave_soft`, because a transmitter has bits, not LLRs.

        `dsss_burst_receiver`'s `llrs` span the whole frame, and an outer
        decoder wants them de-interleaved BEFORE it runs. Slicing to hard bits
        first and de-interleaving those throws away the confidence the soft
        output exists to carry, which is most of what an outer code is for.

        There is no `interleave_soft`: a transmitter has bits, not LLRs.

        Parameters
        ----------
        x : npt.NDArray[np.float32]
            n_in soft values, one per interleaved unit-bit.
        out : npt.NDArray[np.float32] | None
            Where to write n_in values; must not overlap in.

        Returns
        -------
        NDArray[np.float32]
            n_in, or 0 on a refusal.

        Raises
        ------
        ValueError
            If the C call writes no output. Its return value is a count, so a
            zero-length result is a REFUSAL rather than an empty answer. The
            exception message is ``deinterleave_soft: the length is not a whole
            number of blocks. A partial block is refused, not padded; one block
            is this object's block_bits``.

        Examples
        --------
        >>> import numpy as np
        >>> from doppler.coding import Interleaver
        >>> il = Interleaver(rows=2, cols=3)
        >>> llr = np.array([1., 2., 3., 4., 5., 6.], dtype=np.float32)
        >>> np.asarray(il.deinterleave_soft(llr)).tolist()
        [1.0, 3.0, 5.0, 2.0, 4.0, 6.0]

        """

    def deinterleave_soft_max_out(self, n_in: int, /) -> int:
        """Output values for n_in soft input values — the same number.

        Parameters
        ----------
        n_in : int
            Input length in values.

        Returns
        -------
        int
            n_in.

        Examples
        --------
        >>> from doppler.coding import Interleaver
        >>> Interleaver(rows=4, cols=8).deinterleave_soft_max_out(32)
        32

        """

    @property
    def rows(self) -> int:
        """Interleaving depth -- codewords interleaved."""

    @property
    def cols(self) -> int:
        """Units per codeword."""

    @property
    def unit_bits(self) -> int:
        """Bits per interleaved unit; 1 interleaves bits, 8 octets."""

    @property
    def block_bits(self) -> int:
        """Bits in one block -- `rows * cols * unit_bits`. Every call takes a
        whole multiple of this.
        """

    @property
    def burst_len(self) -> int:
        """The longest burst this geometry fully spreads: a burst of up to this
        many consecutive units on the wire touches each codeword at most once.
        An outer code correcting `t` units per codeword survives a burst of `t
        * burst_len`.
        """

    @property
    def separation(self) -> int:
        """The other half of the link budget -- what `burst_len` spreads a
        burst ACROSS. Equal to `cols`, and named for what it buys rather than
        for the matrix it comes from.
        """

    def destroy(self) -> None:
        """Release the underlying C resources immediately.

        Ordinarily unnecessary: the resources are freed when the object is
        garbage-collected. Call this to release them at a definite point
        instead, or use the object as a context manager, which calls it on
        exit.

        Idempotent: calling it again on an already-released object does
        nothing. Every other method raises ``RuntimeError`` once it has run.
        """

    def __enter__(self) -> "Deinterleaver":
        """Enter a context manager, returning this object.

        Lets a Deinterleaver be used in a `with` statement so its C resources
        are released deterministically on exit rather than at collection time.

        Returns
        -------
        Deinterleaver
            This same object, not a copy.
        """

    def __exit__(
        self,
        exc_type: object | None = ...,
        exc: object | None = ...,
        tb: object | None = ...,
        /,
    ) -> None:
        """Exit a context manager, releasing the Deinterleaver.

        Equivalent to calling `destroy()`. Returns ``None``, so an exception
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
