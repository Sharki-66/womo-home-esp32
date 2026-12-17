#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2025-2026 Hajo Harms
# SPDX-License-Identifier: MIT
#
# Firmware-Release für das OTA-Update (firmware/shared/OTA.md):
#   tools/release.sh 1.2.0 ["Kurzbeschreibung"]
#
# 1. firmware/VERSION setzen, Display + Sensorboard bauen (signiert)
# 2. Signatur und eingebettete Version beider Images prüfen
# 3. manifest.json erzeugen (dist/release-<version>/)
# 4. nach Rückfrage: VERSION committen, Tag v<version>, Push, GitHub-Release
#
# Die Geräte holen sich das Manifest über .../releases/latest/download/manifest.json,
# ein Release wird also erst sichtbar, wenn es das neueste (kein Pre-Release) ist.
set -euo pipefail

VERSION="${1:-}"
NOTES="${2:-}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
FW="$ROOT/firmware"
IDF_EXPORT="${IDF_EXPORT:-/home/hajo/esp/v5.5.2/esp-idf/export.sh}"
KEY="$FW/shared/keys/ota_signing_key.pem"
PUB="$FW/shared/ota_signing_pub.pem"
DIST="$ROOT/dist/release-$VERSION"

die() { echo "FEHLER: $*" >&2; exit 1; }

[[ "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || die "Aufruf: $0 MAJOR.MINOR.PATCH [\"Kurzbeschreibung\"]"
[[ -f "$KEY" ]] || die "privater Schlüssel fehlt: $KEY (siehe firmware/shared/OTA.md)"
command -v gh >/dev/null || die "gh (GitHub CLI) nicht installiert"
git -C "$ROOT" rev-parse -q --verify "refs/tags/v$VERSION" >/dev/null && die "Tag v$VERSION existiert bereits"

CUR="$(head -n1 "$FW/VERSION")"
python3 - "$VERSION" "$CUR" <<'EOF' || die "Version $VERSION ist nicht größer als $CUR"
import sys
new, cur = (tuple(map(int, v.split('.'))) for v in sys.argv[1:3])
sys.exit(0 if new > cur else 1)
EOF

# Nur firmware/ und tools/ dürfen keine offenen Änderungen haben (Release = Stand im Repo)
if [[ -n "$(git -C "$ROOT" status --porcelain -- firmware tools | grep -v ' firmware/VERSION$' || true)" ]]; then
    git -C "$ROOT" status --short -- firmware tools
    die "offene Änderungen in firmware/ oder tools/ – erst committen"
fi

echo "$VERSION" > "$FW/VERSION"

# shellcheck disable=SC1090
source "$IDF_EXPORT" >/dev/null
for board in sensorboard display; do
    echo "== Build $board $VERSION"
    (cd "$FW/$board" && idf.py build >/dev/null) || die "Build $board fehlgeschlagen"
done

mkdir -p "$DIST"
cp "$FW/display/build/lvgl_porting.bin"         "$DIST/display.bin"
cp "$FW/sensorboard/build/womo_sensorboard.bin" "$DIST/sensorboard.bin"
# ELF nur lokal (nicht hochgeladen): zum Auswerten von Core Dumps/Backtraces dieser Version
cp "$FW/display/build/lvgl_porting.elf"         "$DIST/display.elf"
cp "$FW/sensorboard/build/womo_sensorboard.elf" "$DIST/sensorboard.elf"

for img in display sensorboard; do
    espsecure.py verify_signature --version 2 --keyfile "$PUB" "$DIST/$img.bin" 2>&1 \
        | grep -q "Signature block 0 verification successful" || die "$img.bin: Signatur ungültig"
    # esp_app_desc_t liegt hinter Image-Header (24 Byte) + Segment-Header (8 Byte), version bei +16
    v="$(python3 -c "import sys; d=open(sys.argv[1],'rb').read(); print(d[0x30:0x50].split(b'\0')[0].decode())" "$DIST/$img.bin")"
    [[ "$v" == "$VERSION" ]] || die "$img.bin meldet Version '$v' statt $VERSION"
done

python3 - "$DIST" "$VERSION" "$NOTES" <<'EOF'
import datetime, hashlib, json, os, sys
dist, version, notes = sys.argv[1:4]
m = {"version": version, "date": datetime.date.today().isoformat(), "notes": notes}
for img in ("display", "sensorboard"):
    data = open(os.path.join(dist, img + ".bin"), "rb").read()
    m[img] = {"size": len(data), "sha256": hashlib.sha256(data).hexdigest()}
json.dump(m, open(os.path.join(dist, "manifest.json"), "w"), indent=2)
print(json.dumps(m, indent=2))
EOF

echo
echo "Images und Manifest in $DIST"
read -r -p "Release v$VERSION jetzt committen, taggen, pushen und auf GitHub veröffentlichen? [j/N] " ok
if [[ "$ok" != "j" && "$ok" != "J" ]]; then
    echo "Abgebrochen. firmware/VERSION steht auf $VERSION (zurücksetzen mit: git checkout firmware/VERSION)"
    exit 0
fi

git -C "$ROOT" add firmware/VERSION
git -C "$ROOT" commit -m "Firmware $VERSION" >/dev/null
git -C "$ROOT" tag -a "v$VERSION" -m "Firmware $VERSION"
git -C "$ROOT" push origin HEAD "v$VERSION"
gh release create "v$VERSION" --repo Sharki-66/womo-home-esp32 --title "Firmware $VERSION" \
    --notes "${NOTES:-Firmware $VERSION für Display und Sensorboard (OTA).}" \
    "$DIST/manifest.json" "$DIST/display.bin" "$DIST/sensorboard.bin"
echo "Release v$VERSION veröffentlicht. Die Displays finden es bei der nächsten Prüfung (oder „Nach Updates suchen“)."
