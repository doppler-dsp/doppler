# example-projects/rpm-consumer/ccsds-415 — a downstream project's own
# Makefile.
#
# Thin on purpose: CMake is the build system, and this wraps the commands
# you would otherwise type. `make help` lists everything.

BUILD_DIR        ?= build
CMAKE_BUILD_TYPE ?= Release
# Where doppler is installed. Empty means a system install CMake can already
# find, which the -devel RPM is; set it for any other install:
#   make PREFIX=~/.local run
PREFIX           ?=
# More CMake options, e.g. CMAKE_ARGS=-DCCSDS415_FETCH_FTXUI=ON to fetch
# FTXUI for the TUI where no package provides it.
CMAKE_ARGS       ?=
# The program's own options, e.g. ARGS='--carrier lo --esn0 6'.
ARGS             ?=
# Where the captures go, and the plots from them.
OUT              ?= $(BUILD_DIR)/out
# plot.py's Python: the one `make install-deps` made, if it did.
PYTHON           ?= $(if $(wildcard .venv/bin/python),.venv/bin/python,python3)
# Options for install-deps.sh, e.g. DEPS_ARGS=--tui (--help lists them).
DEPS_ARGS        ?=

CMAKE_FLAGS := -DCMAKE_BUILD_TYPE=$(CMAKE_BUILD_TYPE) $(CMAKE_ARGS)
ifneq ($(strip $(PREFIX)),)
CMAKE_FLAGS += -DCMAKE_PREFIX_PATH=$(abspath $(PREFIX))
endif

# V=1 shows the build and every command, as `make build` does by itself.
V                ?=

.PHONY: all install-deps build built run check tui plot clean help
.DEFAULT_GOAL := build

all: build

install-deps:
	@./install-deps.sh $(DEPS_ARGS)

# Configure every time: cheap, and a cached configure would silently ignore
# a changed PREFIX.
build:
	cmake -S . -B $(BUILD_DIR) $(CMAKE_FLAGS)
	cmake --build $(BUILD_DIR)

# The same, quiet: one line when there is something to build, and all of the
# output when it fails.
ifneq ($(strip $(V)),)
built: build
else
LOG = $(BUILD_DIR)/build.log
built:
	@mkdir -p $(BUILD_DIR)
	@[ -x $(BUILD_DIR)/ccsds415 ] && [ -f $(LOG) ] && \
	    [ -z "$$(find *.cpp *.hpp CMakeLists.txt -newer $(LOG))" ] \
	    || echo "Building…"
	@{ cmake -S . -B $(BUILD_DIR) $(CMAKE_FLAGS) \
	   && cmake --build $(BUILD_DIR); } >$(LOG) 2>&1 \
	   || { cat $(LOG); rm -f $(LOG); exit 1; }
endif

# The program checks itself and exits non-zero on any failed check, so
# `make run` succeeding is the test.
run: built
	@mkdir -p $(OUT)
	@$(BUILD_DIR)/ccsds415 --out $(OUT) $(ARGS)

# The scene's Es/N0, measured where the receiver takes it: seconds.
check: built
	@$(BUILD_DIR)/ccsds415-scene-check

# The same run, drawn live at real time (q quits). Built only where FTXUI
# is found: see CMakeLists.txt.
tui: built
	@mkdir -p $(OUT)
	@[ -x $(BUILD_DIR)/ccsds415-tui ] || { \
	    echo "make tui needs FTXUI: run make install-deps DEPS_ARGS=--tui"; \
	    exit 1; }
	@$(BUILD_DIR)/ccsds415-tui --out $(OUT) $(ARGS)

# Plots what `make run` captured: numpy and matplotlib, no doppler wheel.
# PLOT_ARGS=--save writes PNGs beside the captures instead of showing them.
PLOT_ARGS ?=
# Asked before plot.py runs: an older Python stops at its first line.
PLOT_NEEDS = import sys; from importlib.util import find_spec; \
    sys.exit(sys.version_info < (3, 9) \
             or not (find_spec("numpy") and find_spec("matplotlib")))
plot:
	@$(PYTHON) -c '$(PLOT_NEEDS)' || { \
	    echo "make plot needs Python 3.9 or newer with numpy and" \
	         "matplotlib, and '$(PYTHON)' is not: run make install-deps"; \
	    exit 1; }
	@$(PYTHON) plot.py $(OUT) $(PLOT_ARGS)

clean:
	rm -rf $(BUILD_DIR)

help:
	@echo "rpm-consumer/ccsds-415 — the 415.1-B-1 receiver from C++"
	@echo
	@echo "  make install-deps       install what the project needs (dnf)"
	@echo "  make build              configure and compile"
	@echo "  make run                build, then run and self-check"
	@echo "  make check              measure the scene's Es/N0"
	@echo "  make tui                the same run drawn live (needs FTXUI)"
	@echo "  make plot               plot the captures (numpy, matplotlib)"
	@echo "  make clean              remove $(BUILD_DIR)/"
	@echo
	@echo "  DEPS_ARGS='<options>'   install-deps.sh's options (--help lists them)"
	@echo "  PREFIX=<dir>            where doppler is installed"
	@echo "  CMAKE_ARGS='<flags>'    more CMake options"
	@echo "  ARGS='<options>'        the program's options (--help lists them)"
	@echo "  OUT=<dir>               captures and plots (default $(BUILD_DIR)/out)"
	@echo "  PLOT_ARGS=--save        write PNGs rather than showing them"
	@echo "  V=1                     show the build"
	@echo "  CMAKE_BUILD_TYPE=<t>    default Release"
	@echo "  BUILD_DIR=<dir>         default build"
