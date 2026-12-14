#!/bin/bash
# Installe (ou met à jour) /Applications/TornaDAW.app à partir du dernier build (build/).
# A relancer après chaque build. Refuse si TornaDAW de /Applications est ouvert (quittez-le d'abord : Cmd+Q).
set -euo pipefail
cd "$(dirname "$0")"
SRC="build/TornaDAW_artefacts/Release/TornaDAW.app"
DST="/Applications/TornaDAW.app"
[ -d "$SRC" ] || { echo "Pas de build : make -C build -j10 TornaDAW"; exit 1; }
if pgrep -f "$DST/Contents/MacOS/TornaDAW" > /dev/null; then
    echo "TornaDAW (Applications) est ouvert : quittez-le (Cmd+Q) puis relancez ce script."; exit 2
fi
TMP="/Applications/.TornaDAW-install.app"
rm -rf "$TMP"
ditto "$SRC" "$TMP"
codesign --force --deep -s - "$TMP" > /dev/null 2>&1 || true     # signature locale complète (icône et ressources comprises)
rm -rf "$DST"
mv "$TMP" "$DST"
# les copies de build ne doivent pas apparaître dans Spotlight (seule celle des Applications)
touch build/.metadata_never_index
[ -d build-live ] && touch build-live/.metadata_never_index
/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f "$DST" || true
touch "$DST"
echo "Installe : $DST ($(stat -f '%Sm' "$SRC/Contents/MacOS/TornaDAW"))"
