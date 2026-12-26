---
description: "Move a C program to the prefixed names: every public name starts with dp_ or DP_, and one script changes a program that used the old ones"
---

# Moving to the Prefixed C Names

<p class="github-only">
GitHub shows this page without the code it includes.
<a href="https://doppler-dsp.github.io/doppler/guide/c-names/">Read it on the documentation site</a>.
</p>

Every macro, type, enum value and function in doppler's C headers starts
with `dp_` or `DP_`. Up to version 0.93 many did not, so a program's own
`CF32` could collide with ours. A program written against those versions
needs the new names, and one script changes it.

## Change your program

**1. Get the script.** It is two files, the script and its table of names,
and needs Python 3.9 or later and nothing else. They come with the first
release that has the new names, the one after 0.93; the archive of an older
release does not hold them. Put them in a folder of their own:

<!-- doc-version:start -->

<!-- docs-snippet: no-exec=downloads the release tarball -->

```sh
mkdir -p doppler-rename
curl -fsSL https://github.com/doppler-dsp/doppler/archive/refs/tags/v0.94.0.tar.gz \
  | tar -xz --strip-components=2 -C doppler-rename \
    doppler-0.94.0/scripts/rename_prefix.py \
    doppler-0.94.0/scripts/prefix-names.txt
```

<!-- doc-version:end -->

**2. Commit your program**, so that `git diff` shows what the script did.

**3. Look.** This changes nothing. It prints how many places it would change,
and the places it leaves for you:

<!-- docs-snippet: skip=its script is the one step 1 downloads; test_rename_prefix_gate.py runs this on the program below -->

```sh
python3 doppler-rename/rename_prefix.py ~/my-program
```

**4. Write:**

<!-- docs-snippet: skip=its script is the one step 1 downloads; test_rename_prefix_gate.py runs this on the program below -->

```sh
python3 doppler-rename/rename_prefix.py ~/my-program --write
```

**5. Rebuild** against the new headers. Running the script again changes
nothing.

**To undo it**, use your version control: `git restore .` in your program
puts back what you committed in step 2.

## An example

A program written against 0.93, `~/my-program/main.c`:

<!-- docs-snippet: skip=the old names, which the headers no longer have; test_rename_prefix_gate.py renames and builds it -->

```c
#include <doppler/farrow/farrow_core.h>
#include <stdio.h>

int
main (void)
{
  dp_farrow_state_t f;
  farrow_init (&f, FARROW_LINEAR);
  for (int i = 0; i < 4; i++)
    farrow_push (&f, (float)i);
  float y = crealf (farrow_eval (&f, 0.5f)); /* halfway from 1 to 2 */
  printf ("farrow_eval: %.1f\n", y);
  return y == 1.5f ? 0 : 1;
}
```

Step 3 prints:

```text
READ THESE (not changed):
  main.c:12: C string: farrow_eval
rename_prefix: would change 4 place(s) in 1 file(s)
```

After step 4 the program builds, and these lines are different:

```diff
-  farrow_init (&f, FARROW_LINEAR);
+  dp_farrow_init (&f, DP_FARROW_LINEAR);
   for (int i = 0; i < 4; i++)
-    farrow_push (&f, (float)i);
-  float y = crealf (farrow_eval (&f, 0.5f)); /* halfway from 1 to 2 */
+    dp_farrow_push (&f, (float)i);
+  float y = crealf (dp_farrow_eval (&f, 0.5f)); /* halfway from 1 to 2 */
```

## What it changes

- **C and C++:** names in code and in comments. The path of an `#include`
    stays, because no header was renamed.
- **Python:** names in comments and strings, such as a docstring or a
    `cffi` declaration, never code.
- **Rust:** names in comments.
- **Everything else**, such as CMake files and Markdown: names anywhere in
    the text. `CF32` and the other sample formats change only in a Markdown
    block marked `c`, because they are also words.

In a git repository it reads the tracked files, so `git add` a new file
first. It leaves `vendor/` and `build/` alone.

## What it leaves for you

These are listed under `READ THESE`:

- **A name in a C or Rust string**, or the start of a family of names there
    (`RC_STAGE_%s`). It is data to your program, so only you know whether it
    means doppler's.
- **A name a macro pastes together**, such as `RC_STAGE_##x`. Change the
    piece, here to `DP_RC_STAGE_##x`.
- **A name in Python or Rust code.** That is a name of your own, unless it
    is a Rust binding you wrote for one of doppler's.

**If your program has its own `CF32`**, or another name in the table, the
script cannot tell it from doppler's and renames it too. The diff shows it.
Give the name to `--except` to leave it alone, and change the places that
mean doppler's by hand:

<!-- docs-snippet: skip=its script is the one step 1 downloads, and it runs on the reader's own program -->

```sh
python3 doppler-rename/rename_prefix.py ~/my-program --write --except CF32
```

## What it refuses

It writes nothing, and says why, when your program already uses one of the
new names for something else. Rename yours first, or leave the old name for
later with `--except`.

## What did not change

- **What the library does.** Every function takes the same arguments and
    gives the same output.
- **The functions the library exports.** They had the prefix already. The
    functions that changed are inline ones, which are compiled into your
    program.
- **The Python API.**
- **Saved state.** A blob an object wrote with 0.93 still loads. The one
    exception is a saved waveform `Plan`: the first load rebuilds it from its
    spec, which takes longer, and gives the same plan.
- **`DOPPLER_H`**, the include guard of `doppler.h`, and the guard
    `DOPPLER_CLIB_COMMON_H`.

## Headers that are no longer installed

The 11 headers named `*_private.h` were installed up to 0.93 and are not
any more. They hold the insides of an object, no public header includes one,
and the shared library exports nothing they declare. A program that included
one has to use the object's public header.

## Every name

The old name, then the new one. For all but five the new name is the old one
with `dp_` or `DP_` in front: `syncword_hit_t` is `dp_syncword_result_t`,
`dll_set_inc` is `dp_dll_apply_inc`, and
`DECLARE_DP_BUFFER`, `DECLARE_DP_BUFFER_VIEW` and `DECLARE_DP_BUFFER_FRAMES`
begin with `DP_DECLARE_BUFFER`. The list is the table the script reads.

```text
--8<-- "scripts/prefix-names.txt"
```
