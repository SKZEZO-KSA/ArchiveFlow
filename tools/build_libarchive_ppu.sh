#!/usr/bin/env bash
# Bundled source already contains the callback-only PPU patches.
set -euo pipefail
source_dir="${1:?Pass the bundled vendor/libarchive directory}"
: "${PS3DEV:?Set PS3DEV to the installed SDK}"
export PSL1GHT="${PSL1GHT:-$PS3DEV}"
export PATH="$PS3DEV/bin:$PS3DEV/ppu/bin:$PATH"
portlibs_dir="$PS3DEV/portlibs/ppu"
source_dir="$(cd "$source_dir" && pwd)"
mkdir -p build/libarchive-ppu
cd build/libarchive-ppu
ac_cv_header_pthread_h=no ac_cv_func_fork=no ac_cv_func_vfork=no \
ac_cv_func_posix_spawnp=no ac_cv_header_spawn_h=no \
CC=ppu-gcc AR=ppu-ar RANLIB=ppu-ranlib \
CPPFLAGS="-I$portlibs_dir/include" LDFLAGS="-L$portlibs_dir/lib" \
"$source_dir/configure" --host="$(ppu-gcc -dumpmachine)" \
 --prefix="$portlibs_dir" --enable-static --disable-shared \
 --without-openssl --without-nettle --without-expat --without-xml2 \
 --without-lz4 --without-zstd --without-lzo2 \
 --disable-bsdtar --disable-bsdcpio --disable-bsdcat --disable-bsdunzip
# Refuse a build that would silently omit common 7z compression methods.
for feature in HAVE_LZMA_H HAVE_LIBLZMA HAVE_BZLIB_H HAVE_LIBBZ2 HAVE_ZLIB_H HAVE_LIBZ; do
 grep -q "^#define $feature 1$" config.h || {
  echo "Required archive decoder missing: $feature" >&2; exit 1;
 }
done
printf '\n#define AF_PS3_CALLBACKS_ONLY 1\n' >> config.h
make -j2
make install
