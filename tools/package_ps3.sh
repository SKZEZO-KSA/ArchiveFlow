#!/usr/bin/env bash
set -euo pipefail
project_root="$(cd -- "$(dirname -- "$0")/.." && pwd)"
cd "$project_root"
input_elf="${1:-build/ps3/archiveflow.elf}"
content_id='UP0001-ARCF00001_00-ARCHIVEFLOW00001'
scetool_bin="${SCETOOL:-scetool}"
: "${PS3:?Set PS3 to the scetool data directory from PS3 Tools Collection}"
command -v "$scetool_bin" >/dev/null || { echo "Missing scetool" >&2; exit 1; }
for tool in ppu-readelf ppu-strip sprxlinker pkg; do
  command -v "$tool" >/dev/null || { echo "Missing tool: $tool" >&2; exit 1; }
done
[[ -f "$input_elf" ]] || { echo 'A genuine PPU ELF is required. No package generated.' >&2; exit 1; }
ppu-readelf -h "$input_elf" | rg -q 'PowerPC64|PowerPC' || { echo 'Input is not a PPU executable' >&2; exit 1; }
stage='build/ps3/pkg-stage'
rm -rf -- "$stage"
mkdir -p "$stage/USRDIR"
cp "$input_elf" build/ps3/package.elf
ppu-strip build/ps3/package.elf
sprxlinker build/ps3/package.elf
# NPDRM/FREE parameters from PS3 Tools Collection's eboot_fix.bat.
"$scetool_bin" --sce-type=SELF --compress-data=TRUE --skip-sections=TRUE \
 --key-revision=01 --self-auth-id=1010000001000003 \
 --self-ctrl-flags=4000000000000000000000000000000000000000000000000000000000000002 \
 --self-app-version=0001000000000000 --self-add-shdrs=TRUE \
 --self-vendor-id=01000002 --self-type=NPDRM \
 --self-fw-version=0003004000000000 --np-license-type=FREE \
 --np-content-id="$content_id" --np-app-type=EXEC --np-real-fname=EBOOT.BIN \
 --encrypt build/ps3/package.elf "$stage/USRDIR/EBOOT.BIN"
test -s "$stage/USRDIR/EBOOT.BIN" || { echo "scetool did not create EBOOT" >&2; exit 1; }
python3 tools/make_sfo.py "$stage/PARAM.SFO"
cp assets/ICON0.PNG "$stage/ICON0.PNG"
if [[ -f assets/PS3LOGO.DAT ]]; then cp assets/PS3LOGO.DAT "$stage/PS3LOGO.DAT"; fi
cp assets/ui-atlas.argb "$stage/USRDIR/ui-atlas.argb"
pkg --contentid="$content_id" "$stage/" build/ps3/ArchiveFlow-SKZEZO.pkg
# Keep the development PKG type used by the original working package.
# Do not convert it in-place to a different package class.
printf '%s\n' 'Built PKG. Installation/boot/extraction on real hardware still need verification.'
