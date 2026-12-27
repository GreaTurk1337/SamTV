#!/bin/bash
# Run in the MSYS2 UCRT64 shell after a build: makes dist/<name>-<version>-windows-x64.zip and its SHA-256.
set -euo pipefail
cd "$(dirname "$0")"
name=$(sed -n 's/^project(\([^ ]*\) VERSION.*/\1/p' CMakeLists.txt)
version=$(sed -n 's/^project([^ ]* VERSION \([^ ]*\).*/\1/p' CMakeLists.txt)
[ -d dist ] && { echo "Move the old dist folder away first."; exit 1; }
out=dist/$name
mkdir -p "$out/licenses"
cp "build/$name.exe" /ucrt64/bin/WebView2Loader.dll "$out/"
strip "$out/$name.exe"
"$(ls /ucrt64/bin/windeployqt*.exe | head -1)" --release --no-translations --no-system-d3d-compiler --skip-plugin-types generic,qmltooling --qmldir qml "$out/$name.exe" > dist/windeployqt.log 2>&1
# It copies all of QtQuick, but the interface needs only these modules.
find "$out/qml/QtQuick" "$out/qml/QtQml" -mindepth 1 -maxdepth 1 -type d ! -name Window ! -name Models ! -name WorkerScript -exec rm -r {} +
# windeployqt only brings Qt; ldd finds the other libraries, including indirect ones.
find "$out" \( -name '*.dll' -o -name '*.exe' \) -exec ldd {} \; | grep -o '/ucrt64/bin/[^ ]*' | sort -u | xargs -I{} cp -n {} "$out/"
printf '[Paths]\nPrefix=.\nPlugins=.\nQmlImports=qml\n' > "$out/qt.conf"  # this Qt looks in its MSYS2 folder otherwise

# Which package every library comes from, with its licence texts and the address of its source code.
find "$out" -name '*.dll' | while read -r dll; do
    source=$(find /ucrt64/bin /ucrt64/share/qt6 /ucrt64/lib/qt6 -name "$(basename "$dll")" 2>/dev/null | while read -r f; do cmake -E compare_files "$f" "$dll" 2>/dev/null && echo "$f" && break; done || true)
    [ -n "$source" ] || { echo "Unknown origin: $dll" >&2; exit 1; }
    pacman -Qqo "$source"
done | sort -u > dist/packages
{
    echo "Libraries in this folder, unchanged from MSYS2 (https://www.msys2.org), with their licences and complete source code."
    while read -r package; do
        info=$(cat /var/lib/pacman/local/"$package"-[0-9]*/desc)
        field() { awk -v f="%$1%" '$0==f{on=1;next} /^$/{on=0} on' <<< "$info" | paste -sd, | sed 's/,/, /g'; }
        echo
        echo "$(field NAME) $(field VERSION)"
        echo "  Licence: $(field LICENSE)"
        echo "  Project: $(field URL)"
        echo "  Source:  https://repo.msys2.org/mingw/sources/$(field BASE)-$(field VERSION).src.tar.zst"
        texts=${package#mingw-w64-ucrt-x86_64-}
        # The ICU package has no licence file, so this repository holds a copy.
        if [ -d "/ucrt64/share/licenses/$texts" ]; then cp -r "/ucrt64/share/licenses/$texts" "$out/licenses/"; else cp -r "licenses/$texts" "$out/licenses/"; fi
    done < dist/packages
} > "$out/licenses/LIBRARIES.txt"
cp LICENSE README.md THIRD_PARTY_NOTICES.md "$out/"
( cd dist && cmake -E tar cf "$name-$version-windows-x64.zip" --format=zip "$name" && sha256sum "$name-$version-windows-x64.zip" | tee "$name-$version-windows-x64.zip.sha256" )
echo "$(grep -c . dist/packages) library packages"
