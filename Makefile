# doppler — development control centre
#
# CONFIGURATION ONLY. Every shared target lives in `standard.mk`, vendored from
# https://just-buildit.github.io/standard.mk and never edited in place — per-repo
# variation is the variables below, because a local edit is a fork. Design RFC:
# doppler-dsp/doppler#555. Plan + criteria: the just-buildit/.github README.
#
# `make help` is GENERATED from the `##` comment on each target's rule line, so
# there is no hand-written target list here. There used to be, and it advertised
# `make wheel` (which had no rule and exited 0 having done nothing) and
# `make gen-pyext` (which did not exist), while omitting 20 targets that did.
#
# Overrides (pass on the command line or export from the environment):
#   BUILD_DIR    Build directory            (default: build)
#   BUILD_TYPE   CMake build type           (default: Release)
#   NPROC        Parallel build jobs        (default: nproc || 4)
#   CMAKE_ARGS   Extra -D flags for every configure step

# ── Windows: the shell ───────────────────────────────────────────────────────
# Recipes are POSIX sh. A native Windows make started from PowerShell or cmd
# finds no `sh` -- Git's installer puts `git` on PATH and not its shell -- and
# then runs every recipe through cmd.exe: "'grep' is not recognized" (#3694).
# So find the Git/usr/bin that holds sh.exe, beside the `git` on PATH first and
# then where the installer puts it, and put it first on PATH, so that `find`
# and `sort` are not System32's. With no Git there, stop with one line.
#
# PATH alone is not enough: a native make picks the shell when it starts, and
# $(shell) keeps it until SHELL is assigned, so the probes below ran in
# cmd.exe while the recipes ran in sh. Nor does assigning /bin/sh help: make
# 4.4.1 looks for <PATH entry>//bin/sh, adds no .exe, and drops an assignment
# it cannot find (find_and_set_default_shell in src/main.c, called from
# src/variable.c). sh.exe is found, on make's own PATH variable.
#
# The search for Git is a glob because "Program Files" holds a space: `?`
# stands for it, and only the one found is expanded back.
#
# Nothing here runs under Git Bash or MSYS2 (MSYSTEM is set), when an sh.exe
# is on PATH already, or when STD_SHELL is given. It sits above the first
# $(shell), which would otherwise go to cmd.exe.
ifeq ($(OS)$(MSYSTEM),Windows_NT)
ifeq ($(origin STD_SHELL),undefined)
_WIN_SP := $(subst ,, )
_win_glob = $(subst $(_WIN_SP),?,$(subst \,/,$(1)))
_win_first = $(firstword $(foreach g,$(1),$(if $(wildcard $(g)),$(g))))
_WIN_PATH := $(subst ;,$(_WIN_SP),$(call _win_glob,$(PATH)))
ifeq ($(call _win_first,$(addsuffix /sh.exe,$(_WIN_PATH))),)
_WIN_SH := $(call _win_first,$(addsuffix /usr/bin/sh.exe,\
    $(patsubst %/cmd,%,$(filter %/cmd,$(patsubst %/,%,$(_WIN_PATH)))) \
    $(addsuffix /Git,$(call _win_glob,$(ProgramFiles)) \
        $(call _win_glob,$(ProgramW6432))) \
    $(addsuffix /Programs/Git,$(call _win_glob,$(LOCALAPPDATA)))))
ifeq ($(_WIN_SH),)
$(error no sh.exe found: the recipes need the one Git for Windows ships \
    (winget install Git.Git), or run make from Git Bash)
endif
export PATH := $(subst /sh.exe,,$(wildcard $(_WIN_SH)));$(PATH)
# standard.mk assigns SHELL from STD_SHELL again, to the same effect.
STD_SHELL := sh.exe
SHELL = $(STD_SHELL)
endif
endif
endif
# Asked of the shell itself, and before anything else is asked through it: in
# cmd.exe every probe below fails, and its message then names the wrong thing
# ("no uv found"). cmd.exe prints this line back as it stands.
ifeq ($(OS),Windows_NT)
ifneq ($(shell echo $$((40+2))),42)
$(error make is running its commands in a shell that is not a POSIX sh \
    (SHELL is "$(SHELL)"). Run make from Git Bash, or report this with the \
    output of `make --version`)
endif
endif

# $(call _sh_path,<path>) -- a path as a recipe can use it on any platform.
# Forward slashes on Windows, because sh eats a backslash: uv answers
# D:\a\.venv\Scripts\python.exe, and CMake was given D:a.venvScripts...
# Windows takes either slash. Elsewhere a backslash is part of the name.
_sh_path = $(if $(filter Windows_NT,$(OS)),$(subst \,/,$(1)),$(1))
# The same for the paths a caller may give, here so that every use below sees
# one spelling. `override`, or a command-line value would win. An environment
# UV is left out: `UV = uv` below replaces it, and _PY_UV converts its own.
ifeq ($(OS),Windows_NT)
_from_caller = $(filter command environment,$(firstword $(origin $(1))))
$(foreach v,BUILD_DIR PY_BUILD_DIR C_INSTALL_DIR DIST_DIR WHEEL_DIR \
    MSVC_ENV_SH,$(if $(call _from_caller,$(v)),\
        $(eval override $(v) := $$(call _sh_path,$$($(v))))))
ifeq ($(origin UV),command line)
override UV := $(call _sh_path,$(UV))
endif
endif

# ── Windows: the compiler ────────────────────────────────────────────────────
# doppler builds with clang-cl and Ninja on Windows: cl.exe has no C99
# _Complex. This is the one home of that choice for what make runs, the CI
# jobs and the smoke scripts under tests/install included. Both go through
# the environment CMake reads, so they reach every configure (the library,
# the extensions, the wheel, the examples) and a tree already configured
# another way keeps its choice. Not covered, because no make is there to
# export it: the vcpkg port, whose triplet names clang-cl for a vcpkg user,
# the by-hand cmake line in docs/install/source.md, and windows.yml, the
# reference leg on the other driver. A CC or CMAKE_GENERATOR of the caller's
# own wins, and so does a -G or -DCMAKE_C_COMPILER in CMAKE_ARGS.
#
# clang-cl needs the MSVC developer environment. When none is loaded
# (VSCMD_ARG_TGT_ARCH is what vcvarsall sets), load it, so `make` works from
# a plain PowerShell. It costs a vcvarsall run, so goals that compile nothing
# skip it, and a nested make inherits it. A failure is kept in _MSVC_ERROR
# for msvc-env-check, because not every goal needs a compiler.
#
# MSVC_ARCH is vcvarsall's argument, and the one knob for the architecture:
# the Python the extensions are built for and loaded by follows it. It is the
# machine's own: arm64 on Windows on Arm, x64 everywhere else. x64 can be
# asked for there, and runs emulated. arm64 needs the ARM64 libraries of
# bootstrap.toml's [dev-arm64.winget], ci.yml's build-and-test-windows-arm64
# runs it by default, and lint-clang-tidy is not available under it (#3820).
#
# The machine's, from the environment, so asking costs no process. winget's
# make is a 32-bit program and Git's sh an x64 one, both emulated on Arm, so
# `uname -m` says x86_64 there and PROCESSOR_ARCHITECTURE is the asking
# program's. A 32-bit one has the machine in PROCESSOR_ARCHITEW6432; an x64
# one has it only in the processor's own name, "ARMv8 (64-bit) Family 8 ...".
_MSVC_HOST := $(if $(or $(filter ARM64,$(PROCESSOR_ARCHITEW6432) \
    $(PROCESSOR_ARCHITECTURE)),$(filter ARMv%,$(firstword \
    $(PROCESSOR_IDENTIFIER)))),arm64,x64)
# Who chose what is built, for the messages. Read before the environment is
# loaded, which sets VSCMD_ARG_TGT_ARCH whoever chose. A nested make finds it
# loaded, by the make above it, which says who chose in DOPPLER_MSVC_FROM.
_MSVC_FROM := $(if $(VSCMD_ARG_TGT_ARCH),$(or $(DOPPLER_MSVC_FROM),the \
    developer environment already loaded),$(if $(strip \
    $(MSVC_ARCH)),MSVC_ARCH,this machine))
# Set but empty is unset, on the command line too.
ifeq ($(strip $(MSVC_ARCH)),)
override MSVC_ARCH := $(_MSVC_HOST)
endif
MSVC_ENV_SH ?= scripts/msvc-env.sh
_MSVC_ERROR :=
ifeq ($(OS),Windows_NT)
CMAKE_GENERATOR ?= Ninja
export CMAKE_GENERATOR
ifeq ($(origin CC),default)
CC := clang-cl
endif
export CC
# A native ARM64 uv prefers an ARM64 Python (since 0.13.0), which cannot load
# an x64 extension, so uv is told. An environment already loaded decides what
# the compiler builds, so it decides this too.
# In lower case, as msvc-env.sh reads it: ARM64 loads the arm64 environment.
_MSVC_TGT := $(subst A,a,$(subst R,r,$(subst M,m,$(subst D,d,$(subst X,x,\
    $(lastword $(subst _, ,$(or $(VSCMD_ARG_TGT_ARCH),$(MSVC_ARCH)))))))))
UV_PYTHON_ARCH ?= $(or $(if $(filter arm64,$(_MSVC_TGT)),aarch64),\
    $(filter x86,$(_MSVC_TGT)),x86_64)
export UV_PYTHON_ARCH
export DOPPLER_MSVC_FROM := $(_MSVC_FROM)
_MSVC_FREE_GOALS := help clean format lint lint-% print-%
ifeq ($(VSCMD_ARG_TGT_ARCH),)
ifneq ($(or $(filter-out $(_MSVC_FREE_GOALS),$(MAKECMDGOALS)),\
    $(if $(MAKECMDGOALS),,all)),)
_MSVC_MK := $(or $(BUILD_DIR),build)/msvc-env.mk
_MSVC_ERROR := $(shell sh scripts/msvc-make-env.sh "$(MSVC_ENV_SH)" \
    "$(MSVC_ARCH)" "$(_MSVC_MK)" 2>&1)
ifeq ($(_MSVC_ERROR),)
include $(_MSVC_MK)
endif
endif
endif
endif

# ci.yml jobs that run on every tree by policy, so the vendored `changes`
# job does not gate them (ci-changes-wiring-check, #1809):
#   pin             a repin PR must resolve its image, version bump or not
CI_ALWAYS_RUN_JOBS = pin

# ── Feature flags ────────────────────────────────────────────────────────────
# doppler is the demanding consumer: every group is on.
HAS_C        = 1
HAS_PYTHON   = 1
HAS_RUST     = 1
HAS_DOCS     = 1
HAS_DOXYGEN  = 1
HAS_BENCH    = 1
HAS_COVERAGE = 1
HAS_RELEASE  = 1
HAS_EXAMPLES = 1

# `make pr-watch PR=<n>`: canonical's (scripts/pr-watch.sh, vendored), which
# reports whether a PR landed or is genuinely failing and never merges.
HAS_PR_WATCH = 1

# The CI toolchain image (gh-885), now the org standard's shared one
# (just-buildit.github.io#86): every Linux CI job runs inside it, pinned with
# every input it was built from in .github/ci-images.env. The flag vendors
# docker/ci.Dockerfile, scripts/ci-image.py and .github/workflows/ci-image.yml
# and hangs `ci-image-check` off lint; doppler's own copy of all three is gone.
# doppler's extension point, docker/ci-extra.sh, now only probes and
# fingerprints: clang's runtime is bootstrap.toml's clang-rt group, and
# nats-server (pinned by hash) its nats group (#2712).
#
# FOUR BASES. build-and-test runs ubuntu-22.04 and ubuntu-24.04 on purpose
# (two glibcs): one image for both would leave the matrix naming two
# environments while testing one. ubuntu:26.10 is the third, and it is not a
# test leg: it is the one base whose CI_IMAGE_BASE_GROUPS includes bench
# (GCC 16, bootstrap.toml [bench.apt]). almalinux:8 is the fourth, for the
# package smoke alone: the stock distro plus a compiler (#2803).
# `docs` is doxygen + graphviz for the doxygen job. NOT `runtime`: doppler
# has no [runtime.*] tables (its FFT is vendored), and install-deps.sh
# refuses a named group with nothing in it. LANDING=branch because the org
# forbids Actions from opening PRs: a weekly repin is pushed to
# ci/repin-image, and that run stays red until a human lands it.
HAS_CI_IMAGE          = 1
CI_IMAGE_REPO         = ghcr.io/doppler-dsp/doppler-ci
CI_IMAGE_BASES        = ubuntu:22.04 ubuntu:24.04 ubuntu:26.10 almalinux:8
CI_IMAGE_GROUPS       = dev docs clang-rt nats
# Ubuntu 26.10 is the bench image: its base also installs the bench group
# (GCC 16, bootstrap.toml [bench.apt]). The other bases keep the default.
CI_IMAGE_BASE_GROUPS  = ubuntu:26.10=dev,docs,clang-rt,nats,bench \
                        almalinux:8=pkg-smoke,pkg-smoke-epel
# AlmaLinux 8 stands in for a user's machine in the package smoke, so it gets
# the consumer's toolchain and nothing else: a tool the image has and a user
# lacks would hide a dependency our packages forgot to name. FTXUI is there
# for the C++ 415 project's TUI, and none of our packages could need it.
CI_IMAGE_BASE_SMOKE   = almalinux:8=package-smoke-image
CI_IMAGE_LANDING      = branch
CI_IMAGE_SMOKE_TARGET = build
# The CI-image rebuild fetches each pinned base the way every other stock pull
# here does: through STOCK_REGISTRY, retried, falling back to STOCK_MIRROR. It
# builds on buildx's container driver, which pulls its FROM inside BuildKit
# where nothing retries a 429, so canonical's ci-image-base probes the
# manifest first and the build pulls from the registry that answered
# (#1982). The pin stays registry-free: a digest is the same image on both.
CI_IMAGE_BASE_REGISTRY = $(STOCK_REGISTRY)
CI_IMAGE_BASE_MIRROR   = $(STOCK_MIRROR)
# The packager image: rpm-build baked into a manylinux_2_28 base, so the
# package build never reaches a distro mirror at CI time (#2544). Its bases
# are canonical's defaults; its package list is bootstrap.toml's [packager.dnf].
HAS_PACKAGER_IMAGE    = 1
PACKAGER_IMAGE_REPO   = ghcr.io/doppler-dsp/doppler-packager
PACKAGER_GROUPS       = packager

# ── Layout ───────────────────────────────────────────────────────────────────
BUILD_DIR   ?= build
BUILD_TYPE  ?= Release
PREFIX      ?= /usr/local
PYEXT_DIR   ?= src/doppler
PY_BUILD_DIR ?= $(BUILD_DIR)
RUST_DIR    ?= ffi/rust
DOCKER_IMAGE ?= doppler
# Container images — the Makefile is the single driver for every docker build;
# CI and release call the docker-* targets, never a raw `docker build` (a stray
# context or a missing --target silently builds the wrong image). Tag + build
# args are overridable; JM_VERSION is read from the manifest so the SDK image's
# jm stays in lock-step with the repo pin.
DOCKER_TAG          ?= dev
DOCKER_VERSION      ?= $(shell grep -m1 '^version' pyproject.toml | cut -d'"' -f2)
JM_VERSION          ?= $(shell grep -m1 '^jm_version' just-makeit.toml | cut -d'"' -f2)
# Where every STOCK image (a Docker Official Image: debian, ubuntu, python,
# almalinux, fedora, nats) is pulled from -- the one home for it. Docker Hub
# by bare name is anonymous in CI, and with several PRs in flight its 429 rate
# limit failed the Docker, glibc and package legs of unrelated PRs (#1950).
# AWS's ECR Public mirror of the official images needs no credentials and
# serves the same digests (checked for every tag doppler pulls). Dockerfiles
# take it as `ARG STOCK_REGISTRY` with no default; `make lint-stock-images`
# refuses a stock image named any other way.
STOCK_REGISTRY      ?= public.ecr.aws/docker/library
# ECR Public rate-limits anonymous pulls per IP too, and runners share IPs, so
# a stock image is PULLED only through scripts/stock-pull.sh, which retries a
# rate limit with backoff (#1979): before a `docker run --pull=never`, and as
# `$(STOCK_PULL) --dockerfile F` before a `docker build -f F`, because
# BuildKit does not retry a FROM. `make lint-stock-images` holds every site.
# When ECR Public refuses an IP its anonymous data quota, the helper pulls
# the same tag from STOCK_MIRROR, Google's anonymous mirror of the official
# images, at the same digests (checked 2026-10-16 for every tag doppler
# pulls), and names it as the primary's (#2256).
STOCK_MIRROR        ?= mirror.gcr.io/library
STOCK_PULL          = STOCK_REGISTRY=$(STOCK_REGISTRY) \
                      STOCK_MIRROR=$(STOCK_MIRROR) bash scripts/stock-pull.sh

# The uv pin, read from pyproject.toml's [tool.uv] required-version by the
# script its gate asks too -- one parser for one declaration (doppler#1940).
# Shell, because install-deps needs the pin where there is no Python yet.
UV_VERSION          ?= $(shell sh scripts/uv-pin.sh)
EXAMPLES_DOCKERFILE := deploy/docker/Dockerfile.examples
NPROC       ?= $(shell nproc 2>/dev/null || \
                       sysctl -n hw.logicalcpu 2>/dev/null || echo 4)
CTEST       := ctest
CMAKE       := cmake

# Python executable used when building extensions with `make pyext`.
# Defaults to the uv-managed venv Python so the extension suffix always
# matches the active interpreter.  Override on the command line:
#   make pyext PYTHON_EXECUTABLE=/usr/bin/python3.13
#
# Who decides, in order (#2364):
#   1. JUST_BUILDIT_PYTHON (just-buildit's wheel build), or a
#      PYTHON_EXECUTABLE given on the command line or in the environment.
#   2. uv is not installed at all: `python3` from PATH. This is the fallback
#      the old `|| which python3` was for -- a box provisioned without uv.
#   3. uv's venv interpreter.
#   4. uv IS installed but refuses (most often: not the version pinned in
#      pyproject.toml): EMPTY, with uv's reason in _PY_ERROR, and every
#      target that builds for or runs the interpreter fails through
#      `python-executable-check` (below). It used to fall through to case 2
#      silently, so `pyext` built for the system Python -- the stale-.so
#      mismatch CLAUDE.md warns about -- and nothing said so.
#   Empty by any route -- `PYTHON_EXECUTABLE=` given empty, or case 2 with
#   no python3 -- is case 4's refusal too, with its own reason.
#
# `$(or $(UV),uv)` because `UV = uv` is defined further down, under Tooling,
# and this block is expanded NOW; a `UV=` on the command line is already
# set, and otherwise the value is the same `uv` the Tooling line assigns.
# Not a `$(error)`: standard.mk's _std_require expands PYEXT_CMD and
# COVERAGE_CMD at parse time, so an error there would stop `make lint` and
# every other target on the same box, not just the ones that need Python.
#
# The interpreter every `uv sync`/`uv run` here builds its venv on, derived
# by scripts/python_versions.py --dev from pyproject.toml's classifiers and
# never typed (doppler#3303): the venv's own Python when it is a supported
# one, else the NEWEST SUPPORTED. Without it uv takes the newest interpreter
# on the box, which may be one the lock has no wheels for (3.15 against
# pillow 12.2.0, #3049), and a fresh checkout or worktree fails to set up.
# A supported venv is kept because naming another Python makes uv REBUILD
# it: a bare-environment `make` (test_make_env_budget.py's) did that to a
# CI leg's 3.12 venv under the suite still running on it. Read once, at
# parse time (`:=`), and only when the caller has not set UV_PYTHON: CI's
# legs set it per leg through setup-uv, and `UV_PYTHON=3.12 make ...` still
# picks another by hand. It sits ABOVE the probe below because the probe's
# `uv run` creates the venv when there is none, and the probe names it on
# its own command line as well, since make before 4.4 does not export to
# $(shell).
# A gated bench goal takes the declared interpreter first, so a fresh clone's
# probe creates .venv on it instead of the dev default. bench-preflight and
# bench-publish are gated too: each runs `$(UV) run`, which creates .venv when
# there is none, and the dev probe would create it on the newest classifier.
# An off-patch .venv gives no value here and falls through to --dev, so the
# probe behaves as it does for every other goal, and the refusal comes from
# bench-interpreter or the bench-interleaved recipe.
# bench-ready, bench-env and bench-pin-check are not gated and not in this
# list: none of them reads the interpreter, so giving them the declared one
# would only build a venv they never use. They skip the probe below instead
# (_NO_PY_GOALS), so a fresh clone's `make bench-ready` leaves no .venv.
# The gated goals, named once so a test can read the list back through a
# probe instead of keeping a copy.
BENCH_GATED_GOALS := bench bench-interleaved bench-ab bench-levels \
    bench-preflight bench-publish bench-rx
BENCH_GOALS := $(filter $(BENCH_GATED_GOALS),$(MAKECMDGOALS))
# The interpreter for the UV_PYTHON question itself, asked before uv has been:
# python3, except on a Windows where it does not run. There the name is absent
# or the Microsoft Store's stub, which is on PATH and exits nonzero, and uv
# brings one; --no-project, so the question creates no .venv, and --no-config,
# so a uv that is not at the pin answers too: winget installs the newest, and
# reading pyproject.toml's required-version it would refuse. Only Windows
# pays for the trial run. A python3 that is missing or cannot read
# pyproject.toml (older than 3.11, no tomli) hands the question to uv, in
# scripts/newer-python.sh (#4249). Everything below the probe uses PY3.
_PY_UV := $(call _sh_path,$(or $(UV),uv))
_PY_BOOT := python3
_PY_TOML := UV="$(_PY_UV)" sh scripts/newer-python.sh
ifeq ($(OS),Windows_NT)
ifneq ($(shell python3 -c "print(1)" 2>/dev/null),1)
_PY_BOOT := $(_PY_UV) run --no-config --no-project python
_PY_TOML := $(_PY_BOOT)
# Stop here: `command -v python3` below would take the stub for a Python.
ifeq ($(or $(JUST_BUILDIT_PYTHON),$(PYTHON_EXECUTABLE),\
    $(shell command -v $(_PY_UV) 2>/dev/null)),)
$(error no uv found, and no Python that runs: the scripts need the Python \
    uv brings (winget install astral-sh.uv))
endif
endif
endif
ifeq ($(origin UV_PYTHON),undefined)
UV_PYTHON := $(if $(BENCH_GOALS),$(shell $(_PY_TOML) scripts/python_versions.py \
    --bench --venv "$(or $(UV_PROJECT_ENVIRONMENT),.venv)" 2>/dev/null))
ifeq ($(UV_PYTHON),)
UV_PYTHON := $(shell $(_PY_TOML) scripts/python_versions.py --dev \
    --venv "$(or $(UV_PROJECT_ENVIRONMENT),.venv)")
endif
endif
export UV_PYTHON
# The bench interpreter: benchmarks/machines.toml `[bench] python`, the one
# declared home. It is read by the gated bench targets: the goals named in
# BENCH_GOALS above (bench, bench-interleaved, bench-ab, bench-levels,
# bench-preflight, bench-publish). Every other target keeps the `--dev` probe,
# which keeps a supported venv on any interpreter. The gated targets share one
# `.venv`, so a `.venv` on another patch stops them: `--bench` refuses it, and
# it is not kept. A venv whose interpreter is missing gives no value either,
# so the --dev fallback rebuilds it on the newest patch of its minor version
# before the gate runs, and the gate then refuses that venv by name. The
# other targets run on a venv unchanged. bench-interpreter is the
# prerequisite of bench, bench-ab, bench-levels, bench-preflight and
# bench-publish, so their refusal stops the target before the recipe.
# bench-interleaved runs the same check in its recipe (see there). The
# per-build gate (check_interpreters, BENCH_PYTHON_CHANGE) is unchanged: it
# compares published sets with each other, and this decides which interpreter
# a run uses.
BENCH_UV_PYTHON = $(shell $(PY3) scripts/python_versions.py --bench \
    --venv "$(or $(UV_PROJECT_ENVIRONMENT),.venv)" 2>/dev/null)

bench-interpreter: ## (internal) Refuse a venv off the declared interpreter
	@$(PY3) scripts/python_versions.py --bench \
	    --venv "$(or $(UV_PROJECT_ENVIRONMENT),.venv)" >/dev/null

# bench-interleaved is left out of that list on purpose: its recipe runs the
# same check inside the block that writes the .rc and the log, so a refused
# launch leaves its exit code and its reason where the release's poll reads
# them. As a prerequisite, the refusal would stop the target before either.
# bench-rx is left out too: it only delegates to bench, which carries the check.
# Derived from BENCH_GATED_GOALS, the one list, so a goal added there is gated
# here as well; the exclusions are the two named above.
_INTERP_PREREQ_GOALS := $(filter-out bench-interleaved bench-rx,\
    $(BENCH_GATED_GOALS))
$(_INTERP_PREREQ_GOALS): bench-interpreter
# The gated recipes run on the declared interpreter even when the caller set
# UV_PYTHON to another in the environment: the export replaces that value for
# the recipe. test_bench_ci_run.py pins it, and fails with the export removed:
# test_a_gated_recipe_sees_the_declared_interpreter_over_the_environment.
# bench-rx is left out: its recipe runs `make bench`, which takes the export.
_EXPORT_UV_PYTHON_GOALS := $(filter-out bench-rx,$(BENCH_GATED_GOALS))
$(_EXPORT_UV_PYTHON_GOALS): \
    export UV_PYTHON = $(BENCH_UV_PYTHON)
_PY_UV_ENV := $(if $(UV_PYTHON),UV_PYTHON=$(UV_PYTHON) )
# bench-ready, bench-env and bench-pin-check run no Python and no `uv run`,
# and bench-env's nested make (bench-env-child) is one too. When they are the
# only goals, the PYTHON_EXECUTABLE probe below is skipped: its `uv run` would
# create .venv on the dev default for a goal that never reads it (#3709).
# The skip is pinned by test_a_goal_that_reads_no_interpreter_makes_no_venv
# in src/doppler/tests/test_bench_ci_run.py: `make -n` of each goal on a fresh
# tree must leave no .venv and run no uv. Other goals still run the probe
# (#3305).
_NO_PY_GOALS := bench-ready bench-env bench-env-child bench-pin-check
_ONLY_NO_PY := $(and $(MAKECMDGOALS),\
    $(if $(filter-out $(_NO_PY_GOALS),$(MAKECMDGOALS)),,1))
# Any uv will do (#3694). winget, brew and pacman install the newest, and only
# the version pyproject.toml pins may touch uv.lock. So a uv that refuses is
# left as it is, and the pinned one, fetched once into the user's cache, goes
# first on PATH for this make and what it starts (scripts/uv-at-pin.sh). When
# the uv on PATH is the pin, the cost is one `uv cache dir`. Skipped for a UV=
# of the caller's, and for goals that run no uv or report on the one on PATH.
# The $(shell) calls below name it in full, because make before 4.4 does not
# export PATH to them.
_ANY_UV_GOALS := $(_NO_PY_GOALS) help clean install-deps install-uv-pin \
    print-uv-version
# An ARM64 Windows Python older than the first NumPy publishes a wheel for
# would have uv build NumPy from source, below, where the probe's `uv run`
# syncs, and fail a long way from the reason. An x64 .venv on 3.9 or 3.10
# gets here by itself, because --dev keeps a supported venv's version. The
# script itself must not be asked for on that Python: uv may have none.
ifeq ($(OS)_$(UV_PYTHON_ARCH),Windows_NT_aarch64)
ifneq ($(or $(filter-out $(_ANY_UV_GOALS),$(MAKECMDGOALS)),\
    $(if $(MAKECMDGOALS),,all)),)
_ARM_PY_FIRST := $(shell unset UV_PYTHON; $(_PY_TOML) scripts/python_versions.py \
    --first-on win_arm64 --python "$(UV_PYTHON)")
ifneq ($(_ARM_PY_FIRST),)
$(error Python $(UV_PYTHON) cannot be used for an ARM64 Windows build: NumPy \
    publishes no ARM64 wheel for it. Set UV_PYTHON to $(_ARM_PY_FIRST) or \
    later, or pass MSVC_ARCH=x64 to build for x64)
endif
endif
endif
ifeq ($(filter command override,$(firstword $(origin UV))),)
ifneq ($(or $(filter-out $(_ANY_UV_GOALS),$(MAKECMDGOALS)),\
    $(if $(MAKECMDGOALS),,all)),)
# PATH's separator is the running make's: `;` for a native Windows make
# (ezwinports, as docs/install/source.md installs), `:` for MSYS2's or
# Cygwin's, which also see OS=Windows_NT, and everywhere else.
_PATH_SEP := $(if $(and $(filter Windows_NT,$(OS)),\
    $(filter-out %-msys %-cygwin,$(MAKE_HOST))),;,:)
# A failed fetch is remembered for the rest of this make: exported, so a
# nested make skips it instead of waiting out uv again (#3824). By the
# script's exit code, read through `||` because make 3.81 (macOS) has no
# .SHELLSTATUS; the marker can be no directory, as no path starts `?`.
_UV_PIN_DIR := $(shell sh scripts/uv-at-pin.sh '$(_PATH_SEP)' \
    || echo '?failed')
ifeq ($(_UV_PIN_DIR),?failed)
_UV_PIN_DIR :=
export DP_UV_PIN_FAILED := 1
endif
ifneq ($(_UV_PIN_DIR),)
export PATH := $(_UV_PIN_DIR)$(_PATH_SEP)$(PATH)
_PY_UV := "$(_UV_PIN_DIR)/uv"
endif
endif
endif
ifneq ($(JUST_BUILDIT_PYTHON),)
PYTHON_EXECUTABLE := $(JUST_BUILDIT_PYTHON)
else ifeq ($(origin PYTHON_EXECUTABLE),undefined)
ifeq ($(_ONLY_NO_PY),1)
PYTHON_EXECUTABLE :=
else
ifeq ($(shell command -v $(_PY_UV) 2>/dev/null),)
ifeq ($(OS),Windows_NT)
# Git's sh names python3 as /c/.../python3, a path native CMake cannot run,
# so a Windows job with no uv yet configured without wfmgen_flag_matrix and
# passed (205 tests, the matrix not among them: #3821). The interpreter's
# own name for itself is the C:\...\python.exe every tool runs; python3
# runs here, or the Store-stub check above has already stopped.
PYTHON_EXECUTABLE := $(shell python3 -c "import sys; print(sys.executable)" \
    2>/dev/null)
else
PYTHON_EXECUTABLE := $(shell command -v python3 2>/dev/null)
endif
else
# printf, because some sh's echo reads the \a in D:\a\python.exe as a bell.
_PY_PROBE := $(shell out=$$($(_PY_UV_ENV)$(_PY_UV) run python -c \
    'import sys; print(sys.executable)' 2>/dev/null) && \
    printf 'ok %s\n' "$$out")
ifeq ($(firstword $(_PY_PROBE)),ok)
PYTHON_EXECUTABLE := $(wordlist 2,$(words $(_PY_PROBE)),$(_PY_PROBE))
else
PYTHON_EXECUTABLE :=
# uv's error line, not a `warning:` printed ahead of it; the first line of
# any kind when uv says nothing starting `error`.
_PY_ERROR := $(or $(shell out=$$($(_PY_UV_ENV)$(_PY_UV) run python \
    -c pass 2>&1 >/dev/null); printf '%s\n' "$$out" | grep -m1 '^error' \
    || printf '%s\n' "$$out" | head -n 1),`$(_PY_UV) run python` failed)
endif
endif
endif
endif
# Whoever decided, one spelling for every use: CMake's flag, PY3, the memory
# guard and the coverage recipes. `override`, for a command-line value.
override PYTHON_EXECUTABLE := $(call _sh_path,$(strip $(PYTHON_EXECUTABLE)))
# Whichever way it came out empty -- an explicit `PYTHON_EXECUTABLE=`, or no
# uv and no python3 -- there is nothing to build for, and an empty value
# would silently drop -DPython3_EXECUTABLE and let CMake pick one.
ifeq ($(strip $(PYTHON_EXECUTABLE)),)
_PY_ERROR := $(or $(_PY_ERROR),PYTHON_EXECUTABLE is empty (set empty, or \
    no uv and no python3 on PATH))
endif

# PY3 runs a repo script that needs nothing but the standard library. Every
# such call is spelled $(PY3), never `python3` (test_makefile_interpreter.py):
# a Windows box provisioned as documented has no python3 (#3694).
#
# It is PYTHON_EXECUTABLE, the interpreter uv resolved above, and python3
# where that is empty: no uv at all (the C-only containers and CI jobs), uv
# refusing, or a goal that skipped the probe. So it needs no uv and syncs
# nothing, which is why these calls are not `$(UV) run python`.
#
# Quoted only when it holds a space, so it can sit inside a quoted command
# elsewhere. The `$\` ending the first line is not a typo: make turns the
# backslash-newline into one space, which leaves `$ `, a reference to the
# empty variable named ` `, so the unquoted value gains no leading space. A
# plain `\` would put one there. The macOS job, on make 3.81, is the only
# check of this line (#3824).
_PY_EXE_Q :=$(if $(word 2,$(PYTHON_EXECUTABLE)),"$(PYTHON_EXECUTABLE)",$\
    $(PYTHON_EXECUTABLE))
PY3 := $(or $(_PY_EXE_Q),$(_PY_BOOT))
# The vendored scripts run on it too (standard.mk).
STD_PYTHON = $(PY3)

# $(call CONTAINER_CHECKOUT,<build dir>) -- the `docker run` flags for "this
# checkout, bind-mounted read-write at /w, worked on by a `make` inside".
# Every such mount goes through here; container-mount-check requires it.
#
# The line above is why. A `make` inside the container expands it too, and
# `uv run` there syncs the project environment -- which, through the mount,
# is the HOST's .venv -- for the container's interpreter, stamping every
# entry point `#!/w/.venv/bin/python`. The next host `make lint` then dies on
# "Failed to spawn: just-makeit" (gh-1452). UV_PROJECT_ENVIRONMENT moves the
# container's venv into the build tree the container already owns: per image,
# gitignored, and cleaned with it.
#
# As the caller, not root: the build tree lands in the checkout, and a
# root-owned one is a `make clean` away from needing sudo.
#
# CONTAINER_USER is how a container runs as the caller, and the one place that
# is decided. Under docker, `-u uid:gid`. Under rootless podman (`docker` is
# often podman's CLI) that uid inside maps to a subordinate uid outside and
# cannot write the mount at all; `--userns=keep-id` maps it to the caller
# (#2933). Shell-expanded, so it is decided on the box that runs it.
CONTAINER_USER = $$(if docker --version 2>/dev/null | grep -qi podman; \
                   then echo --userns=keep-id; \
                   else echo -u $$(id -u):$$(id -g); fi)
#
# CONTAINER_GIT: in a git WORKTREE, `.git` is a file naming the repo's
# common git dir by its absolute host path, which the container does not
# have, so every git command inside failed. scripts/check_test_leaks.py
# then fell back to walking the tree and reported gitignored build trees
# (build-ci/.benchmarks, a matplotlib cache) as leaks: `make ci-run
# TARGET=test-examples-python` was red from a worktree and green from the
# main checkout (#3444). So a worktree's common dir is mounted at its own
# path; a plain checkout's `.git` is inside /w already and needs nothing.
# Shell-expanded, like CONTAINER_USER, on the box that runs it.
CONTAINER_GIT = $$(if [ -f .git ]; then \
                  g=$$(git rev-parse --path-format=absolute \
                       --git-common-dir 2>/dev/null) \
                  && echo "-v $$g:$$g"; fi)
CONTAINER_CHECKOUT = $(CONTAINER_USER) -v "$(CURDIR)":/w -w /w \
                     $(CONTAINER_GIT) \
                     -e UV_PROJECT_ENVIRONMENT=/w/$(1)/.venv

# Extra cmake args passed through to every configure step.
# Example: make build CMAKE_ARGS="-DENABLE_SIMD=OFF"
CMAKE_ARGS  ?=

# Everyday `make build` / `make pyext` target a PORTABLE baseline
# (x86-64-v2) — the same flags every released wheel uses, so a local build
# can never behave differently from what ships.  For host-tuned speed, use
# `make blazing` (sets -DDOPPLER_NATIVE=ON -> -march=native) or pass
# CMAKE_ARGS=-DDOPPLER_NATIVE=ON.  Native builds must never be packaged.
#
# Extra C flags layered on top of -march=native by the `blazing` target.
BLAZING_CFLAGS ?= -march=native

# ── Tooling ──────────────────────────────────────────────────────────────────
# The ONLY place a tool binary is named or given flags. Humans, the pre-commit
# hooks and CI all reach the tools through standard.mk's targets, so a flag
# change is a one-line edit here. Versions live in pyproject.toml's `dev` group
# and are pinned by uv.lock — which is what makes local and CI resolve
# identically, and why the hook config resolves no lock-managed tool itself.
# Override it with an ABSOLUTE path, or a name on PATH: a few recipes `cd`
# into a subproject before running $(UV), where a relative UV= no longer
# names the same file.
UV         = uv

# PY3, deliberately not `$(UV) run python`, and the exception
# is narrow: scripts/nats_streams.py is stdlib-only (there is a test pinning
# that) and its callers are the two places a resolved dev venv cannot be
# assumed. `nats-up` runs in the C-only sanitizer/Docker jobs, which never
# sync the dev group -- routing it through uv made those jobs provision a
# whole Python environment to count streams, and TSan failed in 40s doing it.
# `nats-down` runs `if: always()`, after a job that may have failed for any
# reason at all, including a broken environment.
NATS_STREAMS = $(PY3) scripts/nats_streams.py
# The test suites run under this (test, test-fast, test-python, test-stubs and
# the three sanitizer suites; not yet the examples, #3931, or coverage): a
# PASSING run that leaves a DP_WORK_* work queue it did not find fails,
# naming it (#3908). With no broker it says the queues were not checked,
# which fails too where NATS_STREAMS_REQUIRE=1 (CI's steps with a broker).
NATS_LEAK    = $(NATS_STREAMS) --around --
DEV_RUN    = $(UV) run --group dev
RUFF       = $(DEV_RUN) ruff
# Routed through the dev group, not PATH: uv.lock is the one pin, shared by
# make, the pre-commit hooks and jm's own `c_format_command`.
CLANG_FORMAT = $(DEV_RUN) clang-format
CLANG_TIDY   = $(DEV_RUN) clang-tidy
MDFORMAT   = $(DEV_RUN) mdformat
PRE_COMMIT = $(DEV_RUN) pre-commit
SYNC_CMD   = $(UV) sync

# The ONE spelling of a lock write; `release-pr`'s bump and `jm-pin` both use
# it. A plain `uv lock` keeps any lock that still resolves, whoever wrote it,
# so a foreign uv's marker spelling survives until the next real change and
# then lands in that commit (308 lines in v0.65.0's release, doppler#1940).
# Naming this project in `--upgrade-package` moves no other package (measured:
# 0 version changes) but makes uv re-serialize the whole file, so the
# committed lock is always exactly what the pinned uv writes. lint-uv-lock
# runs the same command `--locked` to prove it.
PY_PROJECT = $(shell grep -m1 '^name = ' pyproject.toml | cut -d'"' -f2)
LOCK_CMD   = $(UV) lock --upgrade-package $(PY_PROJECT)

# ── lint-<tool> dispatch ─────────────────────────────────────────────────────
# LINT_TOOLS stamps out one `lint-<tool>` target each; .pre-commit-config.yaml
# calls `make -s lint-<tool>`, so a hook cannot run a tool differently from the
# way `make format` runs it. That is what closes the "same command, different
# environment" class of drift: the tool comes from `--group dev` and uv.lock
# owns the version, so there is no `additional_dependencies` left to drift.
LINT_TOOLS   = conflict ruff ruff-format mdformat clang-format \
               clang-tidy phase-conversion alloc-helpers stimulus-sources \
               retired-names retired-symbols repo-links broker-links clone-notes ci-pipefail rust-abi \
               pipefail-readers \
               header-example-arity \
               wfm-enum-tables fmod-fold lgamma-reentrant full-scale \
               bench-timer bare-libm stop-handler gnu-flags workflow-tag-triggers \
               version-literals text-encoding cmake-script-policy \
               test-registration \
               complex-include \
               why-param header-file-blocks doc-claims public-symbols \
               namespace-list umbrella \
               curl-fail apt-stall \
               warnings-exempt stock-images action-pins uv-pin uv-lock tlm-name-join \
               ring-internals size-mul named-args acq-pfa-split \
               budget-windows \
               finding-citations test-all-ci changelog-fragments dup-include \
               windows-macro-names source-fields fixed-tmp-paths \
               bench-threads one-body repo-root python-floor \
               github-view
FORMAT_TOOLS = ruff-format ruff mdformat github-view named-args clang-format

# ruff reads its own excludes from pyproject's [tool.ruff] extend-exclude
# (*.pyi, vendor, the re-export __init__.py shims), so the path list is just
# the tree.
RUFF_PATHS = .

# mdformat's own --exclude needs Python >=3.13 (it uses glob.translate), so the
# file list is built from `git ls-files` minus this regex instead — which also
# keeps the exclusions in ONE place rather than mirrored into the hook config.
# Generated, not hand-written: docs/c-api/ is mkdoxy output from the C headers;
# docs/benchmarks.md is `make bench-docs` output (mdformat would realign its
# tables on every regen -> spurious diffs); docs/**/archive/ are frozen
# snapshots (and one trips a plugin render-consistency bug across mdformat-gfm
# versions); examples/*/docs/ is the docs stub `jm new` scaffolds for a nested
# jm project, which `jm apply` recreates; src/doppler/.*/tests/validation/ holds
# each object's results.md, written by that folder's own validate.py, so
# reformatting it would drift against the next regeneration. vendor/ is not
# ours.
MD_EXCLUDE_RE = ^(vendor/|docs/c-api/|docs/example-projects/|docs/guide/wfmgen/options\.md$$|docs/benchmarks\.md$$|docs/.*/archive/|examples/[^/]+/docs/|src/doppler/(.*/)?tests/validation/)

LINT_ruff        = $(RUFF) check --fix --unsafe-fixes $(RUFF_PATHS)
LINT_ruff-format = $(RUFF) format $(RUFF_PATHS)

# ── C formatting ─────────────────────────────────────────────────────────────
# The exclusions live HERE, not in the hook config, for the same reason
# MD_EXCLUDE_RE does: one place, and `make format` cannot disagree with the
# hook about which files are ours.
#
# native/inc/** carries jm-injected public declarations, and *_ext.c are jm
# aggregators — both regenerated by `jm apply`, so formatting them drifts the
# manifest gate. `(^|/)` rather than `^`: examples/downstream-jm is a separate
# jm project living in-tree with its own native/inc, and an anchored pattern
# misses it — clang-format then ping-pongs with jm over its generated headers
# forever. vendor/ is the pristine upstream FFT cores (pocketfft / PFFFT).
#
# jm_bench.h and jm_test.h joined that list once jm 0.59.0 could SAY they had
# diverged. They are jm's create-only files, exactly like the jm_*.h under
# native/inc/ — the only reason they were formatted is that they live under
# native/benchmarks/ and native/tests/, which the path pattern above never
# reached. The cost was invisible until gh-949: `jm status` reported
# jm_bench.h as OUTDATED on a tree whose content is byte-identical to jm's,
# because doppler's own formatter had rewritten it from K&R to GNU. Measured
# — strip all whitespace from both and the hashes match. Its siblings under
# native/inc/ were absent from that same report, which is the control.
#
# So the exclusion is what makes the new signal mean something: with these
# formatted, OUTDATED fires forever on a file nobody needs to act on, and a
# real upstream change would arrive into a line already being ignored.
#
# test_<obj>_symbols.c (jm 0.77.0) is the same case once more, and worse: jm
# regenerates it on every apply and does NOT run c_format_command over it, so
# formatting it here made all 84 STALE in `jm status --check` -- a drift gate
# red on files nobody edited.
C_EXCLUDE_RE = (^|/)(native/inc/|vendor/)|(^|/)jm_(bench|test)\.h$$|_ext\.c$$|_symbols\.c$$|$(DOWNSTREAM_GEN_C_RE)

# The downstream example's per-object fragments are jm-owned
# (`fragment = "generated"`), and that project sets no c_style, so jm renders
# them in its own style -- as it does the module's `_ext.c` aggregator, which
# the `_ext\.c$` alternative above already leaves alone. Formatting them here
# would make its drift check report them STALE; that check is their gate.
#
# The set is read from jm's own ownership stamp, the `/* jm:generated` banner
# on a fragment's first line, not from a file-name pattern. A pattern on
# `_ext_<obj>.c` also caught the HAND-WRITTEN `_ext_<obj>_extra.c` the
# example's README tells authors to use, which then went unformatted by
# anyone. An empty set yields `^()$`, which matches no file.
DOWNSTREAM_GEN_C_RE := ^($(shell git grep -l '^/\* jm:generated ' -- \
    'examples/downstream-jm/native/src/*.c' 2>/dev/null \
    | sed 's/\./\\./g' | paste -sd'|'))$$

# ...except the `_ext.c` of a `no_generate` module, which is HAND-WRITTEN: the
# blanket exclusion left it formatted by nobody until `jm apply`, whose c_style
# pass walks all of native/src, rewrote it under whoever applied next
# (buffer_ext.c after doppler#1432). Derived from the manifest, so a migrated
# module leaves the set by itself.
#
# The hand-written list is taken BEFORE the pipe, and its failure stops the
# target (#2361). It used to be the second half of a `{ ...; }` group piped
# into xargs: POSIX sh has no pipefail, so a failing `list_hand_ext_c.py`
# only shortened the list and the target still exited 0 -- a gate reading
# green while checking less. It also ran a bare `uv`, which ignores the
# `UV=` override, so a box whose uv is not the pin dropped those files
# every time.
C_FILES     = git ls-files '*.c' '*.h' | grep -Ev '$(C_EXCLUDE_RE)'
HAND_EXT_C  = $(UV) run python scripts/list_hand_ext_c.py

LINT_clang-format = @hand=$$($(HAND_EXT_C)) || exit $$?; \
    { $(C_FILES); printf '%s\n' "$$hand"; } \
    | xargs -r $(CLANG_FORMAT) -i --style=file

# clang-tidy does NOT take clang-format's file list, and sharing C_FILES was
# the reason its first real run emitted 6916 lines of which ~1700 were noise.
# clang-format formats any file it is handed; clang-tidy COMPILES one, so it
# needs a translation unit that compile_commands.json actually has an entry
# for. C_FILES has three kinds of file that are not that: the per-object
# `*_ext_<obj>.c` fragments (105 of them) are #included into the generated
# aggregator and never compiled alone, so each one fails on PyObject_HEAD;
# examples/downstream-jm is a separate jm project with its own build tree, so
# every file there fails on a header it cannot find; and a bare .h is not a TU.
# A parse failure is not a finding — it is the gate not running on that file,
# which is the failure mode this whole exercise exists to remove.
#
# Scope is the LIBRARY, not the harnesses. native/tests and native/benchmarks
# carry ~4900 diagnostics, 4587 of them cert-err33-c for an unchecked printf
# return in a test — a real rule, aimed at code where nobody is reading the
# screen. Holding shipped code to it while a test prints freely is the honest
# split, and it is what keeps the gate at zero rather than behind a ratchet.
#
# native/inc is covered WITHOUT being listed: .clang-tidy's HeaderFilterRegex
# surfaces header diagnostics through whichever TU includes them. That is also
# why it must not be listed — clang-tidy would then own a file jm generates.
# The object half of `_ext_<obj>.c` is the CLASS name, so it is CamelCase for
# Resampler/RateConverter/HalfbandDecimator — a lowercase-only character class
# misses exactly those three and lets 53 parse failures back in.
TIDY_FILES = git ls-files 'native/src/*.c' | grep -Ev '_ext(_[A-Za-z0-9_]+)?\.c$$'

LINT_clang-tidy   = @$(TIDY_FILES) | xargs -r $(CLANG_TIDY) -p $(BUILD_DIR) --quiet
# clang-tidy has no Windows ARM64 wheel in any release, so pyproject.toml's
# dev group leaves it out there (#3820) and this lint is unavailable on a
# native arm64 Windows build. It says so and fails, rather than reporting no
# findings from a tool that never ran; MSVC_ARCH=x64 runs it emulated.
# The backslash keeps make from reading the rest of the line as a comment
# (test_lint_clang_tidy_arm64.py).
ifeq ($(OS)_$(UV_PYTHON_ARCH),Windows_NT_aarch64)
LINT_clang-tidy   = @echo "lint-clang-tidy: not available on Windows ARM64:" \
    "clang-tidy publishes no win_arm64 wheel (\#3820). Run it with" \
    "MSVC_ARCH=x64, or on another platform."; exit 1
endif

# FIRST in LINT_TOOLS, and that ordering is the point rather than a
# preference: mdformat NORMALISES a conflict marker instead of refusing it, so
# a check that runs after it is looking for something the formatter has already
# rewritten. Check-only, so not in FORMAT_TOOLS. Logic lives in the script
# rather than inline here so a test can run it over seeded files — a lint
# target whose only exercise is corrupting the repo is a target nobody proves.
LINT_conflict = ./scripts/conflict-check.sh

# Check-only, so it is in LINT_TOOLS but deliberately NOT in FORMAT_TOOLS.
# nco_core.h calls confining the double->phase-word conversion "a STRUCTURAL
# rule rather than a stylistic one", and records that duplicated copies have
# already drifted once (one truncated while a sibling rounded). A rule with
# no gate behind it is how that happened; this is the gate.
LINT_phase-conversion = $(UV) run python scripts/check_phase_conversion_sites.py

# A version-site file states the version ONCE. A second literal is bumped by
# nothing, and it turns `ci-changes` (which substitutes old -> new across each
# changed file) into src=true on every release PR -- the full matrix, forever,
# failing closed and therefore silently. v0.53.0's release PR found the first:
# a comment spelling `libdoppler.so.0.52.0`.
LINT_version-literals = $(PY3) scripts/version_sites.py --check-literals

# Folding a value into [0, m) has one home, dp_fmod_pos() in clib_common.h:
# the fmod-then-add-if-negative fix-up had been written by hand five times
# (a code phase, a harmonic, a table index, the DLL's replica tap, a
# hand-over phase) before #1249 gave it one. No allowlist -- every copy was
# converted when the gate landed.
LINT_fmod-fold = $(UV) run python scripts/check_fmod_fold_sites.py

# A ring's head, tail and mask are buffer.h's alone. acq, detector and
# detector2d each rebuilt the ring's operations from the struct (free space,
# a frame pointer, a reset by two stores) until #1895 moved them onto its
# API; this holds them there. What is left is a ratchet that only shrinks:
# scripts/.ring-internals-ratchet, against the merge base with
# RING_INTERNALS_BASE (#1426).
RING_INTERNALS_BASE ?= origin/main
LINT_ring-internals = $(UV) run python scripts/check_ring_internals.py \
    --base $(RING_INTERNALS_BASE)

# A checked size product has one home, dp_size_mul() in clib_common.h (and
# dp_size_mul_sat() for an upper bound). The `n > SIZE_MAX / k` guard was
# hand-written at every site, spelled a different way each time, and one
# file grew three wrapping products in two review rounds. What is left is a
# ratchet that only shrinks: scripts/.size-mul-ratchet, against the merge
# base with SIZE_MUL_BASE.
SIZE_MUL_BASE ?= origin/main
LINT_size-mul = $(UV) run python scripts/check_size_mul_sites.py \
    --base $(SIZE_MUL_BASE)

# A wire format's full scale has one home, dp_format_full_scale(). doppler
# had FOUR private copies of the constant plus the arithmetic around it
# (wfm_sink, wfm_writer, wfm_reader, pocketfft) and they had already drifted:
# the three wfm ones truncated where every cvt converter rounds -- 6.0 dB of
# extra quantisation noise on every integer wire type -- and all four used
# 2^(N-1)-1 where cvt uses 2^(N-1), so wfm.Reader and cvt.I16ToF32 disagreed
# on 2.3% of int16 codes (#1117). Fires on a file naming the full scale of
# two or more WIDTHS, which is a table; one width's two clamp bounds stay
# legal. No allowlist -- every copy was converted when the gate landed.
LINT_full-scale = $(UV) run python scripts/check_full_scale_sites.py

# The monotonic clock a benchmark times with has one home, jm_bench_now_ns()
# in the vendored native/benchmarks/jm_bench.h. All 106 benchmarks used to
# open `clock_gettime(CLOCK_MONOTONIC)` themselves and carry their own
# four-line `elapsed_sec()` -- 85 copies of one primitive, the same shape as
# fmod-fold and full-scale above, and undrifted only because nobody had yet
# needed to touch it. The UCRT has no clock_gettime, so it was also why every
# benchmark failed to compile on Windows; jm 0.76.4 (gh-1341) put the clock
# in jm_bench.h over QPC/clock_gettime and doppler re-vendored it. No
# allowlist -- every copy was converted when the gate landed. CLOCK_REALTIME
# and struct timespec stay legal: bench_stream.c wall-clock-stamps NATS
# messages and sleeps intervals, which is a different clock for a different
# job, and it is POSIX-only by its own CMake guard.
LINT_bench-timer = $(UV) run python scripts/check_bench_timer.py

# A telemetry probe name "<prefix>.<suffix>" has one home, dp_tlm_name_join()
# in dp_tlm_core.c, which refuses a name that would not fit. Ten
# set_telemetry implementations used a bare snprintf, which truncates
# silently and aliases two probes onto one registry entry (#676). The gate
# refuses a "%s. literal in any file that registers or attaches probes,
# composites included (#1944). No allowlist -- every site was converted by
# #1898.
LINT_tlm-name-join = $(UV) run python scripts/check_tlm_name_join.py

# libm has one spelling in a link line, ${DP_MATH_LIBRARY} -- resolved once in
# the root CMakeLists by find_library, so it is a path on POSIX and empty on
# Windows, where the UCRT carries the math functions and a bare `m` means
# `m.lib`, which does not exist. That is how the Windows link died after all
# ~576 objects compiled (#1364): 85 hand-written link lines named `m`, plus
# eight `extra_link_libs = ["m"]` in the manifest that jm rendered verbatim.
# No allowlist -- every one was converted when the gate landed. Scoped to
# doppler's own CMake project by DERIVING the owning project(), because a
# separate project in the tree never sees DP_MATH_LIBRARY.
LINT_bare-libm = $(UV) run python scripts/check_bare_libm.py

# One place installs a handler for Ctrl+C and the other stop signals,
# native/src/dp_interrupt.c: a second one either swallows the signal, and a
# blocked wait never ends, or is replaced and never runs. Read are the library,
# the examples and the docs' code. No exceptions file.
LINT_stop-handler = $(UV) run python scripts/check_stop_handler.py

# A GCC-style flag in target_compile_options() is silently dropped by
# clang-cl; dp_gnu_compile_options() spells it for either driver (#1360).
LINT_gnu-flags = $(UV) run python scripts/check_gnu_flags.py

# lgamma() writes the global signgam, so two threads race on it -- found by
# TSan the first time a pool of receivers rebuilt their chains across
# threads (#1260). dp_lgamma() in clib_common.h wraps lgamma_r() once; a
# bare lgamma in library C is the next race. No allowlist.
LINT_lgamma-reentrant = $(UV) run python scripts/check_lgamma_sites.py

# A benchmark's scratch file at a fixed /tmp/ path is shared by every copy
# running at once; bench-ab's parallel mode runs ten, and the wfm_reader
# bench segfaulted in five (#3640). The function is bench-ab's check too.
LINT_fixed-tmp-paths = $(UV) run python scripts/check_fixed_tmp_paths.py

# A row that runs more than one thread declares it in its params,
# threads=<N|all>: bench-ab's parallel mode pins a pass to one CPU and finds
# such a row by that spelling alone, and correlator's _t8 rows and the ring
# buffer's producer thread were paired as single-threaded (#3671). Per file;
# the per-row gap is #3672.
LINT_bench-threads = $(UV) run python scripts/check_bench_threads.py

# A header included twice in one preprocessor branch is invisible to the
# compiler -- the include guard swallows the copy -- so nothing failed when
# burst_capture_core.h included correlator_core.h three times and three
# more headers did the same (gh-2752, step 4c). Scans every tracked .c/.h
# except vendor/; C_FILES is not the list, because it leaves out the
# native/inc headers where every one of those repeats was. No allowlist.
LINT_dup-include = $(UV) run python scripts/check_dup_includes.py

# <windows.h> defines near, far, IN, OUT, small and others as object-like
# macros, so an identifier with one of those names breaks only the Windows
# legs (PR #1975, PR #3071). Every tracked .c/.h except vendor/; uses that
# predate the gate are scripts/.windows-macro-names-exempt, which only shrinks.
LINT_windows-macro-names = $(UV) run python scripts/check_windows_macro_names.py

# The acquisition engine prices a gate at three sites, and only the commit
# site has an exact pin (test_correlator_search.c). Each must split pfa over the one
# count, search_band_cells(): a hand count of the native cells re-inlined at
# the sizer or the non-coherent ascend fired the engine at about twice its
# pfa and passed every test (doppler#2218).
LINT_acq-pfa-split = $(UV) run python scripts/check_acq_pfa_split.py
# No receiver measurement opens its error-rate window on an analytic
# budget alone (#3231): budget-window calls per file, held to the
# shrink-only scripts/.budget-window-exempt.
LINT_budget-windows = $(UV) run python scripts/check_budget_windows.py

# A validation finding is cited by its key or its claim, never by its number
# (#2059). A report numbers findings by position and resolves `R.ref(key)` at
# render, refusing a typed number there; a C test, header, page or example has
# no render step, so a number in it re-points silently when a finding before
# it is dropped -- #2056 left five such citations. Both directions: no typed
# number anywhere tracked, and every `finding \`key\`` names a key some
# validate.py records, so a renamed finding cannot leave a citation behind.
# Registration-free (git ls-files). PY3: stdlib only, the patterns
# loaded by path from the one declaration Report also imports.
LINT_finding-citations = $(PY3) scripts/check_finding_citations.py

# Path.read_text() without an encoding decodes with the locale codec, which
# is cp1252 on Windows: the first Windows run of the suite lost three test
# modules to it at collection, and 68 such reads sat in the package, library
# code included (doppler#1457). Every one was made explicit; no allowlist.
LINT_text-encoding = $(UV) run python scripts/check_text_encoding.py

# A correlator function that a byte-equality test relies on is one compiled
# body (CORR2D_ONE_BODY): an inlined copy per caller was vectorized
# differently by GCC 16 at -march=native with AVX-512, and the 1-D and 2-D
# twins differed in the last bits (#3782); GCC 13 on AArch64 did the same
# by fusing (#2831). The list is ONE_BODY in the script, its one home.
# PY3: stdlib only.
LINT_one-body = $(PY3) scripts/check_one_body.py

# A trusted internal allocation goes through clib_common.h's abort-on-OOM
# helpers, because the alternative is an unwind path no test can reach --
# uncoverable by construction, against a patch-coverage gate every changed C
# line has to satisfy. The helpers landed 2026-07-21 and the rule then lived
# in a memory file and nowhere else, so nothing extended it and a bare malloc
# beside a helper call passed every gate the repo had. Ratcheted: the 313
# sites that predate it may only shrink. Its second rule
# (scripts/_alloc_products.py): no inline product in ANY size argument of an
# allocator -- malloc, realloc, calloc and the dp_x/dp_*n helpers -- since
# `calloc (a * b, size)` has wrapped `a * b` before calloc's own check;
# dp_mallocn / dp_xmallocn / dp_xreallocn take the factors instead.
# scripts/.alloc-product-ratchet holds the sites that predate it, shrink-only.
LINT_alloc-helpers = $(UV) run python scripts/check_alloc_helpers.py

# The list of files exempt from the -Wall -Wextra gate (`warnings-check`, below):
# every entry exists, and none was ADDED since the merge base -- it may only
# shrink. The build half needs two compilers and a Release build, so it is a
# CI gate (GATES_DEPS), not a lint.
LINT_warnings-exempt = $(UV) run python scripts/check_warnings.py --exempt-only

lint-alloc-helpers-baseline: ## Re-record both alloc ratchets after converting some
	@$(UV) run python scripts/check_alloc_helpers.py --update-baseline

# A rename is finished when the old name appears NOWHERE, and that is a
# different event from the build going green. fec_ -> ccsds_tm_ (#828) went
# green with eleven occurrences of the retired prefix still in the tree --
# five of them the NAME a C test prints, which no compiler can notice. The
# list is data, added by the commit that retires a name.
LINT_retired-names = $(UV) run python scripts/check_retired_names.py

# ...and nothing REQUIRED the row: #2886 removed every dp_corr_* symbol with
# none, and a caller it missed broke every Build job (#2905). A public
# symbol or native/inc/doppler header gone since the merge base needs a row.
LINT_retired-symbols = $(UV) run python scripts/check_retired_symbols.py

# The docs point at the RELEASE the reader installed, not at main
# (doppler#2857): no `blob/main` link and no `git clone` without --branch outside
# the pages docs/.main-links-allowed names, and every pinned link names a file
# that exists in the tree and at the tag. The tag is fetched when it is not
# local, and a CI run that cannot get it FAILS: a skip would make this check
# nothing where checkouts carry no tags.
LINT_repo-links = $(UV) run python scripts/check_repo_links.py

# A page that needs a NATS broker links the page that says how to run one
# (doppler#2857): doppler is a client, and nothing else tells a reader what to
# start. Discovered over docs/; exemptions are data, in docs/.broker-link-exempt.
LINT_broker-links = $(UV) run python scripts/check_broker_links.py

# A page that runs a repository-only command (`make build`, `./build/...`,
# `docker compose`) carries a pinned `git clone` (doppler#2857). Discovered
# over docs/; exemptions are data, in docs/.clone-note-exempt.
LINT_clone-notes = $(UV) run python scripts/check_clone_notes.py

# A `cmake -P` script inherits no policies: without its own
# cmake_minimum_required every policy is OLD, which CMake 4 hides and the CMake
# CI runs does not (#1578: IN_LIST failed every Linux build). PY3:
# the script imports nothing outside the standard library.
LINT_cmake-script-policy = $(PY3) scripts/check_cmake_script_policy.py

# Code in the package finds the repo root with repo_root(), never by counting
# directories up from __file__: the coverage job runs a copy two levels deeper,
# where the count ends inside build-cov/ (#2711). No allowlist. PY3: the script
# imports nothing outside the standard library.
LINT_repo-root = $(PY3) scripts/check_repo_root.py

# A call argument newer than requires-python, zip(strict=) so far. ruff's
# target-version holds the syntax to the floor and not the library. PY3: the
# script imports nothing outside the standard library.
LINT_python-floor = $(PY3) scripts/check_python_floor.py

# A test registered under an if() is registered in every branch, as a
# reported skip, dp_test_not_here(), where it cannot run: a configuration
# that drops one without a word passes without it (#3821, #3816). PY3: the
# script imports nothing outside the standard library.
LINT_test-registration = $(PY3) scripts/check_test_registration.py

# native/ C includes doppler/dp_complex.h, never <complex.h>: MSVC's has no
# crealf/cimagf/cabsf for _Complex float, so a direct include compiles on
# every platform but Windows (#3803). So do the consumer programs meant to
# build there (#3874). No allowlist. PY3: stdlib only.
LINT_complex-include = $(PY3) scripts/check_complex_include.py

# A header's example block is compiled by NOTHING. `docs/**` fences are built
# -Werror against libdoppler.a; a header's is rendered by doxygen, published
# to docs/c-api/**, and -- for a constructor -- transplanted by jm into the
# .pyi a Python user reads, and not one of those paths type-checks it. So
# dp_mpsk_receiver_create()'s example passed SIXTEEN arguments to a fifteen-
# parameter function, and dp_ber_meter_score()'s passes eleven to five. This is
# the cheap half of #1082: arity only, no compiler, no stand-in preamble for
# the locals an example fragment references. Python doctest blocks are
# skipped on their `>>>` -- they carry the binding's arity, not the C one.
# Ratcheted: the 11 that predate it may only shrink.
LINT_header-example-arity = \
    $(UV) run python scripts/check_header_example_arity.py

# Integer-coded arguments are passed by name: no PSD window or averaging
# mode, and no Spectrogram mode, is an integer literal in a tracked .c, .h or
# .md. The constructors take a plain int, so the compiler cannot refuse `0` or
# `1`, and a number hides which choice was meant -- #2097 swapped the
# Spectrogram's modes, and a numbered call would have changed meaning without
# a diff (#1968); #1894's review found 283 more. The names come from the C
# enums `SSOT: enum=X` binds to just-makeit.toml (wfm-enum-tables rule 7),
# read with that gate's parser, so this keeps no copy of them. `--fix` writes
# the names, which makes this target the fixer `make format` runs too.
# Registration-free (git ls-files). `uv run`: it reads the manifest's TOML.
LINT_named-args = $(UV) run python scripts/check_named_args.py --fix

# A docs page reads on GitHub as well as on the site (#4163): a callout is
# `> [!NOTE]`, never `!!!` or `???`, and a page that includes code with
# `--8<--`, which GitHub cannot fill in, opens with a link to itself on the
# site. `--fix` writes that line, so `make format` is the only hand it needs.
LINT_github-view = $(UV) run python scripts/check_github_view.py --fix

# A refusal names its cause through `const char **why` -- a static sentence,
# written only on refusal, NULL allowed, never freed. Every public refusal API
# already did, and nothing said so, so the next one proposed a second shape
# (`char *why, size_t why_cap`). Derived from native/inc/**, never a list:
# every parameter named `why` or `*_why` must be exactly `const char **`.
# Rule: docs/dev/contributing/error-convention.md. PY3: stdlib only.
LINT_why-param = $(PY3) scripts/check_why_param.py

# doxygen-check's coverage pass (EXTRACT_ALL=NO) skips every member of a
# header with no @file block, without a warning: 19 headers and 118
# undocumented members hid that way. Doxygen cannot report it, so this does,
# over the pass's own scope (the Doxyfile's INPUT and excludes, plus
# DOXYGEN_COVERAGE_EXCLUDE). PY3: stdlib only.
LINT_header-file-blocks = $(PY3) scripts/check_header_file_blocks.py \
    $(addprefix --exclude ,$(DOXYGEN_COVERAGE_EXCLUDE))

# The shared libraries export what native/inc/** publishes and nothing else
# (doppler#1164). cmake/public-symbols.txt is that set, read by the build
# without Python; this holds it to the headers. `make public-symbols`
# rewrites it. PY3: stdlib only.
LINT_public-symbols = $(PY3) scripts/gen_public_symbols.py --check

# The list of public C names without the dp_ prefix only shrinks (#4099).
# This half asks git and needs no compiler; `namespace-check` reads the
# headers with clang and runs in the C job.
LINT_namespace-list = $(PY3) scripts/check_namespace.py --list-only

# doppler/doppler.h reaches every public header, or the header is named with
# the reason it stays out, and a C example that includes four or more takes
# the umbrella (#4136). PY3: stdlib only.
LINT_umbrella = $(PY3) scripts/check_umbrella.py

public-symbols: ## Rewrite cmake/public-symbols.txt from native/inc (the export list's source)
	@$(PY3) scripts/gen_public_symbols.py

# The snippet runners execute every docs fence and test_examples.py every
# example, so broken code is caught. Code that checks NOTHING is not: a bare
# `np.array_equal(a, b)` statement runs, discards its answer, and the page
# still tells the reader a and b are equal. This refuses a claim computed and
# dropped, and an example with no assert/raise/sys.exit(<expr>) at all
# (doppler#1682). Discovery is the snippet runners' own, imported.
# PY3: the script needs nothing outside the standard library and the
# source tree.
LINT_doc-claims = $(PY3) scripts/check_doc_claims.py

# A waveform name table's ORDER is the C enum value, so a second copy does not
# fail to compile -- it maps a flag to the wrong waveform. just-makeit.toml has
# claimed to be the tables' one source since gh-285; measured, that was true of
# the Python binding only, while C kept twelve in wfmgen.c, seven in wfm_json.c
# and three in wfm_names.h, one pair already in OPPOSITE orders (#760). This
# holds the one header to the manifest's [[enum]] blocks, to the C enums that
# pin the indices, and to the no-second-home rule.
# Design: docs/design/waveform-enum-ssot.md
LINT_wfm-enum-tables = $(UV) run python scripts/check_wfm_enum_tables.py

# Every owned Field of dp_wfm_source_t (a dp_wfm_seq_t member) is mentioned at each
# of the four hand-written sites that own a source's arrays, so a new one
# cannot be missed in a fourth file (mac_header was missed by the Plan).
# Why not one shared list: the sites own different subsets on purpose.
LINT_source-fields = $(UV) run python scripts/check_source_owned_fields.py

# A CI step may not throw away the exit code it just produced. The default
# Actions shell is `bash -e`, where a PIPELINE reports the last command's
# status -- so `make coverage | tee coverage.txt` was green over a recipe that
# had failed, and the missing report only surfaced one step later as the patch
# gate opening an lcov that was never written. Same shape as the leading `-`
# this repo removed from the coverage pytest: the code is computed and then
# discarded. Registration-free -- it walks every workflow and composite action,
# so a new file is covered the moment it exists.
LINT_ci-pipefail = $(UV) run python scripts/check_workflow_pipelines.py

# ...and no pipe in that shell feeds a reader that stops early. Under
# pipefail, `producer | grep -q` (or head, sed q, awk exit) fails with
# rc 141 when the reader exits before the producer has finished writing,
# and a `!` in front inverts that, so an `if` or a `! ... || die` gate
# decides by timing. The rules are the vendored
# scripts/pipefail-readers.py's (standard.mk says each repo runs it over
# its own shell); this is doppler's execution home for it, which #3388
# vendored and nothing ran (#3389). Registration-free: every tracked
# shell script, workflow and composite action, read from git at run
# time, so a new file is held the moment it is tracked. vendor/ is not
# ours to edit.
PIPEFAIL_READER_FILES = $(shell git ls-files '*.sh' \
    '.github/workflows/*.yml' '.github/workflows/*.yaml' \
    '.github/actions/*/action.yml' '.github/actions/*/action.yaml' \
    | grep -v '^vendor/')
LINT_pipefail-readers = $(PY3) scripts/pipefail-readers.py --pipefail-only \
    $(PIPEFAIL_READER_FILES)

# A push trigger with only `paths:` fires on every TAG push (GitHub ignores
# paths for tags): ci-image.yml rebuilt the image on each release tag.
LINT_workflow-tag-triggers = $(UV) run python scripts/check_workflow_tag_triggers.py

# A curl without --fail saves an HTTP error page as the file and exits 0: the
# CI image build failed in `tar`, naming the wrong thing, on a transient error
# body, and `curl | bash` runs one (doppler#1738). Every curl in
# deploy/docker/ and .github/ must say --fail.
LINT_curl-fail = $(UV) run python scripts/check_curl_fail.py

# A stock image named by its bare Docker Hub name is an anonymous pull, and
# with several PRs in flight Docker Hub's 429 rate limit failed the Docker,
# glibc and package legs of PRs that changed nothing near them (#1950). Every
# stock image comes through STOCK_REGISTRY; the repo's own images (named for
# DOCKER_IMAGE) and other registries' are fine by rule. Vendored files are
# canonical's to fix, so their findings are listed, not failed.
# scripts/.stock-pull-exempt may only shrink from its state at the merge base
# with STOCK_IMAGES_BASE; the pre-commit job checks out at fetch-depth 0, so
# origin/main is there to read (#1979).
STOCK_IMAGES_BASE ?= origin/main
LINT_stock-images = $(UV) run python scripts/check_stock_images.py \
    --own-prefix $(DOCKER_IMAGE) --vendored "$(VENDORED_FILES) standard.mk" \
    --base $(STOCK_IMAGES_BASE)

# A tag or a branch in `uses:` can move, so the code a job runs changes with
# no commit here; the PyPI publish step was pinned to a branch (#4152).
LINT_action-pins = $(UV) run python scripts/check_action_pins.py

# uv.lock's bytes depend on the uv that writes it (doppler#1940), so uv is
# pinned once, in pyproject.toml's [tool.uv] required-version, and uv refuses
# every project command on any other version. This holds the INSTALLERS to
# it: setup-uv only through the composite action with `version-file`, every
# other installer through UV_VERSION.
# scripts/.bare-uv-allow (rule 4) may only shrink from its state at the merge
# base with UV_PIN_BASE, read the way STOCK_IMAGES_BASE's list is.
# `make test-all` runs every test target CI runs, or scripts/.test-all-exempt
# says why it cannot run locally: a branch green under test-all and red in CI
# is what #2886 was, twice.
LINT_test-all-ci = $(UV) run python scripts/check_test_all_covers_ci.py

# A changelog.d/ fragment the release cut would refuse (prose, or a `### `
# line) is red on the PR that adds it, not at `make release-pr`: two reached
# main and stopped the v0.80.0 cut halfway (#2896). `--lint` runs the
# assembler's own rule function, so the two cannot disagree.
LINT_changelog-fragments = $(UV) run python scripts/changelog-assemble.py --lint

UV_PIN_BASE ?= origin/main
LINT_uv-pin = $(UV) run python scripts/check_uv_pin.py --base $(UV_PIN_BASE)

# The artifact half: the committed uv.lock is exactly what the pinned uv
# writes. Checking the pin cannot establish that -- a textual merge or a hand
# edit produces a lock no uv wrote -- and `uv lock --check` cannot either: it
# passed on a lock in another uv's marker spelling, because uv keeps any lock
# that still resolves. LOCK_CMD forces the re-serialization; `--locked`
# makes it a read-only assertion that nothing would change. uv exits 1 for
# exactly that and 2 for its own errors -- an off-pin uv among them, which
# has already said why -- so only a 1 is explained as a stale lock.
define LINT_uv-lock
@if $(LOCK_CMD) --locked -q; then \
    echo "lint-uv-lock: OK -- uv.lock is exactly what uv $(UV_VERSION) writes"; \
else \
    rc=$$?; \
    if [ $$rc -eq 1 ]; then \
        echo "lint-uv-lock: uv.lock is not what uv $(UV_VERSION) writes."; \
        echo "  Re-lock with the pinned uv and commit the result: make lock"; \
    fi; \
    exit $$rc; \
fi
endef

# ffi/rust/ is the one binding jm does not generate, so `jm status --check`
# has nothing to say about it and an `extern "C"` block is a promise no
# compiler, linker or runtime ever checks. doppler#911 is what that cost: a
# control port declared `*const f32` against a C `const double *`, so C read
# twice the buffer it was handed, from a safe method, and the crate's own test
# passed because it used an all-zero control — the one input whose bit pattern
# is identical at both widths. Check-only, so not in FORMAT_TOOLS.
LINT_rust-abi = $(UV) run python scripts/check_rust_abi.py

# Stimulus and its measurement have ONE home, and it is the library: wfmgen
# (dp_wfm_synth_*/Synth) generates signal, dp_ber_* measures it. A private copy in a
# test, harness or example does not merely duplicate code -- it invents a
# CONVENTION, and the convention is what goes wrong silently. Measured: a
# 0.25-of-peak backoff in ratesync_demo under-drove RateSync ~40x in loop gain
# and failed its own lock assertion with nothing pointing at the level.
LINT_stimulus-sources = $(UV) run python scripts/check_stimulus_sources.py

# mdformat needs Python >=3.10 (see pyproject's dev group, where it carries a
# marker). On a 3.9 dev env it is simply absent, so skip with a notice rather
# than failing -- the CI lint job runs a modern Python and enforces it there.
#
# The skip is decided by the PYTHON VERSION, never by whether the tool started.
# It used to be `$(MDFORMAT) --version`, so a venv with a missing dependency
# (mdurl, or the mkdocs plugin) read as "unavailable", the target returned 0,
# and `make lint` was green locally while CI's mdformat rewrote the file
# (doppler#2857: docs/quickstart.md). A broken tool on Python >=3.10 now FAILS.
define LINT_mdformat
@if $(UV) run python -c 'import sys; sys.exit(sys.version_info < (3, 10))'; then \
    git ls-files '*.md' \
        | grep -Ev '$(MD_EXCLUDE_RE)' \
        | xargs -r $(MDFORMAT); \
else \
    echo "mdformat needs Python >=3.10; this venv is older -- skipping"; \
fi
endef

# ── Test ─────────────────────────────────────────────────────────────────────
# `test` is CTest (native/ unit tests); the Python suite is `test-python`.
#
# $(TEST_EXCLUDE_SWEEP) for the reason SAN_EXCLUDE_SWEEP and COV_EXCLUDE_SWEEP
# give, extended to the OPTIMISED suite -- doppler#1292 measured the
# instrumented ones and stopped there, so `make test` was the one consumer
# still paying for the whole set. Measured 2026-09-12, 20 cores, serial:
#
#   the 34 `sweep` validators are 88.5% of the C suite (294.2s of 332.4s);
#     the other 138 tests are 38.2s. Three validators added in the six days
#     to 2026-09-08 are 199.3s of that 294.2s on their own.
#   `make test` is what CI runs on EVERY platform build (ci.yml), so that
#     294.2s was paid three times per push -- ubuntu-22.04, ubuntu-24.04 and
#     macos-latest -- for one set of machine-independent numeric checks.
#
# They are not dropped, they are RELOCATED: `make test-sweep` runs them and
# the `sweep validators` CI job runs that, once, on the pinned image.
#
# TEST_SWEEP=1 puts them back -- `make test TEST_SWEEP=1` is the full C
# battery, as SAN_SWEEP=1 and COV_SWEEP=1 are for their suites.
TEST_EXCLUDE_SWEEP = $(if $(TEST_SWEEP),,-LE sweep)
# Every suite runs under LEAK_CHECK: a PASSING run must leave no file behind,
# in the source tree or (--ctest) in any test's working directory. Three C
# tests left 67 files in the build tree on every green run, and the same tests
# run by hand from the root dropped them there, gitignored and unseen. The
# wrapper returns the suite's own exit code when it fails. Stdlib-only, so it
# runs on whatever PY3 is in every CI image and matrix leg.
LEAK_CHECK    = $(PY3) scripts/check_test_leaks.py
# The shared memory ceiling (scripts/mem-guard.sh): every parallel pytest and
# every zensical command runs inside one capped systemd slice, so the docs
# build (6 GiB) and an xdist run cannot together exceed RAM and kill the VM --
# which they did twice, 2026-10-01 and 2026-10-03. `MEM_GUARD=0` skips it;
# `make mem-guard-check` fails on a heavy command that does not reach it.
MEM_GUARD_CMD = scripts/mem-guard.sh
# CTEST_SELECT narrows the C suite the way PYTEST_SELECT narrows pytest:
# `make test CTEST_SELECT='-R <re>'` runs only the matching ctests, still
# under LEAK_CHECK; `make test-asan` takes it too. Empty by default, so the
# full suite is unchanged.
CTEST_SELECT  ?=
# ctest's closing "100% tests passed, 0 tests failed out of N" counts a
# skipped test in the 100%. A test registered as a skip on this configuration
# (dp_test_not_here, label `not_here`, #3821) prints ***Skipped and is listed
# under "The following tests did not run"; this line says so once more, after
# the percentage, with the count, so the run never closes on the percentage
# alone. It reports, whatever the suite's exit code, and changes none.
NOT_HERE_NOTE = n=$$($(CTEST) --test-dir $(BUILD_DIR) -N -L not_here \
                    $(TEST_EXCLUDE_SWEEP) $(CTEST_SELECT) \
                    | sed -n 's/^Total Tests: //p'); \
                if [ -n "$$n" ] && [ "$$n" != 0 ]; then \
                    echo "make test: $$n of these tests are registered as"; \
                    echo "  SKIPPED on this configuration and did not run,"; \
                    echo "  though the percentage above counts them; each"; \
                    echo "  prints why (ctest -L not_here -V)."; \
                fi
# Seconds a test may take before ctest ends it and names it. One that hung took
# CI's macOS job with it for 90 minutes and left no output. The slowest takes
# 158 s in CI. Not on the sanitizer and coverage runs: there a sound test takes
# up to 2744 s.
CTEST_TIMEOUT ?= 600
TEST_CMD      = $(NATS_LEAK) $(LEAK_CHECK) --ctest -- \
                    $(CTEST) --test-dir $(BUILD_DIR) --output-on-failure \
                    --timeout $(CTEST_TIMEOUT) \
                    $(TEST_EXCLUDE_SWEEP) $(CTEST_SELECT); \
                rc=$$?; $(NOT_HERE_NOTE); exit $$rc
TEST_FAST_CMD = $(NATS_LEAK) $(LEAK_CHECK) --ctest -- \
                    $(CTEST) --test-dir $(BUILD_DIR) --output-on-failure \
                    --timeout $(CTEST_TIMEOUT) \
                    --stop-on-failure $(TEST_EXCLUDE_SWEEP) $(CTEST_SELECT); \
                rc=$$?; $(NOT_HERE_NOTE); exit $$rc
# The SELECTION must match CI's exactly, or `make test-python` means one thing
# locally and another in CI — which it did: local ran everything under src/,
# CI excluded the `docs_snippets` and `examples` markers. Those two markers have
# their own targets (`test-snippets`, `test-examples-python`), so excluding them
# here is what makes the suites add up instead of overlapping. PYTEST_ARGS is
# how CI adds its coverage reporting without changing what runs.
#
# The suite is embarrassingly parallel across module directories, and
# pytest-xdist is in the dev group, so `make test-python` runs it on every
# core. Override with `PYTEST_ARGS="-n 0"` to force serial.
#
# It is ON by default, in a way that costs nothing: pytest-benchmark disables
# itself under xdist ("Benchmarks cannot be performed reliably in a
# parallelized environment"), so a blanket `-n auto` would silently turn the
# benchmark tests under src/doppler/*/benchmarks/ into correctness-only runs —
# and a gate must not quietly measure less than it appears to. So the run is
# SPLIT: everything except those directories goes through xdist, and they get
# a second, serial pass. Nothing is downgraded and nothing is skipped.
#
# Measured on 8 cores: 274s all-serial -> 178s, as 60s for the parallel bulk
# (2493 tests) plus 117s for the serial benchmark pass (133 tests). Same
# 2626 passed / 6 skipped either way. The benchmark pass now dominates and is
# irreducible by parallelism BY DEFINITION -- pytest-benchmark needs a quiet
# machine, and min_rounds x max_time puts a floor of ~1s on each of its tests.
#
# Do NOT parallelize `test-stubs`: measured 2.35s -> 2.24s (startup dominates),
# and a text-mode .pyi shares ONE doctest namespace across the whole file, so
# any future finer-than-file split would break name bindings that earlier
# examples in the same file establish.
# Plain `=`, not `?=`: the command line still sets these, but an exported
# PYTEST_ARGS or TEST_PATHS left in a shell can no longer silently narrow
# the full suite, or the coverage step that passes PYTEST_ARGS itself.
PYTEST_ARGS     =
PYTEST_SELECT   = -m "not docs_snippets and not examples"
# Every src/doppler/<mod>/benchmarks directory, derived not listed.
PYTEST_BENCH_DIRS = $(wildcard src/doppler/*/benchmarks)
# ONE pass, and the benchmark directories are IN it -- as tests, not as
# measurements. `--benchmark-disable` says so EXPLICITLY: the fixture stays
# (so the 138 benchmark tests still run, and a broken benchmark script fails
# here, where it should) and nothing is timed.
#
# Explicit, because the alternative is implicit and conditional: pytest-
# benchmark also disables itself whenever xdist is active, which would leave
# this depending on `-n auto`. `PYTEST_ARGS="-n 0"` is a DOCUMENTED override
# (see the note above), and under it the timing would quietly switch back on
# inside the step everyone runs -- slower, and taking measurements nobody
# reads. `-p no:benchmark` is the wrong knob: it removes the fixture, and all
# 138 tests error with "fixture 'benchmark' not found". Both measured.
#
# MEASURING is `make bench-python`, and the separation is the point: tests are
# run constantly, benchmarks occasionally, and they answer different
# questions. This target used to do both -- a second, SERIAL pass over the
# benchmark dirs so pytest-benchmark would measure -- which put a measurement
# nobody was reading inside the step everyone runs. Measured in CI: 139s of a
# 268s step, on all SIX Python versions, ~14 minutes a run spent timing code
# on a shared runner and discarding the numbers. Timing on a shared runner is
# also the thing doppler#543 already deleted perf-regression.yml over.
#
# TEST_PATHS is WHAT pytest collects, and the only knob that narrows it:
# `make test-python TEST_PATHS=src/doppler/spectral/tests/test_psd.py`
# runs that file under the same mem-guard, leak check and flags as the full
# suite. Space-separated files or directories. A path given in PYTEST_ARGS
# instead is collected IN ADDITION to src/, so the whole suite runs (#1998),
# which is why sessions reached for a raw `pytest <file>` that skipped the
# guard and the leak check. `-k` still selects by name within TEST_PATHS.
# Not offered on `coverage`: it runs a copied package, and its number is a
# whole-tree number the coverage gates compare, which a narrowed run would
# quietly redefine.
TEST_PATHS      = src/
TEST_PYTHON_CMD = $(MEM_GUARD_CMD) $(NATS_LEAK) $(LEAK_CHECK) -- $(UV) run pytest $(TEST_PATHS) -v \
                      $(PYTEST_SELECT) --benchmark-disable -n auto $(PYTEST_ARGS) \
                      $(if $(BENCH_ROWS),--bench-rows=$(BENCH_ROWS_PY))
# The standard target's own description is generic; this line wins in
# `make help` (it is read before standard.mk) and names the knob.
test-python: ## Run the Python test suite (TEST_PATHS=<files/dirs> to narrow)
TEST_RUST_CMD   = cargo test --manifest-path $(RUST_DIR)/Cargo.toml

# Fail-closed: every src/doppler/examples/*.py (plus the standalone example) is
# discovered and run by the pytest gate -- no hand list to rot. Skips live in
# src/doppler/examples/.examples-skip (reasons mandatory).
TEST_EXAMPLES_CMD = $(MAKE) --no-print-directory test-examples-c

TEST_ALL_DEPS = test test-examples test-python test-examples-python \
                test-snippets test-stubs test-rust

# The stream suite's nats:// tests self-skip when 127.0.0.1:4222 is
# unreachable, so whether they RUN is a property of the environment, not of the
# test selection. CI started the broker with a bare `bash scripts/start-nats.sh`
# and tore it down with an inline `docker rm -f nats` written two different
# ways -- and `gates-check` scans for `make <target>`, so the one step that
# decides whether a whole transport is exercised was invisible to the gate that
# exists to catch CI-only steps. As targets they are visible, listed in
# GATES_PROVISION, and runnable before `make test-python` or `make coverage`.
#
# `docker rm -f` first because start-nats.sh runs `docker run --name nats`,
# which fails outright if a container by that name is already there -- fine for
# a fresh runner, wrong for a dev box running it twice.
nats-up: ## Start the NATS JetStream broker the nats:// stream tests need
	@docker rm -f nats >/dev/null 2>&1 || true
	@STOCK_REGISTRY=$(STOCK_REGISTRY) STOCK_MIRROR=$(STOCK_MIRROR) \
	    bash scripts/start-nats.sh
	@$(NATS_STREAMS) --check

# The remedy `nats-up` names. Deleting is guarded to DP_WORK_* and DP_KEEP, so
# a shared broker's other streams are reported and left alone.
nats-purge: ## Delete the JetStream streams that test runs left (DP_WORK_*, DP_KEEP)
	@$(NATS_STREAMS) --delete --quiet-when-absent

# Symmetric with start-nats.sh's two paths: kill the binary by its pidfile,
# remove the container if there is one. Both unconditionally and both quietly,
# because `nats-down` runs with `if: always()` after a failed job and must not
# turn "the tests failed" into "the cleanup failed too".
#
# EVERY WRITER IS STOPPED AND WAITED FOR BEFORE THE STORE IS REMOVED, and that
# ordering is the whole point. `kill` returns when the signal is QUEUED, not
# when the process is gone -- measured here, nats-server stayed alive for ~900
# further `kill -0` polls after `kill` returned, and a JetStream shutdown
# spends that window flushing stream state to disk. An `rm -rf` racing it
# empties a stream's msgs/ directory and then fails its rmdir on a file the
# server re-created in between:
#
#   rm: cannot remove '.../streams/DP_WORK_ep752264292/msgs': Directory not empty
#
# which is a cleanup step failing a job whose tests had passed. Reproduced
# deterministically against a writer that keeps writing through SIGTERM: with
# the wait it removes clean, without it, that exact message.
#
# The container comes down before the store too. It publishes no bind mount
# today, so it cannot be the writer -- but "stop every writer, then remove" is
# the invariant, and ordering it the other way would let a future bind mount
# reintroduce this silently.
#
# The removal itself cannot fail the target. That is the `if: always()` rule
# above: the store is a temp directory, and a surviving one is worth a warning
# and not worth converting a red test run into a red cleanup.
# THE STREAMS COME OUT FIRST, and that is the ordering this target was
# missing rather than a refinement. Everything below cleans up a broker THIS
# repo started -- the pidfile's process, the container, its own temp store.
# But start-nats.sh REUSES a broker already listening on 4222, and on that
# path there is no pidfile, no container and no temp store, so every step
# below is a no-op and the durable work queues simply stay. They accumulated
# to 5,236 streams / 40.8 GiB on one dev box, and because a work queue is
# keyed by an endpoint that repeats (dp-chain-<port>), a later run opened onto
# the previous era's queue and a compose test failed on 174,133 frames in a
# retired wire format. Deleting them needs the broker UP, so it happens here,
# before anything is killed.
#
# Non-fatal for the same reason the store removal below is: this runs with
# `if: always()` after a job that may already have failed, and a cleanup step
# must not convert red tests into a red cleanup.
nats-down: ## Stop and remove the NATS JetStream broker
	@$(NATS_STREAMS) --delete --quiet-when-absent \
	    || echo "nats-down: WARNING — could not purge DP_WORK_* streams"
	@pidfile="$${NATS_PIDFILE:-$${TMPDIR:-/tmp}/doppler-nats.pid}"; \
	 if [ -f "$$pidfile" ]; then \
	     pid="$$(cat "$$pidfile")"; \
	     kill "$$pid" 2>/dev/null || true; \
	     n=0; \
	     while kill -0 "$$pid" 2>/dev/null; do \
	         n=$$((n + 1)); \
	         if [ $$n -eq 100 ]; then kill -9 "$$pid" 2>/dev/null || true; fi; \
	         if [ $$n -ge 150 ]; then \
	             echo "nats-down: pid $$pid outlived SIGTERM+SIGKILL"; \
	             break; \
	         fi; \
	         sleep 0.1; \
	     done; \
	     rm -f "$$pidfile"; \
	 fi
	@docker rm -f nats >/dev/null 2>&1 || true
	@store="$${TMPDIR:-/tmp}/doppler-nats-store"; \
	 rm -rf "$$store" 2>/dev/null || rm -rf "$$store" 2>/dev/null || true; \
	 if [ -e "$$store" ]; then \
	     echo "nats-down: WARNING — $$store survived removal, so something is"; \
	     echo "  still writing to it. Not failing the target: this runs after a"; \
	     echo "  job that may already have failed, and the store is a temp dir."; \
	 fi
	@echo "nats-down: broker stopped"

# `gates` must run every gate CI does — enforced by `gates-check` (standard.mk),
# which scans ci.yml and fails on any `make <target>` CI runs that `gates`
# cannot reach. Every such target is here or in GATES_PROVISION; nothing is
# silently omitted. GATES_PROVISION is the setup/build steps a dev runs BEFORE
# gating (install the deps, build the tree), not gates themselves.
# nats-up/nats-down are provisioning, not gates: they decide whether the
# nats:// stream tests RUN at all (the suite self-skips on an unreachable
# broker), so they belong to the "bring the box up" half, the same as build.
# doppler's root compile_commands.json is a relative SYMLINK into the build
# tree, not a copy: it resolves to whatever the last configure wrote, so there
# is nothing to refresh and no staleness gate to add, and being relative it
# survives a worktree or a fresh clone. That is not a preference — the root
# entry had silently been a stale in-source COPY (247 entries against 425, cc
# off PATH with no -O3 -march), and scripts/bench_report.py reads it, so
# published benchmark records carried an unoptimized toolchain line.
#
# canonical takes `copy` or `symlink` (just-buildit.github.io#23, filed from
# here after its cp refused outright against the symlink doppler already had).
COMPILE_DB = symlink

# ccache-stats prints a hit rate; it asserts nothing and cannot fail the
# build, so it is provisioning/reporting rather than a gate. gates-check is
# what noticed -- CI called a target `gates` could not reach, and said so.
#
# gates-check only walks that ONE direction, though: CI -> gates. An entry
# below that no workflow runs passes it without a word, which is how
# test-ubsan and test-tsan sat here-adjacent and gated no PR for their whole
# lives (#1026). The mirror check belongs in standard.mk, which is vendored
# verbatim -- just-buildit/just-makeit#1158.
# package-c-tarball is the Windows job's BUILD step (it builds, installs and
# zips in one recipe, the one release.yml runs), so it is provisioning too.
#
# GATES_WINDOWS_ONLY are real gates whose execution home is ci.yml's binding
# Windows job, and which `make gates` -- run on the Linux dev box, as
# abi-check and glibc-gate already assume -- cannot run: complex-helpers-check
# reads clang-cl objects, and package-c-smoke consumes the archive
# package-c-tarball just built, a recipe that reconfigures the build tree
# without Python and must not be run on a dev box by `make gates`; and
# vcpkg-smoke needs a bootstrapped vcpkg (VCPKG_ROOT), which the Windows
# runner image carries and a dev box has no reason to; and wheel-smoke
# (ci.yml's wheel-smoke-windows, doppler#1586) installs the wheel that job's
# `make wheel` just built -- `make gates` builds none. Excluded
# by name, like provisioning, so that adding one is a visible decision.
GATES_WINDOWS_ONLY = complex-helpers-check package-c-smoke vcpkg-smoke \
                     wheel-smoke
# ci-changes is ci.yml's `changes` job: it CLASSIFIES the diff (is it a
# version bump alone?) so the matrix can skip, and gates nothing itself --
# the gating is `CI passed`'s, in scripts/ci_passed.py.
GATES_PROVISION = install-deps install-uv-pin install-docs-deps build \
                  toolchain-versions \
                  pyext nats-up nats-down install-deps-ci \
                  install-docs-deps-ci \
                  ccache-stats \
                  apt-stall-config \
                  package-c-tarball wheel sdist ci-changes $(GATES_WINDOWS_ONLY) \
                  package-deb package-rpm package-linux
GATES_DEPS    = lint lint-dft-isolation changelog-check release-notes-size-check \
                drift-check doxygen-check docs-check \
                gen-c-api-check \
                validate-check \
                test-all test-sweep pool-wait-check test-stubs test-snippets \
                test-rust bench-run-check bench-labels-pr-check \
                abi-check link-check installed-headers-check \
                cxx-headers-check namespace-check \
                exported-link-check symbol-prefix-check export-check \
                vendored-collision-check \
                test-asan test-ubsan test-tsan warnings-check \
                consumer-faces-check burst-pipeline-check rpm-consumer-check \
                uno-q-check uno-q-nats-check glibc-gate \
                check-isotime-parity nats-vendor-fresh-check \
                nats-vendor-flags-check \
                vendor-notices-check \
                coverage coverage-gate \
                docker-examples ci-run-check package-linux-smoke \
                check-artifact-licenses check-wheel-tags

# ── Build ────────────────────────────────────────────────────────────────────
# The vendored nats.c is configured from an EMPTY directory (#1936), because
# CMake drops the custom command's -D options when a stale cache names
# another compiler. Every CI tree is fresh, so nothing else exercises it:
# this seeds that stale cache (same compiler, another path), runs the real
# `make build` for the vendor target, and checks the vendor's CACHE for every
# option the custom command passes. The cache, not the exit code: with
# protobuf-c and OpenSSL installed the old bug builds green. Its own build
# dir, so it means the same on a dev box as in CI.
#
# The script DELETES that dir, so: plain `=` (an exported NATS_FRESH_DIR
# from the environment cannot aim it), the main tree is passed as
# --protect, and the script refuses anything outside the checkout, the
# checkout itself, or an existing dir it did not make. And the recipe does
# not name $(MAKE): GNU make runs any recipe that does even under `make -n`
# (standard.mk documents the hazard), so the script runs make itself.
NATS_FRESH_DIR = build-nats-fresh
nats-vendor-fresh-check: ## Prove the vendored nats.c keeps its options after a compiler change
	@$(PY3) scripts/check_nats_vendor_fresh.py \
	    --build-dir $(NATS_FRESH_DIR) --protect $(BUILD_DIR) --cmake "$(CMAKE)" \
	    $(if $(NATS_REQUIRE_PREMISE),--require-premise)

# The vendored nats.c adds /W4 on Windows and never turns -Wunused-function
# off there, so under clang-cl src/mem.h's unused NATS_FREE_STRINGS warned
# 78 times a build (#3906). cmake/nats-vendor-quiet.cmake appends the flag
# to nats_static, AFTER /W4; this reads the compile commands and requires
# that order for every nats.c source, and of one a clang compiled the switch
# of cmake/dp_clang_dfa_switch.cmake (#4318); with NATS_FLAGS_DB so must
# doppler's own build, whose database is one directory up. Bare, it configures nats.c alone as a
# Windows target under clang's cl driver (configure only, so no Windows SDK),
# which takes nats.c's real WIN32 branch on Linux. NATS_FLAGS_DB=<file>
# checks a compile database a real build wrote instead: the clang-cl CI job
# passes its own, and warnings-check passes each of its two.
# Plain `=` for the dir, as for NATS_FRESH_DIR: the script deletes it.
NATS_FLAGS_DIR = build-nats-flags
nats-vendor-flags-check: ## Prove the vendored nats.c gets -Wno-unused-function after its /W4, and the switch of #4318
	@$(PY3) scripts/check_nats_vendor_flags.py \
	    $(if $(NATS_FLAGS_DB),--db $(NATS_FLAGS_DB),\
	    --cross-windows $(NATS_FLAGS_DIR) --protect $(BUILD_DIR) \
	    --cmake "$(CMAKE)")

# Compile through ccache when it is installed, and silently not when it is
# not: bootstrap.toml lists it, but a checkout predating that, or a box
# provisioned another way, must still build. DERIVED rather than declared for
# the same reason the coverage target derives its profile runtime -- asking
# whether the tool is there beats asserting that it is.
#
# CMake caches the launcher in CMakeCache.txt, so an existing build tree keeps
# whatever it was configured with until it is reconfigured. That is why this
# reaches CONFIGURE, not the build step.
CCACHE_BIN   := $(shell command -v ccache 2>/dev/null)
CCACHE_FLAGS := $(if $(CCACHE_BIN),-DCMAKE_C_COMPILER_LAUNCHER=ccache,)

# Only when there is one (#2364): an empty -DPython3_EXECUTABLE= would make
# CMake search PATH and pick the system Python silently, which is the very
# swap this guards against. Absent, a configured tree keeps its cached one.
#
# `-U '_Python3_*'` drops what FindPython cached about that interpreter, so
# every configure probes it again. FindPython keys its cache on the
# interpreter's PATH: a venv rebuilt on another Python keeps its path
# (.venv/bin/python), so a configured tree went on building for the old
# version's include directory and ABI tag, and the extension it produced
# (capture.cpython-313-*.so) could not be imported by the interpreter it was
# built for (3.14). The probe is the interpreter run once.
PY_CMAKE_FLAG = $(if $(PYTHON_EXECUTABLE),\
                    -DPython3_EXECUTABLE=$(_PY_EXE_Q) \
                    -U '_Python3_*')
# Every configure that feeds a suite requires the tools its tests need, so a
# test is never dropped for want of one (#3821, cmake/dp_test_skip.cmake):
# here for build, pyext and warnings-check, and named in the coverage and
# sanitizer configures. The packaging and consumer builds leave it out.
DP_TEST_TOOLS_FLAG = -DDP_REQUIRE_TEST_TOOLS=ON
# The other answer, for a configure into a tree NO suite reads: glibc-gate's
# floor build (no Python in that image at all) and warnings-check's compiler
# trees. Explicit OFF rather than an empty flag, because an earlier ON stays
# in the tree's CMakeCache.txt. test_test_tools_flag.py holds that every such
# configure says one or the other.
DP_TEST_TOOLS_OFF  = -DDP_REQUIRE_TEST_TOOLS=OFF
CMAKE_FLAGS = -DCMAKE_EXPORT_COMPILE_COMMANDS=ON $(PY_CMAKE_FLAG) \
              $(DP_TEST_TOOLS_FLAG) $(CCACHE_FLAGS) $(CMAKE_ARGS)

# `CMAKE_FLAGS` reaches the CONFIGURE step only, and the standard's `build`
# ends with a bare `cmake --build $(BUILD_DIR)` — so there is no flag surface
# for `--parallel`, and doppler's build would drop from $(NPROC) jobs to one.
# CMake's own environment knob covers it, and covers it better: it applies to
# every `cmake --build` in the tree, including `pyext` and both downstream
# example builds, instead of only the one recipe a flag would reach.
export CMAKE_BUILD_PARALLEL_LEVEL = $(NPROC)

# clang-tidy and `scripts/bench_report.py` both look for the compilation
# database at the REPO ROOT, while cmake writes it into $(BUILD_DIR) — so the
# root entry is a second copy of a generated file, and a second copy goes
# stale silently. It did: the root database sat at a July in-source configure
# for weeks (247 entries against the build tree's 425, `cc` off PATH instead
# of the real `-march`/`-O3` line), so every consumer was reading flags no
# translation unit was actually compiled with, and nothing said so.
#
# A SYMLINK cannot drift — it resolves to whatever the last configure wrote,
# so there is nothing to refresh and no staleness gate to add. It is relative,
# so it carries no $(CURDIR) and works in a worktree or a fresh clone; the
# file is gitignored, hence the rule rather than a checked-in link. Hung off
# `build` (standard.mk's, extended here by prerequisite) so a clone gets it
# from the first build. `ln -sfn` is idempotent, and re-running while the
# link dangles — before the first configure — is harmless.
#
# It is a real file target rather than a .PHONY, so make skips it once the
# link is there. That also means `help-check` sees it: the target is listed in
# LOCAL_TARGETS and carries a `##` description like any other. Worth knowing
# why it has to be — help-check skips a file target that EXISTS, and this one
# is gitignored, so it exists on every developer's box and on no fresh
# checkout. Undocumented, it passes locally and fails only in CI.
# Canonical's `compile-commands` produces the root entry the same way, because
# COMPILE_DB is set to `symlink` above — so the explicit target and this
# build-time one agree by construction instead of racing to write the same
# path two different ways. This rule stays because it is hung off `build`: a
# fresh clone gets the database from its first build, without having to know
# to ask for it.
#
# Not on Windows: without Developer Mode, Git's `ln -s` makes a copy. That
# fails before the first configure, which is a fresh clone's first `make`,
# and a copy made later is the stale second file this link exists to avoid.
ifneq ($(OS),Windows_NT)
build: compile_commands.json
endif
compile_commands.json: ## Link the compilation database to the build tree
	@ln -sfn $(BUILD_DIR)/compile_commands.json $@

# Re-configures with BUILD_PYTHON=ON (default is OFF for C-only builds), then
# syncs so the venv sees the freshly built extensions.
#
# UV_SYNC_FLAGS can be overridden by dependents (e.g. just-build passes
# --no-group docs so the wheel build path never downloads the docs toolchain).
UV_SYNC_FLAGS ?=
define PYEXT_CMD
$(CMAKE) -B $(BUILD_DIR) -S . -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
    $(CMAKE_FLAGS) -DBUILD_PYTHON=ON
$(CMAKE) --build $(BUILD_DIR) --parallel $(NPROC)
$(UV) sync $(UV_SYNC_FLAGS)
endef

# Every target that builds for, or runs, PYTHON_EXECUTABLE goes through this
# first, so a uv that refuses fails THEM, loudly, instead of quietly building
# for the system Python (#2364). Targets that need no interpreter -- lint, the
# C suite -- are untouched.
# uv's reason is quoted with single quotes (it carries backticks), so any
# single quote inside it is closed, escaped and reopened.
_PY_ERROR_Q = '$(subst ','\'',$(_PY_ERROR))'
python-executable-check: ## Fail when there is no interpreter to build for
	@if [ -n $(_PY_ERROR_Q) ]; then \
	  echo "python-executable-check: no interpreter to build for:"; \
	  printf '    %s\n' $(_PY_ERROR_Q); \
	  echo "  Fix uv (or pass UV=<the pinned uv>), or name one with"; \
	  echo "  PYTHON_EXECUTABLE=<python>. Not falling back to python3: that"; \
	  echo "  builds the extension for the wrong interpreter (#2364)."; \
	  exit 1; \
	fi
pyext coverage warnings-check test-example-downstream-python: \
    python-executable-check

# The targets that compile stop here when the Windows block at the top could
# not load the MSVC environment, instead of at CMake's "no CMAKE_C_COMPILER".
_MSVC_ERROR_Q = '$(subst ','\'',$(_MSVC_ERROR))'
# The ARM64 libraries are a group of their own, and x64 is a way on.
define _MSVC_ADVICE_ANY
echo "  Install the C++ build tools and clang-cl (bootstrap.toml"; \
echo "  [dev.winget]), or run make from a Developer PowerShell."
endef
define _MSVC_ADVICE_ARM64
echo "  This build is for ARM64 (from $(_MSVC_FROM)), and the ARM64 build"; \
echo "  tools are not installed: after the dev group, run"; \
echo "  'jrx install-deps -Group dev-arm64', or pass MSVC_ARCH=x64 to"; \
echo "  build for x64 instead."
endef
_MSVC_ADVICE = $(if $(findstring VC.Tools.ARM64,$(_MSVC_ERROR)),$(_MSVC_ADVICE_ARM64),$(_MSVC_ADVICE_ANY))
# Nor on a tree configured for the other architecture (#3857).
msvc-env-check: ## (Windows) Fail when there is no MSVC environment, or build/ is another machine's
	@if [ -n $(_MSVC_ERROR_Q) ]; then \
	  echo "msvc-env-check: no MSVC developer environment:"; \
	  printf '    %s\n' $(_MSVC_ERROR_Q); \
	  $(_MSVC_ADVICE); \
	  exit 1; \
	fi
ifeq ($(OS),Windows_NT)
	@sh scripts/build-tree-arch.sh "$(strip $(_MSVC_TGT))" "$(_MSVC_FROM)" \
	    "$(BUILD_DIR)" "$(PY_BUILD_DIR)"
endif
# compile_commands.json is in the list too, because it is build's first
# prerequisite where there is one: it would otherwise be pointed at a tree
# that is then never configured.
build pyext package-c compile_commands.json: msvc-env-check

# What the build above runs on, seen from inside make: on Windows the
# environment is loaded here and not in the caller's shell, whose PATH may
# name another clang-cl or cmake. MAKE_HOST says whether make is a native
# Windows build.
toolchain-versions: msvc-env-check ## Print the make, compiler, CMake and Ninja a build uses
	@echo "make $(MAKE_VERSION), built for $(MAKE_HOST)"
ifeq ($(OS),Windows_NT)
	@echo "building for $(strip $(_MSVC_TGT)), from $(_MSVC_FROM)"
endif
	@for t in $(CC) $(CMAKE) $(if $(filter Ninja%,$(CMAKE_GENERATOR)),ninja); do \
	  command -v $$t && $$t --version | sed -n 1p || \
	    { echo "toolchain-versions: no $$t on PATH"; exit 1; }; \
	done

# `wheel` used to be a .PHONY with no rule: advertised in help, exiting 0 with
# no wheel produced. This is what it should always have been.
WHEEL_CMD = $(UV) build --wheel
# On a glibc newer than every manylinux tag auditwheel knows, the repair fails
# and leaves the wheel tagged plain linux. That is no wheel to give to others,
# so `make wheel` fails too, and says where one comes from. Scoped to this
# target: the recipe is standard.mk's.
wheel: WHEEL_CMD = @$(UV) build --wheel || { rc=$$?; \
	    if ls $(DIST_DIR)/*-linux_*.whl >/dev/null 2>&1; then \
	        echo "make wheel: the wheel in $(DIST_DIR)/ is unrepaired, for this" \
	             "machine only. If its symbols are too new for a manylinux" \
	             "tag, build it in the container:" \
	             "docs/dev/build-internals.md, 'Replicating the wheel build" \
	             "locally'."; \
	    fi; exit $$rc; }

# What a gate runs to get a wheel to judge: one just built, in a new directory
# $$out under build/, so nothing an earlier build left is judged. A repair that
# fails after the wheel is written leaves the wheel to judge, and is said; a
# build that leaves none is red.
JUDGE_DIR = build
JUDGE_WHEEL = mkdir -p $(JUDGE_DIR); \
	out=$$(mktemp -d $(JUDGE_DIR)/judge.XXXXXX) || exit 1; \
	$(WHEEL_CMD) --out-dir $$out || { \
	    ls $$out/*.whl >/dev/null 2>&1 || { \
	        echo "$@: the build left no wheel"; exit 1; }; \
	    echo "$@: the repair failed after the wheel was written (see the" \
	         "error above); judging it unrepaired"; }

# ── Docs ─────────────────────────────────────────────────────────────────────
# zensical reads mkdocs.yml natively. The docs toolchain lives in the `docs`
# dependency group, which is NOT auto-synced — hence `--group docs` on every
# invocation, so a clean checkout renders identically to CI. A stale local
# zensical.toml (gitignored, absent in CI) shadows mkdocs.yml and silently
# truncates the nav, so it is removed before every build.
# The build is held to a PEAK-RSS BUDGET on every machine (scripts/peak_rss.py
# reads getrusage, so it works on a CI runner) and, where systemd has a user
# session, to its own CEILING besides. The ceiling is LOCAL-ONLY: mem-guard
# runs a command unguarded when there is no systemd user session, which is what
# a GitHub runner has, so the budget is what CI sees.
#
# The build runs under its OWN memory ceiling, well under the shared guard's
# (3/4 of RAM): measured, a cold strict build of the 918 pages peaks near
# 520 MB, so 2G leaves four times that. The ceiling is what turns a return of
# the runaway (zensical 0.0.45 + mkdocstrings 1.0.4 grew past 4 GB and took
# the whole slice with it, #2840) into a fast, named failure on one command.
DOCS_MEM_MAX  ?= 2G
DOCS_PEAK_MB  ?= 1536
DOCS_CHECK_BUILD_CMD = $(UV) run python scripts/peak_rss.py --max-mb $(DOCS_PEAK_MB) -- $(ZENSICAL) build --strict
ZENSICAL     = env MEM_GUARD_MAX=$(DOCS_MEM_MAX) $(MEM_GUARD_CMD) $(UV) run --group docs zensical
DOCS_PREPARE = @rm -f zensical.toml && $(UV) run python scripts/check_docs_python.py

# The docs gate: every check runs, every failure is reported in one pass. The
# ordering is the point — cheap script gates first, so a drifted generated file
# is reported without paying for a site build; then the strict build; then
# check_site_links, which walks the freshly built site/ and cannot run before
# it exists.
#
# These were one hand-rolled accumulator loop, with DOCS_CHECK_BUILD_CMD
# neutered to `:` so the recipe could own the build's position. The standard
# now expresses the shape directly, so the build line goes back to being the
# standard's — one implementation again, which is what criterion 5 asked for.
define DOCS_CHECK_PRE_CMDS
$(UV) run python scripts/bench_report.py --page --out docs/benchmarks.md --check
$(UV) run python scripts/bench_board.py page --check
$(UV) run python scripts/check_docstring_coverage.py --check
$(UV) run python scripts/check_wfmgen_flag_docs.py
$(UV) run python scripts/gen_example_projects.py --check
$(MAKE) -s user-docs-check USER_DOCS_FLAGS=--no-ratchet
$(UV) run python scripts/gen_readme.py --check
$(UV) run python scripts/gen_install_scripts.py --check
$(UV) run python scripts/gen_receiver_diagrams.py --check
$(UV) run python scripts/gen_wfm_defaults.py --check
$(UV) run python scripts/gen_stage_kinds.py --check
$(UV) run python scripts/gen_validation_log.py --check
$(UV) run python scripts/gen_doc_versions.py --check
$(UV) run python scripts/gen_changelog_links.py --check
$(UV) run python scripts/check_version_strings.py
$(UV) run python scripts/check_doc_targets.py
$(UV) run python scripts/check_doc_paths.py
$(UV) run python scripts/check_md_tables.py
$(UV) run python scripts/check_mermaid_theme.py
$(UV) run python scripts/check_serializable.py
$(UV) run python scripts/check_doc_face_parity.py
$(UV) run python scripts/check_init_param_optionality.py
$(UV) run python scripts/check_out_param_guard.py
$(UV) run python scripts/check_c_api_link_refs.py
$(UV) run python scripts/check_retired_words.py
$(UV) run python scripts/check_doc_sections.py
$(UV) run python docs/design/spectrogram-measurements/u1u4.py --check
$(UV) run python docs/design/spectrogram-measurements/b2094.py --check
$(UV) run python docs/design/async-dsss-receiver-measurements/record.py --check
$(UV) run python docs/design/acq-surface-measurements/record.py --check
$(UV) run python docs/design/corr2d-hypotheses-measurements/prototype.py --check
$(UV) run python docs/design/corr2d-hypotheses-measurements/record.py --check
$(UV) run python docs/design/spectrogram-measurements/b2062.py --check
$(UV) run python docs/design/symsync-measurements/record.py --check
$(UV) run python docs/guide/threads-measurements/record.py --check
endef

# docs-check's invariants WITHOUT the site build, so pre-commit can run them.
#
# Most of docs-check is zensical building the site. The checks above were 13
# and 1.6 s together when this target was added; on 2026-12-21 they were 33
# and 25 s on 18 cores (`time make -s docs-invariants`), check_doc_sections
# 1.7 s of it. Still run on every commit, which matters because one of them
# -- check_docstring_coverage --check -- is what caught a new class arriving
# undocumented in doppler#858, after a local run came back clean.
#
# Iterates DOCS_CHECK_PRE_CMDS itself rather than restating any of it, so this
# target and docs-check cannot disagree about what an invariant is: adding a
# line above puts it in both. Reports every failure rather than stopping at the
# first, the same as docs-check.
docs-invariants: ## docs-check's fast invariants, no site build (pre-commit)
	@tmp=$$(mktemp); trap 'rm -f "$$tmp"' EXIT; fail=0; \
	 printf '%s\n' "$$DOCS_CHECK_PRE_CMDS" >"$$tmp"; \
	 while IFS= read -r c; do \
	     [ -n "$$c" ] || continue; \
	     echo "=== $$c ==="; \
	     sh -c "$$c" || { echo "docs-invariants: FAILED: $$c"; fail=1; }; \
	 done <"$$tmp"; \
	 if [ "$$fail" != 0 ]; then \
	     echo "docs-invariants: FAILURES above — every check ran, all reported"; \
	     exit 1; \
	 fi; \
	 echo "docs-invariants: OK — $$(printf '%s\n' "$$DOCS_CHECK_PRE_CMDS" \
	     | grep -c .) invariant(s)"

define DOCS_CHECK_POST_CMDS
$(UV) run python scripts/check_site_links.py
$(UV) run python scripts/check_nav_reach.py
$(UV) run python scripts/check_surface.py --no-ratchet
endef

# ── Doxygen ──────────────────────────────────────────────────────────────────
# Version matters more than it looks: doxygen releases disagree about what
# counts as a warning, so checking with a different version than CI's gives a
# different answer. Runs natively when the local doxygen matches CI's, and
# otherwise inside DOXYGEN_IMAGE, which pins it.
DOXYGEN_VERSION ?= 1.9.8
DOXYGEN_CMD      = doxygen Doxyfile

# The coverage pass doxygen-warn-gate runs second, over the headers only.
#
# The Doxyfile sets EXTRACT_ALL=YES so the HTML lists every symbol, and with
# it doxygen treats every symbol as documented: WARN_IF_UNDOCUMENTED never
# fires. The zero-warning gate therefore could not see an undocumented field,
# function, macro, @param or @return, and about 1,010 symbols, 529 functions
# without @param and 385 without @return piled up behind it (doxygen 1.9.8,
# 2026-10-27). This pass turns EXTRACT_ALL off and WARN_NO_PARAMDOC on, over
# *.h files alone: a header is the contract jm copies into the .pyi and
# __doc__. Private structs inside .c files are not in scope here (#2639).
#
# HTML generation stays ON, from the Doxyfile. Doxygen 1.9.8 records a
# function's @param/@return only while it renders output, so with
# GENERATE_HTML=NO every function reads as undocumented (XML alone is not
# enough). Turning it off to save time made this pass report 3,659 gaps
# where 1,970 were real.
DOXYGEN_COVERAGE_OVERRIDES = EXTRACT_ALL=NO WARN_NO_PARAMDOC=YES \
                             FILE_PATTERNS=*.h

# Headers the coverage pass leaves out, each because jm writes it: vendored
# create-only (jm_simd.h, jm_perf.h) or generated (the doppler.h umbrella and
# the _bridge.h and _procglobal.h seams). Their docs are jm's to add (just-makeit#2405); remove
# a line when the pin carries them. lint-header-file-blocks reads this same
# list, so the two never disagree about which headers are in scope.
DOXYGEN_COVERAGE_EXCLUDE = */jm_simd.h */jm_perf.h */doppler/doppler.h \
                           */wfm_compose_bridge.h \
                           */dp_interrupt_guard_procglobal.h

# The same pin, applied to GENERATION rather than checking (gen-c-api).
#
# doxygen versions disagree about output, not just about warnings, so
# regenerating docs/c-api with a local doxygen writes a diff CI would never
# produce. Measured: local 1.15.0 against CI's 1.9.8 turned a nine-line content
# change into 164 modified / 88 added / 6 deleted files, with nothing to
# distinguish the real change from the version churn.
#
# Only the doxygen BINARY needs pinning — mkdoxy and mkdocs come from uv.lock,
# so they are already identical here and in CI. That is why this shims one
# executable onto PATH instead of re-entering the whole target in a container:
# no uv, no network sync, no root-owned output tree.
#
# The pinned doxygen comes from $(CI_IMAGE) — the image CI itself runs in —
# rather than from a bespoke doppler-doxygen image built here. Both existed to
# answer the same question ("give me CI's doxygen"), and the CI image is the
# one that can answer it by construction: the doxygen job runs INSIDE it, so
# what it ships is what CI used, not a second thing built from the same base
# and hoped to match. Retiring the private image also retires 556 MB and a
# `docker build` from every `gen-c-api` on a box whose doxygen differs.
#
# The mount uses the same absolute path inside and out, so any absolute path
# mkdoxy hands to doxygen resolves identically on both sides. `docker run -i`
# is load-bearing, not hygiene: mkdoxy invokes `doxygen -` and pipes the whole
# generated config on STDIN (mkdoxy/doxyrun.py `run`), so without it doxygen
# reads an empty config, emits no XML, and the failure surfaces later as a
# missing index.xml — after the recipe has already wiped docs/c-api.
#
# The version assertion moved with it: an upstream bump in the image must fail
# LOUDLY here rather than silently changing generated output, so both fallback
# paths below check the image's doxygen against DOXYGEN_VERSION first.
#
# "CI has moved" is said only when the image RAN and reported another version.
# A missing docker, or an image that would not run, used to reach the same
# message with an empty version -- "ships doxygen , not 1.9.8" -- and told the
# reader to bump a pin that was right (#2362). Each now says what is missing;
# docker's own stderr is left visible, since it is the reason.
DOXYGEN_IMAGE_CHECK = \
  if ! command -v docker >/dev/null 2>&1; then \
      echo "doxygen: the local doxygen is not $(DOXYGEN_VERSION), and docker is"; \
      echo "  not installed, so CI's doxygen cannot run from $(CI_IMAGE)."; \
      echo "  Install doxygen $(DOXYGEN_VERSION), or docker."; \
      exit 1; \
  fi; \
  ver=$$(docker run --rm $(CI_IMAGE) doxygen --version) || { \
      rc=$$?; \
      echo "doxygen: docker could not run doxygen in $(CI_IMAGE) (exit $$rc)."; \
      echo "  Nothing is known about CI's doxygen from this; see docker's"; \
      echo "  message above (daemon not running, image not pulled, ...)."; \
      exit 1; }; \
  got=$$(printf '%s\n' "$$ver" | cut -d' ' -f1); \
  if [ -z "$$got" ]; then \
      echo "doxygen: $(CI_IMAGE) ran but reported no doxygen version."; \
      echo "  Nothing is known about CI's doxygen from this; check the image."; \
      exit 1; \
  fi; \
  if [ "$$got" != "$(DOXYGEN_VERSION)" ]; then \
      echo "doxygen: the CI image ships doxygen $$got, not $(DOXYGEN_VERSION)."; \
      echo "  CI runs the doxygen job INSIDE that image, so CI has moved too."; \
      echo "  Update DOXYGEN_VERSION and re-check the docs/c-api diff rather"; \
      echo "  than pinning around it."; \
      exit 1; \
  fi

define DOXYGEN_CHECK_CMD
@have=$$(doxygen --version 2>/dev/null | cut -d' ' -f1); \
if [ "$$have" = "$(DOXYGEN_VERSION)" ]; then \
  $(MAKE) -s doxygen-warn-gate; \
else \
  echo "doxygen-check: local $${have:-none} != CI's $(DOXYGEN_VERSION), using the CI image"; \
  $(DOXYGEN_IMAGE_CHECK); \
  docker run --rm -v "$(CURDIR)":/w:ro -w /w $(CI_IMAGE) \
    make -s doxygen-warn-gate; \
fi
endef

# ── Bench ────────────────────────────────────────────────────────────────────
BENCH_THRESHOLD ?= 0.30

# Benchmarks reported by the advisory perf gate but never failed by it
# (jm bench --check --allow). Keep this list SHORT and justified — an
# exemption is a blind spot, so each entry names why the measurement, not the
# code, is untrustworthy.
#
# test_bench_execute_decim_64k: bimodal on GitHub runners. It lands in one of
#   two internally-tight states ~1.66x apart (min 1.10 ms vs 1.84 ms, each
#   with ~1.2% stddev) that track per-process memory layout rather than any
#   code change. It has flagged PRs containing no DSP code at all (#519
#   docs-only +59.7%, #524 tooling-only +66.5%). Not reproducible locally:
#   448 us +/- 0.2% across 8 separate processes. A gate that fires on
#   documentation changes stops being read.
BENCH_ALLOW ?= test_bench_execute_decim_64k

# `jm bench` runs every benchmark CMake builds, not only jm's components: a
# `c_deps` entry (conv, rs), a function-only module (mpsk, ber, snr, util,
# detection) or an object whose component CMakeLists is hand-written
# (spectrogram) has a bench target jm did not generate, and since
# just-makeit#1023 jm discovers those by scanning the built targets.
# Observed 2026-10-09 on the pinned 0.100.1: `make bench BENCH_ARGS=
# "--c-only conv rs spectrogram mpsk ber snr util detection"` ran each and
# wrote its JSON.
#
# scripts/check_bench_coverage.py holds the rest -- every one of them has a
# CMake target, records a measurement, and writes its JSON under the name a
# collector opens. See docs/dev/contributing/benchmarking.md.
# BENCH_ARGS is passed to `jm bench`: component names filter the C side
# ONLY -- the whole Python suite still runs and is saved beside the partial
# C snapshot -- so add --c-only when naming components, e.g.
# `make bench BENCH_ARGS="--c-only spectrogram conv"`. bench-publish refuses
# a C snapshot short of the tree's benchmarks, so a filtered run cannot be
# published by mistake.
BENCH_ARGS        ?=
# GROUP=<name> and ROW='<row id>' select a subset (scripts/bench_select.py).
# Components and files are positional, so jm's own filters narrow both sides.
# A ROW still runs its whole component or file: that script is the one code
# path to delete when jm gains a row filter (doppler-dsp/doppler#3680).
# With neither GROUP nor ROW, it runs `jm bench $(BENCH_ARGS)` unchanged.
# The two folders of the file benchmarks, chosen and checked in one place
# (scripts/bench_media.py) and handed to the C ones as environment. A prefix
# on every recipe that starts a C benchmark. A refused folder is exported
# empty and its rows are left out, with the reason on stderr.
BENCH_MEDIA       = _media="$$($(PY3) scripts/bench_media.py --env)" \
                    && eval "$$_media" &&
BENCH_CMD         = $(BENCH_MEDIA) BENCH_JM="$(UV) run just-makeit" \
                    $(UV) run python -u scripts/bench_select.py \
                    $(if $(GROUP),--group $(GROUP),) $(if $(ROW),--row '$(ROW)',) \
                    -- $(BENCH_ARGS)
BENCH_SAVE_CMD    = $(UV) run just-makeit bench --python-only --tag base
BENCH_COMPARE_CMD = $(UV) run just-makeit bench --check \
                        --python-only --baseline base \
                        --threshold $(BENCH_THRESHOLD) \
                        $(foreach b,$(BENCH_ALLOW),--allow $(b))

# ── Coverage ─────────────────────────────────────────────────────────────────
# `coverage` builds a dedicated clang-instrumented tree and merges the C,
# Python and Rust .profraw into one llvm-cov report; `coverage-gate` fails when
# the C lines a PR adds aren't covered. clang + matching llvm tools required;
# override the tool names if they are version-suffixed (e.g. llvm-cov-22).
COV_DIR       ?= build-cov

# `llvm-cov` consults debuginfod for every object it opens, and Ubuntu turns
# that on FOR EVERY SHELL in /etc/profile.d/debuginfod.sh
# (DEBUGINFOD_URLS=https://debuginfod.ubuntu.com). Nothing it could fetch
# exists — these objects were built here, minutes ago, and carry their own
# coverage mapping — so each lookup is a network round trip that ends in a
# timeout.
#
# Measured on one extension `.so`: **over 120 s producing no output at all,
# against 0.105 s with the variable cleared.** This target opens 33 objects
# and passes over them three times (report, show, export), so the effect is
# not a slow build, it is a target that never finishes. It presents as a
# process asleep at 0 % CPU with an open socket, which reads like a hang in
# llvm-cov and sent one investigation to `-num-threads=1` (no effect —
# threading was never involved) before an fd listing showed the socket.
#
# Cleared for the coverage tools alone, via the recipe rather than a note in
# a doc: a developer's own debuginfod setup is untouched everywhere else, and
# a machine that has the variable set — which on Ubuntu is every machine —
# cannot be the difference between this target working and not.
# Applied at the CALL SITES, not folded into the tool names below: those are
# documented as overridable for a version-suffixed toolchain
# (`LLVM_COV=llvm-cov-22`), and an override must not be able to drop this.
COV_ENV       ?= env DEBUGINFOD_URLS=
LLVM_PROFDATA ?= llvm-profdata
LLVM_COV      ?= llvm-cov
COV_BASE      ?= origin/main
COV_PATCH_MIN ?= 90
# The suites in parts, so that CI can run them on a machine each:
#
#   COV_PART=c        build, the C suite, its profile in $(COV_DIR)/c.profdata
#   COV_PART=python   build, pytest and the Rust tests, in python.profdata
#   COV_PART=report   build, then one report from those two files
#
# Unset, `make coverage` does all of it in one go. Every part builds the whole
# tree: llvm-cov reads the binaries as well as the profiles, and the same
# source and compiler give the same function hashes on every machine.
# COV_PARTS has one home; test_coverage_parts.py holds CI to it.
COV_PARTS      = c python report
COV_PART      ?=
COV_RUN        = $(or $(COV_PART),$(COV_PARTS))
# First in a recipe line: leaves the line undone when its part is not run.
COV_IF_C       = $(if $(filter c,$(COV_RUN)),,exit 0;)
COV_IF_PYTHON  = $(if $(filter python,$(COV_RUN)),,exit 0;)
COV_IF_REPORT  = $(if $(filter report,$(COV_RUN)),,exit 0;)
COV_IF_SUITE   = $(if $(filter c python,$(COV_RUN)),,exit 0;)
# What the report merges: the parts' files, or this run's own profiles.
COV_PROFILES   = $(if $(COV_PART),$(COV_DIR)/c.profdata $(COV_DIR)/python.profdata,$(COV_DIR)/prof/*.profraw)
# The build and the three suites run under a memory ceiling where the host
# can hold one (scripts/mem-guard.sh: a systemd user scope with MemoryMax,
# proved enforced before it is trusted, else unguarded and said so). A
# runaway on a small VM does not fail, it takes the machine down: three WSL
# kills here, the last a C test that read /dev/full without end. This target
# runs everything the repo has, instrumented, eight-wide, so it is where a
# runaway has the most company to take with it. `COV_GUARD=` disables;
# `MEM_GUARD_MAX=4G` holds this run's own scope to 4G, under the shared
# 3/4-of-RAM ceiling it still sits in: it can only LOWER the limit, and only
# for itself. The probe's interpreter is exported rather than prefixed,
# because the ctest phase runs from inside $(COV_DIR) and reaches the script
# through $(CURDIR)/ -- a prefix there would be taken for the path.
COV_GUARD     ?= $(MEM_GUARD_CMD)
# The instrumented C suite excludes the `sweep` validators, exactly as the
# three sanitizer suites do (SAN_EXCLUDE_SWEEP). Spelled as its own variable
# rather than a literal so `check_instrumented_sweep.py` can resolve it, and
# so the two suites' escape hatches read the same. The measurement that
# justifies it is at the ctest call site below. `COV_SWEEP=1` restores them.
COV_EXCLUDE_SWEEP = $(if $(COV_SWEEP),,-LE sweep)
# Only the memory probe's interpreter, so it need not be the venv's: when uv
# refuses (#2364) the probe still runs on python3.
export MEM_GUARD_PYTHON ?= $(or $(PYTHON_EXECUTABLE),python3)
# Excluded from the report: vendored code, jm-generated binding aggregators
# (`<mod>_ext.c`) and per-object fragments, and the test/bench/validation
# harnesses — only first-party _core.c counts.
#
# `native/validation/` was MISSING from that list for as long as the list has
# existed, and it is not a small omission: the validator harnesses are 9310
# lines, a quarter of the reported denominator, counted as library code at
# 78.97%. The rule stated below — "the test SOURCES stay out of the report
# through COV_IGNORE; only what they exercised in library headers is added"
# — is exactly as true of a `validate_*` harness as of a `test_*` one; the
# regex simply never named the directory. Correcting it moves the reported
# total from 84.36% to 86.05%, the number for doppler's own source
# (doppler#1292). `native/src/app/` (the wfmgen CLI) is excluded
# too: its body is an OBJECT lib compiled into BOTH the executable and a `.so`,
# but the report attributes only to the `.so`, whose copy is never executed.
#
# `jm_*.h` is vendored code that simply was not listed. It stayed invisible
# because the patch gate only sees lines a branch CHANGES, and nothing had
# changed one until the 0.58.0 re-vendor — which added jm's `jm_dot_f32` /
# `jm_dot_f64` inline helpers, 22 uncovered lines doppler does not call, and
# failed `coverage-gate` at 18.5% on a header doppler does not write. The
# `jm_` prefix is deliberately narrow: `native/inc/` is otherwise doppler's own
# (`dp_simd.h`, `dp_state.h`, every `*_core.h`) and those inline bodies must
# stay measured. Only jm's own inline functions lose attribution, and the SIMD
# MACROS doppler actually uses are unaffected — a macro expands at its call
# site and is attributed to the `.c` that used it.
COV_IGNORE    ?= (^|/)(vendor|build|build-cov|native/src/app)/|(^|/)jm_[a-z]+\.h$$|_ext(_[A-Za-z0-9_]+)?\.c$$|/(tests|benchmarks|validation)/

# Preflight: can this toolchain link an instrumented binary at all? Without
# it the build compiles every object and dies at the FIRST LINK with "cannot
# find .../libclang_rt.profile.a", which reads like a broken toolchain rather
# than a missing package -- it cost a full gates run to diagnose.
#
# Installed by bootstrap.toml's clang-rt group, which derives apt's versioned
# name, because whether `clang` already carries its profile runtime is a
# property of the distro RELEASE: Ubuntu 22.04 ships it inside clang's own
# packages and has no libclang-rt package at all, while 26.04 splits it into
# libclang-rt-21-dev that `clang` does not depend on. This probe stays the
# assertion, and names the package for the distro at hand when it fails.
define COVERAGE_CMD
@case " $(COV_PARTS) " in *" $(or $(COV_PART),c) "*) ;; *) \
    echo "coverage: COV_PART=$(COV_PART) is not one of: $(COV_PARTS)"; \
    exit 1;; esac
# The report's inputs are looked for before the build, not after it.
@[ "$(COV_PART)" = report ] || exit 0; \
for f in c.profdata python.profdata ctest-junit.xml ctest-tests.json; do \
    [ -s $(COV_DIR)/$$f ] || { \
        echo "coverage: $(COV_DIR)/$$f is missing: run COV_PART=c and COV_PART=python first"; \
        exit 1; }; \
done
@printf 'int main(void){return 0;}\n' > $(COV_DIR)-probe.c 2>/dev/null \
    || { mkdir -p $(dir $(COV_DIR)) ; \
         printf 'int main(void){return 0;}\n' > $(COV_DIR)-probe.c ; }
@clang -fprofile-instr-generate -fcoverage-mapping \
     $(COV_DIR)-probe.c -o $(COV_DIR)-probe 2>/dev/null \
  || { v=$$(clang --version | head -1 | tr -dc '0-9. ' \
              | tr ' ' '\n' | grep -m1 '[0-9]' | cut -d. -f1); \
       echo ""; \
       echo "coverage: clang cannot link -fprofile-instr-generate here."; \
       echo "  The profile runtime (libclang_rt.profile.a) is missing, and"; \
       echo "  clang does not depend on it where it ships separately."; \
       echo ""; \
       echo "  Ubuntu/Debian 24.04+ :  sudo apt-get install libclang-rt-$$v-dev"; \
       echo "  Arch                 :  pacman -S compiler-rt"; \
       echo "  Fedora               :  dnf install compiler-rt"; \
       echo "  openSUSE             :  zypper install llvm-compiler-rt"; \
       echo ""; \
       echo "  make install-deps installs it: bootstrap.toml's clang-rt group"; \
       echo "  derives the name from the clang it finds."; \
       echo ""; \
       rm -f $(COV_DIR)-probe.c $(COV_DIR)-probe; exit 1; }
@rm -f $(COV_DIR)-probe.c $(COV_DIR)-probe
$(CMAKE) -B $(COV_DIR) -S . \
    -DCMAKE_BUILD_TYPE=Debug $(DP_TEST_TOOLS_FLAG) \
    -DCMAKE_C_COMPILER=clang \
    $(CCACHE_FLAGS) \
    -DDOPPLER_COVERAGE=ON -DBUILD_PYTHON=ON \
    $(PY_CMAKE_FLAG) \
    -DPYTHON_PACKAGE_DIR=$(CURDIR)/$(COV_DIR)/pkg/doppler \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    $(CMAKE_ARGS)
$(COV_GUARD) $(CMAKE) --build $(COV_DIR) --parallel $(NPROC)
mkdir -p $(COV_DIR)/pkg/doppler
# The extract below is ADDITIVE -- it overwrites what it carries and leaves
# everything else -- so a test deleted or renamed in src/ lingered here and
# kept running, forever. Found by sabotage: a temporary failing test removed
# from src/ still failed the next run from this copy.
#
# A deleted test that keeps passing is worse than one that keeps failing: it
# reports coverage for source that no longer exists. So the python half is
# cleared first, by name rather than by wiping the directory -- the freshly
# built *.so live here too (PYTHON_PACKAGE_DIR points at it) and removing
# those would force a relink on every run.
find $(COV_DIR)/pkg/doppler -type f ! -name '*.so' -delete 2>/dev/null || true
find $(COV_DIR)/pkg/doppler -type d -empty -delete 2>/dev/null || true
(cd src/doppler && tar cf - --exclude='*.so' .) \
    | (cd $(COV_DIR)/pkg/doppler && tar xf -)
# The tar above excludes *.so but NOT executables, so `_bin/wfmgen` rode
# along from the NORMAL build -- gcc, optimised -- while `import doppler`
# resolved to the instrumented clang/Debug library beside it. Every test
# asserting byte parity between the CLI and the library then compared two
# different builds of the same source and failed on floating-point output:
# 8 of them, invisible under the leading `-` on pytest below.
#
# Installing the instrumented binary makes them RUN and contribute coverage,
# which is the same reasoning as resolving the repo root by walking up
# rather than skipping the tests that could not find it.
#
# `mkdir -p` FIRST, and it is load-bearing rather than defensive. The build
# itself already bundles wfmgen here (wfmcompose/CMakeLists.txt's POST_BUILD
# copy into PYTHON_PACKAGE_DIR), and the purge above then deletes it -- it is
# not a `*.so` -- and takes the emptied `wfm/_bin/` with it. The directory
# came back only from the tar, i.e. only on a box whose `src/doppler/wfm/_bin/`
# already held a binary from a NORMAL build; that path is .gitignored, so it
# exists on a developer's tree and never in CI. This target therefore passed
# locally and died in CI on `install: cannot create regular file`, which is
# the whole "works here" class -- a recipe reaching for an artifact no clean
# checkout has.
mkdir -p $(COV_DIR)/pkg/doppler/wfm/_bin
install -m 755 $(COV_DIR)/native/src/wfmcompose/wfmgen \
    $(COV_DIR)/pkg/doppler/wfm/_bin/wfmgen
@$(COV_IF_SUITE) rm -rf $(COV_DIR)/prof && mkdir -p $(COV_DIR)/prof
@$(COV_IF_C) rm -f $(COV_DIR)/ctest-junit.xml $(COV_DIR)/ctest-tests.json
# -j, because this suite is the single biggest block of the coverage job:
# 682s serial in CI against 135 tests. Source-based coverage is per-PROCESS
# (LLVM_PROFILE_FILE's %p), so concurrent tests each write their own .profraw
# and the merge below is unaffected -- the profile format is what makes this
# safe, not luck.
#
# $(COV_EXCLUDE_SWEEP) for the reason SAN_EXCLUDE_SWEEP gives, measured again
# here because coverage is the one instrumented suite where dropping a test
# could lose REPORT data rather than only time. Both halves were measured on
# one instrumented build, 20 cores, doppler#1292:
#
#   the 34 `sweep` validators are 94.3% of the instrumented ctest CPU
#     (4615.7s of 4893.6s), and validate_acq_surface_jitter ALONE is 1261.7s
#     against a 1266.0s leg -- so the suite finishes when that one test
#     finishes and no amount of -j helps. Excluded: 55.7s.
#   what the report loses is NINE LINES of 29738, 86.05% -> 86.02%, in four
#     files (ber_meter, wfm_synth, doppler_channel, awgn). Each is a line
#     a validator reaches and no unit test does, which is a missing C test
#     rather than coverage worth 21 minutes of instrumented runtime.
#
# The 9.4-POINT drop a naive reading of the same two reports shows is the
# validator HARNESSES reporting on themselves (9310 lines, 78.97% -> 15.54%)
# -- they are harnesses like native/tests/, and COV_IGNORE now says so. The
# two changes ship together on purpose: either alone reads as a collapse.
#
# COV_SWEEP=1 puts them back, as SAN_SWEEP=1 does for the sanitizers.
#
# --output-junit and the --show-only listing are the record of which tests
# SKIPPED and which executable each one is: scripts/cov_skipped_objects.py
# reads both to leave a skipped binary out of the report below. The listing
# takes $(COV_EXCLUDE_SWEEP) too, so it names exactly the set that ran.
$(COV_IF_C) cd $(COV_DIR) && LLVM_PROFILE_FILE="$(CURDIR)/$(COV_DIR)/prof/c-%p-%m.profraw" \
    $(CURDIR)/$(COV_GUARD) $(CTEST) --output-on-failure --no-tests=error \
        -j $(NPROC) --output-junit $(CURDIR)/$(COV_DIR)/ctest-junit.xml \
        $(COV_EXCLUDE_SWEEP)
$(COV_IF_C) cd $(COV_DIR) && $(CTEST) --show-only=json-v1 $(COV_EXCLUDE_SWEEP) \
    > ctest-tests.json
# -n auto for the same reason as ctest above: 486s serial in CI, 102s here.
#
# `not validation_limits` for the reason the ctest leg drops `sweep`, one
# language over. Every test_validation_limits.py builds an object's whole
# validation report in a fixture and asserts its limits; instrumented, the
# async_dsss_pool one alone spent 823.7 s in setup of an 854.5 s pass on 20
# cores (2026-09-18, --durations), and the leg took 40 min on CI's 4. The
# plain `make test-python` still runs every limit on every push -- only the
# ~6x instrumentation tax on them goes. check_instrumented_sweep.py holds it.
# The per-process profile argument is identical -- xdist workers are separate
# processes and %p gives each its own .profraw.
#
# NO LEADING `-`. This ran with make ignoring pytest's exit code, hiding 89
# results (27 failed, 62 errors) in the one job that produces the coverage
# number -- the "a gate that cannot fail" shape where it can least afford to
# be. All 89 are now fixed at their cause rather than tolerated: 81 by
# resolving the repo root by walking up, 7 by installing the instrumented
# wfmgen above, and 1 by withholding a scaling assertion that profiling
# invalidates. A failure here is now a failure.
#
# DOPPLER_BUILD_DIR and PATH are what make this run self-sufficient, and both
# were supplied by the DEVELOPER'S MACHINE until the exit code started being
# read. This job builds only $(COV_DIR), yet three gates asked for `build/`
# (the C doc-snippet compiler, the conv/rs certify harnesses) and four asked
# for console scripts on PATH (`wfmgen` in the sh doc fences, `doppler-source`
# / `doppler-fir` / `doppler-specan` in the cli block tests). A dev box has an
# ordinary build tree and an activated venv, so all of it passed here and
# failed on a runner -- 44 failures and 6 errors, none of them about the code
# under test.
#
# The instrumented wfmgen goes FIRST, ahead of the venv's console script, so
# the fences drive the binary this run built and their work lands in the
# report. The variable is jm's own name for this, already used by the cargo
# leg below and by ffi/rust/build.rs; `build_dir()` in doppler.tests._repo is
# the single reader on the Python side.
#
# --durations: the last tenth of the tests took half of this leg's time in CI
# (2027-01-02), so the log names the tests the whole job waits for.
$(COV_IF_PYTHON) LLVM_PROFILE_FILE="$(CURDIR)/$(COV_DIR)/prof/py-%p-%m.profraw" \
    PYTHONPATH="$(CURDIR)/$(COV_DIR)/pkg" \
    DOPPLER_BUILD_DIR="$(CURDIR)/$(COV_DIR)" \
    PATH="$(CURDIR)/$(COV_DIR)/pkg/doppler/wfm/_bin:$(dir $(PYTHON_EXECUTABLE)):$$PATH" \
    $(COV_GUARD) $(PYTHON_EXECUTABLE) -m pytest $(COV_DIR)/pkg/doppler \
    -q -p no:cacheprovider --ignore-glob='*/benchmarks/*' \
    -m "not examples_serial and not examples_wallclock and not validation_limits" \
    --durations=25 -n auto
# The SERIAL pass, and the reason this job needs one at all: `-n auto` is 4
# workers on CI's runner and 20 on a dev box, and `.examples-serial` exists
# precisely because some examples cannot share the machine -- ddc_fn_scaling
# asserts a thread-scaling speedup to prove execute() releases the GIL, and
# the example pairs rendezvous between two processes over a broker. The
# example gate has split them since the registry was added; THIS job never
# did, so the one command that produces the coverage number ran them under
# full xdist. It cost a report, not just a red line: the run aborts before
# llvm-cov, so `make coverage` emitted nothing at all on a 20-core box and
# `make gates` could not pass there (doppler#1376).
#
# Same shape as test-examples-python, exit code and all: 5 is pytest's "no
# tests collected", which an emptied registry produces, and a gate must not
# go red for the correction that emptied it.
$(COV_IF_PYTHON) set +e; \
    LLVM_PROFILE_FILE="$(CURDIR)/$(COV_DIR)/prof/py-%p-%m.profraw" \
    PYTHONPATH="$(CURDIR)/$(COV_DIR)/pkg" \
    DOPPLER_BUILD_DIR="$(CURDIR)/$(COV_DIR)" \
    PATH="$(CURDIR)/$(COV_DIR)/pkg/doppler/wfm/_bin:$(dir $(PYTHON_EXECUTABLE)):$$PATH" \
    $(COV_GUARD) $(PYTHON_EXECUTABLE) -m pytest $(COV_DIR)/pkg/doppler \
    -q -p no:cacheprovider --ignore-glob='*/benchmarks/*' \
    -m "(examples_serial or examples_wallclock) and not validation_limits"; \
    rc=$$?; \
    if [ $$rc -eq 5 ]; then \
        echo "coverage: no examples_serial/examples_wallclock items — nothing needs a serial pass"; \
    elif [ $$rc -ne 0 ]; then exit $$rc; fi
-$(COV_IF_PYTHON) DOPPLER_BUILD_DIR="$(CURDIR)/$(COV_DIR)" \
    LLVM_PROFILE_FILE="$(CURDIR)/$(COV_DIR)/prof/rs-%p-%m.profraw" \
    $(COV_GUARD) cargo test --manifest-path $(RUST_DIR)/Cargo.toml
# A part hands on one merged file. -failure-mode=all: see the report's merge.
@[ -n "$(COV_PART)" ] || exit 0; $(COV_IF_SUITE) \
$(COV_ENV) $(LLVM_PROFDATA) merge -sparse -failure-mode=all \
    $(COV_DIR)/prof/*.profraw -o $(COV_DIR)/$(COV_PART).profdata
# -failure-mode=all, because a partial .profraw here is EXPECTED, not damage.
# Two tests spawn a child that imports the instrumented extension and is then
# terminated rather than allowed to exit -- test_server_ws.py kills the server
# it started, test_missing_extras.py runs a module that is supposed to fail.
# A killed process never runs the profile runtime's flush, so it leaves its
# mmap'd counter pages behind as 4096-byte files with an unfinished header.
# That is not fixable at the test end: you cannot ask a process you had to
# kill to write a clean profile first.
#
# llvm-profdata's DEFAULT failure mode is `any`, which discards the entire
# report over any single unreadable input -- measured here as 12 such files
# against 166 good ones, and the whole of `coverage` failing with "error: no
# profile can be merged". `all` merges everything readable and only fails when
# nothing is, which is the honest reading of a directory that is expected to
# contain both.
#
# This does not hide a real loss of data: if profiles genuinely stopped being
# written, the numbers collapse and `coverage-gate`'s threshold fails, which
# is the gate that exists for exactly that.
# The test executables are objects too, not only the libraries. A `static`
# function in a header (correlator_private.h's dp_det_peak_list, dp_state.h's
# cursors) is instantiated per translation unit and carries that unit's name
# in the profile, so the copy a C test calls DIRECTLY never merges into the
# library's copies -- and an export over the libraries alone reports the
# test's calls as never made. Measured on #1210: two early returns proven
# by test_correlator_search.c showed DA:0 in the export and 89% in the test binary's
# own report, and the patch gate failed at 88% on lines that had a test. The
# test SOURCES stay out of the report through COV_IGNORE; only what they
# exercised in library headers is added.
#
# The WHOLE build tree, not native/: a test declared in the root CMakeLists
# builds at the top of $(COV_DIR), and `find $(COV_DIR)/native` never saw
# those 19 (test_dp_isotime, test_dp_state, test_dp_mf, ...). #1210's fix
# was therefore half applied -- dp_isotime.h read 70.4% where its own test
# proves 80.5%, and #1360's patch gate failed at 89% on lines a test ran.
# pkg/ is pruned: it holds the Python package, whose .so are listed above.
#
# A test that SKIPPED is left out (scripts/cov_skipped_objects.py, which says
# so on stderr). It ran nothing, and an instruction-set tier binary is the
# only object mapping its tier's code: test_fir_chunk_avx512 is the one place
# fir_core.c's AVX-512 body is compiled, so on a runner without AVX-512 it
# skipped and those lines reported DA:0 -- the patch gate failed at 67% on
# doppler#1934 against source and a test that #1923's run, on an AVX-512
# runner, had covered. The verdict was the runner's CPU, not the code.
# The filter runs in its own statement, not inside the `$$(...)` below: a
# substitution's exit status is discarded, and a filter that failed there
# would hand llvm-cov an empty test list instead of stopping the recipe.
@$(COV_IF_REPORT) tests=$$(find $(COV_DIR) -path $(COV_DIR)/pkg -prune -o -type f -perm -u+x \
         \( -name 'test_*' -o -name 'validate_*' \) -print \
       | $(PYTHON_EXECUTABLE) scripts/cov_skipped_objects.py \
           --junit $(COV_DIR)/ctest-junit.xml \
           --tests $(COV_DIR)/ctest-tests.json) || exit 1; \
objs="$(COV_DIR)/libdoppler.so $$(ls $(COV_DIR)/pkg/doppler/*/*.so \
    2>/dev/null | sed 's/^/-object /' | tr '\n' ' ') \
    $$(printf '%s\n' $$tests | sed 's/^/-object /' | tr '\n' ' ')"; \
$(COV_ENV) $(LLVM_PROFDATA) merge -sparse -failure-mode=all $(COV_PROFILES) \
    -o $(COV_DIR)/doppler.profdata; \
$(COV_ENV) $(LLVM_COV) report $$objs -instr-profile=$(COV_DIR)/doppler.profdata \
    -ignore-filename-regex='$(COV_IGNORE)'; \
$(COV_ENV) $(LLVM_COV) show $$objs -instr-profile=$(COV_DIR)/doppler.profdata \
    -ignore-filename-regex='$(COV_IGNORE)' \
    -format=html -output-dir=$(COV_DIR)/html; \
$(COV_ENV) $(LLVM_COV) export $$objs -instr-profile=$(COV_DIR)/doppler.profdata \
    -ignore-filename-regex='$(COV_IGNORE)' -format=lcov \
    > $(COV_DIR)/coverage.lcov
@$(COV_IF_REPORT) sed -i 's|SF:$(CURDIR)/|SF:|' $(COV_DIR)/coverage.lcov
@$(COV_IF_REPORT) echo "coverage: HTML -> $(COV_DIR)/html/index.html  lcov -> $(COV_DIR)/coverage.lcov"
endef

define COVERAGE_GATE_CMD
$(DEV_RUN) diff-cover $(COV_DIR)/coverage.lcov \
    --compare-branch=$(COV_BASE) \
    --fail-under=$(COV_PATCH_MIN) \
    --format html:$(COV_DIR)/patch.html \
    --format markdown:$(COV_DIR)/patch.md
endef

# ── Release ──────────────────────────────────────────────────────────────────
# ONE declaration of the version sites, in scripts/version_sites.py, with one
# reader and one writer over it. Both directions used to be spelled out here,
# per site, and they differed by more than a filename: five bespoke
# `grep | sed` reads and five bespoke `sed -i` writes, so the two spellings of
# one site could disagree about which line they meant, and a site in one list
# and not the other was invisible.
#
# They DID disagree. The writer stripped a pre-release suffix on the way into
# CMakeLists.txt and Cargo.toml (CMake and Cargo reject `1.2.3rc1`) while the
# reader read back whatever was there and `version-check` demanded every site
# match. Measured 2026-08-24:
#
#     $ make bump-version VERSION=0.44.0rc1
#     $ make version-check
#     ERROR: CMakeLists.txt has 0.44.0, but pyproject.toml has 0.44.0rc1
#
# A bump that cannot pass its own check, in the exact step release.yml runs
# against the tag. Each rule was locally reasonable; jointly they were
# impossible. Pre-releases are now REFUSED with that reason rather than
# half-supported -- doppler has cut zero of them -- and supporting them needs a
# change in the vendored standard.mk: just-buildit/just-buildit.github.io#30.
#
# uv.lock's and ffi/rust/Cargo.lock's copies are re-synced by the `uv lock`
# and `cargo metadata` below; CHANGELOG is prose. A LOCKFILE is never a site
# in the table above -- it is generated, so the fix belongs where it is
# generated from, and a regex rewriting one by hand would be overwritten by
# the next build anyway. Cargo.lock sat at 0.46.0 against a 0.47.0 project
# precisely because nothing regenerated it here (doppler#1316).
VERSION_SITES_CMD = $(PY3) scripts/version_sites.py

# The labels, once. The probe COMMAND is identical for every site, so this
# derives the whole VERSION_PROBES block standard.mk wants instead of carrying
# five hand-written pipelines. `$(shell)` is deliberately absent: standard.mk
# EXPORTS VERSION_PROBES, so a shell in it would run once per recipe, on every
# target -- this is pure make text and costs nothing.
VERSION_SITE_LABELS = pyproject.toml CMakeLists.txt Cargo.toml \
                      bootstrap.toml just-makeit.toml vcpkg.json

define VERSION_PROBE_NEWLINE


endef
# The newline leads each entry rather than trailing it: `foreach` joins with a
# SPACE, and a space after the newline lands inside the next entry's label
# (standard.mk splits on `|` only, so it would print as indentation). Leading
# it puts that space after the command, where the shell ignores it, and the
# empty first line is dropped by standard.mk's own blank-line filter.
VERSION_PROBES := $(foreach L,$(VERSION_SITE_LABELS),$(VERSION_PROBE_NEWLINE)$(L)|$(VERSION_SITES_CMD) --read $(L))

# The version written in a DERIVED form the probe does not print: the package
# name `libdoppler-dsp0.85_0.85.0_amd64.deb` carries the ABI major.minor, which
# a release moves to `0.86` (the bump check accepts only tokens named here).
# Each template is specific on purpose; see standard.mk's CI_DERIVED_VERSION_TOKENS
# and just-buildit.github.io#240. doppler #3317 is the case that needed it.
CI_DERIVED_VERSION_TOKENS = libdoppler-dsp{major}.{minor}

# `--write` sets every DECLARED site and reads them all back, so a site missing
# from VERSION_SITE_LABELS above is still written and still verified -- the
# silent direction of the old two-list arrangement cannot recur.
#
# `cargo fetch --locked` runs FIRST, before anything is written (#2722). The
# `cargo metadata --offline` below cannot resolve on a box whose registry
# cache is empty, and it used to fail after the version files and uv.lock
# were already rewritten, leaving a half-done bump to back out by hand.
# Fetching against the unchanged lock fills the cache, or fails while the
# tree is still untouched. Measured with an empty CARGO_HOME: metadata exit
# 101 before the fetch, 0 after it, and no file changed.
define BUMP_VERSION_CMD
cd ffi/rust && cargo fetch --locked >/dev/null
$(VERSION_SITES_CMD) --write $(VERSION)
$(LOCK_CMD)
cd ffi/rust && cargo metadata --offline --format-version 1 >/dev/null
@$(MAKE) --no-print-directory docs-relink
endef

# PROJECT names the namespaced env var standard.mk accepts a version from:
# JUST_BUILDIT_DOPPLER_VERSION. A BARE exported VERSION is refused for the
# release targets, because that name carries no evidence anyone meant it --
# measured before the guard existed, `VERSION=9.9.9 make -n bump-version`
# rewrote every manifest from a variable nobody typed, and `release-branch`
# would have branched on it. Set here rather than guarded here: the guard is
# generic to every repo on standard.mk and lives there, not in a private copy
# (just-buildit/just-buildit.github.io#29). Inert until that lands.
PROJECT = DOPPLER

# A pointer, not the steps: docs/dev/release.md §2b is their one home. A
# copy here went stale the day the label gate added a step (#2373 review):
# followed at v0.73.0 it skipped `bench-labels-fix` and left the label files
# uncommitted, so the release PR's lint went red.
define RELEASE_BRANCH_NOTES
@echo "  - if perf-relevant code changed since the last release, refresh"
@echo "    the benchmarks for $(VERSION) in the bench box's one clone,"
@echo "    exactly as docs/dev/release.md §2b lists (it is the one copy of"
@echo "    those steps: measure, fix the labels, render, commit)"
endef

# The script is VENDORED from canonical (just-buildit.github.io) and held to it
# by standard-check; everything doppler-specific is here. It used to be a local
# 194-line copy that had drifted from just-makeit's — same filename, same
# target, different capabilities.
#
# RW_MIN_ASSETS is the real count, not a floor well under it: the C archive
# per platform (linux x86_64/aarch64 and macOS arm64 .tar.gz, Windows
# x86_64/arm64 .zip), a starter per non-Windows platform, and the sdist -- 9.
# At 3 it could not notice a whole platform missing from a release.
#
# RW_PUBLISH_JOB must stay precise: a matcher that also caught
# "Publish container images" would read PyPI as live before it is, and one that
# matches nothing at all would let a rerun fire after a successful publish.
#
# The wheel-tag check runs AFTER the script verified the release, against what
# was actually published: the script counts archives and never reads a wheel
# name, which is how two uninstallable Windows wheels shipped (doppler#1817).
# A canned recipe, so the second line stays doppler's and the script stays
# verbatim.
define RELEASE_WATCH_CMD
@REPO=doppler-dsp/doppler RW_PKG=doppler-dsp \
    RW_PUBLISH_JOB="publish to pypi" \
    HANG_MIN=30 RW_MIN_ASSETS=9 \
    RW_ASSET_PATTERN='\.(tar\.gz|zip)$$' \
    scripts/release-watch.sh "$(VERSION)"
@$(MAKE) -s release-wheel-tags VERSION=$(VERSION)
endef

# ── Clean ────────────────────────────────────────────────────────────────────
CLEAN_PATHS = $(BUILD_DIR) $(PY_BUILD_DIR) $(UBSAN_DIR) $(TSAN_DIR) \
              $(ASAN_DIR) build-asan-* \
              $(GLIBC_BUILD_DIR) $(COV_DIR) $(NATS_FRESH_DIR) \
              docs/doxygen/ site/ \
              *.png bench_*.json zensical.toml __pycache__

define CLEAN_CMD
@find $(PYEXT_DIR) -name '*.cpython-*.so' -delete
@find $(PYEXT_DIR) -name '__pycache__' -type d -exec rm -rf {} + 2>/dev/null || true
endef

# ── Repo-local targets ───────────────────────────────────────────────────────
# Named here so they land in `.PHONY` and in generated `help`, and so the same
# gates cover them: criterion 2 is "help lists EVERY target", not "every
# standard target" — a local target help omits is exactly as invisible.
LOCAL_TARGETS = specan record-demo pool-wait-count \
                pool-wait-check pool-wait-table pool-record-write acq-surface-record \
                lint-commit-hostnames lint-commit-hostname-message \
                lint-tracked-hostnames \
                corr2d-hypotheses-record \
                symsync-record \
                threads-record threads-example-record \
                gallery blazing \
                gen-c-api just-build docs-invariants \
                jm-apply jm-apply-downstream jm-adopt jm-adopt-downstream jm-revendor \
                jm-status-docs \
                jm-migrate-fragments \
                jm-upgrade changelog-assemble changelog-assembled-check \
                plot-rx-dynamics \
                gen-c-api-check python-executable-check msvc-env-check \
                toolchain-versions \
                gen-c-api-run \
                package-c package-c-tarball package-c-smoke vcpkg-smoke \
                package-deb package-rpm package-linux package-linux-smoke \
                package-smoke-image \
                complex-helpers-check sdist release-notes \
                release-pr release-notes-body-check \
                release-freshness-check \
                print-jm-version print-stock-registry stock-registry \
                print-uv-version install-uv-pin bench-ready bench-pin-check \
                ci-bench-preflight ci-bench-interleaved \
                bench-env bench-env-child \
                print-python-matrix print-python-primary print-uv-python lock \
                nats-up nats-down nats-purge \
                docs-relink docs-drift-check drift-check changelog-check \
                release-notes-size-check workflow-syntax-check \
                release-runners-check \
                bootstrap-tools-check \
                ci-aggregator-check python-versions-check \
                jm-pin \
                issue-link-check bootstrap-cmd-check \
                validate validate-py validate-c validate-check \
                 validate-async-receiver-sweep validate-async-receiver-noise validate-async-receiver-hits validate-async-receiver-hold validate-async-receiver-leaves validate-async-receiver-rate validate-async-receiver-certify validate-async-receiver-events validate-async-receiver-ber validate-ppe-noise validate-async-pool-sweep validate-async-pool-windows validate-mpsk-receiver-pullin validate-mpsk-receiver-timing \
                validate-spellings-check \
                limits-tests-check \
                test-sweep validation-time-baseline \
                characterize characterization-check \
                doxygen-warn-gate \
                test-examples-c test-examples-python test-example-downstream \
                test-example-downstream-python \
                package-starter-tarball test-starter-tarball \
                test-stubs test-snippets lint-stubs \
                test-ubsan test-tsan test-asan warnings-check \
                check-docstring-coverage \
                abi-check link-check consumer-faces-check \
                burst-pipeline-check rpm-consumer-check uno-q-check \
                uno-q-nats-check \
                glibc-check glibc-gate glibc-image \
                check-isotime-parity \
                tests-ssot validation-report-check \
                lint-alloc-helpers-baseline \
                compile_commands.json \
                install-docs-deps install-deps-ci install-docs-deps-ci \
                apt-stall-config deps-budget-check cargo-floor-check \
                bench-coverage-check bench-run-check bench-labels-pr-check \
                bench-groups bench-groups-assign bench-groups-rows \
                kwarg-parity-check \
                doc-sections-check doc-symbols-check retired-words-check \
                state-versions-check \
                installed-headers-check cxx-headers-check \
                namespace-check namespace-shrink \
                exported-link-check symbol-prefix-check \
                export-check public-symbols \
                vendored-collision-check \
                ci-image-refs-check \
                ccsds-isolation-check lint-dft-isolation instrumented-sweep-check mem-guard-check \
                container-mount-check \
                cargo-lock-check design-pages-check evidence-check \
                wfmgen-flag-matrix \
                gallery-scripts-check user-docs-check user-first-check surface-check ber-names-check bench-commits-check \
                bench-assemble \
                spine-check \
                nats-vendor-fresh-check nats-vendor-flags-check \
                ci-run ci-gates ci-run-check ci-run-uv-probe ccache-stats \
                print-apt-opts \
                wheel-check wheel-smoke release-smoke release-smoke-pypi \
                check-wheel-tags release-wheel-tags \
                vendor-notices-check vendor-notices-write check-artifact-licenses \
                release-smoke-packages consumer-walk rpm-walk docs-walk docs-walk-docker \
                bench-python bench-pool bench-chunk-size bench-rx bench-rx-threads bench-fft-split-sweep bench-fft-alone-sweep \
                bench-fft-gather-sweep bench-fft-gather64-sweep \
                bench-preflight bench-interleaved bench-interpreter bench-levels bench-levels-table bench-ab bench-ab-replay bench-publish \
                bench-docs bench-board bench-board-docs \
                bench-labels-fix \
                bench-stream bench-report bench-restamp \
                docker-runtime docker-sdk docker-downstream docker-stream \
                docker-examples smoke-image

# ── Vendored from canonical ──────────────────────────────────────────────────
# Verbatim copies the drift gate holds to canonical, alongside standard.mk
# itself. Edit canonical and re-vendor; never edit these in place.
VENDORED_FILES = scripts/release-watch.sh
# The MSVC environment for the Windows jobs (#1507): canonical's
# vcvarsall-based replacement for ilammy/msvc-dev-cmd, a node20 action with
# no release since 2024.
VENDORED_FILES += scripts/msvc-env.sh
# Its twin for a native-Windows pwsh with no bash (clang-cl builds).
VENDORED_FILES += scripts/msvc-env.ps1

# Pre-commit hooks that run their own tool rather than `make -s lint-<tool>`
# (standard.mk's hook-dispatch-check refuses any other). All four are
# pre-commit/pre-commit-hooks' fixers and syntax checks, pinned by that repo's
# `rev:` -- the second source of truth the rule exists to end, kept as named
# exceptions until each gets a lint target. The list may only shrink.
HOOK_DISPATCH_EXEMPT = check-yaml check-toml end-of-file-fixer trailing-whitespace

# What `ci-changes` may IGNORE when it asks "is this a version bump and
# nothing else?" (standard.mk's knob, extended rather than copied). A release
# PR carries more than the bump: the gallery PNGs `make gallery` re-rendered
# and the benchmark snapshots `make bench-interleaved` measured, plus the
# docs/benchmarks.md rendered from them. None of them is compiled, imported
# or executed by the test matrix, so treating them as source ran the whole
# matrix twice per release (the PR, then main) over code its parent had
# already passed. The page's label files move with a release too
# (`make bench-labels-fix`), and they feed only the page and `make lint`.
# The Docs workflow still builds the site from them, so a broken asset is
# still caught -- just not by re-running the C/Python tests.
CI_INERT_RE = ^(CHANGELOG\.md|changelog\.d/.+|docs/assets/[^/]+\.png|benchmarks/published/.+|benchmarks/[^/]*\.toml|benchmarks/\.labels-exempt|docs/benchmarks\.md)$$

# THE one declaration of what doppler's docs are, for standard.mk's
# `make ci-docs` (canonical; just-makeit#1801). A diff touching any of these
# builds the site; a diff touching ONLY these is docs-only, and skips every
# job docs cannot break (CODE_ONLY in ci.yml). A deletion outside
# CI_DOCS_DIRS is never docs-only. README.md is generated from
# docs/index.md, so the two move together; benchmarks/published/ feeds the
# site and nothing compiled, and so do the page's label files
# (benchmarks/*.toml, benchmarks/.labels-exempt), which `make lint` --
# never skipped -- gates.
CI_DOCS_RE = ^(docs/|benchmarks/published/|benchmarks/[^/]*\.toml$$|benchmarks/\.labels-exempt$$|mkdocs[^/]*\.yml$$|CHANGELOG\.md$$|changelog\.d/|README\.md$$|CONTRIBUTING\.md$$)

include standard.mk

# standard.mk exports DOCS_CHECK_PRE_CMDS to every recipe, and the list is
# 1.8 KB: on the Windows leg everything make exports comes out of the
# argument space xargs needs (test_make_env_budget.py). Only two recipes
# read it from their environment, docs-check (standard.mk) and
# docs-invariants (above), so it is exported to those two and kept out of
# every other (#3276: the list's one added line tipped the budget).
unexport DOCS_CHECK_PRE_CMDS
docs-check docs-invariants: export DOCS_CHECK_PRE_CMDS := $(DOCS_CHECK_PRE_CMDS)

# ── Everything below is genuinely doppler's own ──────────────────────────────

# Hung off `lint` as an extra prerequisite rather than added to standard.mk,
# which is vendored and must not be edited. CI runs `make lint` and nothing
# else, so this is what makes the rule enforced instead of merely written in
# native/tests/README.md — which is the distinction that matters, since the
# convention WAS written down while 90 copies of CHECK accumulated under it.
#
# `changelog-check` joined this list for the second half of that same reason.
# It was in GATES_DEPS and nowhere else, and NO CI job runs `make gates` — so
# a gate this repo believed it had was executed by nothing on every PR for as
# long as it has existed. Being inert (#705) was only half the problem; not
# running was the other half, and `gates` is a local convenience, not CI.
#
# `release-notes-size-check` joined for the SAME reason, one release later. It
# was still GATES_DEPS-only, so the two-sentences-above paragraph described it
# exactly: a gate the repo believed it had, run by nothing on any PR. It now
# also enforces the per-entry length that changelog.d/README.md asks for, and
# guidance without a gate is the thing this repo keeps re-learning -- v0.44.0
# assembled to 72,636 characters at a median of 24 lines per entry while a
# README asked politely for less.
# `drift-check` joined for the THIRD instance of the same lesson, from the
# other direction. The two above were gates CI did not run; this one CI runs
# in its own job (`ci.yml`'s "jm manifest drift gate") while `lint` did not,
# so the local sweep was the half that lied. A header is an input to jm's
# codegen, and CLAUDE.md points at `make lint` as "every gate CI runs" -- so
# a doxygen `@param` edit could leave a `.pyi` stale, pass lint, pass
# docs-check, pass test-fast, and fail CI on the one gate the local sweep
# omitted. Measured on #1166: four local targets green, `drift-check` exit 2.
# It costs ~35s warm, which is why it was left out and is the whole argument
# against; a round trip through CI costs more (#1171).
#
# `doxygen-check` joins it, because a header feeds THREE generators and the
# other two were already reachable from `lint` -- jm's codegen (drift-check,
# above) and mkdoxy's docs/c-api (gen-c-api-check, via docs-invariants). A
# sweep that covers two of three still sends the third to CI.
#
# It carries a dependency the others do not: it runs the CI image through
# Docker whenever local doxygen is not exactly DOXYGEN_VERSION (1.9.8), which
# is every box measured so far (this one ships 1.18.0). That is a deliberate,
# recorded trade -- doppler development assumes Docker, and it is already
# required by docker-examples and glibc-gate. It is the
# reason to re-open this line if that ever stops being true: the failure mode
# is `lint` refusing to report on a contributor's own change for a reason
# that has nothing to do with it. Pinning local doxygen to 1.9.8 makes it
# run natively and skip Docker entirely.
lint: tests-ssot characterization-check validation-report-check changelog-check \
      workflow-syntax-check release-runners-check ci-aggregator-check \
      python-versions-check \
      release-notes-size-check \
      issue-link-check bootstrap-cmd-check bootstrap-tools-check \
      deps-budget-check \
      ci-image-refs-check cargo-floor-check \
      bench-coverage-check kwarg-parity-check doc-sections-check \
      doc-symbols-check retired-words-check state-versions-check \
      ccsds-isolation-check lint-commit-hostnames lint-tracked-hostnames \
      container-mount-check cargo-lock-check lint-dft-isolation \
      instrumented-sweep-check mem-guard-check \
      design-pages-check evidence-check \
      gallery-scripts-check user-docs-check user-first-check \
      spine-check \
      surface-check ber-names-check bench-commits-check validate-spellings-check \
      limits-tests-check \
      drift-check doxygen-check \
      vendor-notices-check

# The base the assertion ratchet compares against, same shape as COV_BASE:
# no test file may end up with FEWER assertions than the base ref has. A
# migration or a badly resolved rebase can drop assertions while the suite
# stays green -- this branch dropped 43 across three files before it was
# caught, and only one of the three was visible to review.
ASSERT_BASE ?= origin/main
tests-ssot: ## Verify no C test re-defines dp_test.h's macros or loses assertions
	@$(UV) run python scripts/check_tests_ssot.py --base $(ASSERT_BASE)

# A published benchmark set stamps doppler_meta.commit as its provenance, and
# a reader must be able to check that commit out. A set measured on a release
# branch, then squash- or rebase-merged, names a commit main never receives;
# v0.48.0 and v0.65.0 were restamped by hand, and four sets were not (#1322).
# Needs full history: CI's lint job checks out with fetch-depth: 0, and a
# shallow clone fails naming the depth. Sets that can never be fixed are in
# scripts/.bench-commit-exempt, which only shrinks.
BENCH_COMMIT_BASE ?= origin/main
# A distributed release set (#3668): each group's box measured its rows, and
# this concatenates the fragments under build/bench-runs/v<ver>/<group>/. The
# refusals are named in scripts/bench_assemble.py; nothing is written when one
# fires.
bench-assemble: ## Assemble a distributed release set from its groups' fragments (VERSION=)
	@test -n "$(VERSION)" || { echo "usage: make bench-assemble VERSION=X.Y.Z"; exit 2; }
	@DOPPLER_BENCH_RUN_DIR=$(BENCH_RUN_DIR) $(UV) run python scripts/bench_assemble.py $(VERSION)

bench-commits-check: ## Fail when a published benchmark names a commit main cannot reach
	@$(UV) run python scripts/check_bench_commits.py --base $(BENCH_COMMIT_BASE)

# On `lint` rather than `bench` deliberately: `bench` is the occasional
# activity (see bench-python), so a gate hung off it reports a missing
# benchmark weeks after the component landed, if ever. Both directions are
# checked -- a tested component with no benchmark, and a benchmark no runner
# can reach -- because this repo has now had both, and the second one looks
# fixed from every angle except the snapshot it never appears in.
#
# It also holds the benchmarks page's label table (#2372): every row the
# newest published release measures has a plain name, unit and definition in
# benchmarks/labels.toml, or a line in benchmarks/.labels-exempt -- which may
# only shrink against BENCH_LABELS_BASE's merge base.
# The half bench-coverage-check cannot see: a benchmark that builds but
# crashes or exits nonzero. Discovers every built bench_*_core, so it needs a
# built tree and runs in CI right after `make test` (#2675). Stdlib-only,
# so PY3: the build-and-test-linux container has no uv.
bench-run-check: ## Run every built C benchmark; fail on any nonzero exit
	@$(BENCH_MEDIA) $(PY3) scripts/check_bench_runs.py $(BUILD_DIR) --rows $(BENCH_ROWS_C)

# The pull request half of the label gate (#2390). bench-coverage-check holds
# the rows the newest RELEASE measured, so a row a PR adds was seen first at
# `make bench-docs` on release day: v0.83.0 published five unlabelled rows
# from #3029. This holds the rows the PR's own CI run measured, written by
# the two steps that already run every benchmark untimed: bench-run-check
# (C, with each row's recorded unit) and `make test-python BENCH_ROWS=1`
# (Python; the scripts/pytest_bench_rows.py plugin, opt-in so a plain run
# writes nothing). A Python row records its unit only in a timed run, so
# its unit is read from its source (bench_report.py_source_unit, #3807).
# Each leg also refuses a label for a row its suite no longer emits, and
# holds each group's count of its suite's rows to benchmarks/groups.toml
# (#3766). PY3, not uv: the C leg's container has no uv. A Python with no
# TOML parser fails, naming it, never skips.
BENCH_ROWS_C  = $(BUILD_DIR)/bench-rows-c.json
BENCH_ROWS_PY = $(BUILD_DIR)/bench-rows-py.json
# BENCH_LABELS_SUITE picks which rows file(s): a CI job checks the suite it
# measured (`c` on the build leg, `py` on the Python leg); `all`, for
# `make gates`, both. Any other value names no file, and the checker
# refuses an empty list.
BENCH_LABELS_SUITE ?= all
_bench_rows_c   = $(BENCH_ROWS_C)
_bench_rows_py  = $(BENCH_ROWS_PY)
_bench_rows_all = $(BENCH_ROWS_C) $(BENCH_ROWS_PY)
bench-labels-pr-check: ## Fail on a row this run measured with no label (BENCH_LABELS_SUITE=c|py|all)
	@$(PY3) scripts/bench_report.py --check-pr-rows \
	    $(_bench_rows_$(BENCH_LABELS_SUITE))

# `make gates` reproduces CI's gate set, and CI's Python leg records its
# rows; without this the local run's test-all would write no Python rows
# file and bench-labels-pr-check would fail on its absence. Exported, so the
# sub-make `gates` starts sees it.
ifneq ($(filter gates,$(MAKECMDGOALS)),)
export BENCH_ROWS = 1
endif

BENCH_LABELS_BASE ?= origin/main
bench-coverage-check: ## Verify every tested component has a benchmark that runs
	@$(UV) run python scripts/check_bench_coverage.py
	@$(UV) run python scripts/check_bench_groups.py
	@$(UV) run python scripts/bench_levels.py --check
	@$(UV) run python scripts/bench_report.py --check-publish
	@$(UV) run python scripts/bench_assemble.py --check-published
	@$(UV) run python scripts/bench_report.py --check-labels \
	    --base $(BENCH_LABELS_BASE)

# On `lint` rather than `drift-check`, because drift-check structurally
# CANNOT see this: a `_kwlist` lives in the wrapper body of a sacred
# `_ext_<obj>.c` fragment, and jm's own output says that part is "yours …
# not counted as drift". Measured before this target existed -- renaming
# DelayCf64.ptr's kwarg back to `n` left drift-check reporting exactly what
# it reported before, and passing, while a caller following the stub got a
# TypeError (#619). Reads both faces instead, discovering every fragment.
# GitHub does not parse a `run:` block, so a shell syntax error there does not
# announce itself -- the shell runs what it managed to parse and the step fails
# somewhere else. v0.43.0's release died on
# `mkdir: build/starter-pkg: Permission denied` because an unbalanced `"` in a
# COMMENT closed the container's script early and the rest ran on the runner.
workflow-syntax-check: ## Verify every workflow `run:` block is valid shell
	@$(UV) run python scripts/check_workflow_syntax.py

# release.yml pins every runner image. v0.84.0's x86_64 py3.9 PyPI smoke ran
# on `ubuntu-latest`, which had rolled to 26.04, and setup-python has no 3.9
# there (#3188). ci.yml's Windows builds and tests stay on -latest on purpose,
# as the early warning; its wheel-smoke-windows runs on the release's labels, so
# a pull request tries those first, and this holds the two together.
release-runners-check: ## Verify release.yml pins its runners, and CI's wheel smoke is on its Windows labels
	@$(UV) run python scripts/check_release_runners.py

# protect-main requires ONE status check, `CI passed`, so ci.yml's `ci-passed`
# `needs` list is the whole merge gate: a job left out of it can fail on every
# PR and block nothing. Relaxing the ruleset from four named checks to that one
# aggregator (2026-09-14) moved the gate into a hand-kept YAML list; this reads it.
# release.yml's collecting jobs are the same shape: one that downloads artifacts
# by pattern must need every job that uploads a match, and the PyPI upload,
# which cannot be taken back, must need what the GitHub Release collects.
ci-aggregator-check: ## Verify every ci.yml job feeds `CI passed`, and release.yml publishes nothing before all is built
	@$(UV) run python scripts/check_ci_aggregator.py

python-versions-check: ## Verify the Python classifiers match requires-python, and release.yml builds the whole wheel set
	@$(UV) run python scripts/python_versions.py
	@$(UV) run python scripts/check_wheel_tags.py --builds

kwarg-parity-check: ## Verify each binding accepts the keywords its stub publishes
	@$(UV) run python scripts/check_kwarg_parity.py

# check_doc_paths.py holds the FILE half of a prose citation; this holds the
# SECTION half. Neither is covered by check_site_links, which reads links in
# the built site and cannot see `docs/design/mpsk.md` §3.2 written as prose
# inside a C comment. Both halves matter for the same reason: a citation
# reads as authority, so one pointing at the wrong argument is worse than
# none -- the reader concludes the claim is unsupported (#795). In the
# commit hook's docs-invariants list too (#3276: a commit that passed the
# hook failed it in `make lint` and reached a push).
#
# With a base it also refuses a count in scripts/.doc-section-bare-exempt that
# rose on the branch. docs-check runs it without one: its CI checkout is
# shallow, and has no base to read.
doc-sections-check: ## Verify every section citation resolves, and is a link on a docs page
	@$(UV) run python scripts/check_doc_sections.py --base $(CHANGELOG_BASE)

# The third half of a prose citation: a `dp_*` name a page tells the reader
# to call. A fence marked skip= is not compiled and prose is not a fence, so
# a renamed or deleted symbol survived every other docs gate (#2580).
doc-symbols-check: ## Verify every C symbol named in docs/ exists in the tree
	@$(UV) run python scripts/check_doc_symbols.py

# A word the "Retired words" tables of docs/design/vocabulary.md retire does
# not come back in the prose it is retired from. The rows are read from the
# page, so a row added there is enforced here with no second edit; existing
# uses are the shrink-only scripts/.retired-words-exempt. In the commit
# hook's docs-invariants list too (#3276: a check only `make lint` runs
# reaches a push).
retired-words-check: ## Verify no retired word (vocabulary.md's tables) is used in docs prose
	@$(UV) run python scripts/check_retired_words.py

# A state blob's `(magic, version)` names one layout for all time, or
# `set_state` reinterprets an old blob instead of refusing it. Read from the
# headers at every release tag, so it needs the tags (CI's lint checkout has
# fetch-depth 0) and fails closed without them (#2569).
state-versions-check: ## Verify no state magic's version reuses one it has shipped
	@$(UV) run python scripts/check_state_versions.py

# `build` as a prerequisite, not a note: this reads `nm` output, so without a
# built archive it has nothing to check -- and a gate that skips when its
# input is missing is the failure it exists to catch, one level up. It says
# so and fails rather than passing on an empty set.
#
# Absolute, with no allowlist. The two headers #801 named are deleted, so the
# right number is zero; an allowlist would only be somewhere for a third to
# hide -- and there WAS a third, which this found on arrival.
#
# PY3, not `uv run`: this runs in the C-only build jobs, which
# never set uv up -- `make: uv: No such file or directory`, exit 127, which
# is a gate that cannot run rather than one that fails. The script imports
# nothing outside the standard library precisely so it does not need one.
installed-headers-check: build ## Verify installed headers declare only what the libraries define, and define no feature-test macro
	@command -v $(PY3) >/dev/null 2>&1 || { \
	    echo "installed-headers-check: no Python — this gate has not run,"; \
	    echo "  so it has not passed."; exit 1; }
	@$(PY3) scripts/check_installed_headers.py

# A C++ program is a consumer like any other, and for a third of the tree
# `#include "doppler/<x>_core.h"` was a compile error nothing reported: the
# build is `LANGUAGES C` on purpose, so no C++ compiler ever read a header
# (doppler#3108). Two halves, because parsing is not meaning:
#
#   1. every installed header parses as C++ under g++ AND clang++, bar the
#      shrink-only list scripts/.cxx-headers-exempt and the
#      Python-only headers of scripts/.cxx-headers-not-cxx, which the gate
#      checks no consumer's include reaches;
#   2. a C++ program that includes the headers bare, hands std::complex
#      buffers over by pointer and passes one complex BY VALUE both ways,
#      prints exactly what its C twin prints; and own.cpp holds what
#      doppler/dp_own.hpp promises (doppler#4253), with the warnings for
#      converting arguments on.
#
# The C++ compilers are driven directly, never through CMake: adding CXX to
# the project would make every configure need one, to test a header.
# CXX_HEADER_COMPILERS is overridable so a box with one compiler can still
# run half 1 on purpose; CI names both, and a missing one fails, not skips.
# Linux only in CI: on macOS `g++` is clang++, so the pair proves less.
CXX_HEADER_COMPILERS ?= g++ clang++
CXX_HEADER_STD       ?= c++11
cxx-headers-check: build ## Verify installed headers parse as C++, and a C++ consumer matches its C twin
	@command -v $(PY3) >/dev/null 2>&1 || { \
	    echo "cxx-headers-check: no Python — this gate has not run,"; \
	    echo "  so it has not passed."; exit 1; }
	@$(PY3) scripts/check_cxx_headers.py --std $(CXX_HEADER_STD) \
	    $(foreach c,$(CXX_HEADER_COMPILERS),--cxx $(c))
	@t=$$(mktemp -d); d=tests/install/cxx-consumer; rc=0; \
	 cc $$d/main.c -Inative/inc -I$(BUILD_DIR)/native/inc \
	     $(BUILD_DIR)/libdoppler.a -lm -lpthread -o "$$t/c" \
	   && "$$t/c" > "$$t/c.out" || rc=1; \
	 for c in $(CXX_HEADER_COMPILERS); do \
	   [ $$rc -eq 0 ] || break; \
	   $$c -std=$(CXX_HEADER_STD) -Wall -Wextra -Werror $$d/main.cpp \
	       -Inative/inc -I$(BUILD_DIR)/native/inc \
	       $(BUILD_DIR)/libdoppler.a -lm -lpthread -o "$$t/cxx" \
	     && "$$t/cxx" > "$$t/cxx.out" \
	     && [ -s "$$t/cxx.out" ] \
	     && cmp "$$t/c.out" "$$t/cxx.out" \
	     || { echo "cxx-headers-check: FAIL -- the C++ consumer built" \
	               "with $$c does not match its C twin"; rc=1; break; }; \
	   $$c -std=$(CXX_HEADER_STD) -Wall -Wextra -Wconversion \
	       -Wsign-conversion -Werror $$d/own.cpp \
	       -Inative/inc -I$(BUILD_DIR)/native/inc \
	       $(BUILD_DIR)/libdoppler.a -lm -lpthread -o "$$t/own" \
	     && "$$t/own" \
	     || { echo "cxx-headers-check: FAIL -- own.cpp with $$c"; rc=1; }; \
	 done; \
	 [ $$rc -ne 0 ] || echo "cxx-headers-check: OK -- the C++ consumer" \
	     "matches its C twin, and dp_own.hpp owns, under" \
	     "$(CXX_HEADER_COMPILERS)."; \
	 rm -rf "$$t"; exit $$rc

# symbol-prefix-check's other half (#4099): what the headers DECLARE. Every
# macro, type, tag, enum value and function an installed header gives a C
# program starts with dp_ / DP_; the names that do not yet are listed in
# scripts/.unprefixed-names, which only shrinks. clang reads the headers, so
# nothing has to be built.
namespace-check: ## Verify every name the installed headers declare carries dp_ / DP_
	@$(PY3) scripts/check_namespace.py

namespace-shrink: ## Take renamed names off scripts/.unprefixed-names (adds none)
	@$(PY3) scripts/check_namespace.py --write

# The TEXT of the exported doppler-targets.cmake, because nothing that builds
# a consumer on the build machine can see the defect: an absolute library path
# (v0.51.0 exported find_library's `/usr/lib64/libm.so`) exists there, and
# only a consumer on another distro fails. CMake writes the export file into
# the build tree at configure time, so this needs `build` and no install.
# PY3 for the same reason as installed-headers-check above.
exported-link-check: build ## Verify the exported CMake link interface names no absolute path
	@$(PY3) scripts/check_exported_link_paths.py $(BUILD_DIR)

# Every symbol the installed archives export carries dp_ (#1545 for what jm
# derives, #1565 for the rest, vendored code as dp__v_*). Absolute: no
# allowlist -- a bare export is a collision with any other library that
# exports the same name, and only the consumer's link would notice. Reads
# `nm`, so it needs the build; PY3, standard library only.
symbol-prefix-check: build ## Verify every exported symbol carries the dp_ prefix
	@DOPPLER_BUILD_DIR=$(BUILD_DIR) $(PY3) scripts/check_symbol_prefix.py

# Each shared library exports exactly what a public header publishes and its
# archive defines -- nothing leaks (vendored cJSON/PFFFT/nats.c, internals),
# nothing is missing (doppler#1164). The static archives' half is
# symbol-prefix-check above. Reads `nm -D`, so it needs the build.
export-check: build ## Verify the shared libraries export exactly the public headers' symbols
	@DOPPLER_BUILD_DIR=$(BUILD_DIR) $(PY3) scripts/check_exports.py

# Hung off `lint` rather than `validate-check` deliberately. `validate-check`
# re-runs each validator and compares -- a STALENESS gate, and staleness is
# not correctness: a generator that emits a broken report agrees with itself
# perfectly. Under that green gate, five of six reports carried a malformed
# table and ALL SIX rendered none of the findings they counted. This reads
# the RENDERED file instead, so it also catches a hand edit and a future
# validator that grows its own emitter. On `lint` it runs in the fast CI
# job, seconds after the mistake, instead of behind the validators.
validation-report-check: ## Verify every generated validation report is structurally sound
	@$(UV) run python scripts/check_validation_reports.py

# The docs system deps (doxygen, graphviz) — the `docs` group in
# bootstrap.toml. The Python half (zensical, mkdocs, mkdoxy) comes from uv's
# `docs` group, not from here. standard.mk's `install-deps` installs only the default groups
# (runtime, dev) and is vendored, so it cannot take a group; this local target
# is the one place CI's doxygen job and the Pages docs workflow both reach for
# the docs group, keeping bootstrap.toml the single dependency list. Bootstraps
# jrx when neither it nor jbx, its deprecated name on an older box, is there.
install-docs-deps: ## Install the docs system deps (bootstrap.toml `docs` group)
	@command -v jrx >/dev/null 2>&1 || command -v jbx >/dev/null 2>&1 \
	    || curl -sSL https://just-buildit.github.io/get-jb.sh | bash
	PATH="$$HOME/.local/bin:$$PATH"; export PATH; \
	if command -v jrx >/dev/null 2>&1; then jrx install-deps -g docs; \
	else jbx install-deps -g docs; fi
	@rc=0; for t in doxygen dot; do \
	    command -v $$t >/dev/null 2>&1 \
	        || { echo "install-docs-deps: '$$t' is not on PATH after install-deps"; rc=1; }; \
	 done; \
	 [ $$rc -eq 0 ] && echo "install-docs-deps: doxygen and dot are on PATH" \
	    || { echo "install-docs-deps: the docs group did not provide every tool"; exit 1; }

# ── Provisioning with a deadline (doppler#879) ───────────────────────────────
# Both targets above reach the network three times — the jrx bootstrap curl,
# then jrx's own apt/brew — and none of those calls carries a timeout. So a
# stalled mirror does not fail provisioning, it HANGS it, until GitHub's
# 360-minute job limit, reporting `pending` the whole way where a reader
# cannot tell it from slow CI. Measured 2026-08-19: one commit hung 3h45m and
# then 2h42m at `Install system dependencies` while a sibling branch passed
# the identical step ninety seconds later.
#
# A RETRY ALONE WOULD HAVE BEEN DECORATION. The retry-on-failure pattern this
# repo already runs (.github/actions/setup-uv) keys on a step EXITING
# non-zero — correct for the 2026-08-07 fetch that timed out and *returned* an
# error, and inert against a hang, which never exits at all. The deadline is
# what converts the hang into a failure; the retry is what then recovers
# instead of merely failing faster. scripts/with-deadline.sh carries both, in
# that order, and says so.
#
# These wrap rather than replace `install-deps` so there is still ONE spelling
# of how the tool runs: a developer keeps the plain target, CI reaches for the
# bounded one, and neither is a second copy of the invocation.
#
# Sized from measurement rather than feel: healthy runs took 16–179s across 9
# samples (median 18), so 300s is ~1.7x the worst observed. The workflow steps
# carry `timeout-minutes` too — the backstop for a shell with no `timeout(1)`,
# and the half that cannot be bypassed.
# 600, not 300. The first live run caught a REAL stall at 300s — apt sat 229
# seconds with zero output midway through a 114 MB download from
# azure.archive.ubuntu.com — so the deadline works. But the 9 healthy samples
# it was sized from (16-179s) were all fast ones, and a wall-clock deadline
# CANNOT tell a stalled mirror from a slow one. 600s is ~3.4x the worst
# observed healthy run and still bounds a true hang at ten minutes against the
# 360 it used to get. The apt-level timeout below is what actually makes that
# distinction; this is the backstop for everything it does not cover.
#
# THE BUDGET MUST FIT THE STEP CEILING, and the first version of this did not:
# 600s x 3 tries is 30 minutes against a `timeout-minutes: 15`, so a retry
# after a full-deadline attempt was killed mid-download every time. Measured
# exactly that way -- the reclaim worked, apt restarted cleanly with no lock
# error, and the step ceiling ended it four minutes later. Keep
#
#     DEPS_DEADLINE x DEPS_TRIES + backoff  <  the workflow's timeout-minutes
#
# true whenever either number moves: 420 x 3 + 30s is ~21.5 min, under the 25
# the steps now allow.
#
# THREE SHORTER ATTEMPTS, NOT TWO LONG ONES, and the split is measured rather
# than guessed. On 2026-08-19 the runners' azure mirror was answering `Ign` and
# apt was falling back to archive.ubuntu.com, where the same 112 MB sometimes
# trickled. What the timings show is that the RETRY IS THE THING THAT WORKS:
#
#   Build on ubuntu-24.04   831s = 600 (attempt 1 killed) + 10 + 221 -> PASSED
#   Python 3.13 (re-run)    119s                                     -> PASSED
#   coverage, Python 3.11  1210s = 600 + 10 + 600, both exhausted    -> FAILED
#
# A healthy attempt is 120-220s, so 600s was buying nothing after the first
# few minutes -- a stalled attempt spends the rest of its deadline stalled.
# Three 420s attempts give the mirror lottery three rolls with ~2x headroom
# over a healthy install, inside the SAME step ceiling that two 600s attempts
# used. deps-budget-check enforces the inequality above either way.
DEPS_DEADLINE ?= 420
DEPS_TRIES    ?= 3

# Teach apt to fail a STALLED connection fast and retry it itself.
#
# This is the layer the problem actually lives at. A wall-clock deadline can
# only ask "has the whole step taken too long", which conflates a hung mirror
# with a large download over a slow link. apt can ask the question that
# matters — "has this connection produced no bytes for 30 seconds" — and its
# own retry RESUMES rather than restarting, with no dpkg lock left behind,
# which is exactly what the outer retry cannot do (see with-deadline.sh).
#
# Written as a config drop-in because `jrx install-deps` invokes apt-get
# itself and takes no pass-through options. Linux only: `sudo`/apt may not
# exist (macOS runners use brew), so the whole thing is best-effort and never
# fails provisioning by itself.
#
# The values are declared ONCE, here, and reach two places: the host
# drop-in below, and APT_OPTS, the same values as `apt-get -o` options for
# a docker build, which never reads the host's apt.conf. Every Dockerfile
# takes APT_OPTS as a build-arg and every build passes it;
# scripts/check_apt_stall.py (lint) holds both lists to each other, holds
# every literal copy (the pinned CI image's docker/ci.Dockerfile, where a
# change means a repin; bootstrap.toml's clang-rt step) to these values, and
# re-derives APT_RETRIES from the floor below. There is no ftp entry: no
# source in this tree is ftp.
#
# What failed (train #3434, job 141279958291, Dockerfile.examples dev-base):
# archive.ubuntu.com timed out first and security.ubuntu.com failed after
# it. apt retried each index 3 times, which is already apt's default since
# 2.3.2, so setting Retries=3 changed nothing. `apt-get update` then exited
# 0 with a `W: Some index files failed to download` line, and the install
# behind it failed on the symptom ("Unable to locate package").
#
# APT_RETRIES is DERIVED, not picked. apt >= 2.3 waits min(2^k, MAX) s
# before retry k (apt 2.8.3 apt-pkg/acquire-worker.cc:644-651, MAX =
# Acquire::Retries::Delay::Maximum, apt's default 30, set explicitly here so
# the buster loop below reads the same cap). In that job apt was failing
# for 104 s (33.6 s to 137.3 s of the build step) when it gave up, and the
# outage's END WAS NOT OBSERVED: 104 s is a floor on it, not a measured
# bound. APT_RETRIES is the fewest retries whose backoff alone covers the
# floor: 1+2+4+8+16+30+30+30 = 121 s >= 104 s, so 8. The time each failed
# attempt takes comes on top, so the real window is longer.
#
# APT_TIMEOUT_S guards a different failure: a STALL, where a connection is
# open and the bytes stop. apt's own default waits 120 s per attempt for
# that. The retry count above does not depend on it.
#
# APT::Update::Error-Mode=any is `apt-get update --error-on=any` as a config
# key (apt 2.8.3 apt-private/private-cmndline.cc:213), so one declaration
# reaches every update, including the ones `jrx install-deps` runs from the
# host drop-in: a failed index fetch fails the update, not the install after.
#
# buster (Dockerfile.glibc228) runs apt 1.8, which predates all of this:
# measured, it retries with no delay and exits 0 on a failed fetch, and it
# ignores Error-Mode. That image's update runs in a bounded loop that reads
# the same Retries and Delay::Maximum out of APT_OPTS; it goes when the image
# does.
APT_OUTAGE_FLOOR_S    = 104
APT_RETRY_DELAY_MAX_S = 30
APT_RETRIES           = 8
APT_TIMEOUT_S         = 30
APT_STALL_CONF        = /etc/apt/apt.conf.d/99-doppler-stall
define APT_STALL_CONFIG
Acquire::http::Timeout "$(APT_TIMEOUT_S)";
Acquire::https::Timeout "$(APT_TIMEOUT_S)";
Acquire::Retries "$(APT_RETRIES)";
Acquire::Retries::Delay::Maximum "$(APT_RETRY_DELAY_MAX_S)";
APT::Update::Error-Mode "any";
endef
export APT_STALL_CONFIG
APT_OPTS = -o Acquire::http::Timeout=$(APT_TIMEOUT_S) \
           -o Acquire::https::Timeout=$(APT_TIMEOUT_S) \
           -o Acquire::Retries=$(APT_RETRIES) \
           -o Acquire::Retries::Delay::Maximum=$(APT_RETRY_DELAY_MAX_S) \
           -o APT::Update::Error-Mode=any
LINT_apt-stall = $(UV) run python scripts/check_apt_stall.py \
    --opts '$(APT_OPTS)' --conf "$$APT_STALL_CONFIG" \
    --floor $(APT_OUTAGE_FLOOR_S)

print-apt-opts: ## The apt-get -o options every Dockerfile build passes
	@echo '$(APT_OPTS)'

apt-stall-config: ## Make apt fail a stalled mirror fast (CI, Linux, no-op elsewhere)
	@if command -v apt-get >/dev/null 2>&1 && command -v sudo >/dev/null 2>&1; \
	 then \
	    printf '%s\n' "$$APT_STALL_CONFIG" \
	        | sudo tee $(APT_STALL_CONF) >/dev/null \
	        && echo "apt-stall-config: $(APT_TIMEOUT_S)s connection timeout, $(APT_RETRIES) retries" \
	        || echo "apt-stall-config: could not write $(APT_STALL_CONF) — skipped"; \
	 else \
	    echo "apt-stall-config: no apt-get/sudo — skipped (not an error)"; \
	 fi

# The Rust floor, as a gate rather than a comment. Cargo writes lockfile
# format v4 from 1.78 onward and will rewrite this file the first time it
# resolves anything -- silently, since a lockfile is not something anyone
# reads. The distro cargo on both Ubuntu LTSes is 1.75, which REFUSES v4
# ("lock file version 4 requires -Znext-lockfile-bump"), so a bump strands
# every developer who provisioned from bootstrap.toml.
#
# That is not hypothetical: it is gh-887, and it went unnoticed because the
# hosted runner's rustup cargo shadowed apt's, so CI passed while the
# documented dev path could not run `make test-rust` at all. The bump is
# invisible, the failure is far from the cause, and both halves are why this
# is a gate.
cargo-floor-check: ## Fail if the Rust lockfile or MSRV leaves the distro floor
	@lock=$(RUST_DIR)/Cargo.lock; toml=$(RUST_DIR)/Cargo.toml; rc=0; \
	 v=$$(grep -m1 '^version = ' "$$lock" | tr -dc '0-9'); \
	 if [ "$$v" != "3" ]; then \
	     echo "cargo-floor-check: $$lock is format v$$v, not v3."; \
	     echo "  cargo >= 1.78 rewrote it. The distro cargo on both Ubuntu"; \
	     echo "  LTSes is 1.75 and cannot read v4, so this strands anyone"; \
	     echo "  provisioned from bootstrap.toml (gh-887)."; \
	     echo "  Fix: sed -i 's/^version = 4$$/version = 3/' $$lock"; \
	     echo "  and re-run the Rust tests to confirm nothing needed v4."; \
	     rc=1; \
	 fi; \
	 if ! grep -q '^rust-version = ' "$$toml"; then \
	     echo "cargo-floor-check: $$toml declares no rust-version."; \
	     echo "  The MSRV is the floor this gate defends; undeclared, cargo"; \
	     echo "  cannot enforce it and the next contributor cannot see it."; \
	     rc=1; \
	 fi; \
	 [ $$rc -eq 0 ] || exit 1; \
	 echo "cargo-floor-check: OK — lockfile v3," \
	      "MSRV $$(grep -m1 '^rust-version = ' "$$toml" | cut -d'"' -f2)"

# The budget rule above, as a gate rather than a comment, because it already
# drifted once: 600x3 shipped against a 15-minute ceiling and every retry died
# mid-download. Derived from the real numbers on both sides -- DEPS_* here, the
# `timeout-minutes:` the workflows actually carry -- so moving either one
# without the other fails here instead of four minutes into a CI retry.
# Every workflow but the VENDORED ones: canonical owns their ceilings, and none
# of them provisions through install-deps-ci, so DEPS_* says nothing about
# them (ci-image.yml builds the image the provisioning moved into). A vendored
# workflow that started provisioning would be canonical's to budget.
DEPS_BUDGET_WORKFLOWS = $(filter-out $(VENDORED_FILES),\
                          $(wildcard .github/workflows/*.yml))
deps-budget-check: ## Verify DEPS_DEADLINE x DEPS_TRIES fits the workflow ceiling
	@budget=$$(( $(DEPS_DEADLINE) * $(DEPS_TRIES) )); \
	 backoff=0; i=1; \
	 while [ $$i -lt $(DEPS_TRIES) ]; do \
	     backoff=$$(( backoff + i * 10 )); i=$$(( i + 1 )); \
	 done; \
	 need=$$(( budget + backoff )); \
	 ceilings=$$(grep -hoE '^[[:space:]]*timeout-minutes: [0-9]+' \
	     $(DEPS_BUDGET_WORKFLOWS) | grep -oE '[0-9]+' | LC_ALL=C sort -un); \
	 if [ -z "$$ceilings" ]; then \
	     echo "ERROR: deps-budget-check found no timeout-minutes in"; \
	     echo "  .github/workflows — the scan found nothing, so it did not"; \
	     echo "  run, so it has not passed."; \
	     exit 1; \
	 fi; \
	 rc=0; \
	 for c in $$ceilings; do \
	     have=$$(( c * 60 )); \
	     if [ $$need -ge $$have ]; then \
	         echo "ERROR: provisioning can need $${need}s"; \
	         echo "  ($(DEPS_DEADLINE)s x $(DEPS_TRIES) tries + $${backoff}s"; \
	         echo "  backoff) against a $${c}-minute step ceiling ($${have}s)."; \
	         echo "  A retry after a full-deadline attempt would be killed"; \
	         echo "  mid-download, which is the bug this pairing exists to"; \
	         echo "  avoid. Lower DEPS_DEADLINE/DEPS_TRIES or raise"; \
	         echo "  timeout-minutes."; \
	         rc=1; \
	     fi; \
	 done; \
	 [ $$rc -eq 0 ] || exit 1; \
	 echo "deps-budget-check: $${need}s budget fits every step ceiling" \
	      "($$(echo $$ceilings | tr '\n' ' ')min)"

# INSTALL_UV_PIN=0: CI's uv comes from .github/actions/setup-uv, its one
# installer, so install-deps does not fetch a second one here (#3658).
install-deps-ci: apt-stall-config ## install-deps under a per-attempt deadline + retries (CI)
	@./scripts/with-deadline.sh $(DEPS_DEADLINE) $(DEPS_TRIES) \
	    $(MAKE) --no-print-directory install-deps INSTALL_UV_PIN=0

install-docs-deps-ci: apt-stall-config ## install-docs-deps under a deadline + retries (CI)
	@./scripts/with-deadline.sh $(DEPS_DEADLINE) $(DEPS_TRIES) \
	    $(MAKE) --no-print-directory install-docs-deps

specan: ## Launch the live spectrum analyzer in a browser
	$(UV) run doppler-specan

record-demo: ## Re-record the specan demo frames (docs/specan/frames.json)
	$(UV) run python -m doppler.specan.record_demo \
	    --frames 120 --rbw 4000 \
	    -o docs/specan/frames.json

# How long a pool takes to hold a satellite: drawn moments at both carriers,
# a line a satellite in build/pool-wait/. To split it over machines, give each
# its own FIRST and MOMENTS and bring the files together. A file names the last
# commit that changed the library, which is what was measured. The guide's 300
# moments a carrier take about 3.7 hours on one 16-thread x86-64 machine.
FIRST ?= 1
pool-wait-count: ## Count how long a pool takes to hold a satellite (FIRST=1 MOMENTS=300: that many drawn moments, from that one)
	@$(MAKE) --no-print-directory build \
	    BUILD_TARGET=validate_async_dsss_pool_scene
	@set -e; mkdir -p $(BUILD_DIR)/pool-wait; for fc in 2.2 2.8; do \
	    f=$(BUILD_DIR)/pool-wait/$$fc-$(FIRST).csv; \
	    echo "# commit $$(git log -1 --abbrev=9 --format=%h -- \
	        'native/src/*.c' 'native/inc/*.h')$$(git diff --quiet HEAD || echo -dirty)" > $$f; \
	    $(BUILD_DIR)/native/validation/validate_async_dsss_pool_scene \
	        --count $(or $(MOMENTS),300) --first $(FIRST) --carrier $$fc \
	        >> $$f; done

# It can fail, and by itself: the busiest of the drawn moments against the
# guide's own share. Not in `--check`, because nearly all its time is making
# the signals; CI's nightly run has it.
pool-wait-check: ## Fail if a pool holds the satellites of busy moments later than the guide says
	@$(MAKE) --no-print-directory build \
	    BUILD_TARGET=validate_async_dsss_pool_scene
	$(BUILD_DIR)/native/validation/validate_async_dsss_pool_scene --check-count

pool-wait-table: ## Write the guide's table from the counts in build/pool-wait/
	$(UV) run python scripts/pool_wait_table.py --write

pool-record-write: ## Re-render the async DSSS pool's record blocks from its data
	$(UV) run python docs/design/async-dsss-receiver-measurements/record.py \
	    --write

# docs/design/acq-surface.md §8 is one run of validate_acq_surface. The run
# is stamped with the commit it was taken at and refused from a dirty tree,
# so commit the validator first, then run this, then commit the data.
acq-surface-record: build ## Re-run the acq surface's validator; rewrite its §8 tables
	$(UV) run python docs/design/acq-surface-measurements/record.py measure
	$(UV) run python docs/design/acq-surface-measurements/record.py --write

# docs/design/corr2d-hypotheses.md §5 is one run of
# validate_corr2d_hypothesis_order. The run is stamped with the commit it was
# taken at and refused from a dirty tree, so commit the harness first, then
# run this, then commit the data.
corr2d-hypotheses-record: build ## Re-time the hypothesis-bank orderings; rewrite §5's tables
	$(UV) run python docs/design/corr2d-hypotheses-measurements/record.py measure
	$(UV) run python docs/design/corr2d-hypotheses-measurements/record.py --write

# docs/guide/threads.md's tables are runs of the pool rod and of its Python
# half, one file a machine. The release's machine is native-x86, and
# release-freshness-check refuses a tag whose run is not from its window. The
# run is stamped with the commit it was taken at and refused from a dirty
# tree; the box must be otherwise idle.
MACHINE ?= native-x86
threads-record: ## MACHINE=native-x86 — re-measure the threads guide's tables (90 min, idle box)
	$(MAKE) build BUILD_TARGET=validate_dp_parallel_rod
	$(UV) run python docs/guide/threads-measurements/record.py measure $(MACHINE)
	$(UV) run python docs/guide/threads-measurements/record.py --write

# The guide's two-pass example, on each of the machines it names. About a
# minute on an idle box; it renders nothing, since --write needs all of them.
threads-example-record: ## MACHINE=a — record the threads guide's two-pass example here
	$(MAKE) build BUILD_TARGET=validate_threads_two_pass
	$(UV) run python docs/guide/threads-measurements/record.py example $(MACHINE)

# docs/design/symsync.md §11 is one run of validate_timing_loop_noise
# --trace. The run is stamped with the commit it was taken at and refused
# from a dirty tree, so commit the harness first, then run this, then
# commit the data and the figures.
symsync-record: build ## Re-trace the timing loops' loop filters; redraw §11's figures and table
	$(UV) run python docs/design/symsync-measurements/record.py measure
	$(UV) run python docs/design/symsync-measurements/record.py figures
	$(UV) run python docs/design/symsync-measurements/record.py --write

# Run all plot-generating examples and copy output PNGs to docs/assets/.
# Run before releasing whenever src/doppler/examples/ has changed.
#
# A characterization subject with a published page belongs here too, and is
# invoked SEPARATELY below rather than joined to the two lists that follow.
# It takes an explicit destination (the argv its `__main__` accepts) and
# writes straight to docs/assets/, so it needs no move.
#
# Why it is regenerated here at all: `docs/assets/dsss_acq_characterization.png`
# was a hand-committed file from 2026-07-11 that NOTHING refreshed — not
# `make gallery` (the script was never in GALLERY_SCRIPTS) and not
# `make characterize`. Its page therefore showed an image that could not be
# reproduced by any target, which is the same "no gate runs it" failure the
# validation tree had.
# ONE entry only: the recipe below passes a hard-coded destination, so a second
# entry would become the first script's argv[1]. Loop + derive the destination
# before adding one — gh-694.
GALLERY_CHARACTERIZATIONS := \
    src/doppler/correlation/tests/characterization/burst_search/characterize.py
# Where `make gallery` tells the characterization to write its plot. Its
# source cannot name the path (it takes it on argv), so release-freshness-check
# is handed this too: a changed subject needs THIS file to change (#2609).
GALLERY_CHARACTERIZATION_PLOT := docs/assets/dsss_acq_characterization.png

# ONE list. The PNGs `make gallery` moves into docs/assets/ are DERIVED from
# it (`check_gallery_scripts.py --outputs`, each script's quoted "<name>.png").
# A second, hand-kept list of those names used to sit in the recipe, and it
# moved plan_background_demo.png on every run while its script was never here
# -- so the plot went stale unseen and v0.59.0 shipped it (#1644).
# `gallery-scripts-check` (on `lint`) closes the other direction: an example
# whose plot is committed under docs/assets/ but which is missing from here.
GALLERY_SCRIPTS := \
    src/doppler/examples/agc_demo.py \
    src/doppler/examples/carrier_nda_fade_demo.py \
    src/doppler/examples/ccsds_link_demo.py \
    src/doppler/examples/agc_settling_design_demo.py \
    src/doppler/examples/ber_awgn_demo.py \
    src/doppler/examples/frame_error_rate_demo.py \
    src/doppler/examples/wfm_receiver_ber.py \
    src/doppler/examples/timing_mcrb_demo.py \
    src/doppler/examples/cic_demo.py \
    src/doppler/examples/corr_demo.py \
    src/doppler/examples/detection_curves.py \
    src/doppler/examples/detection_sim.py \
    src/doppler/examples/detection2d_demo.py \
    src/doppler/examples/delay_doppler_batch_demo.py \
    src/doppler/examples/delay_doppler_bank_demo.py \
    src/doppler/examples/lockdet_demo.py \
    src/doppler/examples/telemetry_fanin_demo.py \
    src/doppler/examples/mpsk_telemetry_capture_demo.py \
    src/doppler/examples/rate_converter_demo.py \
    src/doppler/examples/ratesync_demo.py \
    src/doppler/examples/ddc_fn_demo.py \
    src/doppler/examples/ddc_fn_scaling.py \
    src/doppler/examples/adc_demo.py \
    src/doppler/examples/hbdecim_q15_demo.py \
    src/doppler/examples/wfmgen_demo.py \
    src/doppler/examples/symbols_demo.py \
    src/doppler/examples/wfm_composition_demo.py \
    src/doppler/examples/wcdma_carriers_demo.py \
    src/doppler/examples/plan_background_demo.py \
    src/doppler/examples/crowded_band_demo.py \
    src/doppler/examples/measure_demo.py \
    src/doppler/examples/measure_imd_npr_demo.py \
    src/doppler/examples/awgn_demo.py \
    src/doppler/examples/doppler_channel_demo.py \
    src/doppler/examples/doppler_channel_profile_demo.py \
    src/doppler/examples/wfm_io_demo.py \
    src/doppler/examples/wlan_presets_demo.py \
    src/doppler/examples/dsss_burst_receiver_demo.py \
    src/doppler/examples/dsss_burst_ber_demo.py \
    src/doppler/examples/async_dsss_receiver_lifecycle.py \
    src/doppler/examples/async_dsss_pool_scene.py \
    src/doppler/examples/async_dsss_pool_demo.py \
    src/doppler/examples/dsss_receiver_demo.py \
    src/doppler/examples/carrier_acq_rrc_demo.py \
    src/doppler/examples/mpsk_receiver_demo.py \
    src/doppler/examples/mpsk_receiver_performance_demo.py \
    src/doppler/examples/async_despread_demo.py \
    src/doppler/examples/coding_demo.py \
    src/doppler/examples/costas_demo.py \
    src/doppler/examples/costas_theory_demo.py \
    src/doppler/examples/cvt_quantization_demo.py \
    src/doppler/examples/dll_demo.py \
    src/doppler/examples/dll_theory_demo.py \
    src/doppler/examples/farrow_demo.py \
    src/doppler/examples/mpsk_carrier_theory_demo.py \
    src/doppler/examples/mpsk_constellation_demo.py \
    src/doppler/examples/mpsk_doppler_profile_demo.py \
    src/doppler/examples/mpsk_nda_theory_demo.py \
    src/doppler/examples/q15_uq15_demo.py \
    src/doppler/examples/receiver_lock_demo.py \
    src/doppler/examples/lock_combine_demo.py \
    src/doppler/examples/spectrogram_demo.py \
    src/doppler/examples/state_filter_fade_demo.py \
    src/doppler/examples/symsync_demo.py \
    src/doppler/examples/symsync_theory_demo.py

# The receiver-dynamics figure. NOT a gallery script: the measurement is C
# (validate_rx_dynamics) and this only renders the telemetry that harness
# captured, so it depends on `build` rather than on the Python examples and it
# writes straight to docs/assets/ instead of the gallery's mv dance.
plot-rx-dynamics: build ## Render docs/assets/rx-dynamics.png from the C harness's telemetry
	$(UV) run python scripts/plot_rx_dynamics.py

# The direction a derived move list cannot close: an example whose plot is
# committed under docs/assets/ but which nothing re-renders, because it was
# never added to GALLERY_SCRIPTS. Passed IN, like release-freshness-check.
# No waiver list: the 19 orphans it once held were drained in #1647.
#
# The second call holds the narrowing (#2058): `make -n gallery` narrowed to
# one script must name no plot but that script's, while the default run still
# renders every characterization. One script stands for all of them, because
# the recipe treats them alike; the first is derived rather than named.
# Phase 9 of adding-algorithms.md, gated: every public class has an API
# entry, a guide mention and an example, and every example is a gallery
# script or says in src/doppler/examples/.no-figure why it is not. Today's
# gaps sit in docs/.user-docs-exempt, which only shrinks (compared with
# USER_DOCS_BASE). On `lint`; docs-check's invariants run it with
# --no-ratchet, because the Docs job checks out no base ref.
USER_DOCS_BASE ?= origin/main
USER_DOCS_FLAGS ?=
# #3000: every public export has its entry in the built Python reference.
# The built-site half runs in docs-check (DOCS_CHECK_POST_CMDS, --no-ratchet:
# the Docs job has no base ref); this half runs on `lint`, which has one:
# the source rules (every package declares __all__, a submodule exports only
# what its package re-exports) and docs/.surface-unrendered's ratchet.
surface-check: ## Python surface: every package declares __all__; the unrendered list only shrinks
	@$(UV) run python scripts/check_surface.py --no-site --base $(USER_DOCS_BASE)

# #4110: the C tools for an error rate each have a Python name, and the guide
# names every one. Exceptions, with reasons: scripts/.ber-names-exempt.
ber-names-check: ## Every error-rate tool in C is bound, and the guide names it
	@$(UV) run python scripts/check_ber_names.py

user-docs-check: ## Verify every class has API, guide and example, and every example a gallery decision
	@$(UV) run python scripts/check_user_docs.py --base $(USER_DOCS_BASE) \
	     $(USER_DOCS_FLAGS) $(GALLERY_SCRIPTS)

# What a user meets first (doc-examples.md, #4255): constructors with a short
# call, names instead of the 415 headers' numbers, example projects CI builds,
# short examples. Today's exceptions are in scripts/.user-first-exempt, which
# only shrinks.
user-first-check: ## Verify that calls, numbers, projects and examples are what a new user can use
	@$(UV) run python scripts/check_user_first.py --base $(USER_DOCS_BASE)

# The lifecycle card (docs/dev/contributing/adding-algorithms.md) as a
# table: for each object the branch touches, which of the card's phases are
# present, missing, or skipped with a declared reason (#3140). Each row is
# answered by the gate that owns it, and the phases are read from the card,
# so the two cannot disagree. A gap fails unless scripts/.spine-gaps holds
# it; that list only shrinks, and a new line needs a `Spine-skip:` trailer
# in one of the branch's commits.
#
# BASE is the base issue-link-check and changelog-check measure against
# (CHANGELOG_BASE, which CI sets to the pull request's base SHA), because
# the Land row is those two gates' verdicts and all three must read one
# branch. SPINE_FLAGS=--all prints every object. In CI the tables are also
# appended to the job summary: GITHUB_STEP_SUMMARY is set there and nowhere
# else.
#
# CLAUDE.md's copy of the card's principles is held to the page too, and
# `make format` rewrites it (docs-relink runs `check_spine.py --fix`). The
# markers are mandatory: a CLAUDE.md without them fails.
BASE ?= $(CHANGELOG_BASE)
SPINE_FLAGS ?=
spine-check: ## Show each touched object's lifecycle phases; fail on an undeclared gap (BASE=<ref>)
	@$(UV) run python scripts/check_spine.py --base $(BASE) $(SPINE_FLAGS) \
	     $(if $(GITHUB_STEP_SUMMARY),--summary "$(GITHUB_STEP_SUMMARY)") \
	     $(GALLERY_SCRIPTS)

gallery-scripts-check: ## Verify every committed gallery plot has a script `make gallery` runs
	@$(UV) run python scripts/check_gallery_scripts.py $(GALLERY_SCRIPTS)
	@$(UV) run python scripts/check_gallery_scripts.py \
	     --narrow $(firstword $(GALLERY_SCRIPTS)) \
	     --characterizations $(GALLERY_CHARACTERIZATIONS)

# EXAMPLES_SKIP is the same list src/doppler/tests/test_examples.py reads, and
# it is read here rather than restated: a script the smoke gate deliberately
# does not run is a script this target cannot run either, and two copies of
# that judgement is how they came to disagree. They did --
# mpsk_receiver_performance_demo.py has been skipped by the gate since its
# Monte Carlo was found to be draw-dependent, while `gallery` ran it anyway and
# exited 1 on the failure, so step 2 of the release checklist could not pass
# (gh-857). A skip is announced with its reason rather than being silent,
# because a quietly-absent panel is how gh-780's stale assets accumulated.
EXAMPLES_SKIP := src/doppler/examples/.examples-skip

gallery: ## Run the plot examples and copy their PNGs to docs/assets/
	@echo "Regenerating gallery plots..."
	@for script in $(GALLERY_SCRIPTS); do \
	    base=$$(basename $$script); \
	    if grep -q "^$$base:" $(EXAMPLES_SKIP) 2>/dev/null; then \
	        printf "  %-45s%s\n" "$$script" "SKIP ($(EXAMPLES_SKIP))"; \
	        continue; \
	    fi; \
	    printf "  %-45s" "$$script"; \
	    $(UV) run python $$script > /dev/null 2>&1 && echo "OK" || { echo "FAIL"; exit 1; }; \
	done
	@for png in $$($(UV) run python scripts/check_gallery_scripts.py \
	        --outputs $(GALLERY_SCRIPTS)); do \
	    [ -e "$$png" ] && mv -f "$$png" docs/assets/ || true; \
	done
	# The demos that WRITE a capture leave it in the repo root. burst.blue
	# was cleaned; the SigMF and BLUE pairs the wfm_io/wfm_write demos
	# emit were not, so `make gallery` left four untracked files behind --
	# which is how an artifact gets committed by accident.
	@rm -f burst.blue probe.ci16 probe.ci16.sigmf-meta \
	       scene.cf32 scene.cf32.sigmf-meta
# A narrowed run renders only what it names (#2058). The characterization is
# no named script's output, and it ran on every narrowed run anyway: on #2056,
# `GALLERY_SCRIPTS=<one demo>` also rewrote dsss_acq_characterization.png,
# an unrelated diff that is easy to commit by accident. So the step runs only
# when GALLERY_SCRIPTS is the Makefile's own list, and a directive rather than
# a shell `if`: the step is then absent from `make -n` too, which is what
# gallery-scripts-check reads. Any GALLERY_SCRIPTS on the command line counts
# as narrowed, the full list included. A plain `make gallery` is therefore
# the only run that refreshes the characterization; release-freshness-check
# reads GALLERY_CHARACTERIZATIONS so that a changed subject cannot be tagged
# with its plot unrendered.
ifeq ($(origin GALLERY_SCRIPTS),file)
	@printf "  %-45s" "$(GALLERY_CHARACTERIZATIONS)"
	@$(UV) run python $(GALLERY_CHARACTERIZATIONS) \
	     $(GALLERY_CHARACTERIZATION_PLOT) > /dev/null 2>&1 \
	     && echo "OK" || { echo "FAIL"; exit 1; }
endif
	@echo "Gallery plots written to docs/assets/."

# ── Undefined behaviour ──────────────────────────────────────────────────────
# The C suite, rebuilt under UBSan, with `halt_on_error=1` so a report is a
# FAILURE and not a line in a log nobody reads.
#
# This exists because the behavioural suite structurally cannot cover this
# class. An out-of-range float->integer conversion is undefined, and on
# x86-64 it happens to yield 0 -- which is frequently the right answer, so
# every test stays green while the program is wrong by the standard and would
# behave differently on another target. Three instances of exactly that have
# already landed in this tree (symsync's nominal_inc, resamp's phase_inc at
# rate 1, get_branch's `ph >> 32`), and two of them CANCELLED, which is how
# `Synth(sps=1)` became a silently dead waveform instead of a crash. A gate
# that only runs the program cannot see any of it; this one can.
#
# `alignment` is excluded, and that is a RATCHET, not an exemption: every
# report is `member access within misaligned address`, from casting a byte
# cursor to a struct pointer in dp_tlm, buffer and dp_state. Fixing them is its
# own change. The exclusion may only ever shrink -- if you find yourself adding
# a second `-fno-sanitize=`, fix the code instead.
#
#   measured     count   how
#   (undated)      821   the number this comment carried before #1026
#   2026-08-27     853   the command below
#
# It GREW by 32 between those two rows, silently, because nothing reads it --
# "may only shrink" is a sentence in a comment, not a gate (#1028).
#
# To re-measure, drop the exclusion, make reports non-fatal, and read the
# output under `ctest -V`:
#
#     make test-ubsan UBSAN_DIR=/tmp/ub UBSAN_OFF=float-divide-by-zero \
#          UBSAN_OPTS=halt_on_error=0
#     ( cd /tmp/ub && ctest -V 2>&1 | grep -c 'runtime error' )
#
# `-V` is load-bearing, and leaving it out cost an hour here: with reports
# non-fatal every test PASSES, so `--output-on-failure` -- what this target
# passes -- prints nothing, and the count comes back 0 from a run that found
# 853. Absent output is not a pass, one layer further out than usual: the
# diagnostics existed and ctest discarded them.
UBSAN_DIR    ?= build-ubsan
UBSAN_OFF    ?= alignment
UBSAN_FLAGS   = -fsanitize=undefined,float-cast-overflow \
                -fno-sanitize=$(UBSAN_OFF) -fno-omit-frame-pointer -g
# halt_on_error is the whole point: without it UBSan prints and carries on,
# the suite passes, and the gate is decorative.
UBSAN_OPTS    = halt_on_error=1:print_stacktrace=1:abort_on_error=1

test-ubsan: ## Run the C suite under UBSan; any undefined behaviour fails
	$(CMAKE) -B $(UBSAN_DIR) -S . \
		-DCMAKE_BUILD_TYPE=Debug $(DP_TEST_TOOLS_FLAG) \
		-DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
		"-DCMAKE_C_FLAGS=$(UBSAN_FLAGS)" \
		"-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=undefined" \
		"-DCMAKE_SHARED_LINKER_FLAGS=-fsanitize=undefined" \
		$(CMAKE_ARGS)
	$(CMAKE) --build $(UBSAN_DIR) --parallel $(NPROC)
# An empty result set is not a pass -- see test-asan.
	@n=$$($(CTEST) --test-dir $(UBSAN_DIR) $(SAN_EXCLUDE_SWEEP) -N | sed -n 's/^Total Tests: //p'); \
	 if [ "$$n" = "0" ] || [ -z "$$n" ]; then \
	   echo "test-ubsan: the suite registered no tests — nothing ran,"; \
	   echo "  so this gate has not passed."; exit 1; \
	 fi; \
	 echo "test-ubsan: $$n test(s) under UndefinedBehaviorSanitizer"
	UBSAN_OPTIONS=$(UBSAN_OPTS) \
		$(NATS_LEAK) $(CTEST) --test-dir $(UBSAN_DIR) $(SAN_EXCLUDE_SWEEP) --output-on-failure

# ── AddressSanitizer ─────────────────────────────────────────────────────────
# The C suite rebuilt under ASan, with LeakSanitizer left ON.
#
# UBSan above covers what the standard leaves undefined; this covers what the
# ALLOCATOR knows and the program does not -- reads and writes outside an
# object, and allocations nothing releases. Neither the behavioural suite nor
# UBSan can see that class: an overflowing write lands on whatever the
# compiler happened to put next, so the program is wrong and the assertions
# are green. doppler#1024 is the instance that bought this target. A test
# wrote 93 bytes into a 64-byte stack buffer, 29 bytes into its own caller's
# frame, on top of the array holding the values the next assertion compared
# against. gcc at -O2 padded the frame and hid it for as long as it existed;
# `make test` was 152/152. It surfaced only because the coverage job builds
# with clang at -O0 and the layout there exposed it -- a stack layout, not a
# check. ASan names the write, the buffer and both frames in one report.
#
# Whole-suite, because unlike a race a bad access needs no special test to
# provoke: every target that touches memory is a candidate, which is all of
# them. test-tsan below has since been widened to the whole suite too, for a
# related reason -- a name cannot tell you whether the LIBRARY spawns threads
# underneath a test that has none of its own.
#
# There is NO exclusion here, and that is a property to keep rather than a
# coincidence. Turning the run on found nine failures on a green tree -- two
# genuine out-of-bounds reads and seven leaks -- and all nine were test-side
# and fixed in the same change, so this target has never had a ratchet and
# should not acquire its first one quietly. Adding `detect_leaks=0` or a
# suppressions file is a change in what this gate promises; fix the code.
ASAN_FLAGS  = -fsanitize=address -fno-omit-frame-pointer -g
# clang, not the default compiler (#2130). GCC's AddressSanitizer does not
# instrument an access through a float _Complex lvalue -- crealf(b[i]),
# cimagf(b[i]), a whole-complex load or store -- which is how every DSP
# kernel here reads its samples, so a gcc-built test-asan passed while
# resamp read 19 samples past its delay line. clang reports them. clang's
# ASan runtime ships apart from clang on Ubuntu/Debian 24.04+
# (libclang-rt-<major>-dev); bootstrap.toml's clang-rt group installs it for
# a dev box and CI's image alike, and the probe at the top of test-asan says
# so when it is missing. native/tests/asan_canary.c
# holds the choice: built as the suite was, it must draw an ASan report, so
# `ASAN_CC=gcc` is red.
ASAN_CC    ?= clang
# One tree per compiler, so `ASAN_CC=gcc` (the canary's sabotage) neither
# reconfigures nor rebuilds the clang tree on the way back.
ASAN_DIR   ?= build-asan-$(notdir $(ASAN_CC))
# halt_on_error, for the reason UBSAN_OPTS gives above. `detect_leaks` is
# spelled out rather than left to the platform default: it is ON by default on
# Linux and OFF on macOS, so relying on the default would mean the gate
# silently checks less on one of the two platforms CI builds.
ASAN_OPTS   = halt_on_error=1:abort_on_error=1:detect_leaks=1

test-asan: ## Run the C suite under ASan+LSan; any bad access or leak fails
# Can $(ASAN_CC) link an ASan program at all? Without the runtime, CMake's
# compiler check fails first, with a message about the compiler and not
# about the missing package.
	@mkdir -p $(ASAN_DIR); \
	 $(ASAN_CC) $(ASAN_FLAGS) -Inative/inc native/tests/asan_canary.c \
	   -o $(ASAN_DIR)/asan_probe > $(ASAN_DIR)/asan_probe.log 2>&1 \
	 || { echo "test-asan: $(ASAN_CC) cannot link -fsanitize=address:"; \
	      sed 's/^/    /' $(ASAN_DIR)/asan_probe.log; \
	      echo "  clang's ASan runtime ships apart from clang on Ubuntu/Debian"; \
	      echo "  24.04+ as libclang-rt-<major>-dev; the profile-runtime package"; \
	      echo "  make coverage names for each distro holds it too, and"; \
	      echo "  make install-deps installs it (bootstrap.toml's clang-rt group)."; \
	      exit 1; }
	$(CMAKE) -B $(ASAN_DIR) -S . \
		-DCMAKE_BUILD_TYPE=Debug $(DP_TEST_TOOLS_FLAG) \
		-DCMAKE_C_COMPILER=$(ASAN_CC) \
		-DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
		"-DCMAKE_C_FLAGS=$(ASAN_FLAGS)" \
		"-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address" \
		"-DCMAKE_SHARED_LINKER_FLAGS=-fsanitize=address" \
		$(CMAKE_ARGS)
	$(CMAKE) --build $(ASAN_DIR) --parallel $(NPROC)
# The canary first: a compiler that cannot see a complex out-of-bounds read
# makes every pass below say nothing about one (#2130). It is built with the
# CMAKE_C_COMPILER, CMAKE_C_FLAGS and CMAKE_C_FLAGS_<build type> CMake
# RECORDED, not $(ASAN_CC) and $(ASAN_FLAGS): a `CMAKE_ARGS` naming another
# compiler or flags wins over the -D lines above, and a canary built the way
# this target asked would then vouch for a suite built some other way. A
# target's own options are not read; the scan below catches an object built
# without ASan.
	@cache=$(ASAN_DIR)/CMakeCache.txt; \
	 cc=$$(sed -n 's/^CMAKE_C_COMPILER:[A-Z]*=//p' $$cache); \
	 bt=$$(sed -n 's/^CMAKE_BUILD_TYPE:[A-Z]*=//p' $$cache | tr a-z A-Z); \
	 cflags="$$(sed -n 's/^CMAKE_C_FLAGS:[A-Z]*=//p' $$cache) \
	   $$(sed -n "s/^CMAKE_C_FLAGS_$$bt:[A-Z]*=//p" $$cache)"; \
	 if [ -z "$$cc" ]; then \
	   echo "test-asan: no CMAKE_C_COMPILER in $$cache,"; \
	   echo "  so the canary cannot be built by the suite's compiler."; exit 1; \
	 fi; \
	 $$cc $$cflags -Inative/inc native/tests/asan_canary.c -o $(ASAN_DIR)/asan_canary \
	   || exit 1; \
	 if ASAN_OPTIONS=$(ASAN_OPTS) $(ASAN_DIR)/asan_canary \
	      > $(ASAN_DIR)/asan_canary.log 2>&1 \
	    || ! grep -q 'heap-buffer-overflow' $(ASAN_DIR)/asan_canary.log; then \
	   echo "test-asan: the canary's out-of-bounds float _Complex read went"; \
	   echo "  unreported, so $$cc's ASan cannot see the kernels' bad"; \
	   echo "  sample reads and this gate has not passed (#2130):"; \
	   sed 's/^/    /' $(ASAN_DIR)/asan_canary.log; exit 1; \
	 fi; \
	 echo "test-asan: the canary's complex read was reported -- $$cc sees them"
# One ASan registration flag in every test binary. clang emits
# ___asan_globals_registered in each instrumented object, and an ELF's
# globals are registered once per flag; when cmake/prefix_vendored.cmake
# respelled the archive's copy, a test linking its own object beside
# libdoppler.a held two and registered every global twice -- ASan's same-size
# ODR reports, which surfaced in only two of the binaries holding two flags
# (#2130). Zero flags is a binary built without ASan. The set is ctest's own,
# the ones that are executables in this tree, and an empty set fails.
	@bins=$$($(CTEST) --test-dir $(ASAN_DIR) $(SAN_EXCLUDE_SWEEP) -N -V \
	   | sed -n 's/^[0-9]*: Test command: \([^ ]*\).*/\1/p' | sort -u); \
	 checked=0; bad=0; \
	 for b in $$bins; do \
	   case "$$b" in $(abspath $(ASAN_DIR))/*) ;; *) continue ;; esac; \
	   [ -x "$$b" ] || continue; \
	   syms=$$(nm "$$b") || { echo "test-asan: nm $$b failed"; exit 1; }; \
	   n=$$(printf '%s\n' "$$syms" \
	     | awk '$$NF ~ /asan_globals_registered$$/' | grep -c .); \
	   checked=$$((checked + 1)); \
	   if [ "$$n" = 0 ]; then \
	     echo "test-asan: $$b holds no ASan registration flag --"; \
	     echo "  it was not built with ASan"; bad=1; \
	   elif [ "$$n" != 1 ]; then \
	     echo "test-asan: $$b holds $$n ASan registration flags --"; \
	     echo "  each one registers every global again (#2130)"; bad=1; \
	   fi; \
	 done; \
	 if [ "$$checked" = 0 ]; then \
	   echo "test-asan: found no test executable to check for its ASan"; \
	   echo "  registration flag, so that check has not passed."; exit 1; \
	 fi; \
	 [ "$$bad" = 0 ] || exit 1; \
	 echo "test-asan: one ASan registration flag in each of $$checked test binaries"
# An empty result set is not a pass -- the same trap test-tsan guards: a
# configure that registered no tests would run zero of them and exit 0,
# reporting a clean sanitizer run over nothing at all. CTEST_SELECT (the knob
# `make test` takes) narrows the count and the run alike, so a selection that
# matches nothing fails here too. The build and the two checks above stay
# whole-suite: the flag scan is over every test binary either way.
	@n=$$($(CTEST) --test-dir $(ASAN_DIR) $(SAN_EXCLUDE_SWEEP) $(CTEST_SELECT) -N | sed -n 's/^Total Tests: //p'); \
	 if [ "$$n" = "0" ] || [ -z "$$n" ]; then \
	   echo "test-asan: the selection holds no tests — nothing ran,"; \
	   echo "  so this gate has not passed."; exit 1; \
	 fi; \
	 echo "test-asan: $$n test(s) under AddressSanitizer + LeakSanitizer"
	ASAN_OPTIONS=$(ASAN_OPTS) \
		$(NATS_LEAK) $(CTEST) --test-dir $(ASAN_DIR) $(SAN_EXCLUDE_SWEEP) $(CTEST_SELECT) \
		--output-on-failure

# ── ThreadSanitizer ──────────────────────────────────────────────────────────
# WHOLE-SUITE, like test-asan, and that is a correction rather than a
# preference. This used to run `ctest -R 'race|parallel|thread'` on the
# argument that a name is a better selector than a hand-kept list. Measured
# 2026-08-27 (#1026), that pattern selected 2 of the suite's tests: ONE real
# threaded test, plus `test_acc_trace_core`, which matched by accident on the
# "race" inside "t-race". Three genuinely threaded tests -- test_buffer_core,
# test_dp_tlm_core and test_wfm_plan -- matched nothing and had never run.
#
# The deeper reason a name cannot work: whether a test runs threads is not a
# property of the TEST. `Plan.prepare()` fans its per-source builds across
# cores through dp_parallel, so test_wfm_plan is threaded without a thread
# anywhere in it, and no naming convention can know that. A whole-suite run is
# dominated by targets that cannot report anything, which costs 2m31s of wall
# clock and buys a denominator that is actually true.
#
# NO exclusions. test_stream_nats_core used to be the one: it interrupts a
# stream from a second thread, which raced the process-wide flag in
# dp_interrupt.c. That flag is now a lock-free C11 atomic (#1027), so TSan
# runs the whole suite. TSAN_EXCLUDE stays as a knob for a future genuine
# carve-out, but it must come with an issue, and it is empty by default.
#
# halt_on_error, for exactly the reason UBSAN_OPTS gives above: without it
# TSan prints a race and the suite still passes, and the gate is decorative.
TSAN_DIR     ?= build-tsan
# ── What a SANITIZER suite re-runs ───────────────────────────────────────────
# The `validate_*` harnesses register their `--check` SPOT CHECK as a ctest
# entry (their full sweep is `make validate-c`, run when an object changes).
# That spot check belongs on every PR and it runs in the ordinary C suite,
# where it is cheap. Re-running it under instrumentation is what costs:
# measured on CI run 33132488070, the 23 validators were 80% of ASan's ctest
# time, 80% of UBSan's and 90% of TSan's -- 1166s across the three legs, for
# work the unsanitized suite already did. The same harnesses cost 4.4s and
# 3.3s optimised, so it is a ~60x instrumentation tax, not a big subset.
#
# They are labelled `sweep` in native/validation/CMakeLists.txt by enumerating
# that directory, so this stays true as validators are added. `-LE` excludes
# by label; validate_rx_dynamics is labelled `threaded` instead, because it is
# the only validator that starts one and it costs TSan 0.34s.
#
# Set SAN_SWEEP=1 to put them back -- `make test-asan SAN_SWEEP=1` is the
# instrumented full-battery run, for when a kernel change wants it.
SAN_EXCLUDE_SWEEP = $(if $(SAN_SWEEP),,-LE sweep)

TSAN_EXCLUDE ?=
# The -E flag is emitted only when an exclusion is set, so the default run is
# the whole suite and no empty regex is ever handed to ctest.
TSAN_EXCLUDE_ARG = $(if $(TSAN_EXCLUDE),-E '$(TSAN_EXCLUDE)')
# CI runs the suite in parts, one runner each: ctest runs these tests one at
# a time, and the ones named here take most of its time (#3642).
# TSAN_PART is one of the names, or `rest`: every test that is not one of
# them, a new or renamed test included. Empty runs the whole suite.
# src/doppler/tests/test_tsan_parts.py holds that CI runs every part.
TSAN_LONG     = test_async_dsss_receiver_core test_async_dsss_pool_core
TSAN_PART    ?=
tsan_empty   :=
tsan_space   := $(tsan_empty) $(tsan_empty)
TSAN_LONG_RE  = ^($(subst $(tsan_space),|,$(strip $(TSAN_LONG))))$$
TSAN_PART_ARG = $(if $(TSAN_PART),$(if $(filter rest,$(TSAN_PART)),-E '$(TSAN_LONG_RE)',-R '^$(TSAN_PART)$$'))
TSAN_FLAGS    = -fsanitize=thread -fno-omit-frame-pointer -g
TSAN_OPTS     = halt_on_error=1:second_deadlock_stack=1

test-tsan: ## Run the C suite under TSan; any data race fails [TSAN_PART=<test>|rest]
	@case " $(TSAN_LONG) rest " in *" $(or $(TSAN_PART),rest) "*) ;; *) \
	   echo "test-tsan: TSAN_PART=$(TSAN_PART) is not one of: $(TSAN_LONG) rest"; \
	   exit 1;; esac
	@if [ -n "$(TSAN_PART)" ] && [ -n '$(TSAN_EXCLUDE)' ]; then \
	   echo "test-tsan: TSAN_PART and TSAN_EXCLUDE cannot both be set"; \
	   exit 1; fi
	$(CMAKE) -B $(TSAN_DIR) -S . \
		-DCMAKE_BUILD_TYPE=Debug $(DP_TEST_TOOLS_FLAG) \
		-DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
		"-DCMAKE_C_FLAGS=$(TSAN_FLAGS)" \
		"-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=thread" \
		"-DCMAKE_SHARED_LINKER_FLAGS=-fsanitize=thread" \
		$(CMAKE_ARGS)
	$(CMAKE) --build $(TSAN_DIR) --parallel $(NPROC)
# An empty result set is not a pass -- the same trap the glibc and tarball
# gates were both caught by, and the one this target's old name-pattern was
# nearly caught by: a pattern that matches almost nothing still matches
# something, so the guard fires only in the total case.
	@n=$$($(CTEST) --test-dir $(TSAN_DIR) $(TSAN_EXCLUDE_ARG) $(TSAN_PART_ARG) $(SAN_EXCLUDE_SWEEP) -N \
	      | sed -n 's/^Total Tests: //p'); \
	 if [ "$$n" = "0" ] || [ -z "$$n" ]; then \
	   echo "test-tsan: the suite registered no tests — nothing ran,"; \
	   echo "  so this gate has not passed."; exit 1; \
	 fi; \
	 echo "test-tsan: $$n test(s) under ThreadSanitizer"
	TSAN_OPTIONS=$(TSAN_OPTS) \
		$(NATS_LEAK) $(CTEST) --test-dir $(TSAN_DIR) $(TSAN_EXCLUDE_ARG) $(TSAN_PART_ARG) $(SAN_EXCLUDE_SWEEP) \
		--output-on-failure

# ── -Wall -Wextra (#1658) ────────────────────────────────────────────────────
# This tree compiled with no warning flag at all: 0 of 691 compile lines
# carried -Wall, so an unused result, a sign compare, a fallthrough or an
# unhandled enum was invisible to every gate but the doc-snippet compiles.
# Measuring it turned up three real defects among the warnings in doppler's
# own C (#1831, #1832). That C is at ZERO under gcc and clang; this keeps it so.
#
# What stops it coming back is this target: a Release build of every library,
# test, benchmark, example and Python extension under both compilers, with
# the warnings read from the log by scripts/check_warnings.py. A warning in
# any file not on scripts/.warnings-exempt fails. It is a gate over the BUILD
# LOG rather than a flag in CMakeLists.txt because the one mechanism that
# exempts a single SOURCE file in a subdirectory (a TARGET_DIRECTORY source
# property) is CMake 3.18, and this tree supports 3.16; and a bare -Werror in
# the build would make every user's newer compiler a build break.
#
# BOTH compilers, because they disagree: the gcc-only findings were all
# -Wmaybe-uninitialized, the clang-only ones -Wmissing-field-initializers.
# RELEASE, because -Wmaybe-uninitialized needs the optimiser's flow analysis;
# a Debug build says nothing about it. A fresh tree each run, so every
# translation unit compiles and none is skipped as up to date.
#
# --output-sync=target keeps two parallel jobs from interleaving one
# diagnostic mid-line, which would drop a warning from the count; LC_ALL=C
# keeps the word `warning` English, since a translated one matches nothing
# and reads as a clean build.
#
# The exempt list is the progress meter of the fragment migration (#1446):
# the hand-owned `<mod>_ext_<obj>.c` fragments carry the glue's remaining
# warnings and jm never re-renders them, so the list may only SHRINK -- see
# scripts/check_warnings.py.
#
# The throwaway trees build the Python extensions too, since the glue is
# where most warnings live, so their PYTHON_PACKAGE_DIR points INSIDE each
# tree. The default is src/doppler/, where the editable install imports
# from: until #2518 the clang tree's extensions and wfmgen overwrote the
# checkout's own there, and every later gate measured that build instead
# -- a STALE certification, disagreeing twins and a wfmgen byte-parity miss,
# each reading like a real defect. scripts/check_src_untouched.py snapshots
# every compiled artifact under src/ before the builds and fails on one
# added, changed or removed after; both verdicts are reported either way.
WARN_DIR   ?= build-warnings
WARN_CCS   ?= gcc clang
WARN_FLAGS ?= -Wall -Wextra

warnings-check: ## Build under -Wall -Wextra with gcc AND clang; a warning off the exempt list fails
	@set -e; args=""; snap=$(WARN_DIR)-src-artifacts.json; \
	 $(UV) run python scripts/check_src_untouched.py snapshot $$snap; \
	 for cc in $(WARN_CCS); do \
	   d=$(WARN_DIR)-$$cc; rm -rf $$d; \
	   $(CMAKE) -B $$d -S . -DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
	       $(CMAKE_FLAGS) $(DP_TEST_TOOLS_OFF) -DBUILD_PYTHON=ON \
	       -DPYTHON_PACKAGE_DIR=$(CURDIR)/$$d/pkg/doppler \
	       -DCMAKE_C_COMPILER=$$cc "-DCMAKE_C_FLAGS=$(WARN_FLAGS)" \
	       > $$d.configure.log 2>&1 || { cat $$d.configure.log; exit 1; }; \
	   if ! LC_ALL=C MAKEFLAGS=--output-sync=target \
	        $(CMAKE) --build $$d --parallel $(NPROC) > $$d.log 2>&1; then \
	     cat $$d.log; \
	     echo "warnings-check: the $$cc build FAILED, so nothing was measured"; \
	     exit 1; \
	   fi; \
	   args="$$args --compiler $$cc $$d.log $$d"; \
	 done; \
	 rc=0; \
	 $(UV) run python scripts/check_warnings.py $$args || rc=1; \
	 for cc in $(WARN_CCS); do \
	   $(UV) run python scripts/check_nats_vendor_flags.py \
	       --db $(WARN_DIR)-$$cc/libnats-vendor/compile_commands.json \
	       || rc=1; \
	 done; \
	 $(UV) run python scripts/check_src_untouched.py compare $$snap || rc=1; \
	 exit $$rc

blazing: ## Clean + Release + -march=native (max speed; never packaged)
	@$(MAKE) --no-print-directory clean
	$(CMAKE) -B $(BUILD_DIR) -S . \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
		-DDOPPLER_NATIVE=ON \
		"-DCMAKE_C_FLAGS=$(BLAZING_CFLAGS)" \
		$(CMAKE_ARGS)
	$(CMAKE) --build $(BUILD_DIR) --parallel $(NPROC)

gen-c-api: ## Regenerate docs/c-api/ from the headers (mkdoxy, CI's doxygen)
	@have=$$(doxygen --version 2>/dev/null | cut -d' ' -f1); \
	 if [ "$$have" = "$(DOXYGEN_VERSION)" ]; then \
	   echo "gen-c-api: local doxygen $$have matches CI's — running natively"; \
	   $(MAKE) -s gen-c-api-run; \
	 else \
	   echo "gen-c-api: local $${have:-none} != CI's $(DOXYGEN_VERSION) — shimming the CI image"; \
	   $(DOXYGEN_IMAGE_CHECK); \
	   shim=$$(mktemp -d); \
	   printf '#!/bin/sh\nexec docker run --rm -i %s -v "%s":"%s" -w "$$PWD" %s doxygen "$$@"\n' \
	     "$(CONTAINER_USER)" "$(CURDIR)" "$(CURDIR)" "$(CI_IMAGE)" > $$shim/doxygen; \
	   chmod +x $$shim/doxygen; \
	   PATH="$$shim:$$PATH" $(MAKE) -s gen-c-api-run; rc=$$?; \
	   rm -rf $$shim; exit $$rc; \
	 fi

# The committed tree is replaced only by a COMPLETE render. mkdoxy builds into
# .mkdoxy while $(CAPI_OUT) stays in place; the hand-written index.md (which
# mkdoxy does not emit) is carried over from the tree itself, not from git --
# a commit hook is mid-way through git's state; and the swap is two renames.
# A build that fails leaves the tree exactly as it was.
#
# It did not, once: this target used to `rm -rf docs/c-api` FIRST, and on
# 2026-09-02 a `uv sync` running concurrently (a `make pyext` beside a `git
# commit` whose pre-commit hook runs this) broke the mkdocs build between the
# wipe and the restore -- 594 pages gone, index.md with them, and the
# `git checkout` restore failed too because the deletions were by then
# staged. Nothing was lost, but a note would not stop the next one:
# test_gen_c_api_atomic.py drives this recipe with CAPI_BUILD=false against a
# scratch copy and requires the copy untouched.
#
# CAPI_BUILD / CAPI_OUT are parameters for that test, not knobs: the render
# and the tree it replaces are the same recipe either way.
CAPI_CONFIG ?= mkdocs-capi.yml
CAPI_OUT    ?= docs/c-api
CAPI_BUILD  ?= $(UV) run --group docs mkdocs build -f $(CAPI_CONFIG)
gen-c-api-run: ## gen-c-api proper (re-entered with CI's doxygen on PATH)
	rm -rf .mkdoxy .capi-site
	$(CAPI_BUILD)
	test -d .mkdoxy/doppler/c-api
	cp $(CAPI_OUT)/index.md .mkdoxy/doppler/c-api/index.md
	rm -rf $(CAPI_OUT).new
	mv .mkdoxy/doppler/c-api $(CAPI_OUT).new
	rm -rf $(CAPI_OUT)
	mv $(CAPI_OUT).new $(CAPI_OUT)
	# `latex/` too: the repo's Doxyfile sets GENERATE_LATEX = NO, but mkdoxy
	# builds its OWN config dict and does not, so every run drops an untracked
	# latex/ in the repo root. Cleaned here rather than gitignored — it is
	# output of this target, and nothing else in the tree wants that name.
	rm -rf .mkdoxy .capi-site latex

# docs/c-api/ is GENERATED and COMMITTED, and until now it was the one
# generated tree with no --check behind it: `docs-drift-check` covers
# gen_readme / gen_install_scripts / gen_validation_log
# and stops there. It drifted, exactly as an ungated generated tree does --
# 22 pages, including `util__core_8h.md` missing `ema_step` and
# `ema_alpha_decim` from the EMA primitive campaign, which merged with its C
# API docs never regenerated and nothing to say so.
#
# Regenerates IN PLACE and asks git whether anything moved, rather than
# building into a scratch dir and diffing. That would be a second code path
# for the thing being checked -- doxygen behind a version shim, then mkdoxy,
# then the index.md restore -- and a check that reimplements its subject is
# the duplication this repo keeps paying for. CI's checkout is disposable; a
# developer is left with the tree REGENERATED, which is the state the failure
# message would have told them to produce anyway.
# Compared against the INDEX, not against HEAD, and that distinction is the
# whole difference between a gate and a wall. `git status --porcelain` reports
# a STAGED change too, so the pre-commit hook that runs this could never pass
# on the very commit introducing a regeneration -- you regenerate, `git add`
# exactly as the hook's own message tells you to, and it fails again on the
# files you just staged. The documented recovery did not work, so the habit it
# produced was `--no-verify`, which is worse than the drift.
#
# `git diff` (worktree vs index) is right in both callers. In CI's clean
# checkout the index IS HEAD, so it still asks "does the committed tree match
# the headers"; under pre-commit it asks "does what you are about to commit
# match the headers", which is the same question at the only moment it can be
# answered. Staging a stale tree is still caught: the recipe regenerates in
# place first, so the worktree holds the truth and a stale index differs from
# it.
gen-c-api-check: ## Fail if the committed docs/c-api is stale against the headers
	@$(MAKE) -s gen-c-api >/dev/null
	@d=$$(git diff --name-only -- docs/c-api; \
	      git ls-files --others --exclude-standard -- docs/c-api); \
	 if [ -n "$$d" ]; then \
	     printf '%s\n' "$$d"; \
	     echo "gen-c-api-check: docs/c-api is stale — $$(printf '%s\n' "$$d" \
	         | wc -l | tr -d ' ') file(s) differ from what the headers"; \
	     echo "  produce. The tree has been regenerated in place: review it,"; \
	     echo "  'git add docs/c-api', and commit."; \
	     exit 1; \
	 fi; \
	 echo "gen-c-api-check: docs/c-api matches the headers"

# PEP 517 build hook for just-buildit. It sets JUST_BUILDIT_OUTPUT_DIR and
# JUST_BUILDIT_PYTHON before calling this target; the package tree is copied
# there to be packaged. The docs group is excluded so a docs-dep network blip
# cannot fail a wheel build.
#
# src/doppler keeps every Python's extension modules, one build after another,
# and only JUST_BUILDIT_EXT_SUFFIX names the ones this wheel is for (#3922).
# The others leave the copy, not src/, whose tree a developer still imports.
# A library that is no Python's module (abi3, untagged, a bundled .so) stops
# the build: whether the wheel needs it is not this recipe's to guess.
just-build: UV_SYNC_FLAGS = --no-group docs
just-build: pyext ## PEP 517 build hook for just-buildit
	mkdir -p $(JUST_BUILDIT_OUTPUT_DIR)
	@test -n '$(JUST_BUILDIT_EXT_SUFFIX)' || { \
	    echo "just-build: JUST_BUILDIT_EXT_SUFFIX is not set"; exit 1; }
	cp -r $(PYEXT_DIR) $(JUST_BUILDIT_OUTPUT_DIR)/doppler
	@odd=$$(find $(JUST_BUILDIT_OUTPUT_DIR)/doppler \
	    \( -name '*.so' -o -name '*.pyd' \) \
	    ! -name '*$(JUST_BUILDIT_EXT_SUFFIX)' \
	    ! -name '*.cpython-[0-9]*-*.so' ! -name '*.cp[0-9]*-*.pyd'); \
	test -z "$$odd" || { \
	    echo "just-build: not an extension module of any one Python:"; \
	    echo "$$odd"; exit 1; }
	find $(JUST_BUILDIT_OUTPUT_DIR)/doppler \( -name '*.so' -o -name '*.pyd' \) \
	    ! -name '*$(JUST_BUILDIT_EXT_SUFFIX)' -exec rm -f {} +

# The relocatable C-library package: Release, no Python extension, headers +
# static/shared libs + the cmake/pkg-config config, installed to PREFIX. This is
# the ONE definition of the C tarball build — release.yml's three
# Package-C-library jobs (linux x86_64/aarch64, macOS) each call it, so the
# install layout lives in one place. LIBDIR=lib (not the RHEL/manylinux lib64
# default) so a consumer's find_package/CMAKE_PREFIX_PATH resolves the config on
# every distro (CMake searches lib/ universally; lib64/ only where the platform
# opts in). Tarball naming used to stay in the caller, "per-platform and
# trivial" — see `package-c-tarball` below for how that turned out.
package-c: ## PREFIX=<dir> — build+install the relocatable C library (no Python)
ifndef PREFIX
	@echo "usage: make package-c PREFIX=<dir>"; exit 1
endif
	$(CMAKE) -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release \
	    -DBUILD_PYTHON=OFF -DCMAKE_INSTALL_LIBDIR=lib $(CMAKE_ARGS)
	$(CMAKE) --build $(BUILD_DIR) --parallel $(NPROC)
	$(CMAKE) --install $(BUILD_DIR) --prefix $(PREFIX)
# Every header this install wrote is under include/doppler/ (doppler#1408),
# read from CMake's own install manifest -- so a shared prefix's other
# packages, and a stale older install, are not mistaken for ours. Checked
# HERE so that every caller -- the release tarballs, the Windows job, the
# starter tarball -- gets it, rather than in one of them.
	$(CMAKE) -DMANIFEST=$(BUILD_DIR)/install_manifest.txt -DPREFIX=$(PREFIX) \
	    -P cmake/check_installed_headers.cmake

# "Trivial" was true of each copy and false of the set. This was three
# hand-written `tar -czf` lines in release.yml — one per platform — wrapped in
# two more hand-written manylinux `docker run` blocks, and no target anywhere
# produced the artifact. So the tarball a release ships could not be built or
# inspected before cutting a tag, while `release-smoke` could only test one
# already published: doppler could smoke-test an artifact it could not make.
#
# The platform string is DERIVED here rather than passed in. Each CI copy
# hard-coded its own, which is precisely how one could disagree with the runner
# it ran on; uname cannot. One rename: `darwin` is spelled `macos` in the
# published names.
#
# Not on Windows: there uname names the shell's own architecture, and one
# machine builds for either. The name follows the compiler's target, as the
# Python does (_MSVC_TGT), and check_pe_machine.py holds the binaries to it.
# release-smoke.sh is handed this value rather than deriving one (#3820).
#
# Windows ships a .zip -- what a Windows user expects to open -- and every
# other platform a .tar.gz. The zip is written by `cmake -E tar`: Git Bash's
# tar is GNU tar, which cannot write one, and cmake is already on the path.
# The staging prefix goes UNDER $(BUILD_DIR), not the repo root. CI installed
# to ./install and got away with it on a throwaway runner; on a dev box that is
# an untracked directory in the tree (`install/` is not even gitignored) and
# scattered cmake output, which this repo's layout rule exists to prevent.
ifeq ($(OS),Windows_NT)
C_PLATFORM ?= windows-$(or $(filter arm64 x86,$(_MSVC_TGT)),x86_64)
else
C_PLATFORM ?= $(shell uname -s | tr '[:upper:]' '[:lower:]' \
                  | sed -e 's/^darwin$$/macos/')-$(shell uname -m)
endif
C_ARCHIVE_EXT ?= $(if $(filter windows-%,$(C_PLATFORM)),zip,tar.gz)
C_INSTALL_DIR ?= $(BUILD_DIR)/package-c-prefix
DIST_DIR      ?= dist

package-c-tarball: ## VERSION=x.y.z — build + tar the released C library into $(DIST_DIR)/
ifndef VERSION
	@echo "usage: make package-c-tarball VERSION=<x.y.z>"; exit 1
endif
# Staged fresh every time: an install into a surviving prefix MERGES, so a
# header deleted since the last run would ship in the tarball forever.
# $(abspath), not $(CURDIR)/, because C_INSTALL_DIR follows BUILD_DIR and an
# absolute BUILD_DIR made that `/home/.../doppler//tmp/...` -- cmake installed
# there while tar read the real path, and the release tarball came out EMPTY.
	@rm -rf $(C_INSTALL_DIR)
	@$(MAKE) --no-print-directory package-c PREFIX=$(abspath $(C_INSTALL_DIR))
	@$(PY3) scripts/check_exported_link_paths.py $(C_INSTALL_DIR)
	$(if $(filter windows-%,$(C_PLATFORM)),@$(PY3) \
	    scripts/check_pe_machine.py $(C_INSTALL_DIR) $(C_PLATFORM))
	@mkdir -p $(DIST_DIR)
	@tb="$(abspath $(DIST_DIR))/doppler-$(VERSION)-$(C_PLATFORM).$(C_ARCHIVE_EXT)"; \
	 rm -f "$$tb"; \
	 if [ "$(C_ARCHIVE_EXT)" = zip ]; then \
	     ( cd $(C_INSTALL_DIR) && $(CMAKE) -E tar cf "$$tb" --format=zip . ); \
	 else tar -czf "$$tb" -C $(C_INSTALL_DIR) .; fi
# And then CHECK it, because the failure above wrote a 20-byte archive on its
# way out: had the prefix merely been empty rather than absent, tar would have
# exited 0 and this would have shipped an empty tarball to a GitHub Release.
# Assert the shape a consumer needs, not merely that bytes exist -- the three
# documented faces resolve through include/, lib/ and lib/pkgconfig/.
	@tb="$(DIST_DIR)/doppler-$(VERSION)-$(C_PLATFORM).$(C_ARCHIVE_EXT)"; \
	 list() { $(CMAKE) -E tar tf "$$tb"; }; \
	 for want in include/ lib/ lib/pkgconfig/ lib/cmake/doppler/; do \
	     list | grep -Eq "^(\./)?$$want" || { \
	         echo "package-c-tarball: $$tb has no $$want — refusing to ship it"; \
	         exit 1; }; \
	 done; \
	 echo "package-c-tarball: $$tb ($$(list | wc -l) entries)"

# ── .deb / .rpm (doppler#1409) ───────────────────────────────────────────────
# The same build `package-c` makes, configured for a SYSTEM prefix and the
# libdir each format wants, then split into runtime / dev / tools packages by
# CPack from cmake/packaging.cmake -- the one description of both formats.
#
# Two configures, not one tree moved twice: doppler-targets.cmake computes its
# prefix from its own depth below it, so lib/<multiarch>/cmake/doppler and
# lib64/cmake/doppler are different files. Reconfiguring changes the install
# rules and the .pc files and recompiles nothing.
#
# Built where the release tarballs are -- the manylinux_2_28 image -- so ONE
# binary package per arch covers every distro at or above that glibc floor
# (`glibc-gate`). release.yml calls package-deb/package-rpm inside the
# container it already runs; `package-linux` is the same thing from outside
# one, for a dev box and for CI.
CPACK           ?= cpack
PKG_BUILD_DIR   ?= build-pkg
PKG_OUT_DIR     ?= $(DIST_DIR)/linux-packages
DEB_MULTIARCH   ?= $(shell uname -m)-linux-gnu

define PKG_BUILD
	$(CMAKE) -S . -B $(PKG_BUILD_DIR) -DCMAKE_BUILD_TYPE=Release \
	    -DBUILD_PYTHON=OFF -DCMAKE_INSTALL_PREFIX=/usr \
	    -DCMAKE_INSTALL_LIBDIR=$(1) $(CMAKE_ARGS)
	$(CMAKE) --build $(PKG_BUILD_DIR) --parallel $(NPROC)
	@mkdir -p $(PKG_OUT_DIR)
	cd $(PKG_BUILD_DIR) && $(CPACK) -G $(2)
	@mv $(PKG_BUILD_DIR)/*.$(3) $(PKG_OUT_DIR)/
endef

package-deb: ## Build the .deb packages into $(PKG_OUT_DIR)/ (runtime, -dev, tools)
	$(call PKG_BUILD,lib/$(DEB_MULTIARCH),DEB,deb)

package-rpm: ## Build the .rpm packages into $(PKG_OUT_DIR)/ (needs rpmbuild)
	@command -v rpmbuild >/dev/null 2>&1 || { \
	    echo "package-rpm: no rpmbuild on PATH (dnf install rpm-build), or"; \
	    echo "  run 'make package-linux' to build inside the manylinux image."; \
	    exit 1; }
	$(call PKG_BUILD,lib64,RPM,rpm)

# The packages are built in the PINNED packager image (CI_PACKAGER_IMAGE in
# .github/ci-images.env, #2544): rpm-build is baked in, so no package manager
# runs here, and the build runs with NO network (--network=none). A dnf step
# reintroduced anywhere in this path fails at once, because there is no
# network to reach a mirror. The pin is canonical's: `make ci-image-check`
# and the weekly refresh own it, and this target never builds an image.
#
# The pull and the build are each one attempt through the repo's shared
# with-deadline.sh, no retries: a hung pull or a stuck build fails with the
# phase named, rather than eating the job's timeout. The build's deadline is
# longer than the pull's: the packages take minutes, a pull seconds.
PKG_BUILDER_IMAGE ?= $(CI_PACKAGER_IMAGE)
PKG_BUILDER_DEADLINE ?= 1200
PKG_BUILD_DEADLINE ?= 2400
package-linux: ## Build the .deb and .rpm packages in the pinned packager image, offline
	@test -n '$(PKG_BUILDER_IMAGE)' || { \
	    echo "package-linux: no CI_PACKAGER_IMAGE pin in .github/ci-images.env"; \
	    echo "  (dispatch the CI image workflow on this branch to build and pin it)"; \
	    exit 1; }
	@echo "package-linux: phase 1/2 -- pulling $(PKG_BUILDER_IMAGE) (deadline $(PKG_BUILDER_DEADLINE)s)"
	./scripts/with-deadline.sh $(PKG_BUILDER_DEADLINE) 1 \
	    docker pull $(PKG_BUILDER_IMAGE)
	@echo "package-linux: phase 2/2 -- building the packages offline (deadline $(PKG_BUILD_DEADLINE)s)"
	@rm -rf $(PKG_OUT_DIR)
	./scripts/with-deadline.sh $(PKG_BUILD_DEADLINE) 1 \
	    docker run --rm --init --pull=never --network=none -e HOME=/tmp \
	    $(call CONTAINER_CHECKOUT,$(PKG_BUILD_DIR)) \
	    $(PKG_BUILDER_IMAGE) \
	    make package-deb package-rpm PKG_BUILD_DIR=$(PKG_BUILD_DIR)
	@ls -1 $(PKG_OUT_DIR)

# Install the packages the way a user does -- the distro's own package manager,
# from local files -- in one container per distro, then build and run the
# consumer against /usr with nothing but find_package and pkg-config. The
# floor (almalinux:8, glibc 2.28) is in the list on purpose: it is the claim
# the manylinux build makes.
#
# The Ubuntu 24.04 leg runs on the pinned CI image, not stock ubuntu:24.04
# (doppler#1524). What it checks is OUR packages, whose only archive
# dependencies are libc6 and libc6-dev; what stock 24.04 had to download was
# the consumer's toolchain, which the image already carries. So the leg loses
# nothing and stops reaching a mirror that 404s mid-sync.
#
# The AlmaLinux 8 leg runs on a pinned image too (#2803): stock almalinux:8
# plus the consumer's toolchain and FTXUI, bootstrap.toml's [pkg-smoke.dnf]
# and [pkg-smoke-epel.dnf]. On stock,
# 170 MB of repository metadata and 78 MB of compiler came from a mirror on
# every run, and a slow one spent the leg's whole deadline.
#
# Debian and Fedora stay stock, one per package format, and there the archive
# is the point: they resolve our packages' dependencies against a live one.
# Stock, but pulled through STOCK_REGISTRY (#1950): the same images, not
# Docker Hub's anonymous quota.
PKG_SMOKE_DISTROS ?= $(STOCK_REGISTRY)/debian:stable $(CI_IMAGE_2404) \
                     $(CI_IMAGE_ALMALINUX_8) $(STOCK_REGISTRY)/fedora:latest

# $(call PKG_SMOKE_RUN,<target>,<packages dir, relative to the checkout>) --
# the distro loop both package smokes run, so the packages CI just built and
# the packages a user downloads are held to one script and one distro list.
# Read-only mount: the script only reads the checkout (consumer sources).
# A pinned-image leg (CI_IMAGE_REPO's) runs with NO network: that is the claim
# it exists to keep (the toolchain is baked, our packages install from local files). A
# change that makes it NEED the archive -- a package the image lacks --
# fails here ("Unable to locate package"), rather than quietly returning the
# leg to the mirror it was moved off (doppler#1524). Offline, an
# `apt-get update` only warns, so it can never fetch a newer candidate for
# an install to upgrade to: the 404's other route is closed, not just seen.
#
# Each leg's stock pull and its `docker run` have their own deadline (#2541).
# A stalled leg used to run to the job's 45-minute timeout while the other
# legs waited; now it fails after PKG_SMOKE_DEADLINE seconds, and the FAILED
# line names the distro. One attempt through the shared with-deadline.sh --
# no retries. The pull is bounded too: stock-pull retries only errors docker
# reports, so a silent pull hang was unbounded. `--init` is required: the
# leg's PID 1 is bash, which ignores SIGTERM, so without an init the deadline
# kills the docker CLI, the container keeps running, and the leg exits 137
# ten seconds late rather than 124 (measured on cachyos, Docker 29). With
# --init the container exits 124 and is removed.
PKG_SMOKE_DEADLINE ?= 600
PKG_SMOKE_RUN = for d in $(PKG_SMOKE_DISTROS); do \
	    echo ">> $$d"; \
	    net=; case "$$d" in $(CI_IMAGE_REPO)@*) net=--network=none ;; esac; \
	    ./scripts/with-deadline.sh $(PKG_SMOKE_DEADLINE) 1 \
	        env $(STOCK_PULL) $$d \
	        || { echo "$(1): could not pull $$d"; exit 1; }; \
	    ./scripts/with-deadline.sh $(PKG_SMOKE_DEADLINE) 1 \
	        docker run --rm --init --pull=never $$net -e APT_STALL_CONFIG \
	            -v "$(CURDIR)":/w:ro -w /w $$d \
	        bash tests/install/linux-package-smoke.sh /w/$(2) \
	        || { echo "$(1): FAILED in $$d (the line above says why: a deadline names itself, $(PKG_SMOKE_DEADLINE)s; any other exit is the leg's own)"; exit 1; }; \
	 done; \
	 echo "$(1): PASS in $(PKG_SMOKE_DISTROS)"

# ci-image.yml's smoke of a new AlmaLinux image, before it is pushed
# (CI_IMAGE_BASE_SMOKE). The full package smoke needs built packages, and CI
# runs it on the pinned image; this asks only that the toolchain is there and
# works with no network.
package-smoke-image: ## IMAGE=<ref> Check the package smoke's AlmaLinux image: its toolchain works offline
	@test -n '$(IMAGE)' || { echo "usage: make package-smoke-image IMAGE=<ref>"; exit 1; }
	@docker run --rm --init --network=none -v "$(CURDIR)":/w:ro -w /w '$(IMAGE)' \
	    bash tests/install/package-smoke-image.sh

package-linux-smoke: package-linux ## Install the built packages in each of $(PKG_SMOKE_DISTROS) and consume them
	@$(call PKG_SMOKE_RUN,package-linux-smoke,$(PKG_OUT_DIR))

# The same smoke, on the packages a user actually downloads: this machine's
# architecture's .deb/.rpm set from the GitHub Release, not a local build.
# release.yml builds and uploads them, but until this nothing installed a
# PUBLISHED one on any arch -- v0.53.0's and v0.54.0's were each installed
# once, by hand (doppler#1413), and that by-hand run is how doppler#1451 was
# found. Rehearsable against any released version, which is what makes it
# testable before a tag exists: `make release-smoke-packages VERSION=0.54.1`.
#
# EXACTLY 6 files (runtime, -dev, -tools, times deb and rpm): the smoke script
# takes the first glob match, so a second arch's file in the directory would
# be installed on the wrong machine, and a missing one would fail as "no
# package matching" rather than naming the release as short.
RELEASE_PKG_DIR ?= $(DIST_DIR)/release-packages
release-smoke-packages: ## Install the PUBLISHED .deb/.rpm for this arch in each of $(PKG_SMOKE_DISTROS) (VERSION=x.y.z)
ifndef VERSION
	@echo "usage: make release-smoke-packages VERSION=<x.y.z>"; exit 1
endif
	@rm -rf $(RELEASE_PKG_DIR) && mkdir -p $(RELEASE_PKG_DIR)
	@case "$$(uname -m)" in \
	     x86_64)        deb=amd64; rpm=x86_64 ;; \
	     aarch64|arm64) deb=arm64; rpm=aarch64 ;; \
	     *) echo "release-smoke-packages: no packages for $$(uname -m)"; \
	        exit 1 ;; \
	 esac; \
	 gh release download "v$(VERSION)" -R doppler-dsp/doppler \
	     -D $(RELEASE_PKG_DIR) -p "*_$$deb.deb" -p "*.$$rpm.rpm"; \
	 n=$$(ls $(RELEASE_PKG_DIR) | wc -l); \
	 if [ "$$n" -ne 6 ]; then \
	     echo "release-smoke-packages: v$(VERSION) has $$n $$deb/$$rpm"; \
	     echo "  packages, want 6 (runtime, -dev, -tools x deb, rpm):"; \
	     ls -1 $(RELEASE_PKG_DIR) | sed 's/^/    /'; exit 1; \
	 fi; \
	 ls -1 $(RELEASE_PKG_DIR)
	@$(call PKG_SMOKE_RUN,release-smoke-packages,$(RELEASE_PKG_DIR))

# Walk the docs as a new .deb user would, in a clean container, running the
# pages' OWN commands (tests/install/consumer-walk.sh extracts them): install the
# published packages, the build tools, fetch the consumer project, `make run`,
# and the Debian multiarch conditions failing as the page says (doppler#2856).
# Needs the release the pages name to be published, so it runs after the
# release (release.yml) and on demand: `make consumer-walk`.
CONSUMER_WALK_IMAGE ?= $(STOCK_REGISTRY)/ubuntu:24.04
consumer-walk: ## Do what the docs tell a new .deb user to do, in a clean ubuntu container
	@./scripts/with-deadline.sh $(PKG_SMOKE_DEADLINE) 1 \
	    env $(STOCK_PULL) $(CONSUMER_WALK_IMAGE) \
	    || { echo "consumer-walk: could not pull $(CONSUMER_WALK_IMAGE)"; exit 1; }
	@./scripts/with-deadline.sh $(PKG_SMOKE_DEADLINE) 1 \
	    docker run --rm --init --pull=never -e APT_STALL_CONFIG \
	        -v "$(CURDIR)":/w:ro -w /w \
	        $(CONSUMER_WALK_IMAGE) bash tests/install/consumer-walk.sh /w \
	    || { echo "consumer-walk: FAILED (the line above says why)"; exit 1; }

# The same for the .rpm packages: the C++ RPM consumer's page and README
# (example-projects/rpm-consumer/ccsds-415), pasted into a clean Fedora and a
# clean EL8. RPM_WALK_MODE=candidate installs what `make package-linux` built
# and takes the project from this tree, before a release has either.
RPM_WALK_IMAGES ?= $(STOCK_REGISTRY)/fedora:latest $(STOCK_REGISTRY)/almalinux:8
RPM_WALK_MODE   ?= published
rpm-walk: ## Do what the C++ RPM consumer's README says, in clean Fedora and EL8 containers (RPM_WALK_MODE=candidate|published)
	@for d in $(RPM_WALK_IMAGES); do \
	    echo ">> $$d"; \
	    ./scripts/with-deadline.sh $(PKG_SMOKE_DEADLINE) 1 \
	        env $(STOCK_PULL) $$d \
	        || { echo "rpm-walk: could not pull $$d"; exit 1; }; \
	    ./scripts/with-deadline.sh $(PKG_SMOKE_DEADLINE) 1 \
	        docker run --rm --init --pull=never -e APT_STALL_CONFIG \
	            -v "$(CURDIR)":/w:ro -w /w $$d \
	        bash tests/install/rpm-walk.sh /w $(RPM_WALK_MODE) \
	            /w/$(PKG_OUT_DIR) \
	        || { echo "rpm-walk: FAILED in $$d (the line above says why)"; exit 1; }; \
	 done

# Walk every install path the docs name, from a blank machine, using the pages'
# own commands (tests/install/docs-walk.sh extracts each from its page): pip
# with the [examples] extra, the quick start's Python blocks, a gallery example,
# wfmgen, the C tarball and its three compile faces, a clone + `make build`, the
# .debs (doppler#2857). One BARE container per stage.
#
#   make docs-walk                                  # published: the real release
#   make docs-walk WALK_MODE=candidate              # pre-release dry run
#
# candidate builds the wheel, the C tarball and the .debs from a clone of HEAD in
# a container of the walk's own image (so the glibc matches; any of them given in
# WALK_ARTIFACTS, CI's own, is used instead) and substitutes them for the pinned
# version text, one substitution per page command; published runs the commands as
# the pages write them, against PyPI and the GitHub Release (release.yml, after
# publish). CONTAINER is docker on a runner and podman where that is what the box
# has. The driver is a bash script, not a recipe: this Makefile's SHELL is sh, and
# dash has no `pipefail`. The transcript is WALK_LOG.
WALK_MODE      ?= published
WALK_ARTIFACTS ?=
WALK_IMAGE     ?= $(STOCK_REGISTRY)/ubuntu:24.04
WALK_VERSION   ?= $(shell sed -n 's/^version *= *"\(.*\)"/\1/p' pyproject.toml | head -1)
WALK_LOG       ?= docs-walk-$(WALK_MODE).log
CONTAINER      ?= docker
docs-walk: ## Walk every install path the docs name in a clean container (WALK_MODE=candidate|published)
	@./scripts/with-deadline.sh $(PKG_SMOKE_DEADLINE) 1 \
	    env $(STOCK_PULL) $(WALK_IMAGE) \
	    || { echo "docs-walk: could not pull $(WALK_IMAGE)"; exit 1; }
	@WALK_MODE=$(WALK_MODE) WALK_VERSION=$(WALK_VERSION) WALK_IMAGE=$(WALK_IMAGE) \
	 CONTAINER=$(CONTAINER) WALK_LOG=$(WALK_LOG) WALK_ARTIFACTS=$(WALK_ARTIFACTS) \
	 UV_VERSION=$(UV_VERSION) WORK_DIR=$(abspath $(BUILD_DIR)) \
	 ./scripts/with-deadline.sh 5400 1 bash tests/install/docs-walk-host.sh walk

# The Docker path of the same walk, from the HOST (a container cannot start
# one): docs/install/docker.md's `docker run ... doppler --help`, extracted from
# the page and run unpiped, so its exit status is the verdict. Published only --
# a candidate's image is built, and smoke-tested, by the Docker CI job.
docs-walk-docker: ## Run docs/install/docker.md's `docker run ... doppler --help` against the published image
	@WALK_VERSION=$(WALK_VERSION) WALK_IMAGE=$(WALK_IMAGE) CONTAINER=$(CONTAINER) \
	 bash tests/install/docs-walk-host.sh docker

# The packaged archive, consumed the way a downstream consumes the published
# one: extract it into a fresh prefix and run the release smoke against that
# prefix (find_package static + shared, pkg-config, the stream layer -- each
# where the platform has it). `release-smoke` can only test an asset already
# on a GitHub Release; this is the same script on the archive CI just built,
# so the Windows zip is exercised on every PR rather than first at a tag.
C_SMOKE_PREFIX ?= $(BUILD_DIR)/package-c-smoke-prefix

package-c-smoke: ## VERSION=x.y.z — extract the package-c-tarball archive and smoke-test it
ifndef VERSION
	@echo "usage: make package-c-smoke VERSION=<x.y.z>"; exit 1
endif
	@rm -rf $(C_SMOKE_PREFIX) && mkdir -p $(C_SMOKE_PREFIX)
	@cd $(C_SMOKE_PREFIX) && $(CMAKE) -E tar xf \
	    "$(abspath $(DIST_DIR))/doppler-$(VERSION)-$(C_PLATFORM).$(C_ARCHIVE_EXT)"
	C_PLATFORM=$(C_PLATFORM) \
	    bash tests/install/release-smoke.sh "$(VERSION)" "$(C_SMOKE_PREFIX)"

# The vcpkg face: install doppler through the in-repo overlay port
# (packaging/vcpkg/) and build the same consumer through vcpkg's toolchain
# file -- no CMAKE_PREFIX_PATH, no PATH edit, because a vcpkg user writes
# neither. The port builds THIS checkout, so it is tested on every PR against
# the source it ships with, and wraps the same configure `package-c` runs.
# The work dir sits under $(BUILD_DIR) so a failed run can be inspected.
VCPKG_SMOKE_DIR ?= $(BUILD_DIR)/vcpkg-smoke

vcpkg-smoke: ## [TRIPLET=...] install the vcpkg overlay port and consume it (needs VCPKG_ROOT)
	@rm -rf $(VCPKG_SMOKE_DIR)
	C_PLATFORM=$(C_PLATFORM) \
	    bash tests/install/vcpkg-smoke.sh "$(TRIPLET)" "$(VCPKG_SMOKE_DIR)"

# clang-cl links against the MSVC runtime, which defines none of compiler-rt's
# complex helpers (__mulsc3 and friends) and no _Fcomplex arithmetic. A build
# that references one compiles and then fails at a CONSUMER's link -- how
# `undefined symbol: ___muldc3` reached a user while CI was green. So the
# objects are read, not the build's exit code. Windows-only: llvm-nm ships
# with the clang toolchain there. Both Windows legs call this one recipe.
complex-helpers-check: ## (Windows) Refuse compiler-rt complex helpers in the objects
	@command -v llvm-nm >/dev/null 2>&1 \
	    || { echo "complex-helpers-check: llvm-nm not on PATH"; exit 1; }
	@found=$$(find $(BUILD_DIR) -name '*.obj' -print0 \
	    | xargs -0 -r llvm-nm --undefined-only 2>/dev/null \
	    | grep -iE '_Fcomplex|__mulsc3|__divsc3|__muldc3|__divdc3' \
	    | sort -u || true); \
	 n=$$(find $(BUILD_DIR) -name '*.obj' | wc -l); \
	 if [ "$$n" = 0 ]; then \
	     echo "complex-helpers-check: no .obj under $(BUILD_DIR) — nothing was checked"; \
	     exit 1; fi; \
	 if [ -n "$$found" ]; then \
	     echo "$$found" | head -20; \
	     echo "complex-helpers-check: FAIL — compiler-rt complex helpers are"; \
	     echo "  referenced; the MSVC link has nothing that defines them"; \
	     exit 1; fi; \
	 echo "complex-helpers-check: OK — none referenced in $$n objects"

# ── The starter tarball ──────────────────────────────────────────────────────
# `examples/downstream-jm` shipped as something a newcomer can extract and
# build, with doppler INSIDE it. The point is that the two commands in its
# README are the whole story: no doppler checkout, no install step, no
# CMAKE_PREFIX_PATH, no network.
#
# That is why the SDK is bundled rather than fetched. A FetchContent path would
# have made one platform-independent archive instead of three, and it would
# have moved the failure a beginner hits from "it built" to "it could not
# reach github.com" -- on the first command they run, in the artifact whose
# entire job is to demonstrate that consuming doppler is easy.
#
# The project half comes from `git archive`, not from a copy of the working
# tree: the working tree carries build/, .pytest_cache/ and a
# compile_commands.json full of absolute paths from this machine, and a
# starter that ships someone else's paths is a starter that reads as broken.
#
# TWO names, because they answer different questions. The published asset is
# `doppler-starter-<version>-<platform>.tar.gz`: on a release page beside
# `doppler-<version>-<platform>.tar.gz` it has to say what it IS, and
# `iqtools-…` says nothing to someone who has never heard of iqtools. The
# directory inside it stays `iqtools`, because that is the project's own name
# — its package, its manifests and its README all say so, and renaming it to
# yours is step one of using it.
STARTER_STAGE ?= $(BUILD_DIR)/starter-pkg
STARTER_DIR   ?= iqtools
STARTER_ASSET ?= doppler-starter

package-starter-tarball: ## VERSION=x.y.z — tar the starter project with the SDK bundled
ifndef VERSION
	@echo "usage: make package-starter-tarball VERSION=<x.y.z>"; exit 1
endif
	@rm -rf $(STARTER_STAGE)
	@mkdir -p $(STARTER_STAGE)/$(STARTER_DIR)
# HEAD, so the archive is a commit rather than whatever is unsaved. A starter
# built from a dirty tree cannot be reproduced by the person who receives it.
#
# Through a FILE rather than a pipe into tar, so `git archive` failing is
# caught by its own exit status. Piped, the `||` sees tar's status, not git's,
# and whether that fails is up to how the local tar treats an empty stream:
# GNU tar errors ("This does not look like a tar archive", exit 2), which is
# the only reason the pipe version was safe on Linux, and it is not a property
# worth betting the macOS leg on. Measured in the manylinux container against
# a checkout git refuses -- see the safe.directory note in release.yml.
	@git archive HEAD:$(DOWNSTREAM_DIR) > $(STARTER_STAGE)/project.tar \
	    || { echo "package-starter-tarball: git archive failed — is $(DOWNSTREAM_DIR) committed, and is this checkout one git will read?"; exit 1; }
	@tar -xf $(STARTER_STAGE)/project.tar -C $(STARTER_STAGE)/$(STARTER_DIR)
	@rm -f $(STARTER_STAGE)/project.tar
	@$(MAKE) --no-print-directory package-c \
	    PREFIX=$(abspath $(STARTER_STAGE)/$(STARTER_DIR)/third_party/doppler)
	@mkdir -p $(DIST_DIR)
	@tar -czf "$(DIST_DIR)/$(STARTER_ASSET)-$(VERSION)-$(C_PLATFORM).tar.gz" \
	    -C $(STARTER_STAGE) $(STARTER_DIR)
# Assert the shape the README promises, for the reason package-c-tarball does:
# a tar of an empty prefix exits 0 and ships nothing. Both halves are checked
# -- the project AND the doppler it is supposed to carry -- because bundling
# is the whole claim and a tarball missing it still configures on a machine
# that happens to have doppler installed.
	@tb="$(DIST_DIR)/$(STARTER_ASSET)-$(VERSION)-$(C_PLATFORM).tar.gz"; \
	 for want in $(STARTER_DIR)/CMakeLists.txt \
	             $(STARTER_DIR)/just-makeit.toml \
	             $(STARTER_DIR)/third_party/doppler/include/ \
	             $(STARTER_DIR)/third_party/doppler/lib/libdoppler.a \
	             $(STARTER_DIR)/third_party/doppler/lib/cmake/; do \
	     tar -tzf "$$tb" | grep -q "^$$want" || { \
	         echo "package-starter-tarball: $$tb has no $$want — refusing to ship it"; \
	         exit 1; }; \
	 done; \
	 echo "package-starter-tarball: $$tb ($$(tar -tzf "$$tb" | wc -l) entries)"

# The gate on the artifact, not on the source: extract the tarball somewhere
# with no relationship to this repo and run EXACTLY the commands the README
# leads with. `test-example-downstream` builds the same
# project from the source tree against a build-tree doppler -- a different
# question (can a consumer link libdoppler.a, answered on glibc 2.28 without
# Python), and it cannot see a packaging mistake, because nothing it touches
# comes out of the tarball.
#
# Runs in a temp dir OUTSIDE the repo: extracted under $(BUILD_DIR) it would
# still find this checkout through a relative path and pass while the bundle
# was empty, which is the failure it exists to catch.
#
# BUILD_PYTHON=OFF, and that is the README's headline path rather than a
# convenience here. The tarball can bundle doppler; it cannot bundle
# python3-dev and NumPy's headers, and the jm-owned preamble's
# `find_package(Python3 COMPONENTS Development.Module NumPy)` is REQUIRED --
# so a genuinely flag-free configure fails on any box without them. Measured:
# it fails on this one. The C half is what the tarball can promise with
# nothing installed at all, so the C half is what the README leads with and
# what this gate runs; the Python half is a documented second step with one
# prerequisite, already covered by test-example-downstream-python.
test-starter-tarball: ## Extract the starter tarball and build it with no flags
	@v="$$(sed -n 's/^version = "\(.*\)"/\1/p' pyproject.toml | head -1)"; \
	 $(MAKE) --no-print-directory package-starter-tarball VERSION="$$v" \
	   || exit 1; \
	 tb="$(abspath $(DIST_DIR))/$(STARTER_ASSET)-$$v-$(C_PLATFORM).tar.gz"; \
	 tmp="$$(mktemp -d)"; trap 'rm -rf "$$tmp"' EXIT; \
	 tar xzf "$$tb" -C "$$tmp"; \
	 printf "  %-22s" "extract + build"; \
	 if (cd "$$tmp/$(STARTER_DIR)" \
	     && cmake -B build . -DBUILD_PYTHON=OFF > "$$tmp/log" 2>&1 \
	     && cmake --build build --parallel $(NPROC) >> "$$tmp/log" 2>&1 \
	     && $(CTEST) --test-dir build >> "$$tmp/log" 2>&1); then \
	     echo "PASS"; \
	 else \
	     echo "FAIL"; cat "$$tmp/log"; exit 1; \
	 fi

# Source distribution, sibling of standard.mk's `wheel` (= uv build --wheel).
# release.yml's build-sdist job calls this instead of hand-rolling a
# uv-venv/pip/`python -m build --sdist` bootstrap.
SDIST_CMD = $(UV) build --sdist
sdist: ## Build a source distribution into dist/
	$(SDIST_CMD)
	@echo ""
	@ls -lh dist/*.tar.gz

# JM_VERSION already reads just-makeit.toml (see the Container images block).
# release.yml re-derived the same value with its own grep/sed, so one pin had
# two extractions that agreed only by luck -- and the SDK image's jm is built
# from whichever one the caller happened to use. This is the one that counts.
print-jm-version: ## Print the just-makeit pin (release.yml reads it from here)
	@echo "$(JM_VERSION)"

# The stock-image registry, for the builds release.yml runs itself (#1950).
print-stock-registry: ## Print the registry stock images are pulled through
	@echo "$(STOCK_REGISTRY)"

# For a build that pulls inside BuildKit's own container (buildx's
# docker-container driver, as release.yml's image builds run), where no
# pre-pull reaches. This fetches the MANIFEST of each FROM in
# STOCK_REGISTRY_FILES, with the helper's retry and mirror policy, pulling
# nothing, and prints `stock_registry=<R>`, STOCK_MIRROR when any needed
# it, to $STOCK_REGISTRY_OUT or stdout. The build takes that registry as its
# STOCK_REGISTRY (#1982, #2572).
STOCK_REGISTRY_FILES ?= deploy/docker/Dockerfile.cli \
                        deploy/docker/Dockerfile.examples
stock-registry: ## Probe release image FROMs' manifests; print the registry to build from
	@$(STOCK_PULL) --registry-for $(STOCK_REGISTRY_FILES)

# The same arrangement for the uv pin, which the SDK image bakes in.
print-uv-version: ## Print the uv pin (release.yml reads it from here)
	@echo "$(UV_VERSION)"

# `make install-deps` leaves a dev box with uv at the pin, the way it leaves
# it with the pinned nats-server (doppler#3658). Without it a fresh box
# refuses every uv target until a person moves uv by hand: measured on a
# Linux box whose astral-installed uv 0.13.13 stopped the v0.89.0 benchmark
# driver at its first build.
#
# uv is machine-wide, so this changes the uv EVERY repo on the box sees from
# UV_PIN_BIN (default ~/.local/bin, astral's own). A box that must keep
# another uv opts out with INSTALL_UV_PIN=0. CI does: its uv comes from
# .github/actions/setup-uv, the one CI installer, so install-deps-ci passes
# the opt-out rather than fetch a second copy.
#
# The fetch is scripts/install-uv-pin.sh, the one ci-run's container
# bootstrap runs too. A uv already at the pin is left alone. The last check
# is which `uv` PATH resolves, because installing the pin is not the same as
# running it: on a fresh box ~/.local/bin is often not on PATH yet (Debian
# adds it at login only if it existed then; Arch never does), and a package
# manager's uv ahead of UV_PIN_BIN still wins. Either way the target says
# which, and how to fix it, and fails instead of reporting success for a uv
# the box does not run. It looks at UV_PIN_BIN/uv first: when the fetch
# failed there is no pin to put on PATH, so the closing words are about the
# fetch, not PATH advice that would be false.
INSTALL_UV_PIN ?= 1
UV_PIN_BIN     ?= $(HOME)/.local/bin

# One shell line each, shared by install-uv-pin and install-deps.
_UV_PIN_SKIP = if [ "$(INSTALL_UV_PIN)" = 0 ]; then \
    echo "install-uv-pin: skipped (INSTALL_UV_PIN=0)"; exit 0; fi
_UV_PIN_FETCH = UV_VERSION=$(UV_VERSION) sh scripts/install-uv-pin.sh \
    "$(UV_PIN_BIN)"
_UV_PIN_ON_PATH = uv=$$(command -v uv 2>/dev/null); \
    got=$$($${uv:-false} --version 2>/dev/null | awk '{print $$2}'); \
    pinned=$$("$(UV_PIN_BIN)/uv" --version 2>/dev/null | awk '{print $$2}'); \
    if [ "$$got" = "$(UV_VERSION)" ]; then \
        echo "install-uv-pin: the uv on PATH is $$uv, uv $$got, the pin"; \
    elif [ "$$pinned" != "$(UV_VERSION)" ]; then \
        echo "install-uv-pin: the pinned uv $(UV_VERSION) was not installed into"; \
        echo "  $(UV_PIN_BIN) (the fetch's error is above). PATH is not the"; \
        echo "  problem yet: re-run make install-deps once the fetch can succeed."; \
        exit 1; \
    elif [ -z "$$uv" ]; then \
        echo "install-uv-pin: no uv on PATH. The pin is $(UV_PIN_BIN)/uv,"; \
        echo "  and $(UV_PIN_BIN) is not on PATH. Add it, then open a new"; \
        echo "  shell:  echo 'export PATH=\"$(UV_PIN_BIN):\$$PATH\"' >> ~/.profile"; \
        exit 1; \
    else \
        echo "install-uv-pin: the uv on PATH is $$uv ($${got:-no version}),"; \
        echo "  not the pin $(UV_VERSION) at $(UV_PIN_BIN)/uv. Put"; \
        echo "  $(UV_PIN_BIN) ahead of $$(dirname "$$uv") on PATH."; \
        exit 1; \
    fi

install-uv-pin: ## Install uv at the pin into UV_PIN_BIN, as install-deps does (INSTALL_UV_PIN=0 skips)
	@$(_UV_PIN_SKIP); $(_UV_PIN_FETCH) || exit 1; $(_UV_PIN_ON_PATH)

# bench-ready is the setup a benchmark box needs, and the check that the
# setup holds. Its check is one function, scripts/bench_report.py's
# bench_ready(), which prints an `ok` or a `REFUSED found/wanted` line per
# check and fails on any refusal. The recipe fetches the pin into
# BENCH_UV_BIN (install-uv-pin.sh with UV_BIN_ONLY=1, so a uv already on PATH
# cannot stop the pin landing there), then runs the check, whose image pull
# runs under with-deadline.sh. Not installed here, so a prerequisite: docker
# with its daemon running, and network access to ghcr.io and astral.sh.
#
# BENCH_UV_BIN is the bench box's own uv directory. It holds only the pinned
# uv and uvx, both from that one installer, so the PATH export below shadows
# no other tool. It is not UV_PIN_BIN (~/.local/bin, which install-deps
# uses): that directory holds pip-user and uv-tool shims (cmake, ninja,
# python3, clang-format) that a bench run must not pick up ahead of the
# system's. One variable: bench-ready, the export and the pin check read it.
BENCH_UV_BIN         ?= $(or $(XDG_STATE_HOME),$(HOME)/.local/state)/doppler-bench/uv-bin
BENCH_READY_DEADLINE ?= 1200
_BENCH_UV_FETCH = UV_VERSION=$(UV_VERSION) sh scripts/install-uv-pin.sh \
    "$(BENCH_UV_BIN)"

bench-ready: ## Set up this box for a benchmark run: uv at the pin, the bench image pulled by digest
	@set -e; \
	 UV_BIN_ONLY=1 $(_BENCH_UV_FETCH) || { \
	    echo "bench-ready: REFUSED uv: the fetch of $(UV_VERSION)" \
	         "into $(BENCH_UV_BIN) failed (above)"; \
	    exit 1; }; \
	 $(PY3) scripts/bench_report.py \
	    --bench-ready "$(BENCH_UV_BIN)/uv" "$(UV_VERSION)" "$(CI_BENCH_IMAGE)" \
	    --pull-deadline $(BENCH_READY_DEADLINE)

# The one test for the bench uv. bench-pin-check runs it as a target; the
# bench-interleaved recipe runs it first, inside the block that writes its
# .rc and log, so a refusal leaves the exit code and the reason like every
# other refusal (test_bench_run_rc.py). `false` is what makes the block fail.
_BENCH_PIN_TEST = test -x "$(BENCH_UV_BIN)/uv" || { \
	    echo "bench-pin-check: no pinned uv at $(BENCH_UV_BIN)/uv." \
	         "Run 'make bench-ready' on this box first."; \
	    false; }

bench-pin-check: ## Refuse a guarded bench target with no pinned uv (bench-ready)
	@$(_BENCH_PIN_TEST)

# The bench environment. Every target in _BENCH_ENV_TARGETS runs with
# BENCH_UV_BIN first on PATH, so every recipe's bare `uv`, and every nested
# make, uv run and child process, resolves the pin bench-ready proved.
# Nothing threads an absolute path through a recipe, and the UV= override
# still wins where it is set. One variable, so a new target joins in one
# place.
#
# Guarded: the record-producing targets refuse when no pinned uv is at
# BENCH_UV_BIN: bench-interleaved, bench-preflight, bench-ab, bench-publish,
# and bench-env (a probe). bench-preflight, bench-ab, bench-publish and
# bench-env refuse before their own recipe (bench-ab's interpreter check, a
# prerequisite of its own, runs first); bench-interleaved runs the same test
# inside the block that writes its .rc, so a refusal leaves its code and
# reason where a watcher waits. Not guarded, on purpose: `bench`,
# the development run. Its numbers are not a record, and bench-rx reuses it,
# so a laptop can run it without the image. It still gets the export, so
# when a pin is present its uv is the one that runs.
#
# Not guarded either: bench-levels, bench-python, bench-save and bench-compare
# measure, but they produce development numbers, not published rows.
# bench-coverage-check and bench-assemble run uv in CI, which has no pin, so
# they keep the PATH uv. Not covered: the parse-time `$(shell uv ...)` calls
# near the top of this file, which run the caller's PATH uv.
#
# Not done here: the make ci-run route (#3709). BENCH_UV_BIN is a host path,
# so `make ci-run TARGET=bench-*` refuses inside the container unless
# BENCH_UV_BIN names a path there; nothing here tests that.
_BENCH_ENV_TARGETS = bench-ready bench bench-interleaved bench-preflight \
	bench-ab bench-publish bench-env
$(_BENCH_ENV_TARGETS): export PATH := $(BENCH_UV_BIN):$(PATH)
bench-preflight bench-ab bench-publish: bench-pin-check

bench-env: ## Print the uv and PATH the bench environment resolves, here and in a nested make
bench-env: bench-pin-check
	@echo "bench-env: uv $$(command -v uv) $$(uv --version)"
	@echo "bench-env: path $$PATH"
	@echo "bench-env: cmake $$(command -v cmake || echo none)"
	@$(MAKE) -s --no-print-directory bench-env-child

bench-env-child: ## The nested make bench-env starts; prints the uv it resolves
	@echo "bench-env-child: uv $$(command -v uv) $$(uv --version)"

# install-deps through standard.mk's own hook for a repo's command: the
# fetch first, its failure held rather than raised, then the package install
# standard.mk defines (its variable, not a copy of it), then the PATH check.
# So a uv problem never stops the system packages; it still fails the
# target, last, with the reason.
ifeq ($(value _STD_INSTALL_DEPS_CMD),)
$(error standard.mk no longer defines _STD_INSTALL_DEPS_CMD, which \
    doppler's INSTALL_DEPS_CMD runs; re-derive it from standard.mk)
endif
define INSTALL_DEPS_CMD
-@$(_UV_PIN_SKIP); $(_UV_PIN_FETCH)
$(_STD_INSTALL_DEPS_CMD)
@$(_UV_PIN_SKIP); $(_UV_PIN_ON_PATH)
endef

# The supported Pythons as a JSON list, from pyproject.toml's classifiers --
# the list ci.yml's matrix is built from -- for release.yml's post-release
# PyPI smoke, which installs one wheel per Python on each platform
# (doppler#1817). PY3 rather than `uv run`: verify-version reads it
# before anything installs uv, and the script runs on any Python >= 3.9.
print-python-matrix: ## Print the supported Pythons as JSON (ci.yml and release.yml read it here)
	@$(PY3) scripts/python_versions.py --matrix

print-python-primary: ## Print the primary Python leg, the floor (ci.yml reads it here)
	@$(PY3) scripts/python_versions.py --primary

print-uv-python: ## Print the interpreter uv builds the dev venv on (UV_PYTHON)
	@echo "$(UV_PYTHON)"

lock: ## Re-lock uv.lock with the pinned uv (LOCK_CMD, the one spelling)
	$(LOCK_CMD)

# The ONE definition of the GitHub Release body — release.yml's github-release
# job pipes this into `body_path` rather than carrying its own copy of the
# Install template. Run it locally to see exactly what a tag will publish,
# WITHOUT cutting a release; it fails when the version has no CHANGELOG
# section, which is what an unpromoted [Unreleased] heading looks like.
release-notes: ## VERSION=x.y.z — print the GitHub Release body
ifndef VERSION
	@echo "usage: make release-notes VERSION=<x.y.z>"; exit 1
endif
	@scripts/release-notes.sh "$(VERSION)"

# Regenerates every generated doc region: README.md's synced body from
# docs/index.md, the per-distro install scripts from bootstrap.toml, and the
# release version stamped into doc-version regions.
# The wfmgen flag-matrix golden is GATED by ctest (`wfmgen_flag_matrix`,
# native/src/wfmcompose/CMakeLists.txt, which runs the script with --check)
# and REGENERATED only here: the same script, through uv, against the binary
# `build` just made. Before this target every PR that changed a case ran the
# script by hand with whatever interpreter and build path it had (#1627), and
# the script's docstring and its failure message both name this target.
WFMGEN_EXE = $(BUILD_DIR)/native/src/wfmcompose/wfmgen
wfmgen-flag-matrix: build ## Regenerate native/tests/wfmgen_flag_matrix.json
	$(UV) run python scripts/gen_wfmgen_flag_matrix.py --exe $(WFMGEN_EXE)

docs-relink: ## Regenerate every generated doc region
	$(UV) run python scripts/gen_example_projects.py --write
	$(UV) run python scripts/gen_readme.py --write
	$(UV) run python scripts/gen_install_scripts.py --write
	$(UV) run python scripts/gen_receiver_diagrams.py --write
	$(UV) run python scripts/gen_validation_log.py --write
	$(UV) run python scripts/gen_doc_versions.py --write
	$(UV) run python scripts/gen_jm_pin.py --write
	$(UV) run python scripts/gen_changelog_links.py --write
	$(UV) run python scripts/check_spine.py --fix

# The pre-push half of docs-relink: the regions a source edit can drift
# without touching the generated file. The hook dispatches HERE rather than
# inlining the commands, so the hook and this target cannot disagree
# about what "drifted" means. If it trips: run `make docs-relink`.
docs-drift-check: ## Check the generated doc regions are up to date
	$(UV) run python scripts/gen_example_projects.py --check
	$(UV) run python scripts/gen_readme.py --check
	$(UV) run python scripts/gen_install_scripts.py --check
	$(UV) run python scripts/gen_receiver_diagrams.py --check
	$(UV) run python scripts/gen_validation_log.py --check

# Every object certified under the validation campaign owns
# src/doppler/<module>/tests/validation/<object>/, and `results.md` there is
# GENERATED -- so it gets the same treatment as every other generated region:
# a --check that fails when the committed file no longer matches what the
# code produces. Discovered, not registered, so a new object is gated the
# moment its folder exists.
#
# NB this is the REPORT's staleness only. The limits inside it are asserted
# by src/doppler/<module>/tests/test_validation_limits.py, which runs in the
# ordinary pytest suite -- the two gates answer different questions and both
# are needed.
VALIDATORS = $(shell find src/doppler -path '*/tests/validation/*/validate.py' | sort)

# The two halves are two targets so that a run can ask for ONE by name.
# `make validate-py VALIDATORS=<its validate.py>` regenerates a single
# Python-only object and exits 0. The only spelling for that used to be
# `make validate VALIDATORS=<it> VALIDATORS_C=`, and validate-c's guard
# refused it as an empty glob -- the correct use of the target exited 2, on
# #2033 and again on #2047. The guard cannot tell "no C harness wanted" from
# "no C harness found", so wanting none is said by naming the half, and the
# guard stays for the run that wants both. A prerequisite rather than a
# second recursive call: make finishes it before this recipe starts, so the
# Python half still runs first under -j. validate-spellings-check (on `lint`)
# holds both directions (#2048).
validate: validate-py ## Regenerate every object's validation report and plots (Python, then C)
	@$(MAKE) --no-print-directory validate-c

# An empty list is refused, as validate-c refuses its own: a loop over nothing
# exits 0 having regenerated nothing, whether the glob stopped matching or
# `VALIDATORS=` was typed bare, and either way the success is a lie.
validate-py: ## Regenerate the Python validation reports only (VALIDATORS=<validate.py> to narrow)
	@if [ -z "$(strip $(VALIDATORS))" ]; then \
	    echo "validate-py: no validators -- VALIDATORS is empty, or the glob"; \
	    echo "  over src/doppler/*/tests/validation/*/validate.py found none"; \
	    exit 1; \
	 fi
	@for v in $(VALIDATORS); do \
	    echo "=== $$v ==="; \
	    $(UV) run python $$v || exit 1; \
	 done

# The AsyncDsssReceiver certification commits its full sweeps as
# data/sweep.txt (lock and EVM), data/ber_sweep.txt (the error rate against
# the BPSK bound), data/loss_sweep.txt and data/pullin_windows.txt, and
# renders them, never re-running them on a push: 2770 s in all on a
# Ryzen AI 9 465, 20 threads, 2026-12-07, most of it the lock harness. This re-runs both on purpose, after the receiver, a harness
# or the toolchain changes, then the report. It needs `make build` first: the
# sweeps are the C harnesses'.
validate-async-receiver-sweep: ## Re-run the AsyncDsssReceiver certification's full sweeps into its data/, then its report
	$(UV) run python src/doppler/dsss/tests/validation/async_dsss_receiver/validate.py --sweep

# Its error-rate sweep alone (section 2.6, data/ber_sweep.txt): eight points
# at 4,000 errors, one process each, the longest minutes. Nine cores.
validate-async-receiver-ber: ## Re-run the AsyncDsssReceiver certification's error-rate sweep into its data/, then its report
	$(UV) run python src/doppler/dsss/tests/validation/async_dsss_receiver/validate.py --sweep-ber

# Its noise runs alone (section 2.4, data/noise_search.txt and
# noise_rates.txt): hours of noise through the receiver's own search on either
# link, and 96,000 false seeds at each carrier; data/signal_rates.txt, 8,000
# real seeds at each carrier; and data/noise_track.txt, 200,000 false seeds
# tracked until the receiver lets go, where `locked` must never come up
# (#3143). Every core.
validate-async-receiver-noise: ## Re-run the AsyncDsssReceiver certification's noise-only sweep into its data/, then its report
	$(UV) run python src/doppler/dsss/tests/validation/async_dsss_receiver/validate.py --sweep-noise

# The refine's fine estimate against the truth
# (data/refine_hits.txt, #4006): the receiver's own search hits at 4 and
# 3 dB, 2,000 dwells a cell unless DWELLS says otherwise (whole multiples of
# 20), then the characterization cells at 200. It needs `make build` first.
validate-async-receiver-hits: ## Re-run the fine estimate on the search's own hits into the receiver's data/, then its report (DWELLS=<n> a cell)
	$(UV) run python src/doppler/dsss/tests/validation/async_dsss_receiver/validate.py --sweep-hits $(or $(DWELLS),2000)

# What a one-second dropout costs at the 4 dB floor (data/hold.txt, #4086):
# 2,400 draws, a process a shard on every core. It needs `make build` first.
validate-async-receiver-hold: ## Re-run the one-second dropouts into the AsyncDsssReceiver's data/, then its report
	$(UV) run python src/doppler/dsss/tests/validation/async_dsss_receiver/validate.py --sweep-hold

# The signal leaves, and another or the same one comes (data/leaves.txt,
# #982), a process a shard on every core. It needs `make build` first.
validate-async-receiver-leaves: ## Re-run the signals that leave and return into the AsyncDsssReceiver's data/, then its report
	$(UV) run python src/doppler/dsss/tests/validation/async_dsss_receiver/validate.py --sweep-leaves

# The error rate at the 415.1 points on both links and at both capture rates
# (data/ber_sweep.txt, ber_rates.txt, ber_raw.txt), the same draws on the
# release named by BASE, whose programs are built in a worktree that goes
# whatever happens, and 200 short starts a cell on both (data/release.txt). A
# process a point, on every core. ERRORS=100 is a trial: the report's limits
# refuse it. It needs `make build` first.
validate-async-receiver-certify: BASE = v0.94.0
validate-async-receiver-certify: ERRORS = 4000
validate-async-receiver-certify: ## Re-run the AsyncDsssReceiver's error rates on both links and capture rates, and against BASE=<release>, then its report
	@set -e; base=$(CURDIR)/build/certify-base; \
	trap 'git worktree remove --force "$$base" 2>/dev/null || true' EXIT; \
	git worktree remove --force "$$base" 2>/dev/null || true; \
	git worktree add --detach "$$base" $(BASE); \
	$(CMAKE) -S "$$base" -B "$$base/build" -DBUILD_PYTHON=OFF; \
	$(CMAKE) --build "$$base/build" -j$(NPROC) --target validate_async_dsss_receiver_ber validate_async_dsss_receiver_pullin; \
	$(UV) run python src/doppler/dsss/tests/validation/async_dsss_receiver/validate.py --sweep-certify "$$base/build" "$(BASE)" "$(ERRORS)"

# Random events at the 415.1-B-1 point (data/events.txt, #982): 112 draws of
# fades, flicker, and other signals inside and outside the range, then the
# control with nothing let go. A run that fails by itself writes nothing. It
# needs `make build` first.
validate-async-receiver-events: ## Re-run the AsyncDsssReceiver's random events, and a control that must fail, then its report
	$(UV) run python src/doppler/dsss/tests/validation/async_dsss_receiver/validate.py --events

# The steepest Doppler rate either order of the carrier loop is given, and the
# raw link's receiver over the peak of its steepest pass (data/rate.txt,
# #982): 1,800 starts held for 20 s, 900 third-order starts and 240 passes of
# a minute, a process a shard on every core. It needs `make build` first.
validate-async-receiver-rate: ## Re-run the steepest-rate starts and holds into the AsyncDsssReceiver's data/, then its report
	$(UV) run python src/doppler/dsss/tests/validation/async_dsss_receiver/validate.py --sweep-rate

# The PolynomialPhaseEstimator certification's noise run (section 2.9,
# data/noise.txt): 18.5 million noise dwells against the derived threshold,
# on every core. It needs `make build` first.
validate-ppe-noise: ## Re-run the PolynomialPhaseEstimator certification's noise sweep into its data/, then its report
	$(UV) run python src/doppler/estimation/tests/validation/ppe/validate.py --sweep-noise

# The AsyncDsssPool certification commits its full ghost sweep as
# data/forced.csv, data/second.csv and data/alone.csv (twenty draws a cell,
# both carriers; 459 s in 8 shards on a Core Ultra X7 358H, 2026-12-27) and
# renders them, never re-running them on a push. This re-runs it on purpose,
# after the pool, the receiver, the harness or the toolchain changes, then the report. It needs
# `make build` first: the sweep is the C harness's.
validate-async-pool-sweep: ## Re-run the AsyncDsssPool certification's full ghost sweep into its data/, then its report
	$(UV) run python src/doppler/dsss/tests/validation/async_dsss_pool/validate.py --sweep

# The pool on ten minutes at a time of a real constellation
# (docs/design/pool-constellation-scene.md, section 5): four windows, each
# picked by the rule `--windows` prints it by, at both carriers and at 4 and
# 14 dB at the mask. Sixteen runs of about ten minutes each on a 10-core
# laptop, so by hand and never on a push. POOL_WINDOWS, POOL_CARRIERS and
# POOL_ESN0 take a part of them. It needs `make build` first.
POOL_WINDOWS  ?= typical busy slow50 slow95
POOL_CARRIERS ?= 2.2 2.8
POOL_ESN0     ?= 4 14
POOL_BIN       = $(BUILD_DIR)/native/validation/validate_async_dsss_pool
POOL_OUT      ?= $(BUILD_DIR)/pool-windows
validate-async-pool-windows: ## Run the pool on ten-minute windows of a real constellation, one report each into build/pool-windows/
	@mkdir -p $(POOL_OUT)
	@$(POOL_BIN)_constellation --windows > $(POOL_OUT)/windows.csv
	@set -e; for w in $(POOL_WINDOWS); do for c in $(POOL_CARRIERS); do \
	  from=$$(awk -F, -v w=$$w -v c=$$c '$$1 == w && $$2 == c { print $$3 }' \
	    $(POOL_OUT)/windows.csv); \
	  test -n "$$from"; \
	  for e in $(POOL_ESN0); do \
	    out=$(POOL_OUT)/$$w-$$c-$$e.csv; \
	    $(POOL_BIN)_scene --window $$from --carrier $$c --esn0 $$e > $$out; \
	    echo "$$out"; \
	  done; done; done

# The MpskReceiver certification renders its pull-in transient (section 2.11)
# from data/pullin.csv, the C harness's `--pullin` sweep on both rectangle
# banks (about a minute). This re-runs it on purpose, then the report. It
# needs `make build` first.
validate-mpsk-receiver-pullin: ## Re-run the MpskReceiver pull-in sweep into its data/, then its report
	$(UV) run python src/doppler/track/tests/validation/mpsk_receiver/validate.py --pullin

# Section 2.13, from data/timing.csv: the C harness's settling and slip runs
# for BPSK timing, about 9 minutes on a 16-core Core Ultra X7 358H, a core for
# each of the two. It needs `make build` first.
validate-mpsk-receiver-timing: ## Re-run the MpskReceiver BPSK timing runs into its data/, then its report
	$(UV) run python src/doppler/track/tests/validation/mpsk_receiver/validate.py --timing

# Runs the real `validate-py` and `validate` with stub validators, so it runs
# no real validator and no harness; see the script for how each case is
# isolated. On `lint` because a gate whose correct use exits non-zero teaches
# people to stop reading exit codes, and that is a fast-job mistake.
validate-spellings-check: ## Verify validate-py and validate exit 0 and refuse exactly when they should
	@$(PY3) scripts/check_validate_spellings.py

# The script holds every validation report to a test that asserts its limits:
# validate-check passes a report nobody asserts (#3798). Source only, so it
# needs no build.
limits-tests-check: ## Verify every validation report's limits are asserted by a test
	@$(PY3) scripts/check_limits_tests.py

# The C half of "refresh the validation". ctest runs each of these with
# `--check`, which is the REGRESSION SUBSET -- the downselect that would catch
# a real defect returning. Run with NO arguments they perform the full sweep:
# every axis, every roll-off, the characterisation the reports quote. That is
# a one-and-done per component, refreshed when the component or the toolchain
# changes, and it is why the two modes exist at all.
#
# Measured, and the reason for the split: ratesync_scurve's full sweep is 81s
# and was 78% of `make test-fast`, so every push re-derived characterisation
# that had already been recorded. Its regression subset is 14s.
#
# Output goes to $(BUILD_DIR), not the tree: these tables are evidence for a
# report a human is writing, not a generated artifact with a staleness gate,
# and a validator that writes into the repo is the thing `write=False` exists
# to prevent on the Python side.
# Derived from the tracked SOURCES, not from what happens to sit in the build
# directory. Globbing `$(BUILD_DIR)/native/validation/validate_*` was tried and
# is wrong: it picked up `validate_symsync_ted_scurve`, a binary left from
# 2026-08-08 whose .c had since been deleted, and ran it as though it were a
# live harness. A stale artifact reporting PASS is worse than no harness at
# all, and a build directory is not a source of truth about what exists.
VALIDATORS_C = $(patsubst native/validation/%.c,\
                 $(BUILD_DIR)/native/validation/validate_%,\
                 $(shell git ls-files 'native/validation/*.c'))
VALIDATE_C_OUT = $(BUILD_DIR)/validation-full

# The `sweep` validators' SPOT CHECKS, relocated out of `make test` (see
# TEST_EXCLUDE_SWEEP) and run once, here. ONE run serves both purposes: it
# executes the checks and it produces the timings that are read against the
# table, which wants a row for each check and fails on no time (#1328).
#
# The log goes to a file rather than a pipe: `ctest | tee` would hand this
# recipe tee's exit status and a failing validator would read as a pass.
.PHONY: test-sweep validation-time-baseline
test-sweep: ## Run the sweep validators' spot checks + report their times
	@mkdir -p $(BUILD_DIR)
	$(CTEST) --test-dir $(BUILD_DIR) --output-on-failure -L sweep \
	    --timeout $(CTEST_TIMEOUT) \
	    > $(BUILD_DIR)/sweep-ctest.log 2>&1; \
	 rc=$$?; cat $(BUILD_DIR)/sweep-ctest.log; \
	 if [ $$rc -ne 0 ]; then exit $$rc; fi
	$(UV) run python scripts/check_validation_times.py \
	    --ctest-log $(BUILD_DIR)/sweep-ctest.log --build $(BUILD_DIR)

validation-time-baseline: ## Re-record the sweep spot checks' times from a run
	$(CTEST) --test-dir $(BUILD_DIR) --output-on-failure -L sweep \
	    > $(BUILD_DIR)/sweep-ctest.log 2>&1 || true
	$(UV) run python scripts/check_validation_times.py \
	    --ctest-log $(BUILD_DIR)/sweep-ctest.log --build $(BUILD_DIR) --update

.PHONY: validate-c
validate-c: ## Run every C validation harness's FULL sweep (not the --check subset)
	@if [ -z "$(VALIDATORS_C)" ]; then \
	    echo "validate-c: no harness sources found under native/validation/"; \
	    echo "  A Python-only run is 'make validate-py VALIDATORS=...'."; \
	    exit 1; \
	 fi
	@mkdir -p $(VALIDATE_C_OUT)
	@for v in $(VALIDATORS_C); do \
	    n=$$(basename $$v); \
	    if [ ! -x "$$v" ]; then \
	        echo "validate-c: $$n is not built — run 'make build' first"; \
	        exit 1; \
	    fi; \
	    echo "=== $$n (full sweep) ==="; \
	    $$v > $(VALIDATE_C_OUT)/$$n.txt 2>&1 \
	        || { echo "validate-c: $$n FAILED — see $(VALIDATE_C_OUT)/$$n.txt"; \
	             exit 1; }; \
	 done
	@echo "validate-c: $(words $(VALIDATORS_C)) harness(es) → $(VALIDATE_C_OUT)/"

# `--check` prints a unified diff when a report is stale, and this target used
# to send it to /dev/null -- so the ONE caller anyone uses discarded the whole
# diagnosis and printed a filename. Measured: four reports came back stale in
# CI and the log said only which files, which is the half that does not
# distinguish an edited validator (re-run `make validate`) from a machine
# difference (re-running fixes nothing).
#
# The classification then moved OUT of this recipe (doppler#1074). A shell
# loop cannot be tested, and this one had a third case it did not name: any
# non-zero exit read as STALE, so a validator that CRASHED -- the usual
# reason being a fresh worktree where `make build` has not built the Python
# extensions -- was reported stale and answered with `make validate`, which
# cannot fix an import. The script tells the three apart and is gated by
# test_validate_check_classifies.py. The validator list stays here, so
# VALIDATORS remains the one declaration of what is checked.
validate-check: ## Fail if any validation report is stale (CI gate)
	@$(UV) run python scripts/validate_check.py $(VALIDATORS)

# ── Characterization ─────────────────────────────────────────────────────────
# A characterization sweeps an object across its whole operating envelope —
# C/N0, Doppler, sample rate, seed — until the answer is statistically
# meaningful. That takes MINUTES, which is the entire reason it is a category
# of its own and not an example.
#
# Both subjects here used to live in src/doppler/examples/ and therefore ran on
# every push through the example smoke gate. Measured: 164.6 s + 117.7 s, i.e.
# **75% of that gate's 376 s**, against ~58 s for the other 65 examples put
# together. Shortening a 300-trial Monte-Carlo to fit a smoke gate trades away
# the statistical confidence that is its whole point, so the sweep moved
# instead of shrinking.
#
# Deliberately NOT in GATES_DEPS and not in ci.yml: this target is run on
# purpose, when the envelope is the question. What guards the code per-push is
# each subject's fast twin in src/doppler/<mod>/tests/, plus
# `characterization-check` below — and be honest about the difference: the twin
# proves the helpers still import and run, NOT that the envelope still holds.
# A regression that moves a pull-in boundary without breaking an import waits
# for the next `make characterize`. That window, and the figure-freshness gap
# below it, are tracked in gh-692 rather than left standing on this comment.
#
# Discovered by glob, like VALIDATORS, so a new subject is covered the moment
# its folder exists. That is not a style choice — the validation tree was
# executed by NOTHING for its first two objects because it needed a
# registration step nobody performed (docs/dev/validation.md).
CHARACTERIZATIONS = $(shell find src/doppler \
                        -path '*/tests/characterization/*/characterize.py' \
                      | sort)

characterize: ## Run every characterization sweep (MINUTES — deliberate, not per-push)
	@for c in $(CHARACTERIZATIONS); do \
	    echo "=== $$c ==="; \
	    $(UV) run python $$c || exit 1; \
	 done
	@echo "characterize: $(words $(CHARACTERIZATIONS)) subject(s) swept"

characterization-check: ## Verify every characterization subject is runnable and has a fast twin
	@$(UV) run python scripts/check_characterization.py

# The write half of the drift gate. `drift-check` was the only jm invocation
# the Makefile carried, so the routine action -- REGENERATING after a manifest
# edit or a pin bump -- had no target and got typed as a bare
# `.venv/bin/just-makeit apply`, which the make-SSOT hook then blocks. A gate
# with no matching write target teaches people to reach around the gate.
#
# `uv run` rather than the venv binary, and after the sync, so apply and
# drift-check cannot run different jms -- the skew this repo has been bitten by
# is a bare console script left over from an older pin.
#
# JM_APPLY_ARGS exists because arguments must travel through a variable, but
# note what a path argument does NOT do: `jm apply objects/x.toml` is a FULL
# regeneration that merely starts from that fragment, not a scoped one. Nothing
# here can limit the blast radius, which is why the reminder below is printed
# every time rather than written down somewhere.
JM_APPLY_ARGS ?=

# The jm pin lives in three files and a lock. `just-makeit.toml` is the SSOT,
# `gen_jm_pin.py --write` (via docs-relink) propagates to pyproject.toml and the
# downstream example, and `uv lock` re-resolves the dev group the pin names.
# Before this target that sequence had no home, so every bump improvised it --
# which is how the 0.63.3 -> 0.65.0 bump came to be done with a raw `sed`, a
# direct script call and a bare `uv lock`, in a repo whose rule is that make is
# the SSOT. `gen_jm_pin.py --check` already gates that the sites agree; this
# gates HOW they get there.
jm-pin: ## JM=x.y.z — move the just-makeit pin everywhere and re-lock
ifndef JM
	@echo "usage: make jm-pin JM=<x.y.z>"; exit 1
endif
# Pre-flight BEFORE touching anything, because the failure mode is asymmetric:
# `docs-relink` runs under `uv run`, so once pyproject.toml names a version uv
# cannot resolve, the environment is broken and this target can no longer run
# to fix itself. Measured while writing it -- `make jm-pin JM=9.9.9` left three
# files moved, a stale lock, and no way back through make.
#
# It also answers the question actually being asked most of the time: has the
# version been released yet? `jm status` says CLOSED, and a closed issue is not
# a release.
	@curl -fsS -o /dev/null "https://pypi.org/pypi/just-makeit/$(JM)/json" || { \
	    echo "jm-pin: just-makeit $(JM) is not on PyPI — nothing changed."; \
	    echo "  A merged fix is not a release. Check:"; \
	    echo "    gh release list --repo just-buildit/just-makeit --limit 3"; \
	    exit 1; }
	@sed -i 's/^jm_version = ".*"/jm_version = "$(JM)"/' just-makeit.toml
	@$(MAKE) --no-print-directory docs-relink
	@$(LOCK_CMD)
	@echo "jm-pin: pinned $(JM). Next: make jm-apply, make jm-revendor,"
	@echo "  then make drift-check."

# `jm upgrade` is the migration step a jm release can ask for (0.75.0: the
# `complex` -> `_Complex` respelling of the sacred headers, which `apply`
# cannot do). It rewrites hand-owned files, so it is a target: the make-SSOT
# hook blocks the bare tool, and a bypass is a missing option, not a habit.
jm-upgrade: ## Run just-makeit's project migration (after `make jm-pin`)
	$(UV) sync --group dev --no-install-project
	$(UV) run just-makeit upgrade
	@echo "jm-upgrade: done. Next: make jm-apply, make jm-revendor,"
	@echo "  then the full gate set."

jm-apply: ## Regenerate jm-owned glue from the manifest (then run drift-check)
	$(UV) sync --group dev --no-install-project
	$(UV) run just-makeit apply $(JM_APPLY_ARGS)
	@echo
	@echo "jm-apply: regenerated. Two things this does NOT do for you:"
	@echo "  - a sacred native/src/<mod>/<mod>_ext_<obj>.c fragment is"
	@echo "    reconciled member-by-member, never re-rendered -- read the diff"
	@echo "  - a SCOPED apply (JM_APPLY_ARGS=objects/<obj>.toml) leaves the"
	@echo "    downstream example alone; a bare one regenerates it too."
# The downstream example is a jm project in its own right, and `drift-check`
# has always CHECKED it -- with nothing here to fix what it found. So every
# pin bump ended in the same hand-run `cd examples/downstream-jm && jm apply`,
# which the make-SSOT hook rightly refuses, and which is forgotten often
# enough to have its own note. A bare `jm apply` now regenerates both; a
# scoped one is about one object of doppler's and leaves the example alone.
	$(if $(JM_APPLY_ARGS),,@$(MAKE) --no-print-directory jm-apply-downstream)

# `jm adopt` hands a hand-owned binding fragment to jm (#1446): it sets
# `fragment = "generated"` on the object and renders the whole file, which is
# then drift-gated like a `.pyi`. A sacred fragment is reconciled member by
# member and never re-rendered, so none of jm's fixes to a wrapper it already
# wrote reach it; this is how they do. It rewrites a hand-owned file, so it is
# a target: the make-SSOT hook blocks the bare tool.
#
#   make jm-adopt JM_ADOPT_ARGS='--check --all'            what would flip
#   make jm-adopt JM_ADOPT_ARGS='<obj>... --accept-additions'
#
# `--accept-additions` takes a unit where the render keeps every token of the
# fragment and ADDS code; a unit that DIFFERS removes code and is taken only by
# name (`--accept <unit>`), after reading the diff -- jm cannot tell a
# hand-written body from a render that predates a codegen change.
#
# Each fragment adopted is one fewer file on scripts/.warnings-exempt: delete
# its line, which the -Wall -Wextra gate requires once the file stops warning.
jm-adopt: ## JM_ADOPT_ARGS='<obj>... [--accept-additions] | --check --all' — flip fragments to jm-owned
	@test -n "$(JM_ADOPT_ARGS)" || { \
	    echo "usage: make jm-adopt JM_ADOPT_ARGS='<obj>... --accept-additions'"; \
	    echo "       make jm-adopt JM_ADOPT_ARGS='--check --all'"; exit 2; }
	$(UV) sync --group dev --no-install-project
	$(UV) run just-makeit adopt $(JM_ADOPT_ARGS)

# `jm migrate-to-fragments` moves every `[module.X]` table out of
# just-makeit.toml into its own modules/<name>.toml, beside objects/, and
# leaves the manifest with [project] and its include globs. Every `[obj]`
# already lives in objects/, so the module tables are what it moves. It
# rewrites the hand-owned manifest, so it is a target: the make-SSOT hook
# blocks the bare tool.
#
# It takes NO flags, unlike jm-adopt, because there is nothing to choose: the
# command has one form, it is idempotent (a second run moves nothing), and
# it is safe only from 0.114.1, the first jm whose migration leaves nothing
# for `apply` to do and whose __init__ merge keeps a package's reexports --
# before it, an apply after this dropped 23 names from doppler.wfm.__all__.
# A by-hand target, run once per project; nothing in CI calls it. Follow it
# with `make jm-apply` and `make drift-check`, which must both be no-ops.
jm-migrate-fragments: ## Move each [module.X] to modules/<name>.toml
	$(UV) sync --group dev --no-install-project
	$(UV) run just-makeit migrate-to-fragments
	@echo "jm-migrate-fragments: done. Next: make jm-apply (expect no"
	@echo "  change), make drift-check, then make pyext before any test."

# The write half of check_jm_status.py's vendored-header question: delete each
# jm_*.h that is behind the pin, and `just-makeit apply` writes the pinned
# render -- apply creates a missing create-only file and never rewrites one,
# so this is the one way to replace it. Both projects, same pin.
jm-revendor: ## Re-vendor every jm_*.h that is behind the pinned jm (both projects)
	$(UV) sync --group dev --no-install-project
	$(UV) run python scripts/check_jm_status.py --fix
	cd $(DOWNSTREAM_DIR) && $(UV) run --project $(CURDIR) \
	    python $(CURDIR)/scripts/check_jm_status.py --fix

jm-status-docs: ## List members whose docstring falls back to their name (jm status --docs)
	$(UV) run --group dev just-makeit status --docs

jm-apply-downstream: ## Regenerate the downstream example's jm glue (same pin)
	cd $(DOWNSTREAM_DIR) && $(UV) run --project $(CURDIR) just-makeit apply

# jm-adopt for the downstream example: same arguments, same pin, run from
# its directory so `adopt` reads its manifest rather than doppler's.
jm-adopt-downstream: ## JM_ADOPT_ARGS='<obj>... | --check --all' — jm-adopt for the downstream example
	@test -n "$(JM_ADOPT_ARGS)" || { \
	    echo "usage: make jm-adopt-downstream JM_ADOPT_ARGS='--check --all'"; \
	    exit 2; }
	$(UV) sync --group dev --no-install-project
	cd $(DOWNSTREAM_DIR) && $(UV) run --project $(CURDIR) \
	    just-makeit adopt $(JM_ADOPT_ARGS)

# The jm manifest drift gate. --no-install-project because the gate only reads
# the manifest, so there is no reason to build the C extension for it.
drift-check: ## jm manifest drift gate (CI's 'jm manifest drift')
# FIRST, and before the sync: the pin states the jm version in three files, and
# a bump that misses one used to be invisible — jm's gh-183 skew notice is a
# `warning:` line in a wall of advisory output and does not fail anything
# (mutation-verified: reverting the downstream pin alone left this target
# exiting 0). Checking here, ahead of the sync, also stops us installing one jm
# and gating with a manifest that names another.
	$(UV) run python scripts/gen_jm_pin.py --check
	$(UV) sync --group dev --no-install-project
# ONE status per project, as --check --json: jm's exit code stays the drift
# verdict, and the same report says whether a vendored jm_*.h is behind the
# pin (#2377). doppler keeps the jm headers it commits verbatim, so a
# difference is a stale copy; jm lists it as OUTDATED and counts it as nothing,
# which is how jm_bench.h kept its 32-row cap three releases past the fix. An
# untracked one (the root's declined jm_test.h) is not checked.
	$(UV) run python scripts/check_jm_status.py
	@echo "── downstream jm example ──"
# The example is a just-makeit project in its own right, so its generated
# bindings/stubs/CMake can drift from its manifest exactly like doppler's can.
# Checked with the SAME pinned jm, so the example cannot silently document a jm
# version doppler is not on.
	cd $(DOWNSTREAM_DIR) && $(UV) run --project $(CURDIR) \
	    python $(CURDIR)/scripts/check_jm_status.py

# One definition of "code", used by BOTH questions below — and by
# `issue-link-check`, which asks a third question of the same branch. Splitting
# it was how the halves would drift: a path added to one and not the others
# leaves a gate that is honest about a file the rest have never heard of.
CHANGELOG_CODE_PATHS = src native objects ffi

# The base a BRANCH is measured against. Overridden in CI, where a
# `pull_request` checkout has no local `main` to compare with — see ci.yml.
CHANGELOG_BASE ?= origin/main

# A branch that changes code must SAY what it closes, or say it closes
# nothing. GitHub only closes an issue when a closing keyword reaches the
# default branch, and a commit message carries it there either way doppler
# merges: a rebase keeps each commit, and a squash commit's body is the
# branch's commit messages (repo setting squash_merge_commit_message:
# COMMIT_MESSAGES, measured 2026-09-14). This
# asks whether any branch used one, because nothing did: c0e0e615 gated the
# generated C API tree, which IS #714, and left it open for a day. The same
# triage found #663/#664/#665 fixed-and-open on PR #717. An open count that
# includes finished work is a backlog nobody can plan from.
#
# `No-issue:` passes, deliberately. Most branches close nothing, and a gate
# that demanded an issue number from a re-vendor would argue with its author —
# the failure mode changelog-check's own comment warns about. Silence is the
# only rejected answer, because silence cannot be told apart from a closure
# nobody wrote down.
#
# Logic in the script rather than inline so the gate's own test can drive it
# over seeded messages instead of fabricating a scratch repository.
# bootstrap.toml's `cmd` sections are run verbatim by install-deps, so two
# failures go unseen elsewhere: just-runit's TOML reader cutting a string at
# its first `]`, and [clang-rt.apt] reporting a real failure (no network, no
# sudo, no clang) as a bundled runtime. The script refuses both, running that
# command against stubbed apt for every case it must tell apart.
bootstrap-cmd-check: ## bootstrap.toml cmds are reader-safe; clang-rt.apt, nats and bench.apt run against stubs
	@$(UV) run python scripts/check_bootstrap_cmd.py

# Every [tools.*] source just-runit's `install` fetches must exist (#3869):
# the root gives one only to install-deps (jm comes from the dev group), and
# the downstream-jm example's are the pinned jm template's, or named in the
# script's shrink-only ALLOWED table with their upstream issue.
bootstrap-tools-check: ## bootstrap.toml [tools.*] sources: root install-deps only, example as the pinned jm writes
	@$(UV) run python scripts/check_bootstrap_tools.py

issue-link-check: ## A branch changing code must declare Closes #N or No-issue:
	@PY3="$(PY3)" ISSUE_BASE=$(CHANGELOG_BASE) ISSUE_BASE_NAME=CHANGELOG_BASE \
	    ISSUE_CODE_PATHS="$(CHANGELOG_CODE_PATHS)" \
	    ./scripts/issue-link-check.sh

# `changelog-check` asks TWO questions, folded into one target rather than
# split into two, because they share the code-path definition above and a
# second target would be a second place to keep it right.
#
#   1. PER BRANCH — did THIS branch change code without touching CHANGELOG.md?
#   2. PER REPO   — has code shipped since the last tag with [Unreleased] empty?
#
# Question 1 is the one that matters, and it is new. The repo-state question
# alone goes INERT the moment a single entry exists, so every branch after the
# first passes for free: #700 shipped a public C API — a whole EMA primitive —
# with no entry at all, straight through this target, and #705 is that hole.
# The 0.58.0 bump on `chore/jm-0.58.0` would have gone the same way this week.
# A question about what this branch did cannot be satisfied by somebody else's
# earlier commit, which is exactly the property the repo-state question lacks.
#
# The design is lifted from just-buildit/just-makeit#956, which cites #705 by
# URL as its motivating case; jm hit the same thing from the other side, having
# assembled a seven-PR release in which not one PR wrote an entry. jm keeps it
# in `local.mk`; doppler has no `local.mk`, and this target already lived here.
#
# TOUCHING the file is the bar, not growing a particular section. A refactor
# that genuinely warrants no user-facing note is one honest line from passing,
# and a gate that tries to judge which changes *deserve* an entry is a gate
# that argues with its author.
#
# INERT on main by construction: HEAD is an ancestor of the base there, so the
# range is empty and question 1 has nothing to judge. It only has an opinion on
# a branch that is ahead.
#
# The RELEASE PR is the one legitimate empty [Unreleased]: promotion moves every
# entry into `## [X.Y.Z]`, so the notes exist, just not under [Unreleased]. That
# exemption is narrow on purpose — the version must HAVE a section AND its tag
# must NOT exist yet, which is what stops it becoming permanent. It applies to
# question 2 only; a release PR still touches CHANGELOG.md, so question 1 needs
# no exemption at all.
changelog-assemble: ## Promote changelog.d/ fragments ([Unreleased], or VERSION=x.y.z)
	@$(UV) run python scripts/changelog-assemble.py \
	    $(if $(VERSION),--version $(VERSION))
# Stage what it just did. The fragments are DELETED in the worktree but still
# tracked, so the next `make lint` hands mdformat a list of paths that no
# longer exist and fails on a step that succeeded. Cutting v0.44.0 that cost a
# confused detour; the fix is one line here rather than a sentence in the
# runbook that the next releaser reads after hitting it.
	@git add -A changelog.d CHANGELOG.md

changelog-assembled-check: ## Fail if any fragment is still unassembled
	@$(UV) run python scripts/changelog-assemble.py --check

# The execution home this check did not have. It was named in LOCAL_TARGETS --
# which is the .PHONY/help list -- and in NOTHING else: not GATES_DEPS, not
# lint, no CI job. A gate that runs nowhere reports no findings because it
# never looks, and this repo has now found that shape three times.
#
# `lint` is the wrong home for it: a feature branch legitimately carries
# unassembled fragments, so it would be red on every PR and get deleted. The
# only moment the question means anything is the one irreversible one --
# `tag-release` pushes the tag, the tag starts the release workflow, and
# `github-release` publishes whatever CHANGELOG.md says. Cutting today with
# 62 fragments outstanding would have published 5 entries out of 67.
#
# A prerequisite rather than an edit to standard.mk: tag-release is vendored,
# and a private copy of an upstream target is how the two drift.
tag-release: changelog-assembled-check

# The other two "regenerate it if it changed since the last release" steps --
# release.md §2 (gallery plots) and §2b (published benchmarks) -- which
# nothing checked. Same home and the same argument as the line above: a
# feature branch legitimately changes a gallery script without re-rendering
# its plot, so `lint` would be red on every PR and get deleted. The tag is
# the one moment the question means anything, and the one that cannot be
# taken back.
#
# DIFF-based, never regenerate-and-compare. A gallery PNG is not guaranteed
# byte-stable across a re-render, so a gate that re-rendered and diffed would
# flap -- and a flapping gate gets disabled, taking the real signal with it.
#
# GALLERY_SCRIPTS is passed IN rather than restated in the script: a second
# list is one that can disagree with the first. GALLERY_CHARACTERIZATIONS goes
# with it: its plot lands in docs/assets/ like the scripts' do, and only a
# full `make gallery` renders it (#2058), so a changed subject is a stale plot
# by the same test.
release-freshness-check: ## VERSION=x.y.z — refuse a tag with stale plots or benchmarks
ifndef VERSION
	@echo "usage: make release-freshness-check VERSION=<x.y.z>"; exit 1
endif
	@$(UV) run python scripts/check_release_freshness.py \
	    --version $(VERSION) \
	    $(foreach c,$(GALLERY_CHARACTERIZATIONS),\
	        --plot $(c)=$(GALLERY_CHARACTERIZATION_PLOT)) \
	    $(GALLERY_SCRIPTS) $(GALLERY_CHARACTERIZATIONS)

tag-release: release-freshness-check

# Sized against what would actually be PUBLISHED, not what CHANGELOG.md holds:
# a version section may carry a `### Highlights` block, and release-notes.sh
# publishes that instead when the whole section will not fit. The same number
# doubles as the release-cadence signal -- deferring a release is what makes it
# grow -- so there is no separate "days since the last tag" rule to drift out
# of step with this one. It runs here rather than at tag time because
# `github-release` needs `publish-python`: at tag time the version is already
# on PyPI and PyPI refuses a re-upload.
# The release PR in ONE command. `release-branch` (vendored) branches off
# RELEASE_BASE, origin/main unless the data measured for the release is on a
# branch of its own, and bumps the five version sites; everything after it used to be
# six hand steps in the runbook, and the hand steps are the ones that rot --
# the comparison links were hand-written until 0.43.0, 0.43.1 and 0.43.2 all
# shipped without them and nothing checked (#996).
#
# `release-notes-size-check` runs HERE, before the PR, because this is the
# last place its answer can still be acted on: after the tag, publish-python
# has already written to PyPI and that version can never be re-uploaded.
#
# Deliberately NOT lifted into the vendored standard.mk: it chains
# `changelog-assemble`, which is doppler's own. If a second repo grows the
# same shape, that is the moment to promote it to canonical -- not before,
# and never as a private copy of something that already lives there.
#
# Every tree-only gate `tag-release` will ask, asked HERE, in the order in
# which it can still be acted on -- so a merged, green release commit goes
# through `make ship` without a surprise at the one irreversible step:
#
# - freshness FIRST, before a branch exists (it refused v0.51.1 at the tag),
#   and AGAIN on the release commit, before the push: the check reads
#   HEAD, and only the commit carries the bump, so the first answer is about
#   main and the second is the one `make ship` will get (#3813);
# - the projected size and entry-length check BEFORE assembly: it reads
#   [Unreleased] and the fragments, which assembly empties -- run after it,
#   as it used to be, it measured nothing ("0 entries" for v0.52.0, #1400);
# - after assembly, the RENDERED body, produced by the script release.yml
#   publishes with, plus the assembled and version checks tag-release runs.
release-pr: ## VERSION=x.y.z [RELEASE_BASE=bench/vx.y.z] — branch, bump, assemble, open the release PR
ifndef VERSION
	@echo "usage: make release-pr VERSION=<x.y.z>"; exit 1
endif
	@$(MAKE) release-freshness-check VERSION=$(VERSION)
	@$(MAKE) release-notes-size-check
	@$(MAKE) release-branch VERSION=$(VERSION)
	@$(MAKE) changelog-assemble VERSION=$(VERSION)
	@$(MAKE) docs-relink
	@$(MAKE) version-check VERSION=$(VERSION)
	@$(MAKE) changelog-assembled-check
	@$(MAKE) release-notes-body-check VERSION=$(VERSION)
	git commit -a -m "chore: release v$(VERSION)" -m "No-issue:"
	@$(MAKE) release-freshness-check VERSION=$(VERSION)
	git push -u origin HEAD
	gh pr create --fill --title "chore: release v$(VERSION)"
	@echo ""
	@echo "Merge once \`CI passed\` is green, then:"
	@echo "  git checkout main && git pull && make ship VERSION=$(VERSION)"

release-notes-size-check: ## Fail if the release notes would exceed GitHub's cap
	@$(UV) run python scripts/check_release_notes_size.py

# The body release.yml will actually publish -- rendered by release-notes.sh,
# not re-derived from CHANGELOG.md -- sized against GitHub's cap. This is the
# check that still means something once the fragments are assembled.
release-notes-body-check: ## VERSION=x.y.z — size the rendered release body
ifndef VERSION
	@echo "usage: make release-notes-body-check VERSION=<x.y.z>"; exit 1
endif
	@t=$$(mktemp); trap 'rm -f "$$t"' EXIT; \
	 scripts/release-notes.sh "$(VERSION)" > "$$t" \
	 && $(UV) run python scripts/check_release_notes_size.py --body-file "$$t"

changelog-check: ## A branch changing code must add a changelog entry
	@base=$$($(PY3) scripts/_gitbase.py branch-base --gate changelog-check \
	    --var CHANGELOG_BASE $(CHANGELOG_BASE)) || exit 1; \
	files=$$(git diff --name-only "$$base"..HEAD); \
	if [ -z "$$files" ]; then \
	  ./scripts/uncommitted-code-guard.sh --inert changelog-check $(CHANGELOG_CODE_PATHS) \
	    || exit 1; \
	  echo "changelog-check: no commits ahead of $(CHANGELOG_BASE) — branch check inert"; \
	else \
	  ./scripts/uncommitted-code-guard.sh changelog-check $(CHANGELOG_CODE_PATHS); \
	  ./scripts/changelog-fragment-guard.sh "$$base" || exit 1; \
	  pat=$$(printf '%s\n' $(CHANGELOG_CODE_PATHS) | sed 's|.*|^&/|' | paste -sd'|'); \
	  code=$$(printf '%s\n' "$$files" | grep -E "$$pat" || true); \
	  if [ -z "$$code" ]; then \
	    echo "changelog-check: no code changes on this branch"; \
	  elif printf '%s\n' "$$files" | grep -qE '^(CHANGELOG\.md|changelog\.d/.+\.md)$$'; then \
	    echo "changelog-check: $$(printf '%s\n' "$$code" | grep -c .) code file(s) on this branch, changelog touched — OK"; \
	  else \
	    echo "changelog-check: this branch changes code and says nothing — FAIL"; \
	    printf '%s\n' "$$code" | sed 's/^/  /' | head -20; \
	    echo ""; \
	    echo "  Write ONE FILE naming what changed, so the release is a"; \
	    echo "  promotion rather than an archaeology exercise:"; \
	    echo ""; \
	    echo "    changelog.d/<added|changed|fixed|removed|breaking>/<slug>.md"; \
	    echo ""; \
	    echo "  The directory IS the section heading; the content is the"; \
	    echo "  entry, starting with '- '. See changelog.d/README.md for why"; \
	    echo "  it is a file and not a line in CHANGELOG.md."; \
	    echo "  A purely internal change still gets one honest entry."; \
	    exit 1; \
	  fi; \
	fi; \
	t=$$(git describe --tags --abbrev=0 2>/dev/null || true); \
	n=$$(git log --oneline $${t:+$$t..}HEAD -- $(CHANGELOG_CODE_PATHS) 2>/dev/null | wc -l); \
	e=$$(awk '/^## \[Unreleased\]/{f=1;next} f&&/^## /{exit} f' CHANGELOG.md \
	     | grep -c '^- ' || true); \
	frag=$$(find changelog.d -mindepth 2 -name '*.md' 2>/dev/null | wc -l); \
	e=$$((e + frag)); \
	v=$$(awk -F'"' '/^version = /{print $$2; exit}' pyproject.toml); \
	if [ "$$n" -gt 0 ] && [ "$$e" -eq 0 ] \
	   && grep -q "^## \[$$v\]" CHANGELOG.md \
	   && ! git rev-parse -q --verify "refs/tags/v$$v" >/dev/null 2>&1; then \
	  echo "changelog-check: release PR for $$v — notes are promoted into [$$v], v$$v not yet tagged — OK"; \
	  exit 0; \
	fi; \
	if [ "$$n" -gt 0 ] && [ "$$e" -eq 0 ]; then \
	  echo "changelog-check: $$n code commit(s) since $${t:-repo start}, [Unreleased] is empty and changelog.d/ holds nothing — FAIL"; \
	  exit 1; \
	fi; \
	echo "changelog-check: $$e entry/entries ($$frag unassembled) for $$n code commit(s) since $${t:-repo start}"

# The doxygen gate proper. Split out so doxygen-check's Docker branch can
# re-enter it with the pinned doxygen on PATH. Writes NOTHING into the tree:
# the container mounts the repo read-only, so the generated XML/HTML and the
# log go to a scratch dir. A gate that mutates the tree it checks is a bug.
# Each pass reads doxygen's exit status as well as its log: a doxygen that
# dies (a crash, an OOM kill) writes no warnings, and silence is not a pass.
doxygen-warn-gate: ## The doxygen warning gate proper (re-entered in Docker)
	@out=$$(mktemp -d); \
	{ cat Doxyfile; \
	  echo "OUTPUT_DIRECTORY=$$out"; \
	  echo "WARN_LOGFILE="; } | doxygen - > $$out/stdout.log 2>&1 \
	  || { cat $$out/stdout.log; \
	       echo "doxygen-check: doxygen exited non-zero — FAIL"; \
	       rm -rf $$out; exit 1; }; \
	n=$$(grep -c 'warning:' $$out/stdout.log || true); \
	if [ "$$n" != "0" ]; then \
	  grep 'warning:' $$out/stdout.log; \
	  echo "doxygen-check: $$n warning(s) — FAIL"; rm -rf $$out; exit 1; \
	fi; \
	{ cat Doxyfile; \
	  printf '%s\n' $(DOXYGEN_COVERAGE_OVERRIDES); \
	  echo "EXCLUDE_PATTERNS += $(DOXYGEN_COVERAGE_EXCLUDE)"; \
	  echo "OUTPUT_DIRECTORY=$$out/coverage"; \
	  echo "WARN_LOGFILE="; } | doxygen - > $$out/coverage.log 2>&1 \
	  || { cat $$out/coverage.log; \
	       echo "doxygen-check: doxygen exited non-zero in the coverage pass — FAIL"; \
	       rm -rf $$out; exit 1; }; \
	n=$$(grep -c 'warning:' $$out/coverage.log || true); \
	if [ "$$n" != "0" ]; then \
	  grep 'warning:' $$out/coverage.log; \
	  echo "doxygen-check: $$n undocumented header symbol(s) — FAIL"; \
	  echo "  Every struct field, function, @param, @return, macro, typedef"; \
	  echo "  and enum in a header needs a doc comment: jm copies them into"; \
	  echo "  the Python .pyi and __doc__."; \
	  rm -rf $$out; exit 1; \
	fi; \
	rm -rf $$out; \
	echo "doxygen-check: 0 warnings, every header symbol documented"

# ── Examples ─────────────────────────────────────────────────────────────────
# Smoke-test every standalone C example. Excluded (each needs a live NATS peer
# or terminal interaction, not just a broker): transmitter, receiver,
# pipeline_demo, spectrum_analyzer.
EXAMPLE_BIN_DIR := $(BUILD_DIR)/native/examples
STANDALONE_BUILD_DIR := example-projects/standalone/build
DOWNSTREAM_DIR := examples/downstream-jm
# Build trees live under doppler's BUILD_DIR, not inside the example: the
# example is a jm project and `jm status` walks its tree, so a build dir there
# would be scanned on every drift check.
DOWNSTREAM_BUILD_DIR := $(BUILD_DIR)/downstream-jm

# How long a C example may run before it is called hung, s: the number and the
# rule are HANG_S's, in src/doppler/tests/_repo.py.
# It is load-bearing rather than defensive: the failure this gate exists to
# catch is an example nothing runs, and the cheapest way to reintroduce it
# is an example that runs forever -- the gate then hangs instead of failing,
# which reads as "still working" in CI until the job's own ceiling kills it
# and names the wrong thing. A deadline turns that into a FAIL with the
# example's name on it.
C_EXAMPLE_TIMEOUT ?= 1800
C_EXAMPLE_SKIPS   := native/examples/.examples-skip

test-examples-c: build ## Smoke-test every standalone C example
# DISCOVERED, never listed. This used to iterate a hand-written list of nine
# names, so the other four compiled, shipped and were executed by nothing --
# with no reason recorded, nothing failing if a fifth joined them, and
# nothing noticing if one was deleted (gh-863). Opting one out now costs an
# entry in $(C_EXAMPLE_SKIPS) with a mandatory reason, the same contract
# src/doppler/examples/.examples-skip already holds the Python side to.
	@echo "Running C example smoke tests..."
	@bash scripts/smoke-c-examples.sh $(EXAMPLE_BIN_DIR) $(C_EXAMPLE_TIMEOUT)
# Through the example's own Makefile, for the reason burst-pipeline-check
# gives: its README tells a reader to run `make DOPPLER_BUILD_DIR=... run`, so
# that is the command this has to prove still works. Quiet on success, the
# real configure/compiler/linker error on failure: this step printed only
# FAIL when glibc 2.28 could not resolve pthread_once (doppler#2328), and the
# cause had to be reconstructed from source.
	@echo "Building standalone example..."
	@mkdir -p $(STANDALONE_BUILD_DIR)
	@printf "  %-24s" "awgn_example"; \
	if $(MAKE) --no-print-directory -C example-projects/standalone \
	       BUILD_DIR=$(abspath $(STANDALONE_BUILD_DIR)) \
	       DOPPLER_BUILD_DIR=$(abspath $(BUILD_DIR)) run \
	       > $(abspath $(STANDALONE_BUILD_DIR))/awgn_example.log 2>&1; then \
	    echo "PASS"; \
	else \
	    echo "FAIL"; cat $(abspath $(STANDALONE_BUILD_DIR))/awgn_example.log; \
	    exit 1; \
	fi
	@$(MAKE) --no-print-directory test-example-downstream
	@echo "All C example smoke tests passed."

# The downstream just-makeit project built the way a real consumer builds it:
# `find_package(doppler)` against this build tree, linking libdoppler.a. Its
# own CTest suite writes captures with doppler's writer and reads them back
# through the façade, so it exercises the whole consume-doppler path.
#
# BUILD_PYTHON=OFF deliberately: this runs inside test-examples-c, which CI
# also runs in the debian:buster-slim glibc container where there is no Python
# and no NumPy. Keeping the C half Python-free means "can a downstream link
# libdoppler.a" gets answered on ubuntu, macOS AND glibc 2.28.
test-example-downstream: build ## Build the downstream jm example (C only)
	@echo "Building downstream jm example (C only, links libdoppler.a)..."
# Output is captured rather than discarded: a gate that hides why it failed
# costs a whole CI round-trip to diagnose, which this one did on its first
# macOS run. Quiet on success, the real compiler/linker error on failure.
	@cmake -B $(DOWNSTREAM_BUILD_DIR) $(DOWNSTREAM_DIR) \
	    -Ddoppler_DIR=$(abspath $(BUILD_DIR)) \
	    -DBUILD_PYTHON=OFF \
	    -DCMAKE_BUILD_TYPE=Release \
	    > $(DOWNSTREAM_BUILD_DIR).log 2>&1 \
	    || { echo "  configure FAILED"; cat $(DOWNSTREAM_BUILD_DIR).log; exit 1; }
	@cmake --build $(DOWNSTREAM_BUILD_DIR) --parallel $(NPROC) \
	    > $(DOWNSTREAM_BUILD_DIR).log 2>&1 \
	    || { echo "  build FAILED"; cat $(DOWNSTREAM_BUILD_DIR).log; exit 1; }
	@printf "  %-24s" "downstream-jm"; \
	if $(CTEST) --test-dir $(DOWNSTREAM_BUILD_DIR) > /dev/null 2>&1; then \
	    echo "PASS"; \
	else \
	    echo "FAIL"; \
	    $(CTEST) --test-dir $(DOWNSTREAM_BUILD_DIR) --output-on-failure; \
	    exit 1; \
	fi

# ── The release-path gates ───────────────────────────────────────────────────
# These guard what users actually download. They ran only inside release.yml,
# so they could not be rehearsed: the first time you learn a release gate is
# wrong is while a release is failing. Each is now a target, and each was run
# for real against v0.40.0 before being wired in.

WHEEL_DIR ?= dist

# A distributed wheel must run on any CPU of its arch. `-march=native` on the
# build host sprays AVX2/AVX-512 across every function and SIGILLs on older
# hardware -- doppler 0.5.1 shipped exactly that bug. Wide SIMD is legitimate
# ONLY inside runtime-dispatched functions, which carry the ISA in their name
# and sit behind a __builtin_cpu_supports() check.
#
# One target, not two: the x86 and aarch64 scans were separate CI steps with
# separate `if:` conditions, but they differ only in the register pattern and
# the allowed function-name substring. Detecting the arch here deletes the
# duplication and the condition with it.
wheel-check: ## Verify built wheels carry no -march/-mcpu=native SIMD leak
	@arch="$$(uname -m)"; \
	 case "$$arch" in \
	   x86_64)  pat='%zmm[0-9]|%ymm[0-9]';        ok='avx512'; isa='AVX2/AVX-512';; \
	   aarch64|arm64) pat='[ ,](z[0-9]+\.[bhsdq]|p[0-9]+/[mz])'; ok='sve'; isa='SVE';; \
	   *) echo "wheel-check: no SIMD-leak pattern for $$arch — skipping"; exit 0;; \
	 esac; \
	 ls $(WHEEL_DIR)/*.whl > /dev/null 2>&1 \
	   || { echo "wheel-check: no wheel in $(WHEEL_DIR)/ — run 'make wheel'"; exit 1; }; \
	 fail=0; tmp="$$(mktemp -d)"; \
	 for whl in $(WHEEL_DIR)/*.whl; do \
	     unzip -q -o "$$whl" -d "$$tmp/x"; \
	     find "$$tmp/x" \( -name '*.cpython-*.so' \
	           -o -path '*/wfm/_bin/wfmgen' \) > "$$tmp/solist"; \
	     while IFS= read -r so; do \
	         bad=$$(objdump -d "$$so" 2>/dev/null | awk -v pat="$$pat" -v ok="$$ok" ' \
	           /^[0-9a-f]+ <.*>:/ { fn=$$2; gsub(/[<>:]/, "", fn) } \
	           $$0 ~ pat { if (fn !~ ok) { print fn; exit } }'); \
	         if [ -n "$$bad" ]; then \
	             echo "  FAIL $$(basename $$whl): $$(basename $$so) has $$isa in"; \
	             echo "       non-dispatched function '$$bad' (built with -native?)"; \
	             fail=1; \
	         fi; \
	     done < "$$tmp/solist"; \
	     rm -rf "$$tmp/x"; \
	 done; \
	 rm -rf "$$tmp"; \
	 if [ "$$fail" -ne 0 ]; then \
	     echo "wheel-check: refusing a non-portable wheel — build without -DDOPPLER_NATIVE"; \
	     exit 1; \
	 fi; \
	 echo "wheel-check: portable — $$isa only in runtime-dispatched *$$ok* functions"

# The PRE-publish face of tests/install/wheel-smoke.sh: install the wheel this
# build produced into a throwaway venv and run the e2e from a clean cwd.
# `release-smoke-pypi` below is the post-publish face — the SAME script, because
# the only thing that differs is where the wheel comes from, and a second copy
# would drift from this one the first time either side is fixed.
#
# The venv/PATH and clean-cwd reasoning that used to live here is now in the
# script's header, next to the code it constrains.
wheel-smoke: ## Install the built wheel in a temp venv and run the e2e
	bash tests/install/wheel-smoke.sh --wheel-dir "$(WHEEL_DIR)"

# The published C tarball, fetched and exercised the way a consumer would.
# Runnable against any released version, which is what makes it rehearsable:
# `make release-smoke VERSION=0.40.0` after a release, or before touching the
# script.
release-smoke: ## Smoke-test a PUBLISHED C tarball (VERSION=x.y.z)
ifndef VERSION
	@echo "usage: make release-smoke VERSION=<x.y.z>"; exit 1
endif
	C_PLATFORM=$(C_PLATFORM) bash tests/install/release-smoke.sh "$(VERSION)"

# The published WHEEL, installed from PyPI the way a user gets it — the
# post-publish twin of `release-smoke` above, and the one thing `wheel-smoke`
# cannot do: that installs a local file, so until this nothing in a release
# ever exercised the index (#1347). `release-watch.sh` queries the PyPI
# metadata endpoint, which says a version is LISTED, not that it installs.
# Rehearsable against any released version, which is what makes it testable
# before a tag exists: `make release-smoke-pypi VERSION=0.49.0`.
#
# SMOKE_PYTHON=3.N installs into a venv on that Python, so the wheel pip picks
# is that Python's (doppler#1817: the cp313/cp314 win_amd64 wheels shipped
# uninstallable while the smoke only ever ran cp312). Empty, the venv takes
# whatever Python uv finds, as before.
SMOKE_PYTHON ?=
release-smoke-pypi: ## Smoke-test the PUBLISHED wheel from PyPI (VERSION=x.y.z [SMOKE_PYTHON=3.N])
ifndef VERSION
	@echo "usage: make release-smoke-pypi VERSION=<x.y.z> [SMOKE_PYTHON=3.N]"; exit 1
endif
	bash tests/install/wheel-smoke.sh --pypi "$(VERSION)" \
	    $(if $(SMOKE_PYTHON),--python "$(SMOKE_PYTHON)")

# Every wheel's filename must be one pip would install (doppler#1817): parsed
# by packaging's parse_wheel_filename, and at least one of its tags among
# cpython_tags() for its OWN Python and platform. v0.60.0 and v0.61.0 shipped
# `cp313-cpwin_amd64-win_amd64`, which pip skips for the sdist. Two faces, one
# script: WHEELS= is the built dist/ that release.yml checks before
# publish-python, VERSION= is what PyPI and the GitHub Release now serve.
# A wheel given as a file is opened too: every extension module in it must be
# for the wheel's own Python and platform (#3922).
# --no-install-project: neither check has a reason to build the extension.
WHEEL_TAGS = $(UV) sync -q --group dev --no-install-project && \
             $(UV) run --no-sync python scripts/check_wheel_tags.py

#
# With VERSION= the wheels must also be the WHOLE set, by name: every Python
# and platform of scripts/python_versions.py's wheel_set, and nothing else.
#
# Without WHEELS= it judges one it builds (JUDGE_WHEEL). WHEELS= given empty is
# red: a glob that found nothing.
check-wheel-tags: ## WHEELS="dist/*.whl" [VERSION=x.y.z] — refuse a wheel pip would never install or with another Python's modules in it, or a set with one missing (default: build one and check it)
ifeq ($(origin WHEELS),undefined)
	@test -z '$(VERSION)' || { \
	    echo "check-wheel-tags: VERSION= needs the whole set in WHEELS="; exit 2; }
	@$(JUDGE_WHEEL); \
	$(WHEEL_TAGS) $$out/*.whl
else
	@$(WHEEL_TAGS) $(if $(VERSION),--expect "$(VERSION)") $(WHEELS)
endif

release-wheel-tags: ## VERSION=x.y.z — the same check, whole set included, on the PUBLISHED wheels
ifndef VERSION
	@echo "usage: make release-wheel-tags VERSION=<x.y.z>"; exit 1
endif
	@$(WHEEL_TAGS) --expect $(VERSION) --pypi doppler-dsp $(VERSION) \
	    --release doppler-dsp/doppler v$(VERSION)

# The vendor gate. vendor/components.toml is the one declaration of every
# vendored component; this proves its directories, license texts, headers and
# build files agree with it, and that THIRD_PARTY_NOTICES is what it renders.
# Design and why: docs/design/third-party-notices.md.
vendor-notices-check: ## Gate: vendor/components.toml agrees with vendor/ and THIRD_PARTY_NOTICES
	@$(UV) sync -q --group dev --no-install-project && \
	 $(UV) run --no-sync python scripts/vendor_notices.py --check

vendor-notices-write: ## Regenerate THIRD_PARTY_NOTICES from vendor/components.toml
	@$(UV) sync -q --group dev --no-install-project && \
	 $(UV) run --no-sync python scripts/vendor_notices.py --write

# The built-artifact license check: the License-Expression, the License-File
# names and the files they name, read from what the build produced. A wheel
# and an sdist are checked alike.
#
# Without WHEELS= and SDIST= it judges one of each that it builds, and not
# dist/: a wheel an earlier build left there is not what this tree makes. The
# release and CI name their artifacts. Either one given empty is red.
ARTIFACT_LICENSES = $(UV) sync -q --group dev --no-install-project && \
                    $(UV) run --no-sync python scripts/check_artifact_licenses.py \
                    --notices THIRD_PARTY_NOTICES
check-artifact-licenses: ## WHEELS="dist/*.whl" SDIST="dist/*.tar.gz" — license metadata of built artifacts (default: build one of each and check them)
ifeq ($(origin WHEELS) $(origin SDIST),undefined undefined)
	@$(JUDGE_WHEEL); \
	$(SDIST_CMD) --out-dir $$out || { \
	    echo "$@: the sdist build failed"; exit 1; }; \
	$(ARTIFACT_LICENSES) $$out/*.whl $$out/*.tar.gz
else
	@$(foreach v,WHEELS SDIST,$(if $(filter undefined,$(origin $v)),,\
	    test -n '$(strip $($v))' || { echo "$@: $v= names no file"; exit 1; };)) \
	$(ARTIFACT_LICENSES) $(WHEELS) $(SDIST)
endif

# ── The binary-hygiene gates ─────────────────────────────────────────────────
# These inspect what the build actually produced, and each one exists because
# the property it checks is invisible in source and expensive to discover late:
# a wheel that SIGILLs on a user's CPU, a C library that drags in libstdc++, an
# archive a downstream cannot link. They were inline CI steps, so none could be
# run before pushing.

# Linux-only: both inspect ELF with objdump/nm/ldd. The link smoke below is
# the cross-platform one.
# Per-sample bodies that must inline into their callers. Each is reached once
# per input sample; left a function of its own, its call is the cost. v0.88.0
# shipped rc_push_impl out of line and the M-PSK receiver ran 17% slower
# (doppler#3544). It is marked JM_FORCEINLINE; this holds the mark, and
# HOT_INLINE_SEEN, its public caller, must be in the archive, so a
# missing or unreadable archive fails rather than reading as clean.
HOT_INLINE_RE := rc_push_impl
HOT_INLINE_SEEN := dp_RateConverter_execute_ctrl_push_tap

abi-check: ## Verify the built libraries are portable and C++-free (Linux)
	@fail=0; \
	 echo "=== portable SIMD (no leaked AVX2/AVX-512) ==="; \
	 bad=$$(objdump -d $(BUILD_DIR)/libdoppler.so 2>/dev/null | awk ' \
	   /^[0-9a-f]+ <.*>:/ { fn=$$2; gsub(/[<>:]/, "", fn) } \
	   /%zmm[0-9]|%ymm[0-9]/ { if (fn !~ /avx512/) { print fn; exit } }'); \
	 if [ -n "$$bad" ]; then \
	     echo "  FAIL: wide SIMD in non-dispatched function '$$bad' —"; \
	     echo "        a wide-SIMD flag leaked into the default build?"; \
	     fail=1; \
	 else echo "  OK — wide SIMD only in runtime-dispatched *avx512* functions."; fi; \
	 echo "=== C++-free (no libstdc++ / CXXABI anywhere) ==="; \
	 pat='GLIBCXX_|CXXABI_|std::|operator new|operator delete'; \
	 bad=$$(nm -CD $(BUILD_DIR)/libdoppler.so 2>/dev/null | grep -E "$$pat" || true); \
	 bad="$$bad$$(nm -C $(BUILD_DIR)/libdoppler.a 2>/dev/null | grep -E "$$pat" || true)"; \
	 bad="$$bad$$(nm -CD $(BUILD_DIR)/libdoppler_stream.so 2>/dev/null | grep -E "$$pat" || true)"; \
	 bad="$$bad$$(nm -C $(BUILD_DIR)/libdoppler_stream.a 2>/dev/null | grep -E "$$pat" || true)"; \
	 bad="$$bad$$(nm -CD $(BUILD_DIR)/libdoppler_console.so 2>/dev/null | grep -E "$$pat" || true)"; \
	 bad="$$bad$$(nm -C $(BUILD_DIR)/libdoppler_console.a 2>/dev/null | grep -E "$$pat" || true)"; \
	 if [ -n "$$bad" ]; then \
	     echo "  FAIL: doppler references the C++ runtime — the build must be pure C:"; \
	     echo "$$bad" | head -20; fail=1; \
	 elif ldd $(BUILD_DIR)/libdoppler.so 2>/dev/null | grep -qi 'libstdc++' \
	   || ldd $(BUILD_DIR)/libdoppler_stream.so 2>/dev/null | grep -qi 'libstdc++' \
	   || ldd $(BUILD_DIR)/libdoppler_console.so 2>/dev/null | grep -qi 'libstdc++'; then \
	     echo "  FAIL: a dynamic libstdc++ dependency"; fail=1; \
	 else echo "  OK — C++-free everywhere; links -lm only."; fi; \
	 echo "=== per-sample bodies inlined (doppler#3544) ==="; \
	 syms=$$(nm $(BUILD_DIR)/libdoppler.a 2>/dev/null) \
	     || { echo "  FAIL: nm could not read $(BUILD_DIR)/libdoppler.a"; syms=; fail=1; }; \
	 if ! printf "%s\n" "$$syms" \
	      | grep -q -E ' T $(HOT_INLINE_SEEN)$$'; then \
	     echo "  FAIL: no $(HOT_INLINE_SEEN) in the archive, so the check saw nothing"; \
	     fail=1; \
	 else \
	     bad=$$(printf "%s\n" "$$syms" \
	           | awk '$$2 ~ /^[tT]$$/ {print $$3}' \
	           | grep -E '^($(HOT_INLINE_RE))(\.|$$)' | sort -u || true); \
	     if [ -n "$$bad" ]; then \
	         echo "  FAIL: a per-sample body is a function of its own:" $$bad; \
	         echo "        a call per input sample cost the M-PSK receiver 17%"; \
	         fail=1; \
	     else echo "  OK — the per-sample push body is inlined into its callers."; fi; \
	 fi; \
	 echo "=== versioned SONAME (libdoppler.so.MAJOR.MINOR, doppler#1407) ==="; \
	 want=$$($(VERSION_SITES_CMD) --read CMakeLists.txt | cut -d. -f1,2); \
	 for lib in libdoppler libdoppler_stream libdoppler_console; do \
	     got=$$(readelf -d $(BUILD_DIR)/$$lib.so 2>/dev/null \
	            | sed -n 's/.*(SONAME).*\[\(.*\)\]/\1/p'); \
	     if [ "$$got" = "$$lib.so.$$want" ]; then echo "  OK — $$got"; \
	     else echo "  FAIL: $$lib.so has SONAME '$$got', want '$$lib.so.$$want' —"; \
	          echo "        an unversioned SONAME lets an upgrade swap the ABI"; \
	          echo "        under every consumer already linked."; fail=1; fi; \
	 done; \
	 if [ "$$fail" = 0 ]; then echo "abi-check: ALL PASS"; \
	 else echo "abi-check: FAILURES above"; exit 1; fi

# Cross-platform, unlike abi-check: this is the question a downstream actually
# asks — does libdoppler.a link with the two flags the docs name? — and it is
# answered on Linux and macOS both.
# `-lm -lpthread` is the whole documented link line, and it is spelled here
# by hand ON PURPOSE: this target answers what a downstream typing the
# command gets, so taking the flags from pkg-config would make it agree with
# itself rather than with the docs. pthread joined the line when rs.c moved
# to `pthread_once`, which dp_once (doppler#2328) now calls for every lazily
# built table. On glibc >= 2.34 it is folded into libc and omitting it still
# links, which is exactly why a gate that names it is worth having.
# A consumer with its OWN cJSON / nats.c links doppler statically, and doppler
# keeps its own copies (#1565). The archives embed both; before their symbols
# were respelled dp__v_* this failed at the consumer's link -- `multiple
# definition of 'cJSON_Parse'` -- which is exactly what it did when sabotaged
# by reversing the rename on copies of the two archives. POSIX-only, like
# libdoppler_stream (#1575).
#
# And SHARED (doppler#1164): there a clash is no link error at all -- the
# loader binds one cJSON_Parse for the program and both libraries, and before
# the export lists doppler called the consumer's (exit 2, measured).
vendored-collision-check: build ## A consumer with its own cJSON/nats.c still links doppler, static and shared
	@t=$$(mktemp -d); b=$$(cd $(BUILD_DIR) && pwd); \
	 if cc tests/install/vendored-collision/app.c -Inative/inc \
	       -I$(BUILD_DIR)/native/inc $(BUILD_DIR)/libdoppler_stream.a \
	       $(BUILD_DIR)/libdoppler_console.a \
	       $(BUILD_DIR)/libdoppler.a -lm -lpthread -o "$$t/vc" \
	    && "$$t/vc" \
	    && cc tests/install/vendored-collision/app.c -Inative/inc \
	       -I$(BUILD_DIR)/native/inc -L"$$b" -ldoppler_stream -ldoppler_console \
	       -ldoppler \
	       -Wl,-rpath,"$$b" -lm -lpthread -o "$$t/vc-shared" \
	    && "$$t/vc-shared"; then \
	     rm -rf "$$t"; \
	 else \
	     echo "vendored-collision-check: FAIL -- a consumer's own cJSON or" \
	          "nats.c collides with doppler's (see output above)"; \
	     rm -rf "$$t"; exit 1; \
	 fi

link-check: ## Smoke-test that a downstream links libdoppler.a with -lm -lpthread
	@t=$$(mktemp -d); \
	 if cc example-projects/consumer/main.c -Inative/inc -I$(BUILD_DIR)/native/inc \
	       $(BUILD_DIR)/libdoppler.a -lm -lpthread -o "$$t/consumer_smoke" \
	    && ( cd "$$t" && ./consumer_smoke > /dev/null ); then \
	     echo "link-check: OK — libdoppler.a links with -lm -lpthread."; \
	     rm -rf "$$t"; \
	 else \
	     echo "link-check: FAIL — a downstream cannot link libdoppler.a" \
	          "with -lm -lpthread"; \
	     rm -rf "$$t"; exit 1; \
	 fi

# The three documented consumer faces (bare cc / CMake find_package /
# pkg-config), built against a fresh install of THIS build tree and asserted
# to produce identical output. build-three-ways.sh is the SSOT — the docs
# --8<-- include its command regions, and release-smoke.sh runs the same
# script against the PUBLISHED tarball. This target gives CI's per-commit path
# and a local dev the exact same check without waiting for a release.
consumer-faces-check: build ## Build a consumer via cc/CMake/pkg-config, assert identical output and both .pc flavours
	@t=$$(mktemp -d); \
	 $(CMAKE) --install $(BUILD_DIR) --prefix "$$t/pfx" > /dev/null \
	 && bash tests/install/stream-consumer/build-three-ways.sh "$$t/pfx" \
	 && CMAKE=$(CMAKE) bash tests/install/pc-flavours.sh $(BUILD_DIR) "$$t/pfx"; \
	 rc=$$?; rm -rf "$$t"; exit $$rc

# example-projects/burst-pipeline is a directory users are told to COPY, so it
# has to keep building the way they will build it: find_package against an
# install prefix, not this source tree. It runs too, and its checks are real --
# `repeats` against a hand-listed train, the declared SNR recovered from the
# gap and the burst, a cached Plan render byte-identical to a full compose, and
# BLUE round-tripped byte-exact -- so this also catches an API change that
# still compiles.
#
# THROUGH THE EXAMPLE'S OWN MAKEFILE, not a cmake line of our own. Its README
# tells a reader to run `make PREFIX=... run`; a gate that configured CMake
# separately would prove something adjacent to what they are about to type,
# and would keep passing after that Makefile broke. `run` builds both link
# modes -- the static one is where a missing transitive dependency shows up --
# and the static binary's EXISTENCE is asserted here rather than there,
# because the example only NOTES its absence while this gate must fail on it.
burst-pipeline-check: build ## Build+run example-projects/burst-pipeline against an install prefix
	@t=$$(mktemp -d); \
	 $(CMAKE) --install $(BUILD_DIR) --prefix "$$t/pfx" > /dev/null \
	 && $(MAKE) --no-print-directory -C example-projects/burst-pipeline \
	        BUILD_DIR="$$t/b" PREFIX="$$t/pfx" run \
	 && { [ -x "$$t/b/burst_pipeline_static" ] || { \
	        echo "burst-pipeline-check: static target not built"; exit 1; }; }; \
	 rc=$$?; rm -rf "$$t"; \
	 if [ $$rc -eq 0 ]; then echo "burst-pipeline-check: OK — both link modes"; fi; \
	 exit $$rc

# The same shape, for the C++ receiver at the CCSDS 415.1-B-1 point
# (example-projects/rpm-consumer/ccsds-415): every `make` command its
# README shows, as written, against a scratch install
# (tests/install/readme-commands.sh discovers them). Each run checks that
# the receiver locked, that a frame passed its CRC and that the capture is
# complete, and `make plot` runs headless, so a change to the capture format
# that breaks the plotter breaks here. The receiver's own claims, its error
# rate among them, are held by the library's tests, not here. The README's
# table has to be what the program prints
# (tests/install/rpm-consumer-readme.sh). Then a receiver
# that never locks (tests/install/rpm-consumer-unlocked.sh) fails and says
# so. And the capture of a killed run (tests/install/rpm-consumer-cut.sh) is
# refused in a sentence, not plotted.
# It links statically only, as
# from the -devel RPM; the RPM itself is built against on Fedora and EL8 by
# package-linux-smoke.
rpm-consumer-check: build ## Run every README command of example-projects/rpm-consumer/ccsds-415 against an install prefix
	@t=$$(mktemp -d); \
	 $(CMAKE) --install $(BUILD_DIR) --prefix "$$t/pfx" > /dev/null \
	 && BUILD_DIR="$$t/b" PREFIX="$$t/pfx" OUT="$$t/out" \
	    PYTHON="$(DEV_RUN) python" MAKEFLAGS= \
	    bash tests/install/readme-commands.sh \
	        example-projects/rpm-consumer/ccsds-415 \
	 && bash tests/install/rpm-consumer-readme.sh "$$t/b/ccsds415" "$$t/out" \
	        example-projects/rpm-consumer/ccsds-415/README.md \
	 && bash tests/install/rpm-consumer-unlocked.sh "$$t/b/ccsds415" "$$t/out" \
	 && { n=$$(ls "$$t"/out/*.png 2>/dev/null | wc -l); [ "$$n" -eq 2 ] || { \
	        echo "rpm-consumer-check: want 2 plots, got $$n"; exit 1; }; } \
	 && bash tests/install/rpm-consumer-cut.sh "$$t/out" $(DEV_RUN) python; \
	 rc=$$?; rm -rf "$$t"; \
	 if [ $$rc -eq 0 ]; then echo "rpm-consumer-check: OK — every README command ran and checked itself, both carriers plotted, a receiver that never locks fails and says so"; fi; \
	 exit $$rc

# The same shape as burst-pipeline-check, for the RTL-SDR front end the UNO Q
# example demonstrates: install to a scratch prefix, then the example's OWN
# `make PREFIX=... run`, which self-tests in both link modes -- the cu8 bias
# present before the DDC and filtered after it, the tone mixed to DC, the SNR
# the chain's parameters predict. Its failures are real exits, so this is a
# check of U8ToF32 + DDC + PSD composed, not only of the example compiling.
uno-q-check: build ## Build+run example-projects/uno-q against an install prefix
	@t=$$(mktemp -d); \
	 $(CMAKE) --install $(BUILD_DIR) --prefix "$$t/pfx" > /dev/null \
	 && $(MAKE) --no-print-directory -C example-projects/uno-q \
	        BUILD_DIR="$$t/b" PREFIX="$$t/pfx" run \
	 && { [ -x "$$t/b/uno_q_static" ] || { \
	        echo "uno-q-check: static target not built"; exit 1; }; }; \
	 rc=$$?; rm -rf "$$t"; \
	 if [ $$rc -eq 0 ]; then echo "uno-q-check: OK — both link modes"; fi; \
	 exit $$rc

# The uno-q NATS transport, both patterns, through the example's OWN
# `make nats-check` against a scratch install: pub/sub delivers every frame
# of the self-test scene once, and push/pull does too across a deliberate
# consumer stall, each run held to the self-test's checks. Needs the
# JetStream broker `make nats-up` starts; with none it FAILS -- a check that
# could not run has not passed. CI runs it in the job that starts the broker.
uno-q-nats-check: build ## Build+run example-projects/uno-q's NATS transport (needs make nats-up)
	@t=$$(mktemp -d); \
	 $(CMAKE) --install $(BUILD_DIR) --prefix "$$t/pfx" > /dev/null \
	 && $(MAKE) --no-print-directory -C example-projects/uno-q \
	        BUILD_DIR="$$t/b" PREFIX="$$t/pfx" nats-check; \
	 rc=$$?; rm -rf "$$t"; exit $$rc

# The oldest glibc a released ARTIFACT may reference. Pure inspection, and only
# meaningful against a build MADE on that glibc: pointed at a modern distro's
# build it fails on that build's legitimately newer symbols, which is the
# check working, not a bug. `glibc-gate` below supplies the old-glibc input;
# this target is what it (and nothing else now) runs against the result.
#
# It inspects libdoppler.so AND every example binary, because the .so alone was
# not the whole shipped surface. deploy/docker/Dockerfile.examples ships three
# of those binaries (transmitter/receiver/spectrum_analyzer) in the compose
# image, and they had drifted to GLIBC_2.38 — fmod plus the __isoc23_sscanf /
# __isoc23_strtol redirects glibc's own headers apply from 2.38 onward — while
# this gate stayed green, because it only ever opened one file. `glibc-gate`
# was already BUILDING those binaries at the floor and then throwing the
# evidence away. The list is globbed, never enumerated, so a new example is
# covered the moment it builds.
GLIBC_MAX ?= 2.28
GLIBC_EXAMPLE_DIR = $(BUILD_DIR)/native/examples
glibc-check: ## Verify no glibc symbol newer than $(GLIBC_MAX) (needs an old-glibc build)
# Fail-closed on BOTH ways of reading nothing, because "no bad symbols found"
# and "no symbols found" produced the identical green line: pointed at a dir
# with no .so, objdump wrote its error to stderr, $$BAD came back empty and
# this printed ALL SYMBOLS OK. Harmless while a human ran it right after a
# build; a false pass once `glibc-gate` made it a gate in GATES_DEPS. The same
# trap has two more mouths now that the input is a globbed list: an empty glob,
# and a single file in the list that objdump reads nothing from.
	@so=$(BUILD_DIR)/libdoppler.so; \
	 if [ ! -f "$$so" ]; then \
	     echo "glibc-check: no $$so to inspect — build it first," \
	          "or run 'make glibc-gate' to build one on glibc $(GLIBC_MAX)"; \
	     exit 1; \
	 fi; \
	 examples=$$(find $(GLIBC_EXAMPLE_DIR) -maxdepth 1 -type f -perm -u+x \
	             2>/dev/null | sort); \
	 if [ -z "$$examples" ]; then \
	     echo "glibc-check: no example binaries under $(GLIBC_EXAMPLE_DIR) —" \
	          "the compose image ships three of these, so an empty list is a" \
	          "broken build, not a clean run"; \
	     exit 1; \
	 fi; \
	 rc=0; high=; n=0; \
	 for f in "$$so" $$examples; do \
	     n=$$((n + 1)); \
	     seen=$$(objdump -T "$$f" 2>/dev/null \
	             | grep -oP 'GLIBC_\K[0-9.]+' | sort -Vu); \
	     if [ -z "$$seen" ]; then \
	         echo "glibc-check: $$f references no versioned glibc symbol at" \
	              "all — objdump read nothing, so nothing was asserted"; \
	         rc=1; continue; \
	     fi; \
	     bad=$$(printf '%s\n' "$$seen" \
	            | awk -F. -v mx="$(GLIBC_MAX)" \
	                'BEGIN{split(mx,m,".")} $$1 > m[1] || ($$1 == m[1] && $$2 > m[2])'); \
	     if [ -n "$$bad" ]; then \
	         echo "glibc-check: $$f references glibc > $(GLIBC_MAX):" \
	              "$$(printf '%s ' $$bad)"; \
	         rc=1; \
	     fi; \
	     high=$$(printf '%s\n%s\n' "$$high" "$$seen" \
	             | grep -v '^$$' | sort -Vu | tail -1); \
	 done; \
	 [ $$rc -eq 0 ] || exit 1; \
	 echo "glibc-check: all glibc symbols <= $(GLIBC_MAX) across $$n files" \
	      "(highest: $$high)"

# The missing half: a way to PRODUCE an old-glibc build anywhere. Without it
# the floor was answerable only by pushing and reading CI, and `glibc-check`
# sat in GATES_DEPS as a gate no dev box could pass — so the fix is to supply
# the input, never to weaken the assertion above.
#
# Its own build dir, deliberately. Sharing $(BUILD_DIR) would leave a
# Buster-compiled CMake cache in the dev's tree, and the next local
# `cmake -B build` aborts on the changed compiler. STANDALONE_BUILD_DIR is
# overridden for exactly the same reason: it is the one path reached by
# `test-examples` that is not already derived from BUILD_DIR.
#
# `test-examples` runs here because it is the half of CI's old job that
# proves the artifact WORKS under glibc $(GLIBC_MAX), not merely that its
# symbol table looks right — dropping it would quietly shrink coverage.
#
# The image is a toolchain, not a product: no source baked in, checkout
# bind-mounted, nothing published. That is why this `docker build` sits here
# beside the gate it feeds rather than in the container-images section, whose
# rule is about the images doppler SHIPS.
GLIBC_BUILD_DIR  ?= build-glibc228
GLIBC_IMAGE      ?= $(DOCKER_IMAGE)-glibc228:$(DOCKER_TAG)
GLIBC_DOCKERFILE := deploy/docker/Dockerfile.glibc228

# The toolchain image is its own target because it now has TWO consumers:
# this gate, and `docker-stream`, which compiles the compose image's three
# streaming binaries at the floor rather than on the modern builder. Inlining
# the `docker build` in both would be two definitions of "glibc $(GLIBC_MAX)"
# free to drift — the exact thing Dockerfile.glibc228's own header says moving
# it out of ci.yml was meant to stop.
glibc-image: ## Build the glibc $(GLIBC_MAX) toolchain image (shared: glibc-gate, docker-stream)
	$(STOCK_PULL) --dockerfile $(GLIBC_DOCKERFILE)
	docker build -f $(GLIBC_DOCKERFILE) \
	    --build-arg "APT_OPTS=$(APT_OPTS)" \
	    --build-arg STOCK_REGISTRY=$(STOCK_REGISTRY) \
	    -t $(GLIBC_IMAGE) deploy/docker

glibc-gate: glibc-image ## Build in a glibc $(GLIBC_MAX) container, then run glibc-check on it
# Run as the caller, not root: the build tree lands in the bind-mounted
# checkout, and a root-owned build-glibc228/ is one `make clean` away from
# needing sudo. One `make` invocation, three goals — command-line overrides
# propagate to the sub-makes `test-examples` spawns.
#
# This build runs no ctest (the examples and the symbol check), and the floor
# image has no python3, so it requires no test tools: DP_TEST_TOOLS_OFF. With
# the default it stopped at configure on wfmgen_flag_matrix's Python (#3821).
	docker run --rm $(call CONTAINER_CHECKOUT,$(GLIBC_BUILD_DIR)) \
	    $(GLIBC_IMAGE) \
	    make build test-examples glibc-check \
	        BUILD_DIR=$(GLIBC_BUILD_DIR) \
	        DP_TEST_TOOLS_FLAG=$(DP_TEST_TOOLS_OFF) \
	        STANDALONE_BUILD_DIR=$(GLIBC_BUILD_DIR)/standalone
# Repoint the compilation database at the normal build tree. The isolation
# above is about the CMake cache; this is the OTHER thing a BUILD_DIR override
# leaks into the checkout, and it was missed. `build` depends on the
# `compile_commands.json` target, whose recipe is
# `ln -sfn $(BUILD_DIR)/compile_commands.json $@` — so the sub-make above
# repoints the repo-root symlink at build-glibc228/ and LEAVES it there.
#
# What that database contains is the problem: it was generated inside the
# container under `-w /w`, so every entry names `/w/native/src/...`. Measured
# after a gate run: 434 entries, and ZERO of them exist on the host.
#
# doppler's own `make lint-clang-tidy` is unaffected — it overrides
# LINT_clang-tidy to pass `-p $(BUILD_DIR)` and takes its file list from
# `git ls-files`, so it never reads this symlink. The consumers that DO are
# clangd (every C file in the editor resolves against a database of paths that
# do not exist) and standard.mk's default `-p .` recipe, which any repo not
# overriding it would hit.
#
# $(BUILD_DIR) here is the OUTER value (the override applies only to the
# sub-make), so this restores whatever the developer actually builds into.
# Unconditional rather than guarded: re-linking to where it already points is
# a no-op, and a conditional would have to re-derive the default it is fixing.
	@ln -sfn $(BUILD_DIR)/compile_commands.json compile_commands.json

# ── The CI toolchain image (gh-885) ──────────────────────────────────────────
# Beside the glibc image above and for the same reason: this is a build
# ENVIRONMENT for gates, not one of the images doppler ships. Building,
# pinning, repinning and `ci-image-check` are canonical's (HAS_CI_IMAGE, set
# with its settings at the top of this file); what stays here is what only
# doppler does with the image -- run its gates inside it.

# Make the cache's effect VISIBLE. CI calls this after its build steps, so
# the hit rate is in the log rather than being an assumption about a tool
# nobody can see working -- if the cache silently stopped hitting, the only
# other symptom would be builds slowly getting longer.
ccache-stats: ## Print compiler-cache hit statistics (no-op without ccache)
	@if [ -n "$(CCACHE_BIN)" ]; then \
	    $(CCACHE_BIN) --show-stats --verbose 2>/dev/null \
	        || $(CCACHE_BIN) --show-stats; \
	 else \
	    echo "ccache-stats: ccache not installed — builds are uncached"; \
	 fi

# Run it like CI runs it, in the SAME image CI pins -- by digest, not by a
# local tag that happens to share a name. This is the payoff of baking the
# toolchain: "works on my machine" and "works in CI" become the same
# sentence, and today's two failures are both cases it would have caught
# before a push. `make test-rust` died in CI on a cargo old enough to reject
# the repo's own lockfile, invisible on a box carrying rustup; and a build
# tree from THIS host, handed to the container, failed to link with
# atan2f@GLIBC_2.43 because the host's glibc is newer than the image's.
#
# Hence CI_BUILD_DIR, and it is not a nicety: the container and the host
# produce objects for different glibcs, so sharing one build/ is how you get
# a link error that looks like a code bug. Same separation, same reason, as
# glibc-gate's build-glibc228.
CI_IMAGE     ?= $(CI_IMAGE_2404)
# The bench image: the one base whose CI_IMAGE_BASE_GROUPS carries `bench`,
# with the GCC 16 toolchain. `bench-ready` proves it and every
# ci-bench-* run measures in it, so the box and the run name one image
# (#3709). Not CI_IMAGE_2404, which is the default for ordinary ci-run.
CI_BENCH_IMAGE = $(CI_IMAGE_2610)
CI_BUILD_DIR ?= build-ci
CI_DOCKER_RUN = docker run --rm $(call CONTAINER_CHECKOUT,$(CI_BUILD_DIR))
# Extra `docker run` flags for one ci-run. Only the ci-bench-* targets set
# it (CI_BENCH_EXTRA below); every other ci-run leaves it empty.
CI_RUN_EXTRA ?=

# The host side of a bench run in the pinned image (#3709). The container has
# no git credentials, so the host fetches origin first: the refs the run
# reads are then current, and the bench scripts skip their own fetch
# (DOPPLER_FETCHED_ON_HOST). It also passes what only the host can see: its
# platform profile (a container hides /sys/firmware/acpi); a ccache directory
# that outlives the --rm container, whose /tmp cache is otherwise cold every
# run; and the pinned uv ci-run-bootstrap.sh installs in the build tree, as
# BENCH_UV_BIN, so the pin guard checks a pin that is really in the container.
# The bench venv is in the container's /tmp, never the bind mount: its
# bin/python links into /tmp, where uv keeps the Python install (#3589), and
# that /tmp goes with the --rm container, so a venv left in the mount would
# dangle for the next run (#3709). CONTAINER_CHECKOUT sets the checkout's
# UV_PROJECT_ENVIRONMENT (/w/<build>/.venv) earlier on the docker line; this
# later -e wins, since docker keeps the last value of a repeated name. A bench
# run never reads or writes the checkout's .venv.
CI_BENCH_EXTRA = --shm-size=2g -v $$HOME/.cache/doppler-bench-ccache:/ccache -e CCACHE_DIR=/ccache -e DOPPLER_FETCHED_ON_HOST=1 -e BENCH_PLATFORM_PROFILE=$$(cat /sys/firmware/acpi/platform_profile 2>/dev/null || echo absent) -e BENCH_UV_BIN=/w/$(CI_BUILD_DIR)/uv-bin -e UV_PROJECT_ENVIRONMENT=/tmp/doppler-bench-venv
# The outcome a watcher waits on (release.md). The container's inner recipe
# writes the same path, and scripts/ci_bench_run.py writes it last, so a
# failure before the container starts still leaves a nonzero code (#3709).
CI_BENCH_RC = $(CI_BUILD_DIR)/bench-runs/$(if $(VERSION),$(VERSION),preflight).rc
# PY3, not $(UV) run: this writes the outer .rc before any uv is
# proven on the host, so a missing uv is a failure the .rc must report.
define CI_BENCH
	@$(PY3) scripts/ci_bench_run.py '$(CI_BENCH_RC)' -- make ci-run TARGET='$(1) $(2)' CI_RUN_EXTRA="$(CI_BENCH_EXTRA)" CI_IMAGE=$(CI_BENCH_IMAGE)
endef

ci-bench-preflight: ## Run bench-preflight in the pinned image; the host fetches origin first (#3709)
	$(call CI_BENCH,bench-preflight,$(if $(BENCH_COMMIT_BASE),BENCH_COMMIT_BASE=$(BENCH_COMMIT_BASE),))

ci-bench-interleaved: ## Run bench-interleaved in the pinned image (VERSION= [K=] [GROUP=]); host fetches first (#3709)
ifndef VERSION
	@echo "usage: make ci-bench-interleaved VERSION=X.Y.Z [K=3] [GROUP=<group>]"
	@exit 2
endif
	$(call CI_BENCH,bench-interleaved,VERSION=$(VERSION) $(if $(K),K=$(K),) $(if $(GROUP),GROUP=$(GROUP),) $(if $(BENCH_PYTHON_CHANGE),BENCH_PYTHON_CHANGE=$(BENCH_PYTHON_CHANGE),) $(if $(BENCH_COMMIT_BASE),BENCH_COMMIT_BASE=$(BENCH_COMMIT_BASE),))

ci-run: ## Run `make TARGET=<goals>` inside the PINNED CI image
	@if [ -z "$(TARGET)" ]; then \
	    echo "ci-run: name what to run, e.g."; \
	    echo "    make ci-run TARGET='build test-rust'"; \
	    echo "    make ci-run TARGET=lint"; \
	    exit 2; \
	 fi
	$(CI_DOCKER_RUN) $(CI_RUN_EXTRA) -e DOPPLER_BUILD_DIR=/w/$(CI_BUILD_DIR) \
	    -e UV_VERSION=$(UV_VERSION) $(CI_IMAGE) \
	    sh scripts/ci-run-bootstrap.sh /w/$(CI_BUILD_DIR) \
	    make $(TARGET) BUILD_DIR=$(CI_BUILD_DIR) \
	        STANDALONE_BUILD_DIR=$(CI_BUILD_DIR)/standalone \
	        ASAN_DIR=$(CI_BUILD_DIR)-asan \
	        UBSAN_DIR=$(CI_BUILD_DIR)-ubsan \
	        TSAN_DIR=$(CI_BUILD_DIR)-tsan \
        WARN_DIR=$(CI_BUILD_DIR)-warnings
# scripts/ci-run-bootstrap.sh first, because the image has no uv: CI's jobs
# get it from the setup-uv action, a step before make, so without this every
# target whose recipe calls uv (warnings-check, lint, gates) died on
# `uv: not found` here (doppler#3433). It installs UV_VERSION, the pin, into
# the container's own build tree and reuses it.
# DOPPLER_BUILD_DIR as well as BUILD_DIR, because they are read by different
# consumers and missing the second one fails in a way that reads as a code
# bug: ffi/rust/build.rs locates the library itself, defaulting to ../../build
# -- the HOST tree -- so `ci-run TARGET=test-rust` linked this box's
# glibc-2.43 .so inside a 2.39 container and died on
# `undefined reference: atan2f@GLIBC_2.43`. Pointing both at the container
# tree is what makes "run it like CI" true rather than nearly true.
# The three sanitizer dirs for a plainer reason: they are separate variables,
# so a container run left a `build-asan/` in the HOST checkout whose
# CMakeCache.txt names /w paths, and the next `make test-asan` on the host died
# with "CMakeCache.txt directory ... is different". Gitignored, so nothing is
# lost -- it just costs an `rm -rf` and a puzzled minute to work out why.
# Repoint the compilation database at the HOST build tree, for the same
# reason glibc-gate does: `build` symlinks it at $(BUILD_DIR), so a container
# run leaves the repo root pointing into $(CI_BUILD_DIR), whose every entry
# names /w/... — paths that do not exist here, which breaks clangd silently.
	@ln -sfn $(BUILD_DIR)/compile_commands.json compile_commands.json

# ci-run is how a CI-only gate is reproduced on a dev box (warnings-check's
# own comment in ci.yml says so), and it reproduced nothing while the image
# had no uv: CI's jobs get uv from the setup-uv action, a step before make,
# so every uv-calling target died on `uv: not found` (doppler#3433). This
# holds it: the probe runs inside the pinned image the way ci-run runs any
# target, and requires the PINNED uv there, not just some uv: the pin read
# from pyproject.toml in the probe, never the UV_VERSION ci-run passed in,
# which would vouch for itself. Its execution
# home is ci.yml's `docker` job, which pulls CI_IMAGE_2404 already.
ci-run-check: ## ci-run gives a target the pinned uv inside the CI image (#3433)
	@$(MAKE) --no-print-directory ci-run TARGET=ci-run-uv-probe

# Run by ci-run-check, inside the image: never on its own.
ci-run-uv-probe: ## (inside the image, by ci-run-check) uv there is the pin
	@pin=$$(sh scripts/uv-pin.sh); \
	 v=$$(uv --version 2>/dev/null | awk '{print $$2}'); \
	 if [ "$$v" != "$$pin" ]; then \
	   echo "ci-run-check: uv inside the CI image is '$$v', not $$pin"; \
	   exit 1; \
	 fi; \
	 echo "ci-run-check: OK -- ci-run gives targets uv $$v, the pin"

# The gate set CI runs, in the environment CI runs it in: how to reproduce a
# CI red locally. Not a pre-push ritual -- before pushing, run what proves the
# change and let CI be the gate (docs/dev/release.md, #1646). `gates` is already "every gate CI
# runs" (gates-check enforces that against ci.yml); this is that list with the
# environment question removed too.
#
# Deliberately NOT a git pre-push hook. `gates` includes `coverage`, which is
# ~10 minutes -- a hook that slow is one people pass --no-verify to, and a
# gate routinely bypassed is decoration. It is a target you run when you mean
# it, and CI remains the thing that is not optional.
ci-gates: ## Run the full gate set inside the PINNED CI image (reproduce CI)
	@$(MAKE) --no-print-directory ci-run TARGET=gates



# Does every image a workflow can run in trace back to the pin file? A
# `container:` naming anything else is how a run stops being reproducible --
# including a tag, which is mutable by definition. Canonical's
# `ci-image-check` asks the other question (is the pin built from this
# tree's image sources); this one is doppler's, because only doppler's ci.yml
# reads the pin through a `pin` job. Delegated to
# scripts/ci_image_refs_check.py: the refs are expressions, so answering this
# means RESOLVING `${{ … }}` rather than skipping it, which is more than a
# grep should be asked to do. Its own header carries why the previous shell
# scan could not survive the change (#1215).
ci-image-refs-check: ## Fail when a workflow container image is not the pin's
	@$(UV) run python scripts/ci_image_refs_check.py

# The layering `wfm/wfm_frame.h` states about itself -- "`ccsds_tm` must depend
# on this file ... so this file must not call `ccsds_tm`'s kernels" -- is a
# property of the include graph, and nothing measured it. The design page
# proposed exactly this gate and it went unwritten, so four components reached
# into `ccsds_tm` while the page said none did.
#
# It reads the two files the general primitive is made of -- wfm_frame.h and
# wfm_frame.c -- and fails on a ccsds_tm include or a call into its kernels.
# A consumer composing the two is the design working, so nothing else is
# scanned (an earlier version ratcheted every component; see the script).
# Logic in a script so the gate's own test can drive it over a seeded tree,
# as `issue-link-check` does.
ccsds-isolation-check: ## Fail when wfm_frame.{h,c} include or call ccsds_tm
	@$(UV) run python scripts/check_ccsds_isolation.py

# The commit-message hostname gate (scripts/check_commit_hostnames.py). The
# range form is the lint leg: builders run `make lint` before they call a
# branch ready, and it needs no hook installed. In CI the name set is only the
# runner's own name, so it passes there; the local run is the one that refuses
# a name this machine knows, from ~/.ssh/config and tailscale.
lint-commit-hostnames: ## Fail when a commit on this branch names a machine this checkout knows
	@$(UV) run python scripts/check_commit_hostnames.py

# The commit-msg hook's one-message form, the early warning. It reads the
# message git has already written to COMMIT_EDITMSG, so the hook takes no
# filename argument (pass_filenames is false in .pre-commit-config.yaml).
lint-commit-hostname-message: ## The commit-msg hook: refuse one message that names a known machine
	@$(UV) run python scripts/check_commit_hostnames.py --message "$$(git rev-parse --git-path COMMIT_EDITMSG)"

# The file leg of the same rule: a tracked file may not name a machine unless
# it is listed in scripts/.tracked-hostnames-exempt, and the list only shrinks
# (cleanup: #3776). Like the commit leg it knows only this host's own name in
# CI, and it says so and exits 0 there.
lint-tracked-hostnames: ## Fail when a tracked file names a machine, or a listed one no longer does
	@$(UV) run python scripts/check_tracked_hostnames.py

# The dft module carries no FFT: no pocketfft, pffft, `fft` include or
# `dp_fft_*` symbol. The design page states it; this gate makes it a check.
# It runs inside `make lint` (CI's `pre-commit` job) and so in GATES_DEPS.
# Empty-state handling is in scripts/check_dft_isolation.py.
lint-dft-isolation: ## Fail when the dft module includes or calls an FFT
	@$(UV) run python scripts/check_dft_isolation.py

# A read-write mount of the checkout is only safe through CONTAINER_CHECKOUT,
# which keeps an in-container `uv run` off the host's .venv (gh-1452). So the
# Makefile must hold EXACTLY ONE such mount -- the declaration's. A second is
# a site that bypasses it; zero means the pattern no longer finds the
# declaration, and a check that finds nothing has checked nothing. `:ro`
# mounts are exempt: nothing can be written through them.
container-mount-check: ## Fail on a writable checkout mount outside CONTAINER_CHECKOUT
	@hits=$$(grep -nE -- '-v +"?\$$\(CURDIR\)"?:[^ :"]+( |\\|$$)' \
	     $(filter Makefile %.mk,$(MAKEFILE_LIST)) /dev/null); \
	 n=$$(printf '%s\n' "$$hits" | grep -c .); \
	 if [ "$$n" -ne 1 ] || ! printf '%s' "$$hits" | \
	     grep -q 'CONTAINER_CHECKOUT = '; then \
	     echo "container-mount-check: want exactly 1 writable checkout"; \
	     echo "  mount (CONTAINER_CHECKOUT's), found $$n:"; \
	     printf '%s\n' "$$hits" | sed 's/^/    /'; \
	     echo "  Use \$$(call CONTAINER_CHECKOUT,<build dir>) (gh-1452)."; \
	     exit 1; \
	 fi

# Cargo.lock records the resolved graph INCLUDING doppler's own version, and
# `bump-version` never regenerated it -- so it stated 0.46.0 against a 0.47.0
# project, one whole release behind. It had no symptom because nothing reads
# it: cargo simply rewrites it on the next build, which is how it was found
# (a `cargo metadata` inside `make gates` dirtied the tree mid-rebase).
#
# A staleness gate rather than a sixth version site: the lockfile is
# GENERATED, so this compares it against its source instead of restating the
# number a third time. Same shape as gen-c-api-check and validate-check.
cargo-lock-check: ## Fail when Cargo.lock's doppler version lags Cargo.toml
	@$(UV) run python scripts/check_cargo_lock.py

# The `sweep` validators cost ~20-40x under instrumentation and their `--check`
# already runs in the Release suite. ASan, UBSan and TSan each excluded them,
# with a measurement; the COVERAGE leg did not, and nothing could say so -- the
# omission had no symptom until the job began being cancelled at its 90-minute
# cap, which reads as flaky infrastructure rather than as a leg doing work
# twice. It blocked every open PR in the repo for a day (doppler#1292).
#
# The rule is the property, not the flag: an instrumented block that runs ctest
# must exclude the label. A fourth sanitizer added tomorrow is covered without
# being registered anywhere. Logic in a script so the gate's own test can drive
# it over seeded makefiles, as `issue-link-check` does.
instrumented-sweep-check: ## Fail when an instrumented ctest leg runs the sweep validators
	@$(UV) run python scripts/check_instrumented_sweep.py

# The VM dies, it does not fail, when RAM runs out: twice in three days the
# docs build and an xdist pytest run took it down together, each fine alone.
# scripts/mem-guard.sh now holds every guarded command to ONE shared slice
# ceiling -- which only helps the commands that reach it. The rule is the
# property: a parallel pytest or a zensical command must expand to the guard.
# A new heavy suite is covered the day it is written.
mem-guard-check: ## Fail when a parallel pytest or a docs build runs outside the memory guard
	@$(UV) run python scripts/check_mem_guarded.py

# A design page states what IS. The convention was written down, applied once
# by hand to this very page -- async-dsss-receiver.md was split at 3686 lines,
# its dated record moved to a companion -measurements.md keeping the section
# numbers -- and then did not hold: the page was back to 2270 lines and 17%
# play-by-play. A rule with no gate is a wish.
#
# Three patterns, each a heading or a preamble and never prose: a dated
# section, a `**Status:**`/`*Phase N*` preamble, a record-family heading. The
# companion `-measurements.md` is exempt BY NAME, so a new one is covered the
# moment it exists. Ratcheted, because rx-test.md (1270) and mpsk.md (1978, 79
# external §-citations) cannot be fixed here -- and the list fails on a FIXED
# entry too, so it can only shrink.
design-pages-check: ## Fail when a design page narrates its own construction
	@$(UV) run python scripts/check_design_pages.py

# Evidence is a command that runs, not a folder of one run's output (#4112).
# The rule is docs/dev/contributing/adding-algorithms.md's, "Four places
# evidence lives". The files that came before it are listed, and the list only
# shrinks against this base.
EVIDENCE_BASE ?= origin/main
evidence-check: ## Fail when a run's saved output is added under docs/**/*-measurements/
	@$(UV) run python scripts/check_evidence.py --base $(EVIDENCE_BASE)

# The recorded specan demo frames used to be gated by `specan-check`, which
# asked whether `docs/specan/frames.json` moved whenever anything under the
# specan source did. That question is a proxy for the one that matters -- are
# the committed frames what the analyzer produces? -- and it could not answer
# it, because the recorder was unseeded: any re-record satisfied the gate, so
# a behaviour-neutral edit passed only by committing a noise diff (#1195).
#
# `record_demo` is seeded now, which also made the old gate UNSATISFIABLE: a
# faithful re-record of an inert change produces identical bytes, so there is
# no diff for it to find and no action that clears it
# ([[feedback-a-check-that-cannot-succeed]]).
#
# The real check lives where a build already exists --
# `src/doppler/specan/tests/test_recorded_demo_frames.py` re-records 120
# frames in 0.25 s and compares them to the committed file: geometry exactly,
# levels within 0.2 dB (the C FFT's SIMD tier varies by arch and the frames
# round to 0.1 dB). No watched-path list to keep in sync, which is what the
# old gate got wrong once already -- it watched only the Python while the
# 1601-vs-801 bin drift arrived through the C side.

# dp_isotime.h follows just-runit's `iso-8601-basic`; it does not define it.
# test_dp_isotime.c pins a snapshot of that helper's output, and a snapshot
# goes stale silently — the committed vectors keep passing while the helper
# moves on, and doppler keeps emitting a spelling the comment above them
# says matches. This runs the real helper against the real C, so the
# agreement is checked rather than claimed.
#
# ISOTIME_REQUIRE=1 makes a missing just-runit an error instead of a skip.
# CI sets it, because CI checks out the reference and an absent one there means
# the gate silently stopped gating; a developer without the checkout gets the
# skip and still has the golden vectors.
ISOTIME_REQUIRE ?= 0
check-isotime-parity: build ## Check dp_isotime.h against just-runit
	@BUILD_DIR=$(BUILD_DIR) bash scripts/check_isotime_parity.sh \
	    $(if $(filter 1,$(ISOTIME_REQUIRE)),--require,)

# ── The doc gates ────────────────────────────────────────────────────────────
# These four existed ONLY as inline CI steps, so none could be run locally by
# name — you found out a docstring example was broken by pushing. The RFC
# counted them as five gates with no target (#555); they are three targets
# because the snippet trio always runs together, under one CI condition.

# A UserWarning is an error here: an example that warns (an under-powered
# BurstAcquisition, #2581) teaches a reader the configuration the object
# itself says is wrong. An example that warns ON PURPOSE catches the warning
# in the example, where the reader can see it.
test-stubs: ## Doctest every generated .pyi stub
	$(NATS_LEAK) $(UV) run python -m pytest --doctest-glob='*.pyi' -q -W error::UserWarning \
	    $$(find $(PYEXT_DIR) -name '*.pyi')

# 79-col gate for the generated .pyi stubs. They are jm-owned and excluded from
# the main ruff run (its autofixing rules would rewrite them and drift the
# manifest gate), so this is a SEPARATE check-only pass: E501 + W505 have no
# autofix, so they verify the width WITHOUT ever touching the bytes -- the one
# way to enforce a rule on generated files without drifting them. E501 catches
# every line (signatures + docstring prose); W505 (doc-line-too-long) is the
# intent-explicit doc twin, redundant at max-doc-length == line-length == 79 but
# selected to document purpose. --isolated bypasses pyproject's .pyi exclusion
# (which force-excludes them). NOT yet wired into `lint`/CI: it is red today
# because jm emits unwrapped docstring summaries + wide signatures. It goes
# green once just-makeit wraps generated stubs to 79 (just-makeit#744); wire it
# into the `lint` prereqs at that point.
lint-stubs: ## Check generated .pyi stays within 79 cols (check-only; see jm#744)
	$(RUFF) check --isolated --select E501,W505 --line-length 79 \
	    --config 'lint.pycodestyle.max-doc-length = 79' \
	    $$(find $(PYEXT_DIR) -name '*.pyi')

# Docstring-coverage burn-down meter. Scores BOTH doc faces: the .pyi stubs
# (static, always) and the runtime __doc__ (needs the built extension, so this
# reads both only after `make build`/`make pyext`; without a build it reports
# the stub face and notes the runtime face was skipped). This target is the
# human-facing both-face REPORT; the no-regression ratchet
# (`--check` against docs/.docstring-coverage-baseline) runs inside the
# docs-check gate (DOCS_CHECK_PRE_CMDS above), green from baseline and failing
# only on backsliding. Refresh the baseline after improving coverage with
# `python scripts/check_docstring_coverage.py --update-baseline`.
check-docstring-coverage: ## Report docstring coverage across both Python faces
	$(UV) run python scripts/check_docstring_coverage.py

# python/C/shell fences under docs/. Run as one target and reported together:
# a page usually breaks all three the same way, and stopping at the first costs
# a whole round trip to see the rest. The C gate compiles every fence against
# build/libdoppler.a, so `make build` first; the python gate's `broker=` fences
# need a NATS broker on :4222 and skip without one.
#
# PAGE=<docs-relative path> narrows all three gates to one page while you are
# writing it. Each gate parametrizes over pages with the docs-relative path as
# the test id, so one `-k` reaches all three without any of them growing a
# selector of its own.
#
#     make test-snippets PAGE=guide/wfmgen/coding.md
#
# It exists because the unscoped target is the whole corpus, and iterating on
# a single new page through it is slow enough that the actual behaviour was to
# reach past `make` for a raw pytest with `-k` -- seven times in one session,
# each prefixed with MAKE_SSOT_OK=1 to get past the hook that exists to stop
# exactly that. A rule routinely bypassed is a missing option, not a
# discipline problem: the bypass ran a DIFFERENT command from the gate, which
# is how a page passes locally and fails in CI.
#
# Unscoped is still the gate. PAGE is an iteration aid, so it says so on the
# way out rather than printing the same "ALL FENCE GATES PASS" line a full run
# earns.
# A UserWarning fails a fence, as in test-stubs: a page example that warns
# shows the reader a configuration the object itself calls wrong (#2581).
test-snippets: ## Run the python/C/shell doc-fence gates (PAGE=<path> to narrow)
	@fail=0; empty=0; n=0; \
	 for t in test_doc_snippets test_c_doc_snippets test_c_header_code \
	              test_sh_doc_snippets; do \
	     echo "=== $$t ==="; \
	     n=$$((n + 1)); \
	     $(LEAK_CHECK) -- $(UV) run python -m pytest -m docs_snippets -q \
	         -W error::UserWarning $(if $(PAGE),-k "$(PAGE)") \
	         src/doppler/tests/$$t.py; rc=$$?; \
	     : "5 is pytest's 'collected nothing'. Under PAGE that is the normal"; \
	     : "answer for two of the three -- a page with only sh fences has no"; \
	     : "python or C ones -- so it is not a failure. Unscoped it stays"; \
	     : "one, because the corpus having no fences means discovery broke."; \
	     if [ "$$rc" = 5 ] && [ -n "$(PAGE)" ]; then empty=$$((empty + 1)); \
	     elif [ "$$rc" != 0 ]; then fail=1; fi; \
	 done; \
	 if [ "$$fail" != 0 ]; then echo "test-snippets: FAILURES above"; exit 1; \
	 elif [ -n "$(PAGE)" ] && [ "$$empty" = "$$n" ]; then \
	     : "Every gate collected nothing, so the selector matched NO page."; \
	     : "Reporting that as a pass is how a typo'd PAGE reads as green."; \
	     echo "test-snippets: PAGE=$(PAGE) matched no fences in any gate —"; \
	     echo "  nothing ran. The id is the docs-relative path, e.g."; \
	     echo "    make test-snippets PAGE=guide/wfmgen/coding.md"; \
	     exit 1; \
	 elif [ -n "$(PAGE)" ]; then \
	     echo "test-snippets: PAGE=$(PAGE) passes ($$empty of $$n gate(s) had"; \
	     echo "  no fences of their kind) — NOT a full run; the gate is"; \
	     echo "  \`make test-snippets\` with no PAGE."; \
	 else echo "test-snippets: ALL FENCE GATES PASS"; fi

# Parallel by default, for the same reason `test-python` is: the workload is
# embarrassingly parallel and pytest-xdist is already a dev dependency. Each
# example runs as its own SUBPROCESS in a throwaway cwd with MPLBACKEND=Agg and
# stdin closed (see test_examples.py), so there is no shared state for workers
# to collide over — unlike the benchmark suite, which must stay serial because
# pytest-benchmark disables itself under xdist, and unlike `test-stubs`, where
# a text-mode .pyi shares one doctest namespace across the file.
#
# Measured on 8 cores, and only one half of the win is parallelism:
#
#   376.6 s  before — three Monte-Carlo sweeps dominated the gate
#    68.8 s  after moving them to `make characterize` (5.5x, still serial)
#    ~13  s  with -n auto as well; 20.6 s for this whole target, downstream
#            example included
#
# The two halves are worth keeping separate because the first one is where the
# thinking was: 164.6 s + 117.7 s + 18.9 s of sweep against ~58 s for every
# other example combined. No amount of parallelism fixes a gate whose cost is
# one item, and Amdahl said so — with the biggest sweep still present the floor
# was its own 164.6 s.
#
# What is left is the shape xdist is actually good at: the longest single
# example is now `detector2d_acq_demo.py` at ~6.2 s, with a smooth tail behind
# it (5.6, 5.3, 4.0, 3.0 …), so no one item sets the floor. Sublinear scaling
# is expected and not worth chasing — several examples drive Plan.prepare()'s
# own pthread parallel-for, so workers oversubscribe by design.
#
# TWO passes, and the split is the point — exactly as `test-python` splits out
# its benchmark directories, for the same reason. `ddc_fn_scaling.py` asserts a
# 2-thread speedup (`su2 > 1.25`) to prove `execute()` releases the GIL; under
# xdist the workers already own every core, so it measured **1.15x** and read
# the contention as "execute appears GIL-bound". A gate must not fail for
# running, and equally must not be weakened to fit its harness, so the examples
# whose assertion IS a timing get a second serial pass. Which ones is declared
# in `src/doppler/examples/.examples-serial` (reasons mandatory), and the
# `examples_serial` marker is applied from that registry — so neither pass
# names a script and the registry stays the only place a name appears.
#
# Override with PYTEST_ARGS="-n 0" to force serial, matching `test-python`.
# test_c_example_pairs.py runs here rather than under test-examples-c for
# two reasons that are both about this being the only place it can actually
# run: the C examples it drives need a live broker AND the built binaries,
# and this is the gate CI reaches with both (test-examples-c also runs in
# the macOS build job, where there is no nats-server to start). It
# self-skips without either.
test-examples-python: ## Run the Python example gate (requires pyext)
	$(MEM_GUARD_CMD) $(LEAK_CHECK) -- $(UV) run pytest \
	    -m "examples and not examples_serial and not examples_wallclock" \
	    -q -n auto \
	    $(PYTEST_ARGS) src/doppler/tests/test_examples.py \
	    src/doppler/tests/test_c_example_pairs.py \
	    src/doppler/interrupt/tests/test_ctrl_c.py
	@# Exit 5 is pytest's "no tests collected", which is what an EMPTY
	@# .examples-serial produces -- every item deselected. That is the
	@# registry doing its job (the constraint was fixed and the line
	@# deleted), so it must not read as a failure: this target would then go
	@# red for the correction, which is the same "a gate must not fail for
	@# running" rule the serial pass exists to honour. Measured, not
	@# assumed -- a marker expression selecting nothing exits 5 here.
	@set +e; \
	 $(LEAK_CHECK) -- $(UV) run pytest -m "examples and examples_serial" -q \
	     $(PYTEST_ARGS) src/doppler/tests/test_examples.py; \
	 rc=$$?; \
	 if [ $$rc -eq 5 ]; then \
	     echo "test-examples-python: .examples-serial is empty — nothing needs a serial pass"; \
	 elif [ $$rc -ne 0 ]; then exit $$rc; fi
	@# The wall-clock tests' serial pass (examples_wallclock, pyproject.toml):
	@# a subprocess under a time limit that sharing the machine can break.
	@# Never empty while the C-twin pairs exist, so exit 5 here is a failure.
	@$(LEAK_CHECK) -- $(UV) run pytest -m "examples and examples_wallclock" \
	     -q $(PYTEST_ARGS) src/doppler/tests/test_c_example_pairs.py \
	     src/doppler/interrupt/tests/test_ctrl_c.py \
	     src/doppler/interrupt/tests/test_stop_patterns.py
	@$(MAKE) --no-print-directory test-example-downstream-python

# The Python half of the downstream example: build its extension against the
# same interpreter pytest will use, then run its own suite. Separate from the C
# half because test-examples-c also runs in a Python-free CI container.
#
# The suite is the point of the example, not a smoke test -- it pins that the
# jm `view` really is a second constructor over one core, so a regression in
# jm's view codegen fails here rather than in someone's project.
test-example-downstream-python: ## Build + test the downstream example (Python)
	@echo "Building downstream jm example (Python extension)..."
	@cmake -B $(DOWNSTREAM_BUILD_DIR)-py $(DOWNSTREAM_DIR) \
	    -Ddoppler_DIR=$(abspath $(BUILD_DIR)) \
	    -DBUILD_PYTHON=ON \
	    $(PY_CMAKE_FLAG) \
	    -DCMAKE_BUILD_TYPE=Release \
	    > $(DOWNSTREAM_BUILD_DIR)-py.log 2>&1 \
	    || { echo "  configure FAILED"; cat $(DOWNSTREAM_BUILD_DIR)-py.log; exit 1; }
	@cmake --build $(DOWNSTREAM_BUILD_DIR)-py --parallel $(NPROC) \
	    > $(DOWNSTREAM_BUILD_DIR)-py.log 2>&1 \
	    || { echo "  build FAILED"; cat $(DOWNSTREAM_BUILD_DIR)-py.log; exit 1; }
	@# Its own pyproject, so not doppler's addopts: pytest-benchmark would
	@# create .benchmarks/ in the cwd -- the repo root -- on every run.
	PYTHONPATH=$(abspath $(DOWNSTREAM_DIR))/src $(LEAK_CHECK) -- \
	    $(UV) run pytest -q $(DOWNSTREAM_DIR)/src/iqtools/capture/tests/ \
	    --benchmark-storage=file://$(abspath $(BUILD_DIR))/.benchmarks

# ── Bench scripts that are not save/compare ──────────────────────────────────
# Representative published numbers live under benchmarks/published/v<ver>/, two
# builds per release (portable = the wheel, native = -DDOPPLER_NATIVE=ON), each
# stamped with the compiler + flags. Measure on a REAL machine, not CI.
#
# bench-interleaved is the canonical path: it builds portable + native in two
# git worktrees, runs the whole suite once per build, then re-runs only the
# units whose rows moved, up to K passes (K=3 is the cap; override with K=N),
# keeping each benchmark's minimum over the passes that measured it (a noise
# filter; the interleaving is what puts a pass's drift on both builds).
# bench-publish stamps a single build by hand if you need it.
# The Python microbenchmarks, MEASURED -- serially, because pytest-benchmark
# disables itself under xdist and a number it refuses to produce is better
# than one taken on eight busy cores.
#
# It is its own target because it is its own activity: `make test-python` runs
# constantly and runs these files as TESTS (xdist, no timing); this runs
# occasionally and is the only thing that times them. Folding the two put a
# 139s measurement inside every test run, six times over in CI, feeding
# nothing -- see TEST_PYTHON_CMD.
bench-python: ## Time the Python microbenchmarks (serial; pytest-benchmark)
	$(UV) run pytest $(PYTEST_BENCH_DIRS) -v $(PYTEST_SELECT) $(PYTEST_ARGS)

# The AsyncDsssReceiver's cost in one command: the searching and the tracking
# flavors at the CCSDS 415.1-B-1 point, at each band end, as ns/sample and x
# real time on one core (bench_async_dsss_receiver_core.c).
# A delegation to `bench`, so the run is jm's and the JSON lands where every
# bench's does; the release's numbers still come from bench-interleaved on a
# quiet machine.
bench-fft-split-sweep: ## Print how much work a share needs before FFT nthreads > 1 pays on this machine
	@$(MAKE) --no-print-directory build BUILD_TARGET=bench_fft_core
	DP_FFT_SPLIT_SWEEP=1 $(BUILD_DIR)/native/src/fft/bench_fft_core

bench-fft-alone-sweep: ## Print where FFT execute_many's few adjacent CF32 columns run faster one at a time (DP_FFT_MANY_ALONE)
	@$(MAKE) --no-print-directory build BUILD_TARGET=bench_fft_core
	DP_FFT_ALONE_SWEEP=1 $(BUILD_DIR)/native/src/fft/bench_fft_core

bench-fft-gather-sweep: ## Print FFT execute_many's CF32 column time at every gather width, 1 to 64 (DP_FFT_MANY_GATHER)
	@$(MAKE) --no-print-directory build BUILD_TARGET=bench_fft_core
	DP_FFT_GATHER_SWEEP=1 $(BUILD_DIR)/native/src/fft/bench_fft_core

bench-fft-gather64-sweep: ## Print how FFT2D CF64 time depends on the columns gathered side by side (DP_FFT_MANY_GATHER64_BYTES)
	@$(MAKE) --no-print-directory build BUILD_TARGET=bench_fft2d_core
	DP_FFT_GATHER64_SWEEP=1 $(BUILD_DIR)/native/src/fft2d/bench_fft2d_core

# Not a published row: a table to run on purpose, the evidence for the
# receiver's default thread count (#4024). THREADS="1 2 4 all", ROUNDS=3.
bench-rx-threads: ## Print the AsyncDsssReceiver search's slowest pushes, wall and CPU time at several thread counts
	@$(MAKE) --no-print-directory build BUILD_TARGET=bench_async_dsss_receiver_core
	DP_RX_THREADS="$(or $(THREADS),1 2 4 all)" DP_RX_THREADS_ROUNDS="$(ROUNDS)" \
	  $(BUILD_DIR)/native/src/async_dsss_receiver/bench_async_dsss_receiver_core

# Not a published row either: the tables in docs/guide/chunking.md and
# docs/design/chunked-stream.md.
bench-chunk-size: ## Print the speed and memory of a read, tune and write loop at each chunk size (SOURCE=composer: of Composer.stream() alone; SAMPLES=N: a shorter signal)
	$(UV) run python scripts/bench_chunk_size.py $(if $(SOURCE),--source $(SOURCE)) $(if $(SAMPLES),--samples $(SAMPLES))

bench-pool: ## Time the pool on a typical and a practical worst moment (MOMENTS=N: the spread over N drawn moments)
	@$(MAKE) --no-print-directory build BUILD_TARGET=bench_async_dsss_pool_core
	$(BUILD_DIR)/native/src/async_dsss_pool/bench_async_dsss_pool_core \
	  $(if $(MOMENTS),--moments $(MOMENTS),--quick)

bench-rx: ## Time the AsyncDsssReceiver alone: tracking and searching at 415.1-B-1
	@$(MAKE) -s bench BENCH_ARGS="--c-only async_dsss_receiver"

# The bench box keeps ONE clone, not one per release (docs/dev/release.md
# §2b): fetch, then bench-preflight, then `git checkout --detach`, then
# bench-interleaved. The preflight clears the previous release's snapshot
# and rendered page once origin/main has the same content (compared as
# `git status` does, line endings converted); `git checkout`
# refuses while they are still there. Anything main lacks, anything staged
# and not committed, and any symlink refuses instead, touching nothing.
# bench-interleaved runs the same check first.
bench-preflight: ## Clear the last release's bench outputs once main has them
	$(UV) run python scripts/bench_interleaved.py --preflight \
	    --base $(BENCH_COMMIT_BASE)

#
# The run's length is set by pass 1 (every unit, both builds, after two
# worktree builds) and by the re-run passes; docs/dev/release.md says what is
# measured and what is not. It is launched in the background over ssh,
# so it leaves its outcome where a watcher can wait on it (#2681): the log
# at $(BENCH_RUN_DIR)/<VERSION>.log and, written LAST, the exit code at
# $(BENCH_RUN_DIR)/<VERSION>.rc -- on success and on any failure, including
# uv itself failing. Wait with `until test -f <VERSION>.rc`, never on the
# process: a remote `pgrep -f` matches its own ssh shell, so it never sees
# the run end, and v0.77.0's failed run read "running" for hours that way.
BENCH_RUN_DIR ?= $(BUILD_DIR)/bench-runs
BENCH_RUN_RC   = $(BENCH_RUN_DIR)/$(VERSION).rc
bench-interleaved: ## Measure portable + native, denoised; re-runs what moved (VERSION=; K= a cap; GROUP= for a fragment)
ifndef VERSION
	@echo "usage: make bench-interleaved VERSION=X.Y.Z [K=3] [GROUP=<group>]"
	@echo "  in the bench box's one clone, after: git fetch origin &&"
	@echo "  make bench-preflight && git checkout --detach origin/main"
	@exit 1
endif
	@mkdir -p $(BENCH_RUN_DIR) && rm -f $(BENCH_RUN_RC) $(BENCH_RUN_RC).tmp
	@{ $(_BENCH_PIN_TEST) \
	  && $(PY3) scripts/python_versions.py --bench \
	    --venv "$(or $(UV_PROJECT_ENVIRONMENT),.venv)" >/dev/null \
	  && { echo "launch load (1/5/15 min): $$(cut -d' ' -f1-3 /proc/loadavg 2>/dev/null || echo unavailable)"; \
	  echo "launch processes (by CPU):"; \
	  { ps -eo pid,pcpu,etimes,comm --sort=-pcpu 2>/dev/null || echo "  ps unavailable"; } | head -15; \
	  DOPPLER_BENCH_RUN_DIR=$(BENCH_RUN_DIR) $(UV) run python scripts/bench_interleaved.py $(VERSION) \
	    $(if $(K),-k $(K),) --base $(BENCH_COMMIT_BASE) \
	    $(if $(BENCH_PYTHON_CHANGE),--python-change,) \
	    $(if $(GROUP),--group $(GROUP),); }; \
	  echo $$? > $(BENCH_RUN_RC).tmp; } 2>&1 \
	  | tee $(BENCH_RUN_DIR)/$(VERSION).log; \
	  mv $(BENCH_RUN_RC).tmp $(BENCH_RUN_RC); exit $$(cat $(BENCH_RUN_RC))

# The A/B gate a performance PR is held to (#2759): A and B built at one set of
# flags in throwaway worktrees, alternated K times, and per row min-of-K, each
# side's band (second-best minus best pass), the ratio and a verdict. A row
# ties when the two mins differ by no more than the larger band, and never
# less than 1% of A's min; it exits 1 on any SLOWER row, or on a row A
# measured and B did not. K is at least 3 (docs/dev/contributing/
# benchmarking.md). BENCH_ARGS narrows the suite as it does for
# `make bench`. Writes nothing under benchmarks/published/. By hand: nothing
# in CI runs it (a bench box and minutes).
# A renamed family is paired through benchmarks/renames.toml (#2900), the
# table the benchmarks page and the label gate read: A's c:acq::<row> is
# judged against B's c:correlator::<row>, suffix for suffix. A renamed row
# on one side only fails.
# PARALLEL=1 is the other mode: A and B at the same instant on two cores of
# one class, each row the median of its K per-pass B / A ratios against its
# band and a 5% floor, K at least 4. PARALLEL=0 or unset is the sequential
# mode above; any other value is an error.
bench-groups: ## Regenerate benchmarks/groups.toml (RECORD=<timing.json>; KEEP=1 refreshes rows and wall_s only)
ifndef RECORD
	@echo "usage: make bench-groups RECORD=build/bench-runs/v<ver>-timing.json"
	@echo "       [SNAPSHOTS=<dir of that set's JSON, default beside the record>] [MACHINES='box-a box-b box-c']"
	@exit 2
endif
	$(UV) run python scripts/balance_bench_groups.py --record $(RECORD) \
	    --snapshots $(or $(SNAPSHOTS),benchmarks/published/$(patsubst %-timing.json,%,$(notdir $(RECORD)))) \
	    $(if $(MACHINES),--machines $(MACHINES),) $(if $(KEEP),--keep,)

# The counts without a timing record (#3766): a pull request that adds rows
# lists both suites untimed, as its CI does, and rewrites `rows`/`rows_c`
# from that listing. wall_s waits for the next full-pass record. A listing
# that names no row for some grouped unit (a TEST_PATHS= run) is refused.
bench-groups-rows: ## Rewrite groups.toml's row counts from this tree's untimed rows files
	$(UV) run python scripts/balance_bench_groups.py \
	    --rows-from $(BENCH_ROWS_C) $(BENCH_ROWS_PY)

bench-groups-assign: ## Move one bench into a group (UNIT= GROUP=); the gate's fix
ifndef UNIT
	@echo "usage: make bench-groups-assign UNIT=<component or bench path> GROUP=<name>"
	@exit 2
endif
ifndef GROUP
	@echo "usage: make bench-groups-assign UNIT=<component or bench path> GROUP=<name>"
	@exit 2
endif
	$(UV) run python scripts/balance_bench_groups.py --assign $(UNIT) $(GROUP)

bench-ab: ## A/B two commits: min-of-K, or PARALLEL=1 paired medians (A= B= [K>=3, or >=4 with PARALLEL=1] [BUILD=] [PARALLEL=1])
ifndef A
	@echo "usage: make bench-ab A=<ref> B=<ref> [K=5] [BUILD=portable|native]"
	@echo "       [PARALLEL=1] [JSON=out.json] [CONFIRM=first.json] [BENCH_ARGS=...]"
	@exit 2
endif
ifndef B
	@echo "usage: make bench-ab A=<ref> B=<ref> [K=5] [BUILD=portable|native]"
	@exit 2
endif
	$(if $(or $(GROUP),$(ROW)),set -e; BENCH_ARGS="$$(BENCH_JM='$(UV) run just-makeit' $(UV) run python -u scripts/bench_select.py --print-args $(if $(GROUP),--group $(GROUP),) $(if $(ROW),--row '$(ROW)',))"; export BENCH_ARGS;,) \
	$(BENCH_MEDIA) \
	DOPPLER_BENCH_RUN_DIR=$(BENCH_RUN_DIR) $(UV) run python scripts/bench_ab.py $(A) $(B) $(if $(K),-k $(K),) \
	    $(if $(BUILD),--build $(BUILD),) \
	    $(if $(filter 1,$(PARALLEL)),--parallel,$(if $(filter-out 0,$(PARALLEL)),$(error PARALLEL is 1 or 0, not '$(PARALLEL)'),)) \
	    $(if $(JSON),--json $(JSON),) \
	    $(if $(GROUP),--group $(GROUP),) $(if $(ROW),--row '$(ROW)',) \
	    $(if $(CONFIRM),--confirm $(CONFIRM),)

bench-ab-replay: ## How often each bench-ab rule is wrong, from saved A/A runs (RUNS="a.json b.json")
ifndef RUNS
	@echo 'usage: make bench-ab-replay RUNS="aa1.json aa2.json"'
	@exit 2
endif
	$(UV) run python scripts/bench_ab_replay.py $(RUNS)

bench-publish: ## Stamp one build's numbers for a release (VERSION= BUILD=)
ifndef VERSION
	@echo "usage: make bench-publish VERSION=X.Y.Z BUILD=portable|native"; exit 1
endif
	$(UV) run python scripts/bench_report.py --publish $(VERSION) \
		--build $(or $(BUILD),portable) \
		$(if $(BENCH_PYTHON_CHANGE),--python-change,)

# bench-levels names the C rows whose per-start minimums split into more than
# one level (#3649), from N fresh starts of each binary, pinned as a release
# pins. It replaces benchmarks/levels/raw/$(VARIANT).json and regenerates
# benchmarks/levels.toml; `make lint` (bench-coverage-check) fails unless that
# table is the regeneration of the committed raw files. Commit the result.
bench-levels-table: ## Regenerate benchmarks/levels.toml from the committed raw files (measures nothing)
	$(UV) run python scripts/bench_levels.py --write-toml

bench-levels: ## Measure C rows with more than one per-start level (VARIANT=portable|native N= COMPONENTS=)
	@test -n "$(VARIANT)" || { echo "usage: make bench-levels VARIANT=portable|native"; exit 1; }
	$(BENCH_MEDIA) \
	DOPPLER_BENCH_RUN_DIR=$(BENCH_RUN_DIR) $(UV) run python scripts/bench_levels.py --variant $(VARIANT) $(if $(N),--starts $(N),) $(COMPONENTS)

bench-docs: ## Render docs/benchmarks.md from the published numbers
	$(UV) run python scripts/bench_report.py --page --out docs/benchmarks.md
	@$(MAKE) -s bench-board-docs

# The small Arm board's own set (#4274): the building blocks, in the build a
# release ships. It runs ON the board and needs no uv.
bench-board: ## On the UNO Q: measure the building blocks (VERSION=X.Y.Z)
ifndef VERSION
	@echo "usage: make bench-board VERSION=X.Y.Z   (on the board)"; exit 1
endif
	$(PY3) scripts/bench_board.py measure $(VERSION) \
	    $(if $(ROUNDS),--rounds $(ROUNDS),)

bench-board-docs: ## Draw the UNO Q page's table from the board's committed measurements
	$(UV) run python scripts/bench_board.py page
	$(UV) run python scripts/gen_example_projects.py --write

# The label gate's housekeeping (#2372): delete the legacy-units entries and
# exempt lines it refuses only because they are no longer needed -- a row
# that records its own unit now, is labelled now, or is retired. A release
# measured after #2314 records every C row's unit, so its PR runs this once
# and benchmarks/legacy-units.toml goes. Labels are never touched. An exempt
# line goes as soon as the newest release lacks its row, so a row missing
# from ONE set (a broker-dependent Python bench that skipped) needs a label,
# not its old line, when it returns: check the removals it prints.
bench-labels-fix: ## Delete the legacy-unit and exempt lines the label gate refuses
	$(UV) run python scripts/bench_report.py --fix-labels

# A set measured on a branch that was then squash- or rebase-merged names a
# commit main never receives, which bench-commits-check refuses (#1322).
# This restamps doppler_meta.commit to the ONE commit on main with the
# identical tree, leaves commit_info.id (the literal checkout) alone, and
# re-renders the page; bench-docs is a no-op for a set it does not show.
bench-restamp: ## Restamp a published set onto main's tree-identical commit (VERSION=)
ifndef VERSION
	@echo "usage: make bench-restamp VERSION=X.Y.Z"; exit 1
endif
	$(UV) run python scripts/bench_restamp.py $(VERSION) --base $(BENCH_COMMIT_BASE)
	@$(MAKE) --no-print-directory bench-docs

# Transport (P0) bench: NATS firehose throughput + status-plane RTT via the
# bench_stream C harness. Self-contained — starts a JetStream broker on an
# isolated port (temp store) and tears it down.
bench-stream: ## Transport bench: NATS firehose + status-plane RTT
	$(UV) run python scripts/bench_stream.py $(if $(VERSION),--publish $(VERSION),)

bench-report: ## Portable-build trend across releases
	$(UV) run python scripts/bench_report.py

# ── Container images ─────────────────────────────────────────────────────────
# Three shapes, one job each (see deploy/docker/README.md). Each target builds
# AND smoke-runs its image, so the target is the whole gate — CI just calls it.
# Raw `docker build` is never invoked outside these rules; the flags live here.

# Each target builds its image, then smoke-tests it via scripts/smoke-image.sh
# — the SAME script release.yml runs against the pushed image, so the local
# gate and the published-image gate cannot drift (see the script header).

docker-runtime: ## Build+smoke the runtime "try it" image (needs the wheel on PyPI)
	$(STOCK_PULL) --dockerfile deploy/docker/Dockerfile.cli
	docker build -f deploy/docker/Dockerfile.cli \
	    --build-arg STOCK_REGISTRY=$(STOCK_REGISTRY) \
	    --build-arg STOCK_REGISTRY=$(STOCK_REGISTRY) \
	    --build-arg DOPPLER_VERSION=$(DOCKER_VERSION) \
	    -t $(DOCKER_IMAGE):$(DOCKER_TAG) .
	bash scripts/smoke-image.sh runtime $(DOCKER_IMAGE):$(DOCKER_TAG)

docker-sdk: ## Build+smoke the SDK / develop image (doppler-sdk)
	$(STOCK_PULL) --dockerfile $(EXAMPLES_DOCKERFILE)
	docker build -f $(EXAMPLES_DOCKERFILE) --target sdk \
	    --build-arg "APT_OPTS=$(APT_OPTS)" \
	    --build-arg STOCK_REGISTRY=$(STOCK_REGISTRY) \
	    --build-arg STOCK_REGISTRY=$(STOCK_REGISTRY) \
	    --build-arg BUILD_BASE=$(CI_IMAGE_2404) \
	    --build-arg JM_VERSION=$(JM_VERSION) \
	    --build-arg UV_VERSION=$(UV_VERSION) \
	    -t $(DOCKER_IMAGE)-sdk:$(DOCKER_TAG) .
	bash scripts/smoke-image.sh sdk $(DOCKER_IMAGE)-sdk:$(DOCKER_TAG)

docker-downstream: ## Build+smoke the iqtools showcase image (doppler-downstream-jm)
# The build itself runs `make test` inside the image, so a green build IS the
# smoke; the run only confirms the shipped, pre-built package imports.
	$(STOCK_PULL) --dockerfile $(EXAMPLES_DOCKERFILE)
	docker build -f $(EXAMPLES_DOCKERFILE) --target downstream-jm \
	    --build-arg "APT_OPTS=$(APT_OPTS)" \
	    --build-arg STOCK_REGISTRY=$(STOCK_REGISTRY) \
	    --build-arg STOCK_REGISTRY=$(STOCK_REGISTRY) \
	    --build-arg BUILD_BASE=$(CI_IMAGE_2404) \
	    --build-arg JM_VERSION=$(JM_VERSION) \
	    --build-arg UV_VERSION=$(UV_VERSION) \
	    -t $(DOCKER_IMAGE)-downstream-jm:$(DOCKER_TAG) .
	bash scripts/smoke-image.sh downstream \
	    $(DOCKER_IMAGE)-downstream-jm:$(DOCKER_TAG)

# Depends on glibc-image because this is the one image whose binaries RUN on a
# different base than the one that compiled them, so they are built at the
# floor (see Dockerfile.examples' stream-build stage). That dependency is also
# why `docker compose up` on a clean checkout cannot be the entry point for
# this image: the FROM in stream-build names a local tag nothing pulls.
# docker-compose.yml says so at the top.
docker-stream: glibc-image ## Build+smoke the lean compose streaming-services image
	$(STOCK_PULL) --dockerfile $(EXAMPLES_DOCKERFILE)
	docker build -f $(EXAMPLES_DOCKERFILE) --target stream-services \
	    --build-arg "APT_OPTS=$(APT_OPTS)" \
	    --build-arg STOCK_REGISTRY=$(STOCK_REGISTRY) \
	    --build-arg STOCK_REGISTRY=$(STOCK_REGISTRY) \
	    --build-arg GLIBC_BASE=$(GLIBC_IMAGE) \
	    -t $(DOCKER_IMAGE)-stream-services:$(DOCKER_TAG) .
	bash scripts/smoke-image.sh stream \
	    $(DOCKER_IMAGE)-stream-services:$(DOCKER_TAG)

docker-examples: docker-sdk docker-downstream docker-stream ## Build+smoke all build-on-doppler images
	@echo "All build-on-doppler images built and smoked."

# The targets above smoke a LOCAL single-arch `:dev` image; release.yml smokes
# the PUSHED multi-arch one, once per architecture. That per-arch loop was
# written out three times in release.yml (runtime / sdk / downstream),
# identical but for the kind and the image ref — the same hand-copying that
# this file's own comments record twice: the release SDK check silently
# degrading to a version print, and the #601 quoting SyntaxError. Both lived in
# a re-typed copy, so the loop is now typed once too.
SMOKE_ARCHES ?= amd64 arm64

smoke-image: ## KIND=<runtime|sdk|downstream|stream> IMAGE=<ref> — smoke it on $(SMOKE_ARCHES)
ifndef KIND
	@echo "usage: make smoke-image KIND=<kind> IMAGE=<ref>"; exit 1
endif
ifndef IMAGE
	@echo "usage: make smoke-image KIND=<kind> IMAGE=<ref>"; exit 1
endif
	@for a in $(SMOKE_ARCHES); do \
	     bash scripts/smoke-image.sh $(KIND) "$(IMAGE)" "linux/$$a" || exit 1; \
	 done
