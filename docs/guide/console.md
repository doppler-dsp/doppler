---
description: "A screen for a C or C++ receiver program: lock, C/N0, Doppler and the last frame in its own terminal, in three calls"
---

# A Screen for a Receiver Program

A C or C++ program can show its receivers in its own terminal while it runs:

```text
 CCSDS 415 receiver · 2.2 GHz                                  Updated 0 s ago
┌ Signal ─────────────────────────────┐┌ Last frame ─────────────────────────┐
│ Locked                        ● yes ││ Sync word                      eb90 │
│ C/N0                     45.5 dB-Hz ││ Version / spare               0 / 0 │
│ Es/N0                       10.7 dB ││ Bypass / control command      1 / 0 │
│ Doppler                    +33.3 Hz ││ Spacecraft / channel         42 / 1 │
│ Speed                   397.4 MSa/s ││ Length             262 = 263 octets │
│ Sample rate              11.0 MSa/s ││ Sequence                          0 │
│ Frames passed CRC                 6 ││ CRC                            2048 │
│ Frames failed CRC                 0 ││                                     │
└─────────────────────────────────────┘└─────────────────────────────────────┘
```

To see one first, run the [CCSDS 415 project](../example-projects/rpm-consumer/ccsds-415.md)
with its `tui` target.

## What a program adds

