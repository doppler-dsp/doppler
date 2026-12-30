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

Built into libdoppler_stream: src/crypto.c. The signing code there is taken from TweetNaCl, which describes itself as a self-contained public-domain C library. Function secure_memzero() at crypto.c:467 is marked by upstream nats.c as derived from libsodium's sodium_memzero; libsodium's ISC notice is carried below as an embedded license. Not built: src/stan/ (NATS Streaming is off, so protobuf-c is not linked), TLS and libsodium. Upstream ships no NOTICE file at this revision. The doc/ directory of upstream is not vendored. READ AGAIN ON EVERY UPGRADE: native/src/stream/stream_nats.c (nats_put, nats_write_out) writes to a full socket itself, with nats.c's internals, and refuses to compile against any other version. It relies on natsConnection's mu, bw, usePending and sockCtx (fd, fdActive, ssl), on the natsBuf_* functions and natsConn_bufferWrite, on natsMutex_TryLock being recursive for its owner, and on how the publish path, natsConn_bufferFlush and _processOpError use them.
