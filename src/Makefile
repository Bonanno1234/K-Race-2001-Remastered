CC      ?= gcc
CFLAGS  ?= -O2 -Wall
PYTHON  ?= python3
SOURCE  ?= ../K\ Race.zip
BUILD   ?= ../build
DIST    ?= ../releases

.PHONY: all en vi clean

all:
	$(PYTHON) build_all.py --lang all --source "$(SOURCE)" --build-dir "$(BUILD)" --out-dir "$(DIST)"

en:
	$(PYTHON) build_all.py --lang en --source "$(SOURCE)" --build-dir "$(BUILD)" --out-dir "$(DIST)"

vi:
	$(PYTHON) build_all.py --lang vi --source "$(SOURCE)" --build-dir "$(BUILD)" --out-dir "$(DIST)"

clean:
	rm -rf "$(BUILD)"
