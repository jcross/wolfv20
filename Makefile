# Builds WOLFV20.EXE (Wolfenstein 3D) and SPEARV20.EXE (Spear of Destiny) with Open Watcom v2 and
# NASM. GNU make, on Linux (the Open Watcom tools in $(WATCOM)/binl64).
#
#   make wolf                        build/WOLFV20.EXE
#   make spear                       build/SPEARV20.EXE
#   make                             both
#   make check                       compare the EXEs that were built with HASHES (sha256)
#   make wolf spear check            both, and compare them
#   make clean
#
# WATCOM is the Open Watcom v2 installation, NASM the nasm program. HASHES holds the sha256 of
# each EXE as built with the toolchain named in README.md; another compiler or NASM version
# builds a working game with other bytes.

WATCOM ?= /opt/watcom
NASM   ?= nasm
OUT    ?= build

export WATCOM
export INCLUDE := $(WATCOM)/h
export PATH := $(WATCOM)/binl64:$(PATH)

SRC := $(abspath src)

# 16-bit DOS, medium model (far code, near data), 186 instructions, inline 8087 code with
# emulator fixups, C99, word-aligned structs and int-sized enums, signed char (the Borland C++
# 3.x settings the game was written for), no stack checks.
CFLAGS    = -bt=dos -mm -1 -fpi -fp2 -za99 -zp2 -ei -j -s -zq -w3 \
            -wcd=202 -wcd=303 -wcd=1180 -wcd=1181 -wcd=200 -e=200
NASMFLAGS = -f obj -w+all
LDFLAGS   = 'system dos' 'option quiet' 'option caseexact' 'option stack=4096' 'option dosseg'

# Link order: id's WOLF3D.PRJ. Spear of Destiny leaves out WL_TEXT.C (Wolfenstein's help and
# end texts), as id's Spear projects did.
# FULLDETAIL's full-detail renderer, FD_DR_A.ASM and FD_SC_A.ASM, is linked right after the 4-pixel
# renderer's WL_DR_A.ASM and WL_SC_A.ASM, FULLDET.C right after FD_DR_A.ASM (FULLDET.H).
SOURCES = WL_MAIN.C WL_TEXT.C WL_MENU.C WL_INTER.C WL_GAME.C WL_PLAY.C \
          WL_DEBUG.C WL_DRAW.C WL_DR_A.ASM FD_DR_A.ASM FULLDET.C \
          WL_SCALE.C WL_SC_A.ASM FD_SC_A.ASM WL_STATE.C \
          WL_AGENT.C WL_ACT1.C WL_ACT2.C SIGNON.ASM GAMEPAL.ASM \
          ID_CA.C ID_IN.C ID_MM.C ID_PM.C ID_SD.C ID_SD_A.ASM ID_US_1.C \
          ID_US_A.ASM ID_VL.C ID_VH.C ID_VL_A.ASM ID_VH_A.ASM
SPEAR_SOURCES = $(filter-out WL_TEXT.C,$(SOURCES))

WOLF_OBJS  = $(addprefix $(OUT)/wolf/,$(addsuffix .obj,$(basename $(SOURCES))))
SPEAR_OBJS = $(addprefix $(OUT)/spear/,$(addsuffix .obj,$(basename $(SPEAR_SOURCES))))
HEADERS    = $(wildcard src/*.H src/*.INC src/*.EQU src/*.BIN)

.PHONY: all wolf spear check check-wolf check-spear clean
all: wolf spear
wolf: $(OUT)/WOLFV20.EXE
spear: $(OUT)/SPEARV20.EXE

$(OUT)/wolf $(OUT)/spear:
	mkdir -p $@

# Wolfenstein 3D: no defines
$(OUT)/wolf/%.obj: src/%.C $(HEADERS) | $(OUT)/wolf
	cd $(OUT)/wolf && wcc $(CFLAGS) -i=$(SRC) -fo=$(abspath $@) $(abspath $<)
$(OUT)/wolf/%.obj: src/%.ASM $(HEADERS) | $(OUT)/wolf
	cd $(OUT)/wolf && $(NASM) $(NASMFLAGS) -I$(SRC)/ -o $(abspath $@) $(abspath $<)

# Spear of Destiny: SPEAR
$(OUT)/spear/%.obj: src/%.C $(HEADERS) | $(OUT)/spear
	cd $(OUT)/spear && wcc $(CFLAGS) -dSPEAR -i=$(SRC) -fo=$(abspath $@) $(abspath $<)
$(OUT)/spear/%.obj: src/%.ASM $(HEADERS) | $(OUT)/spear
	cd $(OUT)/spear && $(NASM) $(NASMFLAGS) -DSPEAR -I$(SRC)/ -o $(abspath $@) $(abspath $<)

# FULLDET.C's code is in the full-detail renderer's segment, FD_TEXT, where FD_DR_A.ASM's raycaster
# calls its Hit* functions near
$(OUT)/wolf/FULLDET.obj $(OUT)/spear/FULLDET.obj: CFLAGS += -nt=FD_TEXT

# The link: a wlink directive file per game
$(OUT)/WOLFV20.EXE: $(WOLF_OBJS)
	printf '%s\n' $(LDFLAGS) 'name $(abspath $@)' 'option map=$(abspath $(OUT))/WOLFV20.MAP' \
	    $(patsubst %,'file %',$(abspath $(WOLF_OBJS))) > $(OUT)/wolf/link.lnk
	wlink @$(OUT)/wolf/link.lnk

$(OUT)/SPEARV20.EXE: $(SPEAR_OBJS)
	printf '%s\n' $(LDFLAGS) 'name $(abspath $@)' 'option map=$(abspath $(OUT))/SPEARV20.MAP' \
	    $(patsubst %,'file %',$(abspath $(SPEAR_OBJS))) > $(OUT)/spear/link.lnk
	wlink @$(OUT)/spear/link.lnk

# check: the EXEs already built, and those this make is asked for (make wolf spear check)
GOALS = $(patsubst all,wolf spear,$(MAKECMDGOALS))
check: $(if $(or $(wildcard $(OUT)/WOLFV20.EXE),$(filter wolf,$(GOALS))),check-wolf) \
       $(if $(or $(wildcard $(OUT)/SPEARV20.EXE),$(filter spear,$(GOALS))),check-spear)
	@test -n "$^" || { echo "nothing built: make wolf / make spear first"; exit 1; }
check-wolf: $(OUT)/WOLFV20.EXE
check-spear: $(OUT)/SPEARV20.EXE
check-wolf check-spear:
	@exe=$(notdir $<); \
	if grep -q " $$exe\$$" HASHES; then grep " $$exe\$$" HASHES | (cd $(OUT) && sha256sum -c -); \
	else echo "$$exe: no hash in HASHES at this revision"; fi

clean:
	rm -rf $(OUT)
