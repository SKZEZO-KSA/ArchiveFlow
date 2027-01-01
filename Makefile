CC ?= cc
CFLAGS ?= -O2 -std=c11 -Wall -Wextra -Werror -Wno-misleading-indentation
HOST_LIBS ?= -l:libarchive.so.13
.PHONY: host ps3 clean
host: build/archiveflow
build/archiveflow: src/archive.c src/fileops.c src/fs_posix.c src/cli.c include/af.h include/archive_api.h
	mkdir -p build
	$(CC) $(CFLAGS) -DAF_HOST_ABI -Iinclude src/archive.c src/fileops.c src/fs_posix.c src/cli.c $(HOST_LIBS) -o $@
ps3:
	$(MAKE) -f ps3/Makefile
clean:
	rm -rf build
