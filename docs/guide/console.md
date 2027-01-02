---
description: "A screen for receiver programs: lock, C/N0, Doppler and the last frame, in a program's own terminal or for several programs at once"
---

# A Screen for a Receiver Program

A C or C++ program can show its receivers in its own terminal while it runs:

```text
 CCSDS 415 receiver · 2.8 GHz                                  Updated 0 s ago
┌ Signal ─────────────────────────────┐┌ Last frame ─────────────────────────┐
│ Locked                        ● yes ││ Sync word                      eb90 │
│ C/N0                     45.1 dB-Hz ││ Version / spare               0 / 0 │
│ Es/N0                       10.3 dB ││ Bypass / control command      1 / 0 │
│ Doppler                    -55.0 Hz ││ Spacecraft / channel         42 / 1 │
│ Speed                   223.8 MSa/s ││ Length             262 = 263 octets │
│ Sample rate              11.0 MSa/s ││ Sequence                          0 │
│ Frames passed CRC                14 ││ CRC                            6c7c │
│ Frames failed CRC                 3 ││                                     │
└─────────────────────────────────────┘└─────────────────────────────────────┘
┌ Frames · the newest 6 of 17 ─────────────────────────────────────────────────┐
│ Seq  CRC  Frame                                                              │
│   0  ok   eb90202a0506002dca4133a3ef07fc3dc2cdbd0e6122baf25ce0774f528155f5a… │
│   0  ok   eb90202a050600e2dca4133a3ef07fc3dc2cdbd0e6122baf25ce0774f528155f5… │
│   0  ok   eb90202a0506009e2dca4133a3ef07fc3dc2cdbd0e6122baf25ce0774f528155f… │
│   0  ok   eb90202a050600f9e2dca4133a3ef07fc3dc2cdbd0e6122baf25ce0774f528155… │
│   0  bad  eb90202a050600cf9e2dca4133a3ef07fc3dc2cdbd0e6122baf25ce0774f52815… │
│   0  ok   eb90202a0506006cf9e2dca4133a3ef07fc3dc2cdbd0e6122baf25ce0774f5281… │
└──────────────────────────────────────────────────────────────────────────────┘
```

To see one first, run the [CCSDS 415 project](../example-projects/rpm-consumer/ccsds-415.md)
with its `tui` target.

**Every frame is a line, the newest on top:** its sequence number, its CRC, and
the whole frame in hexadecimal, from the sync word to the CRC. `→` and `←` move
all lines together as far as the CRC at their end, and a wider window shows more
of them. The newest 16 are listed, as many as the window has lines for.

- **A frame that failed its CRC stays in the list, as `bad`.** Any of its bits
    may be wrong, so its sequence number may be too.
- **A bad frame can appear a line or two down, and not on top:** it is known to be
    bad only when the longest frame would have ended, up to about 3 s after its
    start. It takes the place where it was sent.
- **"Last frame"** is the last one that passed.

