---
description: "The general receiver set up for a link that is not CCSDS 415: its code, rates, Doppler and frame, each with a name and when to change it"
---

# AsyncDsssReceiver: a link of your own

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/async-dsss-own-link/">Read it on the documentation site</a>.
</p>

[`Ccsds415Receiver`][doppler.dsss.Ccsds415Receiver] is set up for one link,
CCSDS 415.1-B-1. [`AsyncDsssReceiver`][doppler.dsss.AsyncDsssReceiver] is the
same receiver with every setting open. This example sets it up for a made-up
link: a small satellite's S-band downlink, BPSK, with data that is not lined
up with the spreading code.

```text
An async DSSS link of your own

  Carrier        2.25 GHz
  Code           2,047 chips at 5 Mcps
  Symbols        2,000 a second
  Samples        10 MS/s
  Weakest Es/N0  8 dB, sent at 10 dB
  Doppler        up to 5,000 Hz, 50 Hz/s
  Frame          64 octets of data, CRC-16

  Locked after   0.54 s
  Doppler        3,228 Hz at the end, 3,000 Hz at the start
  Good frames    11 of 12 sent, bad 0
```

## Describe the link

```python
--8<-- "src/doppler/examples/async_dsss_own_link.py:link"
```

## Create the receiver

```python
--8<-- "src/doppler/examples/async_dsss_own_link.py:receiver"
```

What is not named here can stay as it is. If a set of numbers cannot work, the
receiver is not created, and the error lists what each number has to satisfy.

## Run it

```python
--8<-- "src/doppler/examples/async_dsss_own_link.py:run"
```

The first frame passes while the receiver finds the signal, so 11 of the 12
come out.

## Try it

```sh
pip install doppler-dsp
python -m doppler.examples.async_dsss_own_link
```

The same link in C is
`native/examples/async_dsss_own_link.c`.

## See also

- [The receivers guide](../guide/dsss-receivers.md#asyncdsssreceiver-the-packaged-continuous-async-receiver):
    what each lock says, and when to use the symbols.
- [Reading frames](../guide/reading-frames.md#your-own-frame): more on
    describing a frame.
- [A receiver's life](async-dsss-receiver-lifecycle.md): a signal that fades,
    leaves and comes back.

Source: `src/doppler/examples/async_dsss_own_link.py`.
