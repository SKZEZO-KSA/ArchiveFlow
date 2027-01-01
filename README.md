# ArchiveFlow PS3 0.34 source update

Target build/ps3/ArchiveFlow-SKZEZO.pkg. Host tests only. Use Linux SDK setup below.
Run make ps3 with PS3 set to your signing data directory. Supply assets/PS3LOGO.DAT if required.

* Paste asks Yes or No (default No). Matching folders merge and files are staged individually.
  Cancelling a folder operation keeps completed changes. Check .afNNNN.bak after power loss.
* ZIP header errors can trigger a sequential retry with end-record count and decoder CRC checks.
  A failed extraction can leave partial output.
* Start byte splits from .001 and RAR sequences from .part1.rar or .part01.rar.
  Keep all parts together (up to 999). Native spanned ZIP, encryption and unsupported codecs
  are not guaranteed. No fixed GiB ceiling. FAT32 limits each file to 4 GiB minus one byte.
  Large dictionaries and indexes can exceed console memory. Reserve 16 MiB free space.
* Host regression on NTFS with MinGW and Python 3.11 from the project root

    gcc -O2 -DAF_HOST_ABI -Iinclude src/archive.c src/fileops.c src/cli.c tests/fs_win_test.c C:/Windows/System32/archiveint.dll -o af.exe
    python tests/windows_regression.py af.exe
    python tests/zip50_win.py large.zip
    af.exe test large.zip

Generator requires C:/MinGW/bin/zlib1.dll. Output expands to 50 GiB plus two bytes.
Separate sparse test uses a 50 GiB gap.

## Earlier release notes and setup

# ArchiveFlow PS3

Developed by SKZEZO.

A PS3 homebrew archive and file manager with English and Arabic interfaces.

- Extract ZIP/ZIP64, RAR/RAR5, 7z, TAR, GZ, BZ2 and XZ archives.
- Open split 7z archives from `.7z.001`; keep all numbered parts together.
- Keep 7z header offsets, skipped file sizes and BCJ2 main-stream sizes in 64 bits.
- Create ZIP64, 7z and TAR archives. RAR extraction only.
- Copy, cut, paste and rename files and folders.
- Browse HDD and USB storage with automatic USB detection.
- Support FAT32/exFAT read and write; NTFS read only.
- Show progress, elapsed time and free space.
- Format USB as FAT32 or exFAT after confirmation.

FAT32 limits individual files to 4 GiB minus one byte. USB formatting erases contents and requires one connected USB; physical formatting on HEN is not yet verified.

7z support includes Copy, LZMA/LZMA2, PPMd, Deflate, BZip2 and supported BCJ/BCJ2/Delta combinations. Encrypted 7z and third-party codecs such as Zstandard are not supported by this PS3 build. Large dictionaries and BCJ2 auxiliary streams must fit available memory; a 40+ GiB archive does not need to fit in RAM. Use internal HDD or exFAT for individual output files above the FAT32 limit.

Version 0.33 uses the official ps3dev nightly-2026-07-26 Linux SDK (GCC 7.2.0) and signs EBOOT with scetool 0.2.9 using the NPDRM/FREE settings and data from PS3 Tools Collection. The Win32 collection executables could not run in this environment; scetool was built natively from its upstream source. ELF flags match the earlier package. This is a compatibility change, not a confirmed diagnosis of the hardware failure.

Startup reached the UI loop in RPCS3 with HLE libraries and a Null renderer. The UI submits frames before asynchronous storage initialization. `USRDIR/startup.log` now starts in an early constructor before normal runtime constructors, then records each boot stage. Real PS3 display and extraction remain unverified.

The archive core passed 33 upstream 7z fixtures, split-volume checks and a synthetic 40 GiB + 31 byte Copy archive with discarded output on a host computer.

## Build

Use the tested [ps3dev SDK release](https://github.com/ps3dev/ps3dev/releases/tag/nightly-2026-07-26) and host build tools. Install [scetool 0.2.9](https://github.com/naehrwert/scetool), and obtain its `data` directory from PS3 Tools Collection. These external signing tools and data are not bundled here.

```sh
export PS3DEV=/path/to/ps3dev
export PSL1GHT="$PS3DEV"
export SCETOOL=/path/to/scetool
export PS3=/path/to/ps3tools/tools/scetool/data
bash tools/build_dependencies_ppu.sh
make ps3
```

Host regression tests (builds the bundled decoder): `bash tools/test_7z_host.sh`.

## Controls

L1/R1: panel · X: open · Triangle: actions · Circle: back/cancel · SELECT: language · R2: format USB · START: confirm exit.

## License

Application code: MIT. Bundled dependencies retain their own licenses.
