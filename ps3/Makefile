# Source alpha; tool/library interfaces must be validated against installed SDK.
PS3DEV ?= /usr/local/ps3dev
PSL1GHT ?= $(PS3DEV)
PORTLIBS ?= $(PS3DEV)/portlibs/ppu
export PS3DEV PSL1GHT PORTLIBS
export PATH := $(PS3DEV)/bin:$(PS3DEV)/ppu/bin:$(PATH)
CC := ppu-gcc
CFLAGS := -O2 -std=gnu11 -DAF_PS3 -Wall -Wextra -Iinclude -Ips3 -I$(PSL1GHT)/ppu/include -I$(PORTLIBS)/include
LIBS := -L$(PORTLIBS)/lib -L$(PSL1GHT)/ppu/lib -larchive -lfatfs -lntfs_ext -llzma -lbz2 -lz -ltiny3d -lrsx -lgcm_sys -lio -lsysutil -lsysfs -llv2 -lm
ELF := build/ps3/archiveflow.elf
.PHONY: all pkg check
all: pkg
check:
	@command -v ppu-gcc >/dev/null || { echo 'PS3 compiler missing: install ps3dev first'; exit 1; }
	@test -f '$(PORTLIBS)/include/archive.h' || { echo 'Missing PPU libarchive headers and static library'; exit 1; }
	@test -f '$(PORTLIBS)/include/tiny3d.h' || { echo 'Missing Tiny3D'; exit 1; }
$(ELF): check src/archive.c src/fileops.c src/format.c ps3/usb_format.c ps3/fs_lv2.c ps3/fs_usb.c ps3/main.c ps3/ui-atlas.h include/af_display_name.h ps3/runtime_lock.c ps3/usb_watch.c
	mkdir -p build/ps3
	$(CC) $(CFLAGS) src/archive.c src/fileops.c src/format.c ps3/usb_format.c ps3/fs_lv2.c ps3/fs_usb.c ps3/main.c ps3/runtime_lock.c ps3/usb_watch.c $(LIBS) -o $@
pkg: $(ELF)
	bash tools/package_ps3.sh $(ELF)
