- **`doppler-specan --web` keeps up with a live stream.** It read one block
    per frame it drew, 0.123 MSa/s at full span. On yoga-mini (x86), a
    synthetic 2.4 MSa/s stream was 19.0 s behind after 20 s, and memory grew
    4.4 MB/s. Both displays now share one loop that never waits for drawing:
    they show the newest frame and drop the rest. Every page sees the same
    stream, and settings change only between steps. `POST /tune` now answers
    once its change is applied, or says it wasn't if the server is stopping.
    SIGTERM closes the source, unless a read is still running. A step error
    that keeps repeating is logged once a minute. See
    [the design page](docs/design/specan.md).
