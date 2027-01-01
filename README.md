# ArchiveFlow PS3

**Version 0.34**

Developed by **SKZEZO**

ArchiveFlow is a PS3 homebrew archive and file manager with Arabic and English interfaces. It allows users to extract, create, manage, and transfer compressed archives and files directly on the PlayStation 3.

## Features

### Archive Management
- Extract ZIP, ZIP64, RAR, RAR5, 7z, TAR, GZ, BZ2 and XZ archives.
- Create ZIP64, 7z and TAR archives.
- Extract split 7z, RAR and supported ZIP archives.
- Support multiple compression methods, including LZMA, LZMA2, PPMd, Deflate and BZip2.
- Handle large archive offsets and file sizes using 64-bit values.

### File Management
- Copy, cut, paste and rename files and folders.
- Browse internal HDD and USB storage.
- Automatically detect connected USB devices.
- Merge matching folders during paste operations.
- Display operation progress, elapsed time and available storage.

### Storage Support
- FAT32: Read and write.
- exFAT: Read and write.
- NTFS: Read only.
- Format USB drives as FAT32 or exFAT after confirmation.

## Controls

| Button | Function |
|---|---|
| L1 / R1 | Switch panels |
| X | Open / Select |
| Triangle | Actions menu |
| Circle | Back / Cancel |
| SELECT | Change language |
| R2 | Format USB |
| START | Confirm exit |

## Important Notes

- FAT32 supports individual files up to 4 GiB minus one byte.
- Keep all archive parts together when extracting split archives.
- Up to 999 numbered parts are supported by the relevant split formats.
- Encrypted 7z archives and unsupported third-party codecs are not supported.
- Large compression dictionaries and indexes may exceed available console memory.
- Reserve at least 16 MiB of free space for operations.
- USB formatting permanently erases the drive contents.
- Cancelling a folder operation does not undo changes already completed.
- Interrupted operations may leave `.afNNNN.bak` backup files.
- Failed extraction can leave partially extracted files.

## Build Requirements

The PS3 build uses the official ps3dev nightly-2026-07-26 Linux SDK and scetool 0.2.9.

Required tools:
- PS3DEV / PSL1GHT SDK
- GCC and host build tools
- scetool 0.2.9
- PS3 signing data directory
- PS3LOGO.DAT when required

### Build Commands

```sh
export PS3DEV=/path/to/ps3dev
export PSL1GHT="$PS3DEV"
export SCETOOL=/path/to/scetool
export PS3=/path/to/ps3tools/tools/scetool/data

bash tools/build_dependencies_ppu.sh
make ps3
```

Target output:

`build/ps3/ArchiveFlow-SKZEZO.pkg`

## Host Testing

Host regression tests can be performed on Windows using MinGW and Python 3.11.

```sh
gcc -O2 -DAF_HOST_ABI -Iinclude src/archive.c src/fileops.c src/cli.c tests/fs_win_test.c C:/Windows/System32/archiveint.dll -o af.exe

python tests/windows_regression.py af.exe
python tests/zip50_win.py large.zip
af.exe test large.zip
```

The project includes tests for large ZIP archives, filesystem operations and large-file handling.

## Compatibility & Testing Status

- Archive core tested against 7z fixtures and split-volume cases.
- Large-file handling tested on a host computer.
- RPCS3 startup reached the application UI loop.
- Real PS3 display, extraction and physical USB formatting on HEN have not yet been fully verified.

## License

Application code: MIT License.

Bundled third-party dependencies retain their respective licenses.

---

**ArchiveFlow PS3 — Developed by SKZEZO**