The [live values](dsss-receivers.md#live-values) after each push, a screen that
reads them, and a loop that ends when it is asked to:

<!-- docs-snippet: no-run=it needs a terminal and runs until q; test_console_core.c runs the same calls in one -->

```c
#include <doppler/doppler.h>
#include <stdio.h>

/* ./my_receiver < samples.cf32, or behind a pipe */
int
main (void)
{
  static float _Complex x[65536], symbols[65536];
  uint8_t               code[DP_CCSDS_415_SF];
  dp_gold_state_t      *gold = dp_gold_create (
      DP_CCSDS_415_GOLD_TAPS_A, DP_CCSDS_415_GOLD_SEED_A_TEST,
      DP_CCSDS_415_GOLD_TAPS_B, DP_CCSDS_415_GOLD_SEED_B,
      DP_CCSDS_415_GOLD_STAGES);
  dp_gold_generate (gold, sizeof code, code, sizeof code);
  dp_gold_destroy (gold);

  const char                     *why = NULL;
  dp_async_dsss_receiver_state_t *rx = dp_async_dsss_receiver_create_ccsds415 (
      code, sizeof code, DP_CCSDS_415_FC_LO, DP_CCSDS_415_FS,
      DP_CCSDS_415_SYM_TEST, false, &why);
  dp_live_t    *live = dp_live_create (NULL);
  dp_console_t *con
      = rx ? dp_console_start (live, "preset:ccsds415", &why) : NULL;
  if (!con)
    {
      fprintf (stderr, "error: %s\n", why);
      return 1;
    }

  size_t n;
  while (!dp_interrupted () && (n = fread (x, sizeof *x, 65536, stdin)) > 0)
    {
      dp_async_dsss_receiver_steps (rx, x, n, symbols, 65536);
      dp_async_dsss_receiver_live (rx, live);
      dp_live_send (live);
    }

  dp_console_wait (con); /* the last values stay until q */
  dp_console_stop (con); /* the terminal is given back */
  dp_live_destroy (live);
  dp_async_dsss_receiver_destroy (rx);
  return 0;
}
```

- **Look at `dp_interrupted ()` in the loop.** `q` and Ctrl+C ask the program to
    stop, and end nothing by themselves. So the program closes its files as it
    always does.
- **Stop the screen before you free the values** it reads.
- **A pool** takes `dp_async_dsss_pool_live ()` and the same screen, with a row
    for each receiver: the arrow keys choose one, and Enter shows it alone.
- **Leave out `dp_console_wait ()`** if the program should end with its run.

The screen is a library of its own, so a program that has none carries nothing
of it:

| you build with | add                                              |
| -------------- | ------------------------------------------------ |
| CMake          | `doppler::console`, or `doppler::console-static` |
| `pkg-config`   | `doppler_console`                                |

Take doppler itself in the same form, shared or static. With one of each, `q`
would stop the wrong copy.

## What you can rely on

- **The receiver never waits for the screen.** With a screen up, the median push
    of one receiver and of ten was within 1.5 % of that without, and while a
    terminal took no output for three seconds, no call took longer than 0.3 ms
    (`validate_console_cost`, on an idle Apple Silicon Mac and an idle x86-64
    Linux machine).
- **The terminal comes back as it was** at every end of the program: its own,
    `q`, Ctrl+C, `SIGTERM`, a call to `exit ()` in the middle.
- **What the program prints meanwhile is kept**, and printed when the screen is
    gone. Output that goes to a file or a pipe is left alone.
- **`dp_console_stop ()` takes about 1 s at most**, also on a frozen connection.
    It then returns `DP_ERR_TIMEOUT`.

## What to know

- **Where the printed text is meanwhile:** in the folder the program started in,
    in `ccsds415-<process id>.log`, named after the screen. It is deleted once it
    has been printed. After a crash, or when the terminal was closed, it stays.
- **`SIGTERM`, which a plain `kill <pid>` sends, and a closed terminal ask the
    program to stop, as Ctrl+C does.** If it does not look at the flag, a second
    `SIGTERM` gives the terminal back and ends it.
- **A closed terminal ends nothing by itself on Linux and macOS.** A program that
    looks at the flag has all the time it needs to close its files. One that
    doesn't look runs on without a terminal, until `SIGTERM` has come twice.
    Windows has a rule of its own: it ends a program
    [5 s after its window was closed](https://learn.microsoft.com/en-us/windows/console/handlerroutine),
    unless the machine is set to another time.
- **After a crash or `kill -9` the terminal stays as it was** at that moment, with
    the screen on it and no cursor: type `reset`.
- **Ctrl+Z does nothing** while the screen is up.
- **No terminal, no screen.** In a pipe or a service `dp_console_start ()` returns
    NULL and says so. Make it an option of your program, as `--console` is in the
    examples.
- **It has 24 rows or fewer?** What doesn't fit goes from the bottom, and the last
    line says so.

## Which screen

| screen            | for                                  |
| ----------------- | ------------------------------------ |
| `preset:ccsds415` | `Ccsds415Receiver`, `Ccsds415Pool`   |
| `preset:async`    | `AsyncDsssReceiver`, `AsyncDsssPool` |
| a file's path     | a screen of your own                 |
| `NULL`            | every value by its name              |

Those are the classes' names in Python. In C they are the two objects of
[DSSS Receivers](dsss-receivers.md), and the presets differ in how they show the
frame.

**A screen of your own** is a text file. Every value the program sends has a
name, and the file says where it stands:

```text
[screen]
title = My receiver · antenna {antenna}

[Signal]
Locked  = ● {lock}
C/N0    = {cn0:.1f} dB-Hz
? Speed = {speed:.1f} MSa/s

[Last frame]
{frame.*}

[colors]
lock = yes green, other yellow
```

`{antenna}` is a value of the program's own: `dp_live_set (live, "antenna", 2)`.

| in the file                          | it does                                                        |
| ------------------------------------ | -------------------------------------------------------------- |
| `{name}`                             | the value as it is                                             |
| `{name:.1f}`, `{name:+.1f}`          | a number with one digit after the point, and with its sign     |
| `{name:,}`, `{name:x}`, `{name:04x}` | 1,234,567; hexadecimal; at least four digits of it             |
| `{frame.*}`                          | a line for each field of the last frame                        |
| `?` in front of a line               | leave it out when nobody sends the value                       |
| `!` in front of a line in `[screen]` | show it in the title, white on red, when the value is not 0    |
| `[list]`                             | the columns, for a program with several receivers              |
| `[colors]`                           | plain, green, yellow, red, blue, cyan or magenta, by the value |

Start from a preset: `ccsds415.view` and `async.view` are in
`native/src/console/presets`, in the source tree.
A mistake in the file is a sentence with its line number, before the screen
starts. A name that the program doesn't send is named on the last line, with
those that it does send.

## See also

- Two whole programs: the [CCSDS 415 project](../example-projects/rpm-consumer/ccsds-415.md)
    in C++, and `native/examples/async_dsss_pool_demo.c`, in the source tree. Both
    take `--console`.
- [Stopping a Run](interrupt.md): the stop flag that `q` sets.
- [The design](../design/live-view.md), with the measurements.
