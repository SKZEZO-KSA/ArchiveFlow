#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
project_root="$PWD"
export PS3DEV="${PS3DEV:-/usr/local/ps3dev}"
export PSL1GHT="${PSL1GHT:-$PS3DEV}"
export PORTLIBS="$PS3DEV/portlibs/ppu"
export PATH="$PS3DEV/bin:$PS3DEV/ppu/bin:$PATH"
mkdir -p "$PORTLIBS/include" "$PORTLIBS/lib" build/xz-ppu
make -C vendor/tiny3d/lib install -j2
cd vendor/zlib
CC=ppu-gcc AR=ppu-ar RANLIB=ppu-ranlib ./configure --prefix="$PORTLIBS" --static
make -j2 AR=ppu-ar ARFLAGS=rc RANLIB=ppu-ranlib
make install
cd "$project_root"
cd build/xz-ppu
ac_cv_header_stdbool_h=yes CC=ppu-gcc AR=ppu-ar RANLIB=ppu-ranlib CFLAGS="-O2 -std=gnu11" \
 "$project_root/vendor/xz/configure" --host=powerpc64-ps3-elf --prefix="$PORTLIBS" \
 --enable-static --disable-shared --disable-xz --disable-xzdec --disable-lzmadec \
 --disable-lzmainfo --disable-doc --disable-scripts --disable-nls --disable-threads
make -j2
make install
cd "$project_root"
make -C vendor/bzip2 libbz2.a CC=ppu-gcc AR=ppu-ar RANLIB=ppu-ranlib
cp vendor/bzip2/libbz2.a "$PORTLIBS/lib/"
cp vendor/bzip2/bzlib.h "$PORTLIBS/include/"
make -C vendor/fatfs -j2
cp vendor/fatfs/libfatfs.a "$PORTLIBS/lib/"
cp vendor/fatfs/include/*.h "$PORTLIBS/include/"
make -C vendor/ntfs-ext install -j2
bash tools/build_libarchive_ppu.sh "$project_root/vendor/libarchive"
echo 'Dependencies built. Tiny3D and zlib rebuilt; PSL1GHT is provided by the pinned SDK.'
