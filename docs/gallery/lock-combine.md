---
description: "One lock answer from a receiver's code, carrier and timing loops, through a signal that stops."
---

# Three Locks, One Answer

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/gallery/lock-combine/">Read it on the documentation site</a>.
</p>

![Three lock flags and the one answer made of them](../assets/lock_combine_demo.png)

The receiver of [Full-Chain Lock-Up](receiver-lock.md) has three locks. Its
application wants to know one thing: is the link up. `LockCombine` watches the
three objects and answers.

## What you're seeing

- **The answer rises with the last flag**, symbol timing here.
- **The signal stops at the dashed line** and noise goes on.
- **The answer falls with the first flag to notice.** The others may take
    longer, and the answer does not wait for them.

## How it works

`watch()` takes the objects themselves, and asks for no numbers:

```python
--8<-- "src/doppler/examples/lock_combine_demo.py:watch"
```

How often may the answer drop while the signal is good? `size()` chooses the
verify counts for a promise, and `report()` says what they give:

```python
--8<-- "src/doppler/examples/lock_combine_demo.py:size"
```

The carrier loop here is a `Costas`, which cannot be sized; the
[guide](../guide/lock-detection.md#one-answer-from-several-locks) says why and
what to do.

Source: `src/doppler/examples/lock_combine_demo.py`,
and in C
`native/examples/lock_combine_demo.c`.
