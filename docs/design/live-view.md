---
description: "The console: shows receivers in a terminal, as a program that also starts and stops them, or inside a receiver program, and the calls a program publishes its values with"
---

# The console: run receivers and watch them in a terminal

> [!NOTE]
> Decided, and being built in the order of [section 9](#the-order-of-work). Steps 1
> to 3 are there: `dp_live`, [measured](#measured), the console
> [inside a program](#6-inside-a-program), and `doppler-console`. Sizes in lines are estimates. Issue
> [#4303](https://github.com/doppler-dsp/doppler/issues/4303).

One piece of code in two forms:

- **Inside a receiver program:** three calls, and the program has a live screen
    ([section 6](#6-inside-a-program)).
- **`doppler-console`, a program of its own:** it starts and stops one receiver
    program or several, and shows the values of every receiver in them.

A text file says how the screen looks, and for `doppler-console` also what to
run. Every receiver of the library has its screen [as a preset](#the-presets). **A receiver's loop is the same for both.** It publishes named values, never
waits for a screen, and doesn't know who shows them.

Decided:

- C, with no FTXUI and no Python, and `doppler-console` beside `wfmgen`. So
    [`doppler compose`](../cli/index.md), which is Python, is not used for it;
- **the values go through a shared file by default.** Nothing to install or set.
    A NATS server is an option, and does what the file does;
- `ccsds415-tui` is gone. The 415 C++ example and the
    [pool example](../gallery/async-dsss-pool-demo.md) are the first users.

What was open and is decided is in [section 10](#10-decided).

## 1. What a program adds

**The object publishes itself.** For a receiver, or for a pool of ten, this is
all:

```text
dp_live_t *live = dp_live_create (NULL);     the default file, or a name, or nats://

after each push, outside the timed span:
dp_async_dsss_receiver_live (rx, live);      or dp_async_dsss_pool_live (pool, live);
dp_live_send (live);                         never waits

at the end:
dp_live_make_due (live);                     so that the states are the end's too,
dp_async_dsss_receiver_live (rx, live);      and not up to 0.2 s old
dp_live_destroy (live);
```

Both fill the same values, so one screen file fits both. A program adds
its own with `dp_live_set (live, "antenna", 2)` or `dp_live_set_text ()`.

**One message holds the program's own values and any number of items.** The pool
fills one item for each receiver. `dp_live_item (live, "rx", i)` gives the place
for one, and every call above takes it in place of `live`. A program with one
receiver needs no item and never sees the word.

### The names

**The console knows no name.** Each one it looks for stands in the screen file,
and each one it gets comes from a message. So another receiver needs another
screen file and no change to the console.

A receiver publishes two kinds. **Shared names** mean the same for every
receiver, and it sends those it has:

| name               | what it is                                                                 | when there is none               |
| ------------------ | -------------------------------------------------------------------------- | -------------------------------- |
| `lock`             | `yes` when its symbols can be relied on, else a word for where it is       | always there                     |
| `cn0`, `esn0`      | C/N0 in dB-Hz and Es/N0 in dB, measured while it tracks                    | –, when not tracking             |
| `doppler`          | in Hz: the carrier loop's while it tracks, the search's while it refines   | –, when idle, searching or lost  |
| `passed`, `failed` | frames by their CRC                                                        | –, with no frame to look for     |
| `frame.<field>`    | the last good frame's fields, by the names in its [description](frames.md) | –, and after a release           |
| `frame.octets`     | its length                                                                 | the same                         |
| `frames`           | the newest 16 frames, good and bad ([below](#the-list-of-frames))          | `null`, and kept after a release |

**Its own** stand beside them. `AsyncDsssReceiver` and its pool send:

| name         | what it is                                                                               | when there is none              |
| ------------ | ---------------------------------------------------------------------------------------- | ------------------------------- |
| `since`      | seconds of signal since that state began                                                 | always there                    |
| `code_phase` | in chips, 0 up to the code's length, against [a code that never drifts](#the-code-phase) | –, when idle, searching or lost |
| `carrier`    | the nominal carrier it was made for, in GHz                                              | –, when it was given none       |

Their `lock` is `yes` with all five lock flags up, else the state: `idle`,
`searching`, `refining`, `tracking` or `lost`.

What the other receivers send is with their [presets](#the-presets).

**The program's own** come on top:

| name                           | what it is                                                                                                | when there is none                |
| ------------------------------ | --------------------------------------------------------------------------------------------------------- | --------------------------------- |
| `elapsed`, `length`            | the program's: seconds of signal so far, and in all                                                       | no progress line                  |
| `speed`, `sample_rate`         | the program's, both in MSa/s: how fast it processes, and how fast samples come. Their ratio is the margin | –                                 |
| `input.lost`, `input.lost_ago` | samples of its input that never reached the receiver, and seconds since the last of them                  | not sent, where it can't be known |
| `input.behind`                 | seconds that it is behind its input                                                                       | the same                          |
| `recorded`                     | MB of telemetry written so far                                                                            | not sent: nothing is recorded     |

**A name is always sent, if only as `null`.** So an idle receiver shows "–", and
only a name that nobody sends is a mistake in the screen file
([section 8](#8-when-something-is-wrong)). A receiver without a frame sends
`"frame": null` and `"frames": null`, and a screen then has no panel for them.

Only the program times its push and knows its length.
`dp_live_set_speed (live, ns, fs)` gives `speed` and `sample_rate`, from the time
for a sample in ns and the sample rate in Hz. The 415 example then needs three
lines: the receiver, the speed and the progress. Setting each value by hand was 16.

### Another receiver

Its values are set in one function, a line for each, in a file of its own. So the
receiver still doesn't know `dp_live`:

```text
void
dp_mpsk_receiver_live (const dp_mpsk_receiver_state_t *rx, dp_live_t *at)
{
  const int locked = dp_mpsk_receiver_get_locked (rx)
                     && dp_mpsk_receiver_get_sync_locked (rx);
  dp_live_set_text (at, "lock", locked ? "yes" : "no");
  dp_live_set (at, "carrier_freq", dp_mpsk_receiver_get_norm_freq (rx));
  dp_live_set (at, "lock_metric", dp_mpsk_receiver_get_lock (rx));
  dp_live_set (at, "agc_gain", dp_mpsk_receiver_get_agc_gain_db (rx));
}
```

A receiver of a user's own needs nothing from the library but `dp_live_set ()`.

**Not chosen: a table for each receiver, and one function that walks it.** It is
longer, and holds less:

| a value from         | as a table's row                                                                                               | as a call         |
| -------------------- | -------------------------------------------------------------------------------------------------------------- | ----------------- |
| a getter             | needs a small function of its own: C can't safely call getters of different receivers through one pointer type | one line          |
| a status field       | its offset and its type, and the status read first                                                             | one line          |
| several of them      | a function of its own: `lock`, `esn0`, `since` and `code_phase` are such                                       | one line or a few |
| a frame's fields     | can't be a row: the names come from the description when the program runs                                      | one shared call   |
| "when there is none" | one more column, with a condition                                                                              | in the same line  |

### The code phase

`status().chip_phase` is live, but it is the phase at the sample after the last
one fed. Shown as it is, it would jump about with the length of every push. So
`code_phase` is that phase **less the phase of a nominal code that started at
the program's first sample**:

```text
code_phase = (chip_phase - n * chip_rate / fs) mod code length

fs: the sample rate in Hz, as chip_rate.
n: the samples the receiver has been fed, its samples_in. In a pool all have the
   same: the pool's samples less those that wait for a whole group.
```

- **Any push length gives the same value**, and so does a code period that is
    not a whole number of samples: what is left of a period is in `n`.
- **All rows of a pool can be compared**: they have one `n`. It is the end of the
    last whole group of 16 code periods, because the pool feeds its receivers by
    the group. Two programs started at different samples, so theirs can't be
    compared.
- **It moves with the signal's Doppler**, which shifts the code too: by 1.46
    chips a second for each kHz, at both 415 carriers. At +1234.5 Hz that is 1.8
    chips a second. It stands still only for a signal without Doppler, or with
    the Doppler taken out before.
- While it refines, it is the search's phase carried forward, as `doppler` is the
    search's. `lock` says which it is.

### Lost input

A receiver that misses samples loses lock, and nothing on the screen would say
why. So the program reports them:

```text
dp_live_lost (live, n);          n samples were lost; 0 says that it knows of none
dp_live_behind (live, seconds);
```

`dp_live` adds them up and keeps the time. **A program that can't know never calls
them, and then the values are not sent.** It doesn't send a 0 that means "I don't
know".

| the input                                                 | lost                                                                                                                                                       | behind                                           |
| --------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------ |
| a [ring buffer](ring-buffer.md), filled by another thread | its `dropped`, **only if the writer doesn't try again**: it counts the samples of refused calls, and a writer that retries counts the same ones many times | what waits in it, over the sample rate           |
| a [NATS stream](streaming.md)                             | a gap in the header's `sequence`, times the samples in a frame. Exact if all frames have one length, which the sender has to keep                          | now less the header's time, if both clocks agree |
| a file that is still written                              | never any                                                                                                                                                  | what the file has beyond the read position       |
| a pipe                                                    | can't be known: a full pipe holds up the sender, and what the sender then loses is its own                                                                 | can't be known                                   |
| a call that took less than it was given                   | the rest, if the program throws it away. `get_consumed ()` tells                                                                                           | –                                                |

**The count of a stream's gaps exists, but only in an example:**
[receiver_seq.h](https://github.com/doppler-dsp/doppler/blob/v0.96.0/native/examples/receiver_seq.h),
with its own test. It moves into the library's subscriber, which then counts
samples too. Three cases are no loss: the first frame after joining, a number
that starts again at 0 because the sender did, and a frame that comes twice from a
work queue. The count is a lower bound when the sender starts again.

### C/N0 has to be measured

`status().cn0_dbhz_est` is the search's estimate from before the hand-over. It
does not change while the receiver tracks, so it must not be shown as live. What
today's display shows is the `rx.cn0` probe, which needs telemetry attached and its
ring read.

The probe's number is no secret of the telemetry. The code loop has it
anyway ([`dp_dll_get_sample_snr()`](https://github.com/doppler-dsp/doppler/blob/v0.96.0/native/inc/doppler/dll/dll_core.h)),
for every decision of its lock. So the receiver has a getter for its C/N0
now, `cn0_dbhz_now`, and the probe reports the same number from the same
function. It is read after each push and averaged over the time of a message, as
the display does today. That works for both, with no telemetry. While the
receiver doesn't track it is 0, which shows as "–", and the mean starts afresh
when there is a reading again.

### Where the calls live

- `dp_live` knows values, items and messages, and no receiver.
- `dp_async_dsss_receiver_live ()` and `dp_async_dsss_pool_live ()` are in a file
    of their own that includes both. The pool's goes over its receivers and calls
    the receiver's for each. The receiver and the pool don't know `dp_live`.
- The file way needs only the core library. A `nats://` address needs
    `doppler::stream` linked, and without it `create` refuses with a sentence.
- It is a new public object and owes the
    [full lifecycle](../dev/contributing/adding-algorithms.md#the-card). This
    page is the first phase.

### Who calls it, and what it costs

The thread that pushes, between two pushes. `status()` and the frames are only
right there.

- **Every push:** a clock read, and for each receiver that gave out symbols a look
    at its frame counts and its C/N0. A frame is copied when one has ended, since
    the next push would replace it, and its row of the list is written then, once.
- **Five times a second**, as often as today's display draws: the status of each
    receiver, and one message. With ten receivers and frames of 256 octets that
    is 100 kB, 92 of them the lists of frames.

No thread and no lock. So the last message of a program has its frames right in
any case. Its states, `lock` and `doppler` for example, can be 0.2 s old there,
unless `dp_live_make_due ()` was called first.

<a id="measured"></a>

**What it takes of a push**, with every signal held, frames of 256 octets and the
default file. The pool has one thread for one receiver, and its own choice for
ten:

| receivers | samples a push       | Linux, x86-64 | Linux, ARM64 | macOS, ARM64 | Windows, ARM64 |
| --------- | -------------------- | ------------- | ------------ | ------------ | -------------- |
| 1         | 3,501: a code period | 0.8 %         | 3.4 %        | 0.5 %        | 1.1 %          |
| 1         | 56,000               | 0.4 %         | 1.1 %        | 0.2 %        | 0.7 %          |
| 1         | 65,536               | 0.4 %         | 0.9 %        | 0.2 %        | 0.6 %          |
| 10        | 3,501                | 1.4 %         | 1.7 %        | 1.7 %        | 1.0 %          |
| 10        | 56,000               | 1.7 %         | 1.2 %        | 1.6 %        | 1.1 %          |
| 10        | 65,536               | 1.6 %         | 1.2 %        | 1.5 %        | 1.1 %          |

The worst of three runs each, on one machine of each kind. The list of frames
took at most 0.5 % of these, most in the second column's first row. On Windows it
is **not measured**: that column is from before it. Another x86-64 machine, before
it too, took more, up to 1.4 % for one receiver and 2.7 % for ten, in two runs; why is
**not measured**. `validate_dp_live_cost` prints it for your machine,
and `--control` the same with no live values. Two columns need a word:

- **ARM64 under Linux, one receiver, a code period a push: 3.4 %, over the
    limit of 3 %.** Such a push takes 5 µs, and one look at the clock 0.12 µs of
    it: this Linux runs under Windows, where the clock is slow. On the x86-64
    machine a look takes 0.017 µs. A push is rarely so short: at 56,000 samples it
    is 1.1 %.
- **Windows.** This machine was idle. A message of ten receivers takes 90 to 135 µs
    there, with what has to be worked out for it, and 45 to 100 µs on the others.
    Another Windows machine, in use meanwhile, gave up to 3.6 % for ten receivers
    and 1.3 % for one. It makes larger differences by itself: of two equal pools
    with no live values, one took up to 4 % longer than the other.

The pool's output is the same with and
without, to the bit.

## 2. The connection

**One setting, written the same on both sides:**

| where the values go                   | how it is written           | what it is for                                |
| ------------------------------------- | --------------------------- | --------------------------------------------- |
| the default file                      | nothing                     | one program on one machine                    |
| another file                          | a name, or a path           | several programs on one machine               |
| a [NATS server](../install/broker.md) | `nats://host:4222/ccsds415` | another machine, or viewers in several places |

**A screen inside the program needs no setting at all.** The message is always
written to one block of memory first. With a file, the file is that block. With a
server, or when no file can be had, it is plain memory. A screen inside reads the
block where it is. So the file's counter serves it as well, and there is one
writer and one reader in the code. **Both at once comes for free:** a screen
inside, and the file or the server for others.

Nothing is detected, and neither side changes over by itself. So the two can't
end up waiting at different places. Not chosen: **a pipe** blocks the program
when it is full; **UDP** would be new socket code for what NATS does; **the
capture file** has no names until the run ends.

**The message** is the same both ways: the library's
[stream header](https://github.com/doppler-dsp/doppler/blob/v0.96.0/native/inc/doppler/stream/stream.h),
which holds the time, and one JSON object.

```json
{"form": 1, "version": "…", "carrier": 2.2, "elapsed": 12.3, "lock": "yes", "cn0": 44.9, "frame": {"start": 60304, "data": "0f3a"}}
{"form": 1, "version": "…", "elapsed": 12.3, "items": [{"name": "rx.0", "lock": "yes", "cn0": 44.9}, {"name": "rx.1", "lock": "idle"}]}
```

- A field is a number up to 32 bits, and a text in hex above that. A value that
    is not finite is `null`, and shows as "–".
- **A list** is an object with its `rows`, newest first, and with `total`, how many
    there were of them. `frames` is the only one
    ([below](#the-list-of-frames)).
- **Five words belong to the message's form**: `form`, `version`, `items`, `name`
    in an item, and `ended`. `dp_live_set ()` refuses them as names of values.
- **The last message has `"ended": true`**, from `dp_live_destroy ()`. So a viewer
    tells a proper end from a crash.
- **Each message holds everything**, so a viewer that starts late knows every
    name and value about 0.2 s later.
- On the wire it is one new kind of frame, `VALUES`. The
    [telemetry sink](telemetry.md#egress-nats-tlm_sink) can't carry it: its
    records are one `float` with a probe's number and no name.

**Its size:** 10 kB for one receiver with frames of 256 octets. Ten with the
largest frame, 1,017 octets, make 360 kB. **The limit is 1 MiB less 64 bytes, both ways:** a
NATS server's own default, and the size of the file with its counter. The lists take half of it at
most: with more than 15 receivers of the largest frame each list is shorter, and has at least its
newest frame. That way there is room for about 200 such receivers. A larger message is refused with
a sentence, and never cut.

<a id="the-list-of-frames"></a>

**The list of frames** is for reading whole frames, one below the other:

```json
{"frames": {"total": 412, "rows": [{"number": 412, "check": "ok", "seq": 7, "bits": "eb90…a1f3"}, {"number": 411, "check": "bad", "seq": 6, "bits": "eb90…"}]}}
```

- **Good and bad, in the order they were sent.** A frame that failed is known
    only when the longest one would have ended, because it may lie inside a good
    one. So it goes in behind a good one that was sent after it, and the numbers
    from there on go up by one. At the end of a signal it has the bits that came.
- **The [frame reader](../guide/reading-frames.md) gives its bits to the live
    view alone.** `dp_frame_reader_frames ()` has the good ones, as before. The bits
    are still in the reader when a frame has failed, and it copies them: of one
    push the newest 16.
- **Each message has the newest 16**, and no viewer has to collect them: one that
    starts late has them all. With one receiver a window of 24 rows shows 9 of
    them, and one of 31 rows all.

### Different releases

A console and a receiver are often installed at different times. So a message
says in which **form** it is, and which doppler wrote it. The form is a number
that changes only when the message is built differently, and **not for a new
value**.

| what changed                                 | what happens                                                                       |
| -------------------------------------------- | ---------------------------------------------------------------------------------- |
| a new value, or a new receiver               | nothing. A console shows it where a screen file names it, and ignores it elsewhere |
| a value is gone, or has a new name           | "–", and the sentence that names what is sent                                      |
| the console is newer than the message's form | it reads every form there has been                                                 |
| the console is older                         | it can't read it, and says so                                                      |
| the file is laid out differently             | the same. Its first bytes hold a mark and a number for that                        |
| the stream header is of another version      | the library refuses every version but its own already; the console says so         |

The sentence is an error at the start, and stands on the last line when a newer
receiver starts while the console runs:
`this receiver is from doppler 1.4.0, and doppler-console 1.2.0 can't read its values. Install the same version of both.`

One message of each form is kept in the tests, and every later console has to
read it.

### The file

It holds the latest message only, and never grows: 1 MiB, from the start.

- **No half-written state.** Both programs map it into memory. A counter is
    raised before a write and again after it. The viewer takes its copy only if
    the counter was even and has not moved; otherwise it keeps what it shows.
    The writer never waits. The copy is made in atomic words, so that the thread
    sanitizer has nothing to say when both are threads of one program.
- **Reused:** the ring buffer
    [maps a file](https://github.com/doppler-dsp/doppler/blob/v0.96.0/native/inc/doppler/buffer/buffer.h)
    on all three systems already, with both programs having it open. It creates
    the file, so either side can start first. It also cuts a file of another size
    to nothing, so one that is not a live view's is refused first.
- **Ours is told by its mark.** A new file is made under another name, with its
    mark and its whole size, and then gets its own. So a file of that name
    without the mark is somebody else's, and nothing is written to it. To give
    the name only if it is free takes a hard link on Linux and macOS. A file
    system without them, such as FAT, can't have the file, and the program says
    so and runs on.
- **A full disk.** A write through a mapping that finds no space ends the
    program. So all of the file's space is reserved when it is made, and again
    when a program takes one that is there, which may be a copy with holes. Where
    a file system can't reserve, every byte is written once. Without room there
    is no file, and the program says so and runs on. That leaves file systems
    that write each change to a new place, such as btrfs and ZFS: one that fills
    up while the program runs can still end it. This is **not measured**. The
    default place on Linux is in memory and has no such trouble.
- **An option for later: the message written with an ordinary write**, and only
    read through the mapping. A full disk is then an error code on every file
    system. It should work with the counter on Linux and macOS, where a write and
    a mapping go through the same pages in memory: three writes, the counter, the
    message and the counter again. Windows doesn't
    promise that a mapping shows at once what was written to the file, so it
    would keep the way of today. What is open: whether a reader can meet half
    of the counter's eight bytes, and the cost of three calls a message.
    **Not tried.**
- **Where:** `$XDG_RUNTIME_DIR/doppler/` on Linux, or `/tmp/doppler-<user id>/`
    without it; `$TMPDIR/doppler/` on macOS; `%LOCALAPPDATA%\Temp\doppler\` on
    Windows. The same user can read it, and nobody else.
- **Left by a crash**, it has its old time in it, and the viewer shows
    `Updated 3 h ago`. The next run writes over it.
- **A second program at the same place** runs on, with its values in its own
    memory only, and says so:
    `live view: another program writes to <path>. Give this one its own: --live=<name>`.

On Linux the default place is in memory. On macOS and Windows it is on a disk.
**A file is not what makes a call long.** For a minute, a message of ten receivers
at every call and not five times a second. The same with no file, so in plain
memory, has calls that are about as long:

| machine        | runs | messages a run | mean   | longest call, file | longest call, memory |
| -------------- | ---- | -------------- | ------ | ------------------ | -------------------- |
| Linux, x86-64  | 1    | 17 million     | 2.9 µs | 3.5 ms             | 2.3 ms               |
| Linux, ARM64   | 4    | 10 million     | 4.9 µs | 21 ms              | 6.3 ms               |
| macOS, ARM64   | 5    | 11 million     | 4.5 µs | 1.6 ms             | 1.3 ms               |
| Windows, ARM64 | 4    | 10 million     | 4.8 µs | 18 ms              | 13 ms                |

Where nothing is a file, a long call is the system giving the processor to somebody
else. The 21 ms came once; the other three runs there stayed under 4 ms.
`validate_dp_live_cost --stall` prints it.

### The server

Read from
[stream_nats.c](https://github.com/doppler-dsp/doppler/blob/v0.96.0/native/src/stream/stream_nats.c):

| the server is          | a publish today                                                                     | the live view                                     |
| ---------------------- | ----------------------------------------------------------------------------------- | ------------------------------------------------- |
| well                   | goes to a buffer in memory; the NATS client's thread sends it                       | as it is                                          |
| slow or frozen         | the 32 KiB buffer and the socket fill up, and then **it waits, with no time limit** | gives up at once when there is no room            |
| gone in mid-run        | up to 8 MiB are kept and sent later                                                 | sends nothing: old values are of no use           |
| not there at the start | creating the publisher fails                                                        | one try, 2 s at most, then more in the background |

That is about 80 lines in the stream library. Other publishers stay as they are.

**A server that was asked for and isn't there** is an error for the viewer. The
program that publishes warns once and goes on trying (recommended), because the
receiver is what matters: `live view: no server at nats://host:4222 yet. The receiver runs, and goes on trying.`

## 3. The config file

It has two parts: what to run, and how the screen looks. **For a receiver of the
library the second is there already, as a preset.** So this is the whole file
that runs both carriers side by side:

```text
[programs]
2.2GHz = ./ccsds415 --live 2.2GHz --carrier lo --continuous
2.8GHz = ./ccsds415 --live 2.8GHz --carrier hi --continuous

[screen]
layout = preset:ccsds415
```

And this is the preset:

```text
[preset]
about = CCSDS 415 receiver, one or a pool
for   = Ccsds415Receiver, Ccsds415Pool

[list]
Locked     = ● {lock}
C/N0 dB-Hz = {cn0:.1f}
Doppler Hz = {doppler:+.1f}
Code phase = {code_phase:.1f}
Passed     = {passed:,}
Failed     = {failed:,}

[screen]
title      = CCSDS 415 receiver · {carrier:.1f} GHz
? progress = {elapsed:.1f} / {length:.1f} s
! lost     = {input.lost:,} samples lost, {input.lost_ago:.0f} s ago
? behind   = {input.behind:.1f} s behind

[Signal]
Locked            = ● {lock}
C/N0              = {cn0:.1f} dB-Hz
Es/N0             = {esn0:.1f} dB
Doppler           = {doppler:+.1f} Hz
? Speed           = {speed:.1f} MSa/s
? Sample rate     = {sample_rate:.1f} MSa/s
Frames passed CRC = {passed:,}
Frames failed CRC = {failed:,}

[Last frame]
Sync word                = {frame.start:04x}
Version / spare          = {frame.version} / {frame.spare}
Bypass / control command = {frame.bypass} / {frame.ctrl_cmd}
Spacecraft / channel     = {frame.scid} / {frame.vcid}
Length                   = {frame.length} = {frame.octets} octets
Sequence                 = {frame.seq}
CRC                      = {frame.fecf:04x}

[Frames; full width, list of frames]
Seq   = {seq:,}
CRC   = {check}
Frame = {bits}

[colors]
lock   = yes green, lost red, idle plain, other yellow
failed = 0 plain, other red
```

- **A program is one line**, with its name on the screen, for its log and for
    its file: letters, digits, `.`, `-` and `_`. A line with nothing after the
    `=`, or with a `nats://` address, is only watched. With no `[programs]` the
    default file is watched.
- **`list of frames` behind a panel's name** makes its lines the columns of a
    table, with a row for each frame. It takes the window's whole width and the
    rows that are free. The last column has the rest of the width, and `←` `→` move
    it.
- **The rows come from the messages**, and not from the config: a pool that
    sends ten items gives ten rows. A name that an item doesn't have is looked up
    in its program.
- **Paths are relative to the config file**, and its folder is where the programs
    run. An argument with a space goes in double quotes. No shell is involved.
- **A line with `?` in front is left out when nobody sends its value.** The speed
    and the progress come from the program, and a preset can't know if it sends
    them. Without the `?`, such a value is a mistake, and the screen says so.
- **A line with `!` in front is a warning.** It shows only when its first value is
    sent and isn't 0 ([below](#the-warning)).
- **One that differs** gets a section `[program 2.8GHz]`, with `run`, `source` or
    `layout = other.view`, or `layout = preset:mpsk`.
- **The title and the progress line are from the file too**, with the values of
    the selected row. The bar is the first value of `progress` over the second.
    `behind` stands in its place for a live input, which has no length.
- **No formulas**, and a color is looked up by the value itself.
- **With no config**, every value is listed under its own name.

A config file runs programs, so one from somebody else is to be read first. **A
preset never runs anything.**

### The presets

There is one for each kind of receiver in the library. The classes of one kind
share it, because they are one receiver in C with several constructors:

| preset     | for                                             | what its receiver sends                                                                                                                                                                      | the screen                                                                 |
| ---------- | ----------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------- |
| `ccsds415` | `Ccsds415Receiver`, `Ccsds415Pool`              | the shared names, and `since`, `code_phase`, `carrier`                                                                                                                                       | as above                                                                   |
| `async`    | `AsyncDsssReceiver`, `AsyncDsssPool`            | the same. Its frame is the user's, or there is none                                                                                                                                          | the same lists and Signal panel, and one panel with all the frame's fields |
| `dsss`     | `DsssReceiver`                                  | `lock` (`searching`, `tracking`, `yes`), `cn0`, `doppler`, `code_rate`, `lock_metric`. No frames                                                                                             | one panel                                                                  |
| `burst`    | `DsssBurstReceiver`                             | `bursts`, `passed`, `failed`, and of the last burst `start` in seconds, `cn0`, `doppler`, `timing` in chips, `checks_ok`, `checks`, `repaired`                                               | bursts so far, and the last one. No lock: a burst is over when it is known |
| `mpsk`     | `MpskReceiver`, `MpskReceiverR`, `BpskReceiver` | `lock` (`yes`, `no`), `carrier_freq` in cycles per sample, `lock_metric`, `agc_gain` in dB. No frames and no C/N0. It doesn't know its sample rate, so a program that does can add `doppler` | one panel                                                                  |

All of `mpsk`:

```text
[preset]
about = M-PSK receiver without spreading
for   = MpskReceiver, MpskReceiverR, BpskReceiver

[screen]
title      = M-PSK receiver
? progress = {elapsed:.1f} / {length:.1f} s
! lost     = {input.lost:,} samples lost, {input.lost_ago:.0f} s ago
? behind   = {input.behind:.1f} s behind

[Signal]
Locked        = ● {lock}
Carrier       = {carrier_freq:+.6f} cycles/sample
Lock metric   = {lock_metric:.2f}
AGC gain      = {agc_gain:+.1f} dB
? Speed       = {speed:.1f} MSa/s
? Sample rate = {sample_rate:.1f} MSa/s

[colors]
lock = yes green, other yellow
```

And the two panels of `burst`:

```text
[Bursts]
Found        = {bursts:,}
Frames good  = {passed:,}
Frames bad   = {failed:,}

[Last burst]
Start        = {start:.3f} s
C/N0         = {cn0:.1f} dB-Hz
Doppler      = {doppler:+.1f} Hz
Timing error = {timing:+.2f} chips
Checks good  = {checks_ok} of {checks}
Repaired     = {repaired:,}
```

**What some receivers lack today.** Each is a small getter, and belongs to the
receiver:

- `DsssReceiver` reports only the search's C/N0 and Doppler. Both loops have the
    live values inside, so it gets a getter for each. It has no code phase here,
    because it doesn't count its samples.
- `DsssBurstReceiver` counts its bursts, but not how many passed. It gets two
    counts beside that one. A burst whose frame has no check counts as neither.
    Its frame's bits go to the program and not to the receiver, so the frame's
    fields are for the program to add.
- `async` can't name the fields of a frame that the user describes. So there is
    one more form, `{frame.*}`: every field with its name, a line for each. The
    console lists all names already when it has no config.

**How one is used**, in both forms of the console:

| what                | how                                                                  |
| ------------------- | -------------------------------------------------------------------- |
| watch with a preset | `doppler-console --preset mpsk`                                      |
| run and watch       | `layout = preset:mpsk` under `[screen]`, as above                    |
| inside a program    | `dp_console_start (live, "preset:mpsk", &why)`                       |
| see what there is   | `doppler-console --presets`, a line for each, from its `about`       |
| change one          | `doppler-console --print-preset mpsk > my.view`, then name `my.view` |

There is no search path and nothing that wins over something else: `preset:`
means the library's, and anything else is a file. A file with a `layout` has no
panels of its own. To change a preset, print it.

**One home, `native/src/console/presets/*.view`, and built into the library**
(recommended). Real files in the repository, which the build turns into texts in
`doppler::console`. So a preset is there in a program that links it, and in the
Windows zip, with no path to find, and it always fits the library it came with.
About 5 kB in all. Installed files could be read where they are, but printing one
does the same, and a second copy could be of another version.

### Its form

**Why not YAML or JSON:** YAML needs a library we don't have. JSON needs quotes
and commas on every line, and has no comments.

**In braces** stand five forms: `{name}`, `{name:.1f}`, `{name:+.1f}`, `{name:,}`
and `{name:x}` or `{name:04x}`. And `{frame.*}` stands on a line of its own. This
is recommended over `printf`'s own form, because a `%s` or `%n` in a file could
crash the program. The viewer never passes text from the file to `printf`.

## 4. The screen

**With one receiver there is no list of them**, and it is the screen as agreed,
78 columns wide. Only the list of frames takes the whole window. With more, the list stands on top and the selected one's panels
below. Ten receivers of a pool in 24 rows:

```text
 CCSDS 415 receiver pool                                   Updated 0 s ago
   Receiver   Locked      C/N0 dB-Hz  Doppler Hz  Code phase  Passed  Failed
 > pool rx.0  ● yes             44.9     +1234.5       412.7     128       0
   pool rx.1  ● yes             41.2      -310.2        88.0      97       2
   pool rx.2  ● refining           –      +812.0       701.3      31       0
   pool rx.3  ● yes             46.0     -1420.8      1002.6       4       0
   pool rx.4  ● idle               –           –           –      12       1
   pool rx.5  ● idle               –           –           –       0       0
   pool rx.6  ● idle               –           –           –       0       0
   pool rx.7  ● idle               –           –           –       0       0
   pool rx.8  ● idle               –           –           –       0       0
   pool rx.9  ● idle               –           –           –       0       0
 ┌ Signal ───────────────────────────┐┌ Last frame ─────────────────────────┐
 │ Locked                      ● yes ││ Sync word                      eb90 │
 │ C/N0                   44.9 dB-Hz ││ Version / spare               0 / 0 │
 │ Es/N0                     10.1 dB ││ Bypass / control command      0 / 0 │
 │ Doppler                +1234.5 Hz ││ Spacecraft / channel         42 / 1 │
 │ Speed                 480.1 MSa/s ││ Length             261 = 262 octets │
 │ Sample rate            11.0 MSa/s ││ Sequence                          7 │
 │ Frames passed CRC             128 ││ CRC                            a1f3 │
 │ Frames failed CRC               0 ││                                     │
 └───────────────────────────────────┘└─────────────────────────────────────┘
 ━━━━━━━━━━━━──────────── 12.3 / 20.0 s   ↑↓ select  ⏎ alone  s stop  q quit
```

Enter shows the selected one alone, with its frames:

```text
 pool rx.0 · CCSDS 415 receiver · 2.2 GHz                  Updated 0 s ago
 ┌ Signal ───────────────────────────┐┌ Last frame ─────────────────────────┐
 │ as above                          ││ as above                            │
 └───────────────────────────────────┘└─────────────────────────────────────┘
 ┌ Frames · the newest 3 of 130 ────────────────────────────────────────────┐
 │ Seq  CRC  Frame                                                          │
 │   7  ok   eb9014282a0105070f3a91c4…                                      │
 │   6  bad  eb9014282a010506b81c22e7…                                      │
 │   5  ok   eb9014282a0105057d0c5a13…                                      │
 └──────────────────────────────────────────────────────────────────────────┘
 ━━━━━━━━━━━━──────────── 12.3 / 20.0 s   ←→ move  ⏎ list  s stop  q quit
```

### The warning

Lost input stands **in the title line, white on red**, in the list and alone:

```text
 CCSDS 415 receiver · 2.2 GHz     1,284 samples lost, 3 s ago  Updated 0 s ago
```

- **The panels keep their eight rows**, and no row reads 0 for ever.
- **All receivers of a pool share one input**, so it is said once and not in each
    row. In a list of several programs, a `!` stands before the name of each row
    whose program has lost some, and the title line is the selected one's.
- **It stays until the next run.** What was lost is missing from the counts for
    good, and the time says how long ago it was.
- `behind` is no warning by itself. It stands at the bottom, in the place of the
    bar. How far behind is too far depends on the input's buffer, so any limit
    here would be a guess.

### What fits, and what changes

What does not fit goes from the bottom, the data first, and the last line says
so. A list longer than the window scrolls.

- **The head line counts nothing.** "3 locked of 10" would need the console to
    know what locked is, or one more form in braces. The column shows it.
- **The units are in the list's header**, for room. The code phase is in chips,
    and "chips" had no room beside it.
- **An idle receiver** keeps its row, with "–" for what it can't measure.
- **When one lets go of a signal and takes the next**, its row goes through
    `lost` or `idle` to `refining`, `since` starts again, and the last frame is
    emptied, so an old frame never stands beside a new signal. `passed` and
    `failed` go on: the receiver counts them over all its signals.

| when                     | what it shows                                                                  |
| ------------------------ | ------------------------------------------------------------------------------ |
| before the first message | the whole layout with "–", and `Waiting for values at <place>`                 |
| after a proper end       | the last values, and `Ended 12 s ago`                                          |
| after a crash or a stall | the last values, and `Updated 12 s ago`, counting up. No time limit decides it |
| after a new start        | the new values, and nothing old                                                |

Two differences with a server: it keeps nothing, so a viewer that starts after
the end sees no last values, where the file still has them. And the age counts
from a message's arrival, because two machines' clocks differ.

## 5. Starting and stopping

All programs start with `doppler-console`. **Start and stop belong to a
program.** A pool's controller gives its receivers their signals, so one of them
can't be started or stopped by hand; `s` on its row stops the pool, and the
bottom line says so.

| key               | what it does                                                      |
| ----------------- | ----------------------------------------------------------------- |
| `s`               | stops the selected row's program, or starts a new run of it       |
| `x`, `a`          | stops all, starts all                                             |
| `q` or one Ctrl+C | stops all that it started, at the same time, waits for them, ends |
| `k`               | only while one is stopping: ends it hard, without its report      |

One that fails or stops leaves the others running. One that was only watched
runs on. **Nothing is killed in silence:** the bottom line says
`Waiting for 2.8GHz to end, 5 s. k ends it without its report.`

**A clean stop** asks the program, which closes its capture and reports:

|                        | Linux                                      | macOS                          | Windows                                                        |
| ---------------------- | ------------------------------------------ | ------------------------------ | -------------------------------------------------------------- |
| asked with             | SIGINT                                     | SIGINT                         | Ctrl+Break                                                     |
| the viewer is killed   | the system sends them SIGINT: a clean stop | **nothing helps: they run on** | a job object ends them hard, and **the capture is not closed** |
| the terminal is closed | the viewer is told, and stops them         | the same                       | the same, in the about 5 s that Windows leaves                 |

- Each program is in a process group of its own, so the Ctrl+C pressed in the
    viewer doesn't reach it, and it is asked once. On Windows such a group gets
    no Ctrl+C at all, hence Ctrl+Break.
- **The whole group is asked**, and not only the program that the file names: a
    shell waits for what it runs and tells it nothing. When the viewer is killed,
    Linux signals only its own child, so there a script has to use `exec`.
- **The library's handler takes Ctrl+Break**
    ([dp_interrupt.c](https://github.com/doppler-dsp/doppler/blob/v0.96.0/native/src/dp_interrupt.c)),
    if the program asks for `SIGBREAK` as well as `SIGINT`. One that doesn't is
    ended by it at once. The guide has to say it.

**What a program prints** goes to `2.2GHz.log` beside the config file, anew for
each run, and never to the screen. After an error the log's last three lines
stand in place of the panels. At the end a line for each program names its log;
with a single program, all that it printed follows.

**Not chosen: start and stop as messages.** It would work from another machine,
but every program would need a command channel, and one that isn't running can't
be started with it. Over a server, anybody who reaches it could stop a receiver.
So over a server the viewer only watches.

## 6. Inside a program

```text
dp_console_t *con = dp_console_start (live, "preset:ccsds415", &why);

the loop, as before, until its end or dp_interrupted ()

dp_console_wait (con);     if the last values should stay until q
dp_console_stop (con);     the terminal is given back; then dp_live_destroy ()
```

`start` takes a preset or a file. It reads it first, and a mistake in it is a NULL and the sentence from
[section 8](#8-when-something-is-wrong). It then draws in a thread of its own.
The receiver's thread meets that thread nowhere: no lock, no wait.

- **`q`, one Ctrl+C, `SIGTERM` and a closed terminal ask the program to stop**,
    by the library's stop flag ([Ending a wait](io-termination.md)). The
    program's loop has to look at it and end cleanly by itself. `start` asks for
    the library's handler for that, and leaves it in place at the end. It must not use the library's stop guard:
    that would take away a handler that the program had asked for itself, and
    clear a stop that has already come.
- **A program that doesn't look at the flag** ends on the second `SIGTERM`, as it
    would have without a screen on the first. The drawing thread sees that by the
    handler's count since `start`, `dp_interrupt_signals ()`, gives the terminal
    back and lets the signal do what it always does.
- **A closed terminal is one request, however often its signal comes.** An
    interactive bash passes its `SIGHUP` on to its programs and then ends, and
    another comes for that. So it is not counted, and it never ends the program:
    one that is closing its files would lose them. A program that doesn't look at
    the flag runs on, until `SIGTERM` has come twice.
- **Ctrl+Z does nothing.** It would stop the receiver, and leave the screen behind.
- **`s`, `x` and `a` are not there**, and the bottom line doesn't show them. They
    come with `doppler-console` in step 3, whose callback starts and stops
    programs: that is its own, and not in the shared part.
- **The `[programs]` in the file are ignored here**, so one file serves both
    forms.
- **What the program prints meanwhile is not lost.** Printed over the screen, it
    would be gone at the next drawing, an error message too. So from `start` to
    `stop`, output that would go to the terminal goes to a file,
    in the folder the program started in, named after the preset or the screen
    file and the process (`ccsds415-4711.log`), so two of them don't share one. The
    bottom line says so when something has come. `stop` prints it and deletes the
    file. After a crash, or when the terminal was closed, it is still there. Output that already goes to a file or a pipe is left alone.
- **A call to `exit ()`** gives the terminal back and prints what was kept. A
    crash or `SIGKILL` doesn't, and the user types `reset`.

### A terminal that takes no output

The drawing thread is now in the receiver's process, so its end must have a
limit. **`dp_console_stop ()` waits about 1 s at most**, which is what closing a
connection to a frozen server takes already.

- **Linux and macOS:** the console opens the terminal anew for itself, in a mode
    where a write never waits. What finds no room is drawn later. So the thread
    never hangs, and `q` works even then. Only giving back the screen can take
    the second.
- **Windows** has no such mode, and selecting text in a console window is enough
    to hold up a write. `stop` then leaves the thread behind after the second. It
    owns what it uses, and touches nothing of the program's any more.

`stop` says by its return value that it gave up. The receiver runs at its speed
all the while. But what the program prints afterwards goes to the same terminal,
and waits there as in any program. On Windows a DLL has one more case: when
`exit ()` runs its last part, the system has already ended the drawing thread,
which may have held the console's lock. So there `stop` only tries the lock.

### What a screen costs

`validate_console_cost` pushes a group of 56,000 samples, 5.1 ms of signal, at
real time. The screen is up for one second and down for the next, 20 times each.
A push is timed with its live values. On an idle Apple Silicon Mac, in µs:

| receivers | screen | median | 99 % | worst | bytes a second |
| --------- | ------ | ------ | ---- | ----- | -------------- |
| 1         | no     | 148    | 402  | 738   | 0              |
| 1         | yes    | 149    | 384  | 808   | 6,982          |
| 10        | no     | 247    | 313  | 575   | 0              |
| 10        | yes    | 247    | 301  | 514   | 8,971          |

On an idle x86-64 Linux machine, in µs:

| receivers | screen | median | 99 % | worst | bytes a second |
| --------- | ------ | ------ | ---- | ----- | -------------- |
| 1         | no     | 119    | 230  | 366   | 0              |
| 1         | yes    | 120    | 231  | 368   | 3,441          |
| 10        | no     | 757    | 939  | 1,701 | 0              |
| 10        | yes    | 757    | 922  | 1,721 | 9,005          |

- **The screen costs at most 2.4 µs a push in the median**, of the 5.1 ms that a push
    lasts. The worst pushes are about the same with it and without.
- The median of one receiver differs from run to run on x86-64: 174 µs in another
    run, again the same with the screen and without.
- **With a stuck terminal** on the Mac, 424 messages were set and sent in three seconds, and
    the longest took 0.22 ms. `dp_console_stop ()` then took 1.05 s. On x86-64 it was
    0.06 ms and 1.00 s.
- It sends the terminal about 9 kB a second, which a slow ssh line takes too.
- **On a Windows 11 ARM64 machine** the medians were the same within 2.4 µs for one
    receiver (104 to 111 µs) and within 1 µs for ten (654 to 683 µs), in three
    runs. It had other work at the same time, 8 % of its processors. In one of the
    three the worst push of ten receivers took 9.7 ms with the screen, and 3.1 and
    1.9 ms in the others. Why is **not known**. With a stuck terminal the longest
    send took 1.0 ms and the stop 1.0 s.

### Where it is installed

**A library of its own, `doppler::console`, with one public header.** The core
doesn't grow for those who never draw, and no program gets a terminal it didn't
ask for. It is packaged as `doppler::stream` is: in the runtime and development
packages, the tarballs and the zips, shared and static.

| what                | links to                                                      |
| ------------------- | ------------------------------------------------------------- |
| `dp_live`           | it is in the core                                             |
| `doppler::console`  | the core; threads on Linux. Nothing more on macOS and Windows |
| `nats://` in either | `doppler::stream` as well, which brings `ws2_32` on Windows   |
| `doppler-console`   | all of it, statically, as `wfmgen` is today                   |

A program links either the shared or the static form of all of them. With a
mixture it would have two stop flags, and `q` would set the wrong one.

## 7. The code

**Home:** the shared part is `native/src/console`, tested without a terminal.
`doppler-console` is in `native/src/app`, like `wfmgen`: a small `main` that uses
it, and adds the starting of programs. It is installed with the `tools`
component, so it is in the `doppler-dsp-tools` rpm and deb, the tarballs and the
Windows zips.
`wfmgen` has the NATS client linked in already, so nothing new comes in. I
expect it to add less than 1 MB.

**Drawing** is plain escape codes: text, borders and a few colors, put together
in memory and written at once.

| in the library                                                   | lines | left out                                          |
| ---------------------------------------------------------------- | ----- | ------------------------------------------------- |
| the window's size, asked before each redraw                      | 20    | a redraw at the very moment of a change           |
| keys, without waiting for one                                    | 70    | the mouse, a config of keys                       |
| columns of UTF-8 text; borders are placed by column number       | 25    | double-width characters such as Chinese and emoji |
| the second screen, and giving the terminal back at every end     | 50    | a crash or a kill: there the user types `reset`   |
| Windows' console: escape codes and UTF-8 on, and put back        | 40    | consoles older than Windows 10                    |
| list, panels, what fits                                          | 160   |                                                   |
| config file and the forms in braces                              | 200   |                                                   |
| reading the messages                                             | 80    |                                                   |
| presets: into the library, by name; `?` and `{frame.*}`          | 85    |                                                   |
| the warning in the title line and the list; forms of the message | 35    |                                                   |
| the calls, the thread, the callback                              | 120   |                                                   |
| writing without waiting, and the limit at the end                | 60    |                                                   |
| what the program prints meanwhile, kept and given back           | 40    |                                                   |
| **in `doppler-console` only**                                    |       |                                                   |
| starting a program, asking it, and what became of it             | 200   | the library has nothing for this yet              |
| states and logs                                                  | 150   |                                                   |
| `--preset`, `--presets`, `--print-preset`                        | 30    |                                                   |

That is about 985 lines in the library and 380 in the program. Being usable
inside a program is 220 of them. `dp_live` with its two calls is about 480. The
tests come on top. Those for starting programs need only a small program that
stops, doesn't stop, or fails.

**Of the [lifecycle](../dev/contributing/adding-algorithms.md#the-card)** the
console owes, as a public part with no Python class: this page, the header with
its examples, C tests seen to fail, a report that its promises are measured in,
a C example, a benchmark (a push with and without a screen) and a guide. It has
no state to save and no probes. `dp_live` owes the same on its own.

[spectrum_analyzer.c](https://github.com/doppler-dsp/doppler/blob/v0.96.0/native/examples/spectrum_analyzer.c)
draws in C too, but it only clears the screen and prints plain ASCII. The two
share the library's stop handler and no more.

## 8. When something is wrong

The config is read before the display starts. These are printed on the normal
screen, and the program exits with 1:

| what                       | the sentence                                                                                                                     |
| -------------------------- | -------------------------------------------------------------------------------------------------------------------------------- |
| no such file               | `error: there is no my.view. Give a screen file, or none to see every value.`                                                    |
| no such preset             | `error: there is no preset "mpks". There are: async, burst, ccsds415, dsss, mpsk.`                                               |
| a layout and panels        | `error: my.view, line 7: a file with "layout" has no panels of its own. Print the preset and change it.`                         |
| a line it can't read       | `error: my.view, line 5: expected "label = text {value}", a "[panel]" or a comment that starts with #.`                          |
| a format it can't read     | `error: my.view, line 5: "{cn0:.1g}": use .1f, +.1f, a comma, x or 04x.`                                                         |
| a program that isn't there | `error: my.view, line 2: there is no ./ccsds415 in <folder>. Build it, or correct the path.`                                     |
| a server that isn't there  | `error: no server at nats://host:4222. Start nats-server there, or leave out the address to use the shared file.`                |
| a file that is not ours    | `error: notes.txt is not a live view's file. Give another path.`                                                                 |
| no terminal                | `error: this is not a terminal. Use --once to print the screen one time.`                                                        |
| another release            | `error: this receiver is from doppler 1.4.0, and doppler-console 1.2.0 can't read its values. Install the same version of both.` |

Three can only be known once values arrive. They stand on the last line, and the
value shows "–":

| what                      | the sentence                                                                      |
| ------------------------- | --------------------------------------------------------------------------------- |
| a value nobody sends      | `my.view, line 5: there is no value "cno". The program sends: carrier, cn0, ...`  |
| a group nobody sends      | `my.view, line 5: there is no group "fram". The program sends: carrier, cn0, ...` |
| a format for another type | `my.view, line 5: "lock" is a text, and .1f is for numbers.`                      |

The publishing program never stops because of its display. It counts the
messages that found no room, and says so at its end. Control characters in a
text are taken out, so a message can't drive the terminal.

## 9. The first users, and the tests

**The 415 C++ project shows the form inside first**, because it is the shorter
for a user: one program, and nothing to start it with. The steps are
`install-deps` and then its target `tui`, which is `ccsds415 --console`. That does
what `ccsds415-tui` did: one carrier after the other, at real time. It links
`doppler::console-static`, and `install-deps` installs nothing more than today.

In Visual Studio it is a program that the project builds, and can be a startup
item. Its README names the setting that adds `--console`, which is **not
checked** in Visual Studio itself.

**The project ships no screen of its own.** It uses the preset.

Its target `console` is `doppler-console build/carriers.view`, with both carriers
side by side, each started and stopped on its own. That one needs
`doppler-dsp-tools` on Linux, which the project's `install-deps.sh` installs.

- **It lost** `tui.cpp` (472 lines), FTXUI with its package from EPEL and its
    build on Windows, and three checks of FTXUI's terminal (410 lines).
- **It has a clean stop**: Ctrl+C ends the run, and the table says when.
- **Its capture is behind `--telemetry`, off by default**, with the same two
    rates. Its target `plot` runs the program with the full one and then draws,
    because the plot shows every symbol. So `run` and `tui` write no capture.
- **It has `--continuous`**, wfmgen's name: one run with one receiver, until
    stopped. The Doppler is constant there, because a ramp would leave the
    receiver's range. The generator keeps a source's data in memory, 2.4 kB for
    a second of signal, so the signal is an hour, repeated: where it starts
    again the receiver loses it and finds it again.

**The pool example**, `async_dsss_pool_demo.c`, has `--console` in the same way,
which also holds it to real time. Without it, it is as it was, and so are its
printed lines, which are compared with its Python twin's.

**Tests.** One set runs over all three ways, inside, file and server, on Linux,
macOS and Windows, and each is shown to fail once:

- **a made-up receiver**, with names nobody has thought of, in a list and in
    panels, by the unchanged console;
- **every preset, read and drawn with its receiver's real message.** A name that
    the receiver doesn't send is red, unless it has a `?`, and those are sent too
    in this test;
- **every receiver class has a preset:** the public Python classes named
    `...Receiver`, `...ReceiverR` or `...Pool` against the `for` lines, both ways.
    Until all presets are there, the missing ones are in a list that only shrinks;
- **no name in the console's source:** the names are taken from messages that the
    receivers sent, and none of them may be a text in its code. The presets are files
    and not part of that;
- every value and frame field against what was sent, for a receiver and
    for a pool, from the same screen file;
- `code_phase` against the scene's true phase, for each emitter, with pushes of
    different lengths and a code period that is not a whole number of samples:
    the same value each way, and no jump where refining becomes tracking;
- a viewer that starts late; either side first; either side again; old values
    shown as old;
- a pool receiver that lets go of one signal and takes the next;
- lost input: a full ring, a frame missing from a stream, a sender that starts
    again and a frame that comes twice, each against the true count; no warning at
    0, and no value from a program that can't know;
- a message of every form there has been, one of a form still to come, and one
    with a value and an item that nobody knows;
- ten items with the largest frame, and a message over the limit;
- two programs, one stopped or crashed while the other runs on.

Further: a writer and a reader of the file at full speed, and a writer killed in
mid-write; a server that is frozen, gone and back; a screen inside and one
outside at once; what the program printed meanwhile, whole at the end;
`dp_console_stop ()` with a stuck terminal, within its second; the terminal as it
was, after every end; the thread sanitizer; the C/N0 against the scene's,
and against the probe; a stop of one and of all, with the capture whole after it
and nothing left running.

**To be measured:** the time of a push with a
screen inside, for one receiver and for ten, median and worst, each way.

CI needs a NATS server on all three systems for this. Its macOS job has none.

### The order of work

Each step is the receiver's function, its getters, its preset and its tests
together. Lines are estimates, without tests:

| step | what                                                                         | lines                   |
| ---- | ---------------------------------------------------------------------------- | ----------------------- |
| 1    | `dp_live`, with `AsyncDsssReceiver`, the pool and the C/N0 getter            | 480                     |
| 2    | the console inside a program, with `ccsds415` and `async`, and both examples | 985, and 110 in presets |
| 3    | `doppler-console`                                                            | 380                     |
| 4    | the NATS server, and the count of a stream's gaps                            | 120                     |
| 5    | `mpsk`                                                                       | 15, and a preset of 20  |
| 6    | `dsss`, with two getters                                                     | 40, and a preset of 25  |
| 7    | `burst`, with two counts                                                     | 60, and a preset of 30  |

`ccsds415-tui` went with step 2.

## 10. Decided

1. **What a program prints while its own screen is up** is kept in a file and
    printed at the end. So the library redirects the output of somebody else's
    program. Letting it be lost would hide errors.
1. **All programs start at once**, and not at a first key.
1. **Programs left running on macOS** when the viewer is killed: accepted, and the
    guide says so.
1. **A server that isn't there when a receiver starts:** one warning, and it goes
    on trying.
1. **The forms in braces** are the five, and not `printf`'s.
1. **Lost input is a warning in the title line**, and not a ninth row.
1. **The shared names** are those of [section 1](#the-names). They are hard to
    change later, because screen files use them.
1. **Presets are built into the library**, and not installed as files.
1. **Python's binding for publishing** is a step of its own, after the C part.
