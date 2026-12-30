---
description: "Random bytes and whole numbers for a test: the same for a seed in C, C++ and Python, on every machine."
---

# Random test data

A test needs a payload to send, and often a few numbers that differ from one
run to the next. `random_bytes` and `random_ints` make both from a seed, and a
seed gives the same data in C, C++ and Python, on every machine: a C receiver
can be checked against a frame that Python sent.

```python
from doppler.util import random_bytes, random_ints

payload = random_bytes(223)  # 223 bytes, 0 to 255
other = random_bytes(223, seed=2)  # 223 others

lengths = random_ints(5, 1, 1000)  # five frame lengths, 1 and 1000 included
print(lengths.tolist())
```

```text
[105, 728, 123, 599, 590]
```

The same five lengths in C:

```c
#include <doppler/util/util_core.h>
#include <stdio.h>

int
main (void)
{
  uint8_t payload[223];
  dp_random_bytes (sizeof payload, 1, payload);

  int64_t     length[5];
  const char *why;
  if (!dp_random_ints (5, 1, 1000, 1, length, &why))
    {
      fprintf (stderr, "%s\n", why);
      return 1;
    }
  for (int i = 0; i < 5; i++)
    printf ("%lld\n", (long long)length[i]);
  return length[0] == 105 ? 0 : 1;
}
```

- **Data for every frame.** Give frame `i` the seed `seed + i`. Neighboring
    seeds give unrelated data, and any frame can be made again without the
    ones before it. One seed does for a frame's payload and its length:
    `random_bytes` and `random_ints` draw unrelated data from it.
- **Bits.** `random_ints(n, 0, 1)` gives one bit in each number, and
    `np.unpackbits(random_bytes(n))` gives eight from each byte.
- **Every number is equally likely.** A draw outside the range is drawn
    again, never wrapped into it, so no length comes up more often.
- **What is refused.** `low` above `high`, and no numbers at all: a
    `ValueError` with the reason in Python, a return of 0 and the reason in C.

Not for keys or passwords: whoever knows the seed has the data.

For noise use [`AWGN`][doppler.source.AWGN]. For a bit sequence that a
receiver makes again by itself, use [`PN`][doppler.wfm.PN].
