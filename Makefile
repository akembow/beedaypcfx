# Convenience wrapper; the real driver is tools/build.py.
# Works with GNU make on Linux/macOS and with MSYS2 make on Windows.
PYTHON ?= python3

.PHONY: assets host pcfx disc emu all clean

assets:
	$(PYTHON) tools/build.py assets

host:
	$(PYTHON) tools/build.py host

pcfx:
	$(PYTHON) tools/build.py pcfx

disc:
	$(PYTHON) tools/build.py disc

emu:
	$(PYTHON) tools/build.py emu

all:
	$(PYTHON) tools/build.py all

clean:
	$(PYTHON) tools/build.py clean
