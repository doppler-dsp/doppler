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
# More CMake options, e.g. CMAKE_ARGS=-DCMAKE_CXX_COMPILER=clang++.
CMAKE_ARGS       ?=
# The program's own options, e.g. ARGS='--carrier lo --esn0 6'.
ARGS             ?=
# Where the telemetry goes, and the plots from it.
OUT              ?= $(BUILD_DIR)/out
# plot.py's Python: the one install-deps.sh made, if it did.
PYTHON           ?= $(if $(wildcard .venv/bin/python),.venv/bin/python,python3)
# Options for install-deps.sh, e.g. DEPS_ARGS=--no-plot (--help lists them).
DEPS_ARGS        ?=

CMAKE_FLAGS := -DCMAKE_BUILD_TYPE=$(CMAKE_BUILD_TYPE) $(CMAKE_ARGS)
ifneq ($(strip $(PREFIX)),)
CMAKE_FLAGS += -DCMAKE_PREFIX_PATH=$(abspath $(PREFIX))
endif

# V=1 shows the build and every command, as `make build` does by itself.
V                ?=

.PHONY: all install-deps build built run tui console plot clean help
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
	    [ -z "$$(find *.cpp *.hpp *.view CMakeLists.txt -newer $(LOG))" ] \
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

# The same on a screen, at real time (q quits).
tui: built
	@mkdir -p $(OUT)
	@$(BUILD_DIR)/ccsds415 --out $(OUT) --console --seconds 30 $(ARGS)

# Both carriers side by side, each started and stopped on its own. What runs
# is in carriers.view.
CONSOLE := $(if $(strip $(PREFIX)),$(abspath $(PREFIX))/bin/)doppler-console
console:
	@command -v $(CONSOLE) >/dev/null || { \
	    echo "make console needs the program $(CONSOLE), which is in the" \
	         "package doppler-dsp-tools: run ./install-deps.sh"; \
	    exit 1; }
	@$(MAKE) --no-print-directory built
	@$(CONSOLE) $(BUILD_DIR)/carriers.view

# Runs it with all of its telemetry, and plots that: numpy and matplotlib, no
# doppler wheel. PLOT_ARGS=--save writes PNGs beside the telemetry instead of
# showing them. Whether its Python will do is asked before the build.
PLOT_ARGS ?=
plot:
	@$(PYTHON) plot_needs.py || { \
	    echo "make plot needs Python 3.9 or newer with numpy and" \
	         "matplotlib, and '$(PYTHON)' is not: run ./install-deps.sh"; \
	    exit 1; }
	@$(MAKE) --no-print-directory built
	@mkdir -p $(OUT)
	@$(BUILD_DIR)/ccsds415 --out $(OUT) --telemetry-rate full $(ARGS)
	@$(PYTHON) plot.py $(OUT) $(PLOT_ARGS)

clean:
	rm -rf $(BUILD_DIR)

help:
	@echo "rpm-consumer/ccsds-415 — the 415.1-B-1 receiver from C++"
	@echo
	@echo "  make install-deps       install what the project needs (dnf)"
	@echo "  make build              configure and compile"
	@echo "  make run                build, then run and self-check"
	@echo "  make tui                the same on a screen, at real time"
	@echo "  make console            both carriers side by side, until q"
	@echo "  make plot               run with telemetry, and plot it"
	@echo "  make clean              remove $(BUILD_DIR)/"
	@echo
	@echo "  DEPS_ARGS='<options>'   install-deps.sh's options (--help lists them)"
	@echo "  PREFIX=<dir>            where doppler is installed"
	@echo "  CMAKE_ARGS='<flags>'    more CMake options"
	@echo "  ARGS='<options>'        the program's options (--help lists them)"
	@echo "  OUT=<dir>               telemetry and plots (default $(BUILD_DIR)/out)"
	@echo "  PLOT_ARGS=--save        write PNGs rather than showing them"
	@echo "  V=1                     show the build"
	@echo "  CMAKE_BUILD_TYPE=<t>    default Release"
	@echo "  BUILD_DIR=<dir>         default build"
