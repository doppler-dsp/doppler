- **The Windows debug preset builds with an ordinary Python.** Linking the
    extensions asked for Python's debug library, `python313_d.lib`, which a
    normal installation does not have. The preset now uses the C runtime that
    Python uses, and the code is still built for debugging.
