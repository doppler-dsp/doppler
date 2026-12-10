- **`make bench GROUP=<name>` and `make bench ROW='<row id>'` run a part of the suite; every benchmark belongs to one group in `benchmarks/groups.toml`.**
    A group narrows both sides: the C side by component, and a Python selection to its files, through jm's file filter ([#3649](https://github.com/doppler-dsp/doppler/issues/3649), [just-makeit#3047](https://github.com/just-buildit/just-makeit/issues/3047)). A ROW still runs its whole component or file until jm has a row filter.

`make bench-interleaved VERSION=X.Y.Z GROUP=<g> MACHINE=<box>` measures one group and writes its fragment under `build/bench-runs/<ver>/<g>/`, naming the group, box, commit, compiler and interpreter, with no hostname. `make bench-assemble` joins the fragments into one set.