There are two ways to have it. A program can
[show its own](#what-a-program-adds). Or `doppler-console`
[starts several programs](#run-several-programs), shows them together and stops
them.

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

## Run several programs

`doppler-console` is a program of its own, for Linux, macOS and Windows. It reads
a text file that says what to run:

```text
[programs]
2.2GHz = ./ccsds415 --live 2.2GHz --carrier lo --continuous
2.8GHz = ./ccsds415 --live 2.8GHz --carrier hi --continuous

[screen]
layout = preset:ccsds415
```

<!-- docs-snippet: no-exec=starts two receivers and needs a terminal; package-linux-smoke runs this file in one -->

```sh
doppler-console carriers.view
```

It starts both, and shows a row for each receiver and the panels of the chosen
one:

```text
 CCSDS 415 receiver · 2.2 GHz                                  Updated 0 s ago
   Receiver  Locked  C/N0 dB-Hz  Doppler Hz  Code phase  Passed  Failed
 > 2.2GHz    ● yes         45.5       +33.3       412.7       6       0
   2.8GHz    ● yes         45.4       -12.0        88.0       6       0
┌ Signal ─────────────────────────────┐┌ Last frame ─────────────────────────┐
│ Locked                        ● yes ││ Sync word                      eb90 │
```

| key            | it does                                          |
| -------------- | ------------------------------------------------ |
| `↑` `↓`, Enter | choose a receiver; show it alone                 |
| `←` `→`        | move the list of frames                          |
| `s`            | stop the chosen program, or start it again       |
| `x`, `a`       | stop all, start all                              |
| `q` or Ctrl+C  | stop all that it started, wait for them, and end |
| `k`            | while it waits for a program: end that one hard  |

**The program needs two things:**

- **A name for its values**, from its command line, so that two of them don't
    write to one place: `dp_live_create (name)`. In the file above the name is the
    one on the left. If it is another, say so in a section of the program's own.
- **A loop that looks at the stop flag**, with the library's handler for the
    signal that asks it to:

```c
#include <doppler/doppler.h>
#include <signal.h>

int
main (int argc, char **argv)
{
  dp_interrupt_on_signal (SIGINT); /* how it is asked on Linux and macOS */
#ifdef SIGBREAK
  dp_interrupt_on_signal (SIGBREAK); /* and on Windows */
#endif
  dp_live_t *live = dp_live_create (argc > 1 ? argv[1] : NULL);
  if (!live)
    return 1; /* it has said why */
  for (int k = 0; k < 10 && !dp_interrupted (); k++)
    {
      dp_live_set (live, "blocks", k); /* after each push of your receiver */
      dp_live_send (live);
    }
  dp_live_destroy (live);
  return 0;
}
```

**In the file:**

- A line in `[programs]` is a name and a command. The name is made of letters,
    digits, `.`, `-` and `_`. Paths are relative to the file, and its folder is where
    the programs run. An argument with a space goes in double quotes. No shell is
    involved, so there is no `|`, `>` or `$NAME`.
- A line with nothing behind the `=` starts nothing: the values of a program that
    runs already are shown.
- A program that differs from the rest has a section:

```text
[program 2.8GHz]
source = carrier-hi
layout = other.view
```

- The rest of the file is [the screen](#which-screen).

**What you can rely on:**

- **Nothing starts before all is right.** A mistake in the file, or a program that
    isn't there, is a sentence with its line number.
- **A program is asked to stop once**, and has all the time it needs. After a
    second the last line names the one that is waited for, and only `k` ends it
    hard. One behind a shell script is asked as well. A wrapper that passes
    signals on, such as `timeout`, asks it again, as at a Ctrl+C in a terminal.
- **One that fails leaves the others running**, and the last lines it printed
    stand in place of its panels.
- **What a program prints** is in `<name>.log` beside the file, anew for each run.
- **The exit status is 1** if a program failed or was ended with `k`.
- **When `doppler-console` itself is killed**, Linux asks its programs to stop, as
    `q` does. That reaches only what the file names: a script has to start its
    receiver with `exec`, or the receiver runs on. Windows ends them at once, so their files are not closed. **macOS has
    nothing for that, and they run on.**

**To look without starting anything:** `doppler-console --preset ccsds415 --live 2.2GHz`
shows a program that runs, and `--once` prints the screen one time, which needs no
terminal. Without a file and without options it shows every value of the program
that named no place. `doppler-console --help` lists the rest.

It comes with [the packages](../install/c.md): in `doppler-dsp-tools` for Linux
distributions, and in the `bin` folder of the tarballs and the Windows zip. It is
not in the Python wheel.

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
A frame's row has `{number}`, its place among all frames from 1; `{check}`, `ok`
or `bad`; `{bits}`; and `{seq}` if the frame has a field of that name.

| in the file                          | it does                                                        |
| ------------------------------------ | -------------------------------------------------------------- |
| `{name}`                             | the value as it is                                             |
| `{name:.1f}`, `{name:+.1f}`          | a number with one digit after the point, and with its sign     |
| `{name:,}`, `{name:x}`, `{name:04x}` | 1,234,567; hexadecimal; at least four digits of it             |
| `{frame.*}`                          | a line for each field of the last frame                        |
| `?` in front of a line               | leave it out when nobody sends the value                       |
| `!` in front of a line in `[screen]` | show it in the title, white on red, when the value is not 0    |
| `[list]`                             | the columns, for a program with several receivers              |
| `[Frames; list of frames]`           | a panel with a row for each frame: each line under it a column |
| `[colors]`                           | plain, green, yellow, red, blue, cyan or magenta, by the value |

Start from a preset: `doppler-console --print-preset ccsds415 > my.view` writes
one to a file, and `--presets` lists them.
A mistake in the file is a sentence with its line number, before the screen
starts. A name that the program doesn't send is named on the last line, with
those that it does send.

## See also

- Two whole programs: the [CCSDS 415 project](../example-projects/rpm-consumer/ccsds-415.md)
    in C++, and `native/examples/async_dsss_pool_demo.c`, in the source tree. Both
    take `--console`.
- [Stopping a Run](interrupt.md): the stop flag that `q` sets.
- [The design](../design/live-view.md), with the measurements.
