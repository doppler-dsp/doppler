# example-projects/windows-consumer/ccsds-415 -- the RPM project's commands,
# from an ordinary PowerShell or cmd. Each goal is make.ps1's, which finds
# the compiler itself; `make help` lists them.

# Read by make.ps1 from the environment; its header says what each one is.
export BUILD_DIR CMAKE_BUILD_TYPE PREFIX CMAKE_ARGS ARGS OUT PYTHON
export DEPS_ARGS PLOT_ARGS V

GOALS = build run tui console plot clean help install-deps
.PHONY: all $(GOALS)
.DEFAULT_GOAL := build

all: build

$(GOALS):
	@powershell -NoProfile -ExecutionPolicy Bypass -File make.ps1 $@
