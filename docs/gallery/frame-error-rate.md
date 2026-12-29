---
description: "FrameReader on short frames in noise: all the frames lost, and those never found, on the predicted curves."
---

# A Frame Error Rate You Can Quote

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/frame-error-rate/">Read it on the documentation site</a>.
</p>

![Frame error rate and missed sync words against Es/N0, on the predicted curves](../assets/frame_error_rate_demo.png)

Frames of a 32-bit sync word, 64 bits of data and a CRC-16 go over BPSK in
white noise. `FrameReader` gets the frame's description, and nothing else.

## What you're seeing

**The measured rates sit on the predicted curves.** Each point runs until 200
frames were lost, and the bars are 99 % intervals. The curves come from the bit
error rate alone. The script asserts that every interval holds its curve.

**A frame is lost in one of two ways**: its sync word is not found, or it is
found and the check fails. These need different repairs, a longer sync word or
fewer bit errors. The reader counts the frames that came out good and those that
failed, so what is missing from the number sent was never found. Here, at 4 dB and above nearly every lost frame was found
and failed its check.

**None missed is not a rate of zero.** From 5 dB up no sync word was missed in
this run. The arrows are what that still allows: the interval's upper limit.

## How it works

```python
--8<-- "src/doppler/examples/frame_error_rate_demo.py:measure"
```

**A frame that was not found is an error too.** The reader's own `fer()` cannot
know about it, so on a weak signal it reads low. Here the number sent is known,
and `FrameMeter` counts the missing ones: `fer()` holds every frame lost, and
`sync_miss()` those never found.

**The sync word may have 3 wrong bits here, not the 5 the reader works out.**
With 5, random bits look like the word once in 8,800, and a false frame that
fails its check would make up for a missed one in the count. With 3 it is once
in 390,000.

[Reading Frames](../guide/reading-frames.md) has the reader from the start. How
to measure a link with frames of any length, and its bit error rate beside
it, is in the guide:
[A framed signal, end to end](../guide/error-rates.md#a-framed-signal-end-to-end).

## Reproduce

```sh
pip install "doppler-dsp[examples]"   # matplotlib + scipy, once
python -m doppler.examples.frame_error_rate_demo
```

Source: `src/doppler/examples/frame_error_rate_demo.py`. `FrameReader`
in C is in `native/examples/framed_link_demo.c`.
