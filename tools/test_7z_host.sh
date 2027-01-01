#!/usr/bin/env bash
# Host-only tests; never packages the null-output executable for PS3.
set -euo pipefail
cd "$(dirname "$0")/.."
project_dir="$PWD"
prefix="$project_dir/build/deps-host"
mkdir -p "$prefix/include" "$prefix/lib" build/xz-host build/libarchive-host
(cd vendor/zlib; bash configure --static --prefix="$prefix"; make -j2; make install)
make -C vendor/bzip2 -j2 libbz2.a
cp vendor/bzip2/libbz2.a "$prefix/lib/"
cp vendor/bzip2/bzlib.h "$prefix/include/"
(cd build/xz-host
 bash ../../vendor/xz/configure --prefix="$prefix" --enable-static --disable-shared \
  --disable-xz --disable-xzdec --disable-lzmadec --disable-lzmainfo --disable-doc \
  --disable-scripts --disable-nls --disable-threads
 make -j2; make install)
(cd build/libarchive-host
 CPPFLAGS="-I$prefix/include" LDFLAGS="-L$prefix/lib" \
 bash ../../vendor/libarchive/configure --enable-static --disable-shared \
  --without-openssl --without-nettle --without-expat --without-xml2 \
  --without-lz4 --without-zstd --without-lzo2 \
  --disable-bsdtar --disable-bsdcpio --disable-bsdcat --disable-bsdunzip
 make -j2)
for backend in normal null-write; do
 fs=src/fs_posix.c
 [[ "$backend" != null-write ]] || fs=tests/fs_null_write.c
 cc -O2 -std=c11 -Iinclude -Ivendor/libarchive/libarchive src/archive.c \
  src/fileops.c "$fs" src/cli.c build/libarchive-host/.libs/libarchive.a \
  -L"$prefix/lib" -llzma -lbz2 -lz -o "build/archiveflow-$backend"
done
AF_LARGE_CLI=build/archiveflow-null-write python3 tests/test_7z.py build/archiveflow-normal
