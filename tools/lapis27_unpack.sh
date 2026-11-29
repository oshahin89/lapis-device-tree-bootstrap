#!/bin/bash
# Unpack an iOS 27 IPSW for the lapis iOS 27 track (device/lapis_ios27_plan.md) into the layout
# hakios-xnu-kernel's image builders read:
#
#   DIR/rootfs/  DIR/cryptex/os/  DIR/cryptex/app/  DIR/dyld -> the shared cache  DIR/var.skel
#   DIR/DeviceTree.im4p (the chosen board's)  DIR/BuildManifest.plist
#
#   tools/lapis27_unpack.sh IPSW DIR [BOARD]        BOARD: the device tree's board, default d431ap
#
# Based on hakios-xnu-kernel's darwin/tools/unpack.sh (MIT), with its `ipsw fw aea` step replaced by
# hakios's darwin/tools/aea.py (keys from Apple's public fcs-key URL) so no extra binary is needed.
# Encrypted images already decrypted into DIR (NAME.dmg) are reused. Needs: unzip, 7z >= 23, cc,
# python3 with cryptography, liblzfse, and HAKIOS (default reference/hakios-xnu-kernel).
set -euo pipefail
shopt -s inherit_errexit
REPO=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
HAKIOS=${HAKIOS:-$REPO/reference/hakios-xnu-kernel}
[ $# -ge 2 ] && [ $# -le 3 ] || { sed -n '2,10p' "$0" | sed 's/^# \{0,1\}//' >&2; exit 1; }
IPSW=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
OUT=$2
BOARD=${3:-d431ap}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
for tool in unzip 7z cc python3; do
	command -v $tool > /dev/null || { echo "lapis27_unpack: $tool is not installed" >&2; exit 1; }
done
WORK=$OUT/unpack.tmp
mkdir -p "$WORK"
UNZBM=$WORK/unzbm
cc -O2 -w -o "$UNZBM" "$HAKIOS/kernel/deps/build/lzbitmap/unzbm.c" "$HAKIOS/kernel/deps/build/lzbitmap/libzbitmap.c"

unzip -o -q "$IPSW" BuildManifest.plist -d "$OUT"
python3 - "$OUT/BuildManifest.plist" "$BOARD" > "$WORK/parts" <<'PY'
import plistlib, sys
manifest = plistlib.load(open(sys.argv[1], 'rb'))
ids = [b for b in manifest['BuildIdentities']
       if b['Info'].get('DeviceClass') == sys.argv[2] and 'Erase' in b['Info'].get('Variant', '')]
if not ids:
    sys.exit(f'no Erase identity for {sys.argv[2]}')
m = ids[0]['Manifest']
print('version', manifest['ProductVersion'], manifest['ProductBuildVersion'])
for key, name in (('OS', 'rootfs'), ('Cryptex1,SystemOS', 'cryptex/os'), ('Cryptex1,AppOS', 'cryptex/app'),
                  ('DeviceTree', 'devicetree')):
    if key in m:
        print(name, m[key]['Info']['Path'])
PY
read -r _ version build < <(grep '^version ' "$WORK/parts")
echo "lapis27_unpack: iOS $version ($build), board $BOARD, into $OUT"

links() { # as unpack.sh: 7z writes a link leading out of its directory as an empty file and logs it
	python3 - "$1" "$2" <<'PY'
import os, sys
root, made = sys.argv[1], 0
for line in open(sys.argv[2], errors='replace'):
    if 'link' not in line or 'was ignored : ' not in line:
        continue
    path, target = line.split('was ignored : ', 1)[1].rstrip('\n').split(' : ', 1)
    place = os.path.join(root, path)
    if os.path.lexists(place):
        if os.path.islink(place) or not os.path.isfile(place) or os.path.getsize(place) != 0:
            sys.exit(f'{place} is not the empty file 7z leaves for a link')
        os.unlink(place)
    os.makedirs(os.path.dirname(place), exist_ok=True)
    os.symlink(target, place)
    made += 1
print(f'lapis27_unpack: {made} links made in {root}')
PY
}

image() { # image NAME PATH-IN-IPSW: path of the decrypted disk image on stdout
	local plain=$OUT/${1//\//-}.dmg
	if [ -s "$plain" ]; then echo "$plain"; return; fi
	if [ "${2%.aea}" != "$2" ]; then
		python3 "$HAKIOS/darwin/tools/aea.py" decrypt "$IPSW" "$2" "$plain.tmp" >&2
	else
		python3 "$HAKIOS/darwin/tools/aea.py" get "$IPSW" "$2" "$plain.tmp" >&2
	fi
	mv "$plain.tmp" "$plain"
	echo "$plain"
}

unpack() { # unpack NAME PATH-IN-IPSW
	local dir=$OUT/$1 img
	[ -f "$dir/.done" ] && { echo "lapis27_unpack: $1: there already"; return; }
	rm -rf "$dir"
	echo "lapis27_unpack: $1: $2"
	img=$(image "$1" "$2")
	7z x -y -snl "$img" -o"$dir" > "$WORK/7z-${1//\//-}.log" 2>&1 || true
	if [ "$1" = rootfs ]; then
		7z l -slt "$img" > "$WORK/listing" 2> /dev/null || true
		grep -q '^Path = private/var/' "$WORK/listing" || { echo "no /private/var in the listing" >&2; exit 1; }
		python3 "$HAKIOS/darwin/tools/mkvarskel.py" "$WORK/listing" > "$OUT/var.skel"
		rm "$WORK/listing"
	fi
	if grep -E '^ERROR' "$WORK/7z-${1//\//-}.log" | grep -v -e 'link .*was ignored' -e 'Unsupported Method' | grep -q .; then
		grep -E '^ERROR' "$WORK/7z-${1//\//-}.log" | grep -v -e 'link .*was ignored' -e 'Unsupported Method' | head >&2
		exit 1
	fi
	find "$dir" -type f -name '*:com.apple.decmpfs' -print0 | sed -z 's/:com\.apple\.decmpfs$//' |
		xargs -0 -r -n 200 "$UNZBM"
	local left
	left=$(find "$dir" -name '*:com.apple.*' | wc -l)
	[ "$left" -eq 0 ] || { echo "lapis27_unpack: $1: $left files are still compressed" >&2; exit 1; }
	links "$dir" "$WORK/7z-${1//\//-}.log"
	touch "$dir/.done"
	echo "lapis27_unpack: $1: $(du -sh "$dir" | cut -f1)"
}

while read -r name path; do
	case "$name" in
	rootfs | cryptex/os | cryptex/app) unpack "$name" "$path" ;;
	devicetree)
		unzip -o -q -j "$IPSW" "$path" -d "$WORK"
		mv "$WORK/$(basename "$path")" "$OUT/DeviceTree.im4p"
		echo "lapis27_unpack: device tree $(basename "$path")" ;;
	esac
done < "$WORK/parts"
ln -sfn cryptex/os/System/Library/Caches/com.apple.dyld "$OUT/dyld"
rm -rf "$WORK"
echo "lapis27_unpack: done: iOS $version ($build) in $OUT"
