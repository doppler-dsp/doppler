---
description: "where doppler's vendored third-party code is declared, what each artifact must carry for it, and how the SPDX expression on each wheel and sdist is derived from what the artifact contains"
---

# Third-party notices — one declaration, per artifact

Phase 1 of the #3753 license work. It records what our use of each vendored
component requires under its license text and the packaging specs, and the
one declaration that every notice, README, gate and expression derives from.
No code is in this page.

## 1. The rule

Each artifact must carry what its own contents require. A component that the
artifact does not contain adds no obligation to it. The expression on a
distribution names the licenses of the code that distribution contains
(PEP 639's Setuptools example puts vendored licenses into the expression:
`MIT AND (Apache-2.0 OR BSD-2-Clause)`).

## 2. The components

Every row was read from the vendored tree, the upstream repository at the
revision named, or the SPDX list. "Local change" lists what differs from
that revision.

| component        | upstream, revision                                                                                                 | SPDX                                    | notice carried as                                                                      | local change                                                                                                                  |
| ---------------- | ------------------------------------------------------------------------------------------------------------------ | --------------------------------------- | -------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------- |
| cJSON            | `vendor/cjson/LICENSE` (MIT)                                                                                       | MIT                                     | license file                                                                           | none checked                                                                                                                  |
| nats.c 3.9.3     | upstream tag `v3.9.3` (`6367f6ef`); no NOTICE file upstream at that tag                                            | Apache-2.0                              | `vendor/nats.c/LICENSE`, byte-identical to upstream                                    | `CMakeLists.txt:3-6`: `project(cnats LANGUAGES C)` with its comment. The `doc/` directory is absent; recorded, no notice owed |
| pocketfft `.c`   | upstream `pocketfft.c` at `c314ef4` (2018-11-13), unchanged to master                                              | BSD-3-Clause                            | the header line points at `LICENSE.md`, which is carried                               | include line `#include "pocketfft/pocketfft_c99.h"` plus its `doppler:` comment                                               |
| pocketfft `.h`   | upstream `pocketfft.h` at master `81d171a` (2019-05-10)                                                            | BSD-3-Clause                            | as above                                                                               | none at `81d171a`; `cfft_length` and `rfft_length` are upstream                                                               |
| pffft `.c`, `.h` | Pommier's repository (`bitbucket.org/jpommier/pffft`), revision `09796885` (2026-01-05); both files byte-identical | `LicenseRef-pffft-FFTPACK-UCAR`, see §3 | the inline notice, `pffft.c` lines 1-45, which upstream ships as its only license text | none (byte match)                                                                                                             |

Two facts that change the plan, both checked:

- pffft's upstream has no LICENSE file at any revision (`git log --all` on
    the names `licen`, `copying`, `notice`), and its README calls the terms
    "BSD-like". The inline notice is therefore the license text, and we carry it.
- The item 8 branch (`ffb1d1542` and later) adds local changes to pocketfft:
    `pocketfft_cpass.inc`, a four-float instantiation, and `cfft4_*`
    declarations in the `.h`. The declaration is written against the state of
    whichever of #3753 and item 8 lands second.

## 3. The SPDX identifier for pffft

The inline notice was compared to SPDX's BSD-3-Clause text, using SPDX's own
text (`json/details/BSD-3-Clause.json`) and whitespace-normalized diffs.

- **pocketfft `LICENSE.md` matches.** The only differences are the replaceable
    holder and year (`(C) 2010-2018 Max-Planck-Society`), and the bullet
    numbering, which the matching guidelines ignore. Clause 3 and the warranty
    paragraph are verbatim. **Decision: `BSD-3-Clause`.**
- **pffft's inline notice does not match.** Its clause 3 names NCAR's
    Computational and Information Systems Laboratory, the University Corporation
    for Atmospheric Research, and "its sponsors or contributors": a list of
    entities, where the template has one holder slot. Its warranty and liability
    paragraph is worded differently ("WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED" against "AND ANY EXPRESS OR IMPLIED WARRANTIES"), and its liability
    list is longer. The SPDX matching guidelines allow replaceable names and
    holder wording, but not extra or altered clauses, so this is not a match.
- **SPDX has a near id, `UCAR`, and it is the wrong text.** It is the
    Unidata UDUNITS license (2014): it has a patent-termination clause that
    pffft's notice lacks, and a different clause 3. It is not this text.
