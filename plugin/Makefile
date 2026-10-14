#!/usr/bin/make -f
# PROBE 1.5 plugin (DPF)

NAME = PROBE

FILES_DSP = \
	ProbePlugin.cpp \
	Params.cpp \
	Settings.cpp \
	SeqDoc.cpp \
	FactoryData.cpp \
	DemoSongs.cpp \
	../src/engine/synth.cpp \
	../src/engine/seqplay.cpp \
	../src/engine/sequence.cpp \
	../src/engine/SampleKit.cpp \
	../src/engine/dsp.cpp \
	../src/engine/tables.cpp \
	../src/engine/patch.cpp \
	../src/engine/OrigTables44.cpp

ifneq ($(NOUI),1)
FILES_UI = \
	ProbeUI.cpp \
	../src/gui/Gui.cpp \
	../src/gui/Controls.cpp \
	../src/gui/Dialogs.cpp \
	../src/gui/Graphics.cpp \
	../src/gui/AssetsData.cpp \
	../src/gui/Theme.cpp \
	../src/gui/ToolWindows.cpp \
	../src/gui/SeqWindow.cpp \
	../src/engine/fftin.cpp
endif

include ../dpf/Makefile.plugins.mk

# bit-faithful floating point (no FMA contraction) like the original x87 code paths;
# -ffp-contract=off comes after -fno-fast-math, which would otherwise restore the compiler's default
# (clang fuses multiply-adds on ARM64 by default)
BUILD_CXX_FLAGS += -fno-fast-math -ffp-contract=off -std=gnu++17 $(PROBE_EXTRA_FLAGS)
ifeq ($(NOUI),1)
BUILD_CXX_FLAGS += -DDISTRHO_PLUGIN_HAS_UI=0
endif
LINK_FLAGS += $(PROBE_EXTRA_LDFLAGS)
ifeq ($(WINDOWS),true)
# native file dialogs (CoInitializeEx) in ProbeUI.cpp
LINK_FLAGS += -lole32
endif

TARGETS += vst3
TARGETS += clap
TARGETS += vst2
ifeq ($(MACOS),true)
# Audio Unit (.component) for Logic, GarageBand and other AU hosts
TARGETS += au
endif

all: $(TARGETS)
