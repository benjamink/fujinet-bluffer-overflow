PRODUCT = bluffer
PLATFORMS += msdos
PLATFORMS += amiga
PLATFORMS += atari
PLATFORMS += c64
PLATFORMS += coco
PLATFORMS += apple2

# Which firmware the FujiNet runs:
#   make msdos                      fujinet-nio, through fujinet-nio-lib
#   make msdos FUJINET=fujinet      the original firmware, through fujinet-lib
# The results are kept apart, in r2r/nio and r2r/fujinet.
FUJINET ?= nio
ifeq ($(filter nio fujinet,$(FUJINET)),)
  $(error FUJINET must be nio or fujinet)
endif
export FUJINET

SRC_DIRS = src src/%PLATFORM% src/$(FUJINET)
INCLUDE_DIRS = src src/%PLATFORM%

# The C64 and the Apple II draw text with propfont itself, the others only use its fonts.
ifneq ($(filter c64 apple2,$(PLATFORM)),)
  SRC_DIRS += third_party/propfont/cc65
  INCLUDE_DIRS += third_party/propfont/cc65
endif
ifneq ($(filter coco apple2,$(PLATFORM)),)
  INCLUDE_DIRS += src/fonts
endif

# filecfg: settings in a file, appkey: in the FujiNet; planar: art and type for 320 x 200 in 16
# colors; cells: text on character screens
# A disk from the game lobby cannot be written to, and only the original firmware has the lobby.
MSDOS_CFG_nio = filecfg
MSDOS_CFG_fujinet = appkey
PLATFORM_COMBOS = \
  msdos+=$(MSDOS_CFG_$(FUJINET)),planar,fonts,cells \
  amiga+=filecfg,planar,fonts \
  atari+=appkey,cells \
  c64+=appkey,fonts \
  coco+=appkey \
  apple2+=appkey

CFLAGS_EXTRA_MSDOS = -ms -os -s -zq -w3
LDFLAGS_EXTRA_MSDOS = OPTION stack=4096
# The Atari's screen memory is at the top of RAM (RESERVED in src/atari/ui.c).
CFLAGS_EXTRA_ATARI = -Or -Cl
LDFLAGS_EXTRA_ATARI = -C src/atari/atari.cfg -Wl -D__RESERVED_MEMORY__=0x1C20,-D__STACKSIZE__=0x400 -m build/bluffer-atari.map
CFLAGS_EXTRA_C64 = -Or -Cl
LDFLAGS_EXTRA_C64 = -C src/c64/c64.cfg -Wl -D__STACKSIZE__=0x400 -m build/bluffer-c64.map
# For 32K: see src/coco/screen.h. What is loaded has to end below BASIC's stack.
CFLAGS_EXTRA_COCO = -O2 -fomit-frame-pointer -Wno-const --initial-s=8000
LDFLAGS_EXTRA_COCO = --org=2400 --limit=7EC0 --initial-s=8000
# Needs 64K, as ProDOS does.
CFLAGS_EXTRA_APPLE2 = -Or -Cl
LDFLAGS_EXTRA_APPLE2 = -C src/apple2/apple2.cfg -Wl -D__STACKSIZE__=0x400 -m build/bluffer-apple2.map
DISK_TYPE_C64 = d64
DISK_EXTRA_FILES_MSDOS = msdos/README.TXT
DISK_EXTRA_FILES_C64 = c64/readme.prg
DISK_EXTRA_FILES_AMIGA = amiga/bluffer.info:bluffer.info amiga/ReadMe:ReadMe

ifeq ($(FUJINET),fujinet)
  # The game lobby starts a disk with it.
  DISK_EXTRA_FILES_MSDOS += msdos/AUTOEXEC.BAT
  # Set here even if the environment has one: some workspaces do.
  FUJINET_LIB = 5.1.1
  ifeq ($(PLATFORM),amiga)
    $(error fujinet-lib has no Amiga version yet: only FUJINET=nio can be built)
  endif
else
  FUJINET_LIB = __UNDEFINED__
  ifeq ($(PLATFORM),coco)
    $(error fujinet-nio has no CoCo version yet: only FUJINET=fujinet can be built)
  endif
  ifeq ($(PLATFORM),apple2)
    $(error fujinet-nio has no Apple II version yet: only FUJINET=fujinet can be built)
  endif
  # MS-DOS: f5 and ioctl go through FUJINET.SYS, serial drives COM1 itself.
  NIO_MSDOS ?= f5
  NIO_LIB_msdos = fujinet-nio-msdos-$(NIO_MSDOS).lib
  NIO_LIB_amiga = fujinet-nio-amiga.a
  NIO_LIB_atari = fujinet-nio-atari.lib
  NIO_LIB_c64 = fujinet-nio-c64.lib
  # A copy inside this directory, so that defoogi can see it: make nio-lib
  NIO_COPY = lib/fujinet-nio
  NIO_LIB = $(NIO_COPY)/$(NIO_LIB_$(PLATFORM))
  EXTRA_INCLUDE += $(NIO_COPY)/include
  CFLAGS_EXTRA += -DFUJINET_NIO
  EXECUTABLE_EXTRA_DEPS = $(NIO_LIB)
  LDFLAGS_EXTRA_MSDOS += LIBRARY $(NIO_LIB)
  LIBS_EXTRA_AMIGA = $(NIO_LIB)
  LIBS_EXTRA_ATARI = $(NIO_LIB)
  LIBS_EXTRA_C64 = $(NIO_LIB)
endif

include mekkogx/toplevel-rules.mk

R2R_DIR = r2r/$(FUJINET)
BUILD_DIR = build/$(FUJINET)
CACHE_DIR = _cache/$(FUJINET)

ifeq ($(PLATFORM),)
clean::
	rm -rf r2r build _cache

# Builds fujinet-nio-lib from the checkout in FUJINET_NIO_LIB and copies what
# the programs need. Run it on a machine that has the toolchains.
NIO_TARGETS ?= msdos-$(NIO_MSDOS) amiga atari c64
.PHONY: nio-lib
nio-lib:
	tools/nio-lib.sh "$(FUJINET_NIO_LIB)" $(NIO_TARGETS)

# The game server and its tests
.PHONY: server test
server:
	cd server && CGO_ENABLED=0 go build -trimpath -ldflags=-s -o ../build/bluffer-server .
test:
	cd server && go vet ./... && go test ./...
endif

# HDB-DOS runs AUTOEXEC.BAS by itself.
coco/disk-post:: coco/autoexec.bas coco/readme.bas
	decb copy -t -0 coco/autoexec.bas $(DISK),AUTOEXEC.BAS
	decb copy -t -0 coco/readme.bas $(DISK),README.BAS

# In BASIC.SYSTEM: -README
apple2/disk-post:: apple2/readme.bas
	ac -bas $(DISK) README < apple2/readme.bas

ifneq ($(NIO_LIB_$(PLATFORM)),)
$(NIO_LIB):
	@echo "$@ is missing: run 'make nio-lib FUJINET_NIO_LIB=<checkout>' first" >&2; exit 1
endif