- **Decision: `LicenseRef-pffft-FFTPACK-UCAR`**, with the full inline notice
    in `THIRD_PARTY_NOTICES`. PEP 639 permits `LicenseRef-[idstring]` in a
    License-Expression, and just-buildit 0.8.0 passes an SPDX expression through
    without checking its identifiers (`just_buildit/_meta.py`). So doppler
    validates the expression itself: the built-artifact check
    (`scripts/check_artifact_licenses.py`) runs
    `packaging.licenses.canonicalize_license_expression`, the function
    `packaging.metadata` calls for `License-Expression`. PyPI's metadata path
    imports `packaging.metadata` (`pypa/warehouse`, `warehouse/forklift/metadata.py`),
    so the acceptance check is the same function, at the `packaging` version
    PyPI runs (not pinned here). Measured: it accepts the expression in §4 and
    refuses `BSD-3-Clauss`.
- **Release checklist, the user's decision:** uploading a built artifact to
    the TEST index before a release is the end-to-end proof that PyPI accepts
    it. It is not run by this change; the user decides whether it joins the
    release checklist.

## 4. The expression, and what varies per artifact

The full-featured expression, for a build that contains every component:

```
MIT AND Apache-2.0 AND BSD-3-Clause AND LicenseRef-pffft-FFTPACK-UCAR
```

It is derived, not written by hand: the generator takes the components the
artifact contains and emits their identifiers in the declaration's order.
What changes it:

- **A build without the stream module** has no nats.c. Its expression, and its
    `THIRD_PARTY_NOTICES`, drop Apache-2.0 and the nats.c entry. The gate reads
    the same option that CMake uses to decide whether nats.c is compiled.
- **A build without wfmcompose** drops cJSON (MIT) if cJSON is compiled only
    there. The declaration records which option gates each component; the gate
    checks that the option matches the build.
- **The Rust crate** compiles none of the vendored code. It links a
    `libdoppler` built elsewhere, so its package carries its own MIT `LICENSE`
    and no vendored notices. A binary built against it carries what that
    `libdoppler` carries; its distributor owes that notice, not the crate.
- **The sdist** contains every component's source, so its expression is the
    full one, and it carries the same `THIRD_PARTY_NOTICES`.
- **Each platform's wheel** may differ if its contents do. The built-wheel
    check (§6) runs on every platform wheel we build here, and each one's
    License-Expression is checked against what its own contents contain.

## 5. The declaration

One file, `vendor/components.toml`. Each entry carries:

- `name`, `upstream` (URL), `revision` (a tag or a commit), `spdx` (an SPDX id
    or a `LicenseRef-`);
- `license_file` (a path) or `license_source` (a file and line range, for an
    inline notice);
- `local_changes` (a list, each with a path, a line range and a reason);
- `gated_by` (the build option that decides whether the component is compiled,
    or `always`).

The derived outputs:

- `THIRD_PARTY_NOTICES`, generated, one section per component that the
    artifact contains;
- each `vendor/<name>/README.md`, regenerated from the entry. The implementer's
    README for pocketfft (`ffb1d1542`) is replaced by this output once the
    generator exists, and says the same facts until then;
- the expression, generated from the `spdx` values of the components an
    artifact contains.

## 6. Gates

- **Vendor gate** (`make lint`): every `vendor/*` directory must have an entry,
    and every entry must have a vendor directory. The gate also checks that each
    vendored source's license header names the declared SPDX id, by grep, and
    that its listed license file or source range exists. Shrink-only for any
    noisy header.
    **Sabotage:** delete one license from a declared entry, and the gate goes red.
- **Built-artifact check** (`make` target, run in CI): unzips the built wheel
    and sdist, and finds `THIRD_PARTY_NOTICES` and `LICENSE` in
    `dist-info/licenses/`, plus the License-Expression and License-File lines.
    **Sabotage:** remove `THIRD_PARTY_NOTICES` from `license-files`, and it goes
    red. This check has an execution home in CI, which is part of the gate.
- **C install and CPack**: the install tree and the tgz carry `LICENSE` and
    `THIRD_PARTY_NOTICES`. vcpkg's `FILE_LIST` names both.

## 7. Landing order

1. **Doppler side, no backend:** the declaration, the generator, the vendor
    gate with its sabotage, the CMake/CPack/vcpkg install of both files, the
    Rust crate's `LICENSE`, the docs statement that static consumers carry the
    notices. Remove the dead `pocketfft_cxx` link in `ffi/rust/build.rs:17-32`
    in its own commit, after checking that nothing builds through it.
1. **Built-artifact checks** for every type this box can build.
1. **Wheel stage:** `license = "MIT AND Apache-2.0 AND BSD-3-Clause AND LicenseRef-pffft-FFTPACK-UCAR"`, `license-files = ["LICENSE", "THIRD_PARTY_NOTICES"]`, drop the classifier, `just-buildit>=0.8.0` in
    `pyproject.toml:13` with a comment naming #135/#136. Can ride with stage 1
    or follow it; this page's choice is **to follow**, so stage 1 lands on its
    own.
