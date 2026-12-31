- **`Writer.write()` lets other Python threads run**, and refuses a second call
    made meanwhile on the same `Writer` with `RuntimeError`. To a named pipe it
    keeps nothing back, so the reader has every sample when it returns.
