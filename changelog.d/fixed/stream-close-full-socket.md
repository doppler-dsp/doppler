- **Closing a stream socket no longer hangs when the server has stopped
    reading.** With the connection's socket full, `close()` and every
    `dp_*_destroy()` waited for as long as the server did, on a `Publisher` as
    well as a `Pull`. They now give up after 1 s, and Python warns with a
    `RuntimeWarning`. A close that works costs about 40 µs more, once per
    socket.
    [Closing a socket](docs/guide/streaming.md#closing-a-socket-from-another-thread)
    says what can be lost.
