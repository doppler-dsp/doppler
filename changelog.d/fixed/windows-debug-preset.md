- **A Windows debug build links with an ordinary Python.** Building the
    extensions in `Debug` asked for Python's debug library, `python313_d.lib`,
    which a normal installation does not have. The build now takes the C runtime
    that Python uses, and the code is still built for debugging.
