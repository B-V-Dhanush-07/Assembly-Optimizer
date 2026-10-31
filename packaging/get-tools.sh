#!/usr/bin/env bash
# Downloads the AppImage build tools into packaging/tools/ if they are not there yet.
# build-appimage.sh calls this automatically.

set -e

HERE="$(cd "$(dirname "$0")" && pwd)"
TOOLS="$HERE/tools"
mkdir -p "$TOOLS"

fetch() {   # fetch <file name> <url>
    local name="$1" url="$2" dest="$TOOLS/$1"
    if [[ -x "$dest" ]]; then
        echo "Have $name"
        return
    fi
    echo "Downloading $name"
    if command -v curl >/dev/null 2>&1; then
        curl -L --fail --progress-bar -o "$dest.part" "$url"
    elif command -v wget >/dev/null 2>&1; then
        wget -O "$dest.part" "$url"
    else
        echo "Error: need curl or wget." >&2
        exit 1
    fi
    mv "$dest.part" "$dest"
    chmod +x "$dest"
}

fetch linuxdeploy-x86_64.AppImage \
  "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage"

fetch linuxdeploy-plugin-qt-x86_64.AppImage \
  "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage"