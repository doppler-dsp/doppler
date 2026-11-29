- **apt now rides out a mirror outage, and a failed index fetch fails the
    update.** `Acquire::Retries` is derived from an observed outage floor
    of 104 s: 8 retries at apt's 30 s backoff cap cover 121 s. The old
    value of 3 was apt's own default and covered 7 s. The new
    `APT::Update::Error-Mode=any` stops `apt-get update` exiting 0 with a
    `W:` line. Buster's apt 1.8 has neither feature, so
    `Dockerfile.glibc228` runs its update in a bounded loop that reads the
    same values. `make lint-apt-stall` holds the derivation, both lists
    and every literal copy (#3452).
