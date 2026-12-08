# Spectral Dissector — VCV Library release tree (repo root layout)
# Copyright (C) 2026 Xiehuo — GPL-3.0-or-later
#
# The Library build passes RACK_DIR. Locally: make RACK_DIR=../sdk
#
# SD_LIBRARY_FULL_ONLY makes init() register exactly the two models listed in
# plugin.json (full module + EXP). Rack requires a 1:1 match between runtime
# models and the manifest; the Lite modules stay in src/ but are not registered
# and not listed here (they are development/source-only modules).
RACK_DIR ?= ../sdk

FLAGS +=
CFLAGS +=
CXXFLAGS +=

# IEEE-safe FP: keep the shipped binary's floating-point semantics aligned with
# the golden-model A/B test builds (Rack's default adds -funsafe-math-optimizations).
EXTRA_FLAGS += -fno-unsafe-math-optimizations
# Register only the two Library modules (see header comment above).
EXTRA_FLAGS += -DSD_LIBRARY_FULL_ONLY

LDFLAGS +=

SOURCES += $(wildcard src/*.cpp)

DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)
DISTRIBUTABLES += $(wildcard README*)
DISTRIBUTABLES += $(wildcard CHANGELOG*)

include $(RACK_DIR)/plugin.mk
