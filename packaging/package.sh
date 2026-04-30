#!/bin/bash
set -e

WORK_DIR=$(pwd)
APP_DIR="$WORK_DIR/AppDir"
BUILD_DIR="../build"

echo "=== Setting up Environment ==="
# Clean previous build
rm -rf "$APP_DIR" MyTerminal*.AppImage

# FUSE 不可用时用 --appimage-extract-and-run
export APPIMAGE_EXTRACT_AND_RUN=1

# Prepare tools
chmod +x linuxdeploy-aarch64.AppImage
chmod +x appimagetool-aarch64.AppImage
chmod +x linuxdeploy-plugin-gtk.sh

# Link tools to PATH
ln -sf appimagetool-aarch64.AppImage appimagetool
ln -sf linuxdeploy-plugin-gtk.sh linuxdeploy-plugin-gtk
export PATH="$WORK_DIR:$PATH"

echo "=== Installing Application ==="
# Install to AppDir
cd ..
meson install -C build --destdir "$APP_DIR"
cd packaging

# Fix prefix: Move usr/local/* to usr/
if [ -d "$APP_DIR/usr/local" ]; then
    echo "Fixing prefix..."
    cp -r "$APP_DIR/usr/local/"* "$APP_DIR/usr/"
    rm -rf "$APP_DIR/usr/local"
fi

# Ensure icon is in place for linuxdeploy
mkdir -p "$APP_DIR/usr/share/icons/hicolor/scalable/apps"
cp ../data/com.github.myterminal.svg "$APP_DIR/usr/share/icons/hicolor/scalable/apps/"

echo "=== Running LinuxDeploy ==="
./linuxdeploy-aarch64.AppImage \
    --appdir "$APP_DIR" \
    --plugin gtk \
    --output appimage \
    --icon-file "$APP_DIR/usr/share/icons/hicolor/scalable/apps/com.github.myterminal.svg" \
    --desktop-file "$APP_DIR/usr/share/applications/com.github.myterminal.desktop" \
    --custom-apprun "$WORK_DIR/AppRun" \
    --executable "$APP_DIR/usr/bin/myterminal"

echo "=== Packaging Complete ==="
ls -lh MyTerminal*.AppImage
