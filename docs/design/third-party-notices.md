---
description: "where doppler's vendored third-party code is declared, what each artifact must carry for it, and how the SPDX expression on each wheel and sdist is checked against that declaration"
---

# Third-party notices — one declaration, per artifact

Phase 1 of the #3753 license work. It records what our use of each vendored
component requires under its license text and the packaging specs, and the
one declaration that every notice and per-component file derives from.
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

The expression in `pyproject.toml` is the one place the license of the built
artifacts is written down, and it is written by hand:

```
MIT AND Apache-2.0 AND BSD-3-Clause AND LicenseRef-pffft-FFTPACK-UCAR
```

The gate does not derive it. `vendor-notices-check` reads `pyproject.toml`
and requires the expression, after canonicalization, to be exactly doppler's
own id (MIT) plus each declared component's `spdx`, as a set. It also requires
`license-files` to name `LICENSE` and `THIRD_PARTY_NOTICES`, and refuses a
`License ::` classifier beside the expression. A component added to the
declaration without the expression changing is red; so is an expression that
names a license no component declares.

Nothing varies per artifact today. The wheel and the sdist both contain every
component, so they carry one expression and one `THIRD_PARTY_NOTICES`. If a
build ever leaves a component out, that build needs its own expression and
notices; that work is not implemented, and no option here selects it.

The built-artifact check (§6) checks each shipped `THIRD_PARTY_NOTICES`
against the checkout's file, byte for byte, so a wheel built before a
re-vendor is refused.

nats.c declares Apache-2.0 for its own files, and that is the id the expression names for it. The ISC license of libsodium, which nats.c's `crypto.c` takes one function from, is not in the expression: it is carried in the notices as an `embedded` entry, with its text, under nats.c.

The Rust crate compiles none of the vendored code. It carries its own MIT
`LICENSE` and no vendored notices.

## 5. The declaration

One file, `vendor/components.toml`. Each entry carries:

- `name`, `upstream` (URL), `revision` (a tag or a commit), `spdx` (an SPDX id
    or a `LicenseRef-`);
- `license_file` (a path) or `license_source` (a file and line range, for an
    inline notice);
- `local_changes` (a list, each with a path, a line range and a reason);
- `gated_by` (the build option that decides whether the component is compiled,
    or `always`).

The generated outputs:

- `THIRD_PARTY_NOTICES`, one section per declared component;
- each `vendor/<name>/VENDORED.md`, one per component, from its entry.

The expression in `pyproject.toml` is not generated; §4 says what checks it.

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

## 8. Present state

On `license-notices`, from `origin/main`:

- `vendor/components.toml`: the one declaration. Four components, each with
    its revision, its `spdx`, its header family, its `compiled_by` files, its
    local changes, and where a file without the family header is declared as
    an exception with a reason (nats.c's two generated protobuf-c files).
- `THIRD_PARTY_NOTICES` and each `vendor/<dir>/VENDORED.md`: generated by
    `make vendor-notices-write`; never hand-edited.
- `make vendor-notices-check`, in `lint`: the SPDX ids, the license texts and
    line ranges, each header family, the `compiled_by` files, the reverse (an
    undeclared `vendor/` directory), the exceptions, and `pyproject.toml`'s
    expression and `license-files` (§4).
- `make check-artifact-licenses`: the built-artifact check, in the PR wheel
    job and in the release workflow (§8b).
- `make package-c` installs `LICENSE` and `THIRD_PARTY_NOTICES` under
    `share/doc/doppler`, checked into a scratch prefix.

The sabotage tests are `src/doppler/tests/test_vendor_notices_gate.py` and
`src/doppler/tests/test_artifact_licenses_gate.py`. They run through
`make test-python` on those two files. `make lint` was run red and green with
cJSON's `LICENSE` removed.

Not verified here:

- A built wheel. This host's glibc is newer than the `manylinux_2_28` target
    and auditwheel refuses the repair. The release job builds it in the
    manylinux container; the wheel check's first real run is there.
- The Windows wheel job's `make sdist`. It is first-run-in-CI.
- The `.deb` and `.rpm` contents. Not run here.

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
