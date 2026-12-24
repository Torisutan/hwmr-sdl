#!/bin/bash
# pack.sh SYSTEM PROGRAM VERSION: puts a release file for windows-x64, windows-x86, linux-x86_64, linux-aarch64 or macos-arm64 into dist/.
# recomplauncher.json goes into each of them.
set -e
cd "$(dirname "$0")/.."
system=$1 program=$2 version=${3#v}
name=hwmr-sdl-$version-$system
rm -rf "dist/$name"
mkdir -p "dist/$name"
case $system in
windows-*)
    cp "$program" "dist/$name/hwmr.exe"
    cp recomplauncher.json README.md BUGS.md LICENSE "dist/$name/"
    (cd dist && 7z a -tzip -bd "$name.zip" "$name" > /dev/null)
    ;;
macos-*)
    app=dist/$name/hwmr.app/Contents
    mkdir -p "$app/MacOS" "$app/Resources" dist/icon.iconset
    cp "$program" "$app/MacOS/hwmr"
    sed "s/@VERSION@/$version/" packaging/Info.plist > "$app/Info.plist"
    for size in 16 32 128 256; do sips -z $size $size packaging/hwmr.png --out "dist/icon.iconset/icon_${size}x$size.png" > /dev/null; done
    iconutil -c icns dist/icon.iconset -o "$app/Resources/hwmr.icns"
    rm -r dist/icon.iconset
    codesign --force --sign - "dist/$name/hwmr.app"
    cp recomplauncher.json README.md BUGS.md LICENSE "dist/$name/"
    (cd dist && zip -qry "$name.zip" "$name")
    ;;
linux-*)
    dir=dist/$name
    mkdir -p "$dir/usr/bin" "$dir/usr/share/doc/hwmr-sdl"
    cp "$program" "$dir/usr/bin/hwmr"
    strip "$dir/usr/bin/hwmr"
    cp README.md BUGS.md LICENSE "$dir/usr/share/doc/hwmr-sdl/"
    cp recomplauncher.json packaging/hwmr.desktop packaging/hwmr.png "$dir/"
    ln -s hwmr.png "$dir/.DirIcon"
    ln -s usr/bin/hwmr "$dir/AppRun"
    tool=${APPIMAGETOOL:-dist/appimagetool}
    [ -x "$tool" ] || { curl -fsSL -o "$tool" "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-$(uname -m).AppImage"; chmod +x "$tool"; }
    ARCH=${system#linux-} APPIMAGE_EXTRACT_AND_RUN=1 "$tool" --no-appstream "$dir" "dist/$name.AppImage"
    ;;
*)
    echo "unknown system $system" >&2
    exit 2
esac
rm -r "dist/$name"
