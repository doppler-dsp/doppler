# Vendored nats.c

Generated from `vendor/components.toml` by `scripts/vendor_notices.py`. Do not edit by hand.

- **Upstream:** https://github.com/nats-io/nats.c
- **Revision:** v3.9.3 (6367f6ef)
- **License:** `Apache-2.0`
- **License text:** `vendor/nats.c/LICENSE`
- **Built by:** `native/src/stream/CMakeLists.txt` (module stream)

## Local changes

- `vendor/nats.c/CMakeLists.txt` lines 3-6: project(cnats LANGUAGES C): configuring never probes for a C++ compiler; nats.c compiles no C++

## Notes

Built into libdoppler_stream: src/crypto.c. Its TweetNaCl-derived signing code is public domain (TweetNaCl describes itself as a self-contained public-domain C library). Its natsCrypto secure_memzero() has a four-line zeroing loop, marked as derived from libsodium's sodium_memzero (ISC); that is not a substantial portion of libsodium, so no ISC notice is carried. Not built: src/stan/ (NATS Streaming is off, protobuf-c is not linked), TLS and libsodium. Upstream ships no NOTICE file at this revision. The doc/ directory of upstream is not vendored.
