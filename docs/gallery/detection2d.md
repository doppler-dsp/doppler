---
description: "GPS/CDMA Doppler × code-phase search with Šidák-corrected CFAR."
---

# 2-D Acquisition Grid

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/detection2d/">Read it on the documentation site</a>.
</p>

![2-D acquisition demo](../assets/detection2d_demo.png)

## What you're seeing

GPS/CDMA-style acquisition over a 16×16 Doppler × code-phase grid.
The 2-D map flavor of `Correlator` evaluates all 256 cells in a single
FFT2 call.

**Left — `|R[i,j]|` acquisition surface.** The white cross marks the
injected (Doppler bin, code-phase) offset; the red circle marks the
detected peak. Off-peak cells are suppressed by the CAZAC reference
whose circular autocorrelation is exactly zero at all non-zero lags.

**Centre — Pd vs dwell M.** Marcum Q theory curve with the Monte
Carlo operating point overlaid. The per-cell Pfa is tighter than the
system Pfa by the Šidák correction (see below).

**Right — ROC at operating SNR and dwell.** Three traces: Marcum Q
theory, empirical swept-threshold curve, and the MC operating point.
Theory and simulation agree throughout.

## How it works

With N=256 cells, the system Pfa budget must be divided across all
cells. The Šidák correction (`det_pfa_cell`) gives the per-cell gate that
makes N independent cells together meet the system Pfa exactly:

```
pfa_cell = 1 − (1 − Pfa_sys)^(1/N)
theta    = det_threshold(pfa_cell) · sqrt(2/π)
```

The reference is a CAZAC signal (IFFT of a unit-amplitude
random-phase spectrum) — its circular autocorrelation is exactly
zero off-peak, so there is no coherent sidelobe contamination of the
CFAR noise estimate:

```python
--8<-- "src/doppler/examples/detection2d_demo.py:theory"

--8<-- "src/doppler/examples/detection2d_demo.py:reference"
```

One dwell of frames through the streaming detector, gated against
`theta`:

```python
signal_block = np.concatenate([signal_frame().ravel() for _ in range(M)])

det = Correlator(
    ref2d, detect=1, dwell=M, noise_lo=1, noise_hi=N - 1, threshold=0.0
)
for stat in det.push(signal_block)["test_stat"]:
    detected = stat > theta
```

The 2-D detector's `push()` returns a structured array, one record per
dwell, with the fields `row`, `col`, `peak_mag`, `noise_est` and
`test_stat`; compare `test_stat` against `theta` to declare acquisition. A
block may be any length, since a partial frame waits for the next push, and
the record array is sized for the whole block, so a push never drops a
detection.

## Coherent integration is accumulated in the frequency domain

The `dwell=M` coherent integration is the engine room of this demo, and the
2-D map computes it cheaply: it sums the per-frame cross-spectra
`P_k = FFT2(x_k)·conj(FFT2(ref))` and inverts **once** on the dump, instead of
inverting every frame and summing the surfaces. By linearity of the inverse FFT,

```
Σ_k IFFT2(P_k)  =  IFFT2( Σ_k P_k )      (1/N applied once either way)
```

the result is identical — but it runs **one** FFT2 inverse per dump instead of
`M`, so the per-frame cost falls toward forward-only as `M` grows: ~1.7× faster
per frame at `M=8` on a pffft-friendly grid (see `bench_correlator.py`).

This deferral is valid **only for coherent integration** — a complex (linear)
sum. A *non-coherent* combination (`Σ_k |IFFT2(P_k)|²`, accumulating magnitudes)
is nonlinear and must transform each frame; it cannot defer the inverse.

```bash
pip install "doppler-dsp[examples]"   # matplotlib + scipy, once
python -m doppler.examples.detection2d_demo  # → detection2d_demo.png  (~10 s)
```

See [Correlation and Detection](corr.md) for the 2-D map and detector
flavors of `Correlator`, and the full script
[`src/doppler/examples/detection2d_demo.py`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/src/doppler/examples/detection2d_demo.py) for the ROC construction and
Monte Carlo validation behind the right-hand panels.