1. **Docker images:** in scope only if the workflows publish them. Not yet
    checked; stage 4 waits for that.

## 8. Stage 1, present state

Built in `~/doppler-wt-3753` on `license-notices`, from `origin/main`:

- `vendor/components.toml`: the one declaration, four components, with
    their local changes. cJSON's three local patches (a NULL guard and two
    nesting-depth limits in `cJSON.c`) are recorded: its README calls the copy
    "drop-in", and that is wrong.
- `vendor/pocketfft/LICENSE.md`: upstream's file at `81d171a`. The header
    pointed to it and it was missing; it is now present.
- `THIRD_PARTY_NOTICES`: generated by `scripts/vendor_notices.py --write`
    (`make vendor-notices-write`) from the declaration; never hand-edited.
- `make vendor-notices-check`: the vendor gate, in `GATES_DEPS` so it runs in
    `make lint`. It checks the SPDX ids with the canonicalizer, the license texts
    and line ranges, each header family against the declared family, each
    `compiled_by` file, and the reverse (an undeclared `vendor/` directory).
- `make check-artifact-licenses WHEELS=... SDIST=...`: the built-artifact
    check, in `scripts/check_artifact_licenses.py`.
- `ffi/rust/LICENSE` (copy of the root `LICENSE`) and the vcpkg
    `FILE_LIST`, which now names `THIRD_PARTY_NOTICES`.

Sabotage, each proved by its test going red, and by disabling the check it
names:

| check disabled                          | test that goes red                                |
| --------------------------------------- | ------------------------------------------------- |
| canonicalizer                           | misspelled SPDX id (both gate and artifact check) |
| per-component checks (header and paths) | header disagreeing with the declared id           |
| reverse (undeclared directory)          | undeclared `vendor/` directory                    |
| `THIRD_PARTY_NOTICES` named             | dropped from `license-files`                      |

The gate's sabotage tests are `src/doppler/tests/test_vendor_notices_gate.py`;
the artifact check's are `src/doppler/tests/test_artifact_licenses_gate.py`.
Both ran here by calling each test function with a stub `pytest`, not through
`make test-python`, which waits for the box.

**Not done in stage 1:**

- The CMake install rule and CPack for `THIRD_PARTY_NOTICES`. Verifying them
    needs a configure and install, which needs the box.
- `pyproject.toml` (the wheel stage, stage 3): the classifier stays, the
    expression is not set, and `just-buildit` is not raised. So the artifact
    check is not yet wired into a workflow: it has no execution home until
    stage 3 lands, and that is when it joins `release.yml` next to
    `check-wheel-tags`.
- `ffi/rust/build.rs` `pocketfft_cxx` link: separate commit, after a Windows
    build confirms nothing needs it (none in this tree builds that archive).
- The cJSON README and the pocketfft README: still stale until the generator
    regenerates them.
- `make lint` and `make test` for this branch: they need the box.

## 8b. Which artifacts are checked where

The license contents are per artifact, so the check runs on each one that CI
builds. Checked here, what each path builds:

| artifact                                        | built on PRs (`ci.yml`)              | checked on PRs                              | built at release (`release.yml`) | checked at release           |
| ----------------------------------------------- | ------------------------------------ | ------------------------------------------- | -------------------------------- | ---------------------------- |
| Windows x64 wheel, cp312                        | `wheel-smoke-windows`                | yes (`check-artifact-licenses`, then smoke) | `build-windows`, every Python    | yes, `artifact-licenses` job |
| sdist                                           | `wheel-smoke-windows` (`make sdist`) | yes                                         | `build-sdist`                    | yes, `artifact-licenses` job |
| Linux manylinux_2_28 wheels, x86_64 and aarch64 | none                                 | no                                          | `build-python`                   | yes, `artifact-licenses` job |
| macOS arm64 wheels                              | none                                 | no                                          | `build-macos`                    | yes, `artifact-licenses` job |

So a PR that changes the Linux or macOS wheel's license files is caught only
when the release runs. That is a known gap, and it is the reason the release
job exists: `publish-python` depends on `artifact-licenses`, so a platform
wheel that lost its notices blocks the upload. No Linux or macOS wheel is built
on PRs today; adding one would be a new PR job, which is out of scope here.

## 9. Not done in this page

- The built-wheel and docs-site banner checks: they need the box.
- Whether the docs site's bundled mkdocs-material files keep their MIT banner.
    Needs a docs build.
- Whether any platform wheel bundles a runtime (libgcc, the VC runtime). Needs
    a built wheel per platform.
- Pommier's `pffft` notice is complete as shipped, by byte match. The
    marton78 fork's extra holders are not in our file, and our file does not
    come from that fork.
