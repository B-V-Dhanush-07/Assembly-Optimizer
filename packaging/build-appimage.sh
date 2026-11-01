#!/usr/bin/env bash
# Builds dist/Assembly_Optimizer-x86_64.AppImage  (a single file that runs on most Linux distros).
#
#   ./packaging/build-appimage.sh        (or:  make appimage)
#
# It compiles inside an Ubuntu 22.04 container, because an AppImage built directly on a very
# new distro (e.g. Fedora 44) crashes at start-up. Needs: podman  (Fedora:  sudo dnf install podman
# Ubuntu: sudo apt install podman).
#
# The first run is slow: it installs the compiler and Qt into a saved image called
# "asmopt-builder". Every later run reuses that image and takes a minute or two.
#
# Intermediate files go to build/appimage/, only the finished AppImage goes to dist/.
set -e

HERE="$(cd "$(dirname "$0")" && pwd)"   # .../packaging
ROOT="$(dirname "$HERE")"               # project root
cd "$ROOT"
mkdir -p dist build
"$HERE/get-tools.sh"

# Build the tools image (cached after the first time). "-" = no build context.
podman build -t asmopt-builder - < "$HERE/Containerfile"

# Compile and package. The project folder is mounted at /work inside the container.
podman run --rm -v "$ROOT":/work:Z -w /work asmopt-builder bash -c '
  set -e
  export APPIMAGE_EXTRACT_AND_RUN=1 NO_STRIP=1 QMAKE=$(which qmake6)
  export PATH=/work/packaging/tools:$PATH
  rm -rf build/appimage
  cmake -S . -B build/appimage -DCMAKE_BUILD_TYPE=Release -DGUI_OUTPUT_DIR=/work/build/appimage/bin
  cmake --build build/appimage -j
  # Package the binary that was just built INSIDE the container (build/appimage/bin), never a
  # dist/asmopt-gui built earlier on the host: that one is linked against the host Qt and does
  # not match the Qt libraries bundled from the container.
  test -x /work/build/appimage/bin/asmopt-gui
  cd dist
  /work/packaging/tools/linuxdeploy-x86_64.AppImage --appdir /work/build/appimage/AppDir \
      -e /work/build/appimage/bin/asmopt-gui \
      -d /work/packaging/asmopt-gui.desktop -i /work/packaging/asmopt-gui.png \
      --plugin qt --output appimage
'
echo
echo "Done: $(ls -1 dist/*.AppImage)"