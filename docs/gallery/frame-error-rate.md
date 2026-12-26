---
description: "FrameMeter on short frames in noise: frames never found and frames that failed their check, counted apart, on the predicted curves."
---

# A Frame Error Rate You Can Quote

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/frame-error-rate/">Read it on the documentation site</a>.
</p>

![Frame error rate and missed sync words against Es/N0, on the predicted curves](../assets/frame_error_rate_demo.png)

Frames of a 32-bit sync word, 64 bits of data and a CRC-16 go over BPSK in
white noise. The receiver knows the sync word and the layout, and nothing else.

## What you're seeing

**The measured rates sit on the predicted curves.** Each point runs until 200
frames were lost, and the bars are 99 % intervals. The curves come from the bit
error rate alone. The script asserts that every interval holds its curve.

**A frame is lost in one of two ways**: its sync word is not found, or it is
found and the check fails. These need different repairs, a longer sync word or
fewer bit errors, so `FrameMeter` counts them apart: `sync_miss()` is the first,
and `fer()` is both. Here, at 4 dB and above nearly every lost frame was found
and failed its check.

**None missed is not a rate of zero.** From 5 dB up no sync word was missed in
this run. The arrows are what that still allows: the interval's upper limit.

## How it works

```python
--8<-- "src/doppler/examples/frame_error_rate_demo.py:measure"
```

**A frame that was not found is an error too.** Count only the frames you found
and the rate improves as the receiver gets worse at finding them.

How to measure a link with frames of any length, and its bit error rate beside
it, is in the guide:
[A framed signal, end to end](../guide/error-rates.md#a-framed-signal-end-to-end).

## Reproduce

```sh
pip install "doppler-dsp[examples]"   # matplotlib + scipy, once
python -m doppler.examples.frame_error_rate_demo
```

Source: `src/doppler/examples/frame_error_rate_demo.py`. The same two meters
in C are in `native/examples/error_rate_demo.c`.
