#!/bin/bash
# Installe (ou met à jour) /Applications/PushDJ.app à partir du dernier build (build/).
# A relancer après chaque build. Refuse si PushDJ de /Applications est ouvert (quittez-le d'abord : Cmd+Q).
set -euo pipefail
cd "$(dirname "$0")"
SRC="build/PushDJ_artefacts/Release/PushDJ.app"
DST="/Applications/PushDJ.app"
[ -d "$SRC" ] || { echo "Pas de build : make -C build -j10 PushDJ"; exit 1; }
if pgrep -f "$DST/Contents/MacOS/PushDJ" > /dev/null; then
    echo "PushDJ (Applications) est ouvert : quittez-le (Cmd+Q) puis relancez ce script."; exit 2
fi
TMP="/Applications/.PushDJ-install.app"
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
# ancien nom du logiciel : l'app TornaDAW est remplacée par PushDJ (ses données sont reprises au premier lancement)
OLD="/Applications/TornaDAW.app"
if [ -d "$OLD" ]; then
    if pgrep -f "$OLD/Contents/MacOS/TornaDAW" > /dev/null; then
        echo "Ancienne app $OLD encore ouverte : quittez-la puis supprimez-la (elle s'appelle maintenant PushDJ)."
    else
        rm -rf "$OLD" && echo "Ancienne app $OLD supprimee (remplacee par PushDJ)."
    fi
fi
echo "Installe : $DST ($(stat -f '%Sm' "$SRC/Contents/MacOS/PushDJ"))"
