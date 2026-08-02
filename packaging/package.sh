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

echo "=== Checking Locale Files ==="
mkdir -p "$APP_DIR/usr/share/locale"
LOCALE_SOURCE_DIR=""
if [ -d "$BUILD_DIR/po" ]; then
    LOCALE_SOURCE_DIR="$BUILD_DIR/po"
elif [ -d "../po" ]; then
    LOCALE_SOURCE_DIR="../po"
fi

if [ -n "$LOCALE_SOURCE_DIR" ] && find "$LOCALE_SOURCE_DIR" -type f -name '*.mo' 2>/dev/null | grep -q .; then
    find "$LOCALE_SOURCE_DIR" -type f -name '*.mo' | while read -r mo_file; do
        rel_path="${mo_file#$LOCALE_SOURCE_DIR/}"
        target="$APP_DIR/usr/share/locale/$rel_path"
        mkdir -p "$(dirname "$target")"
        cp "$mo_file" "$target"
        echo "Copied locale: $rel_path"
    done
else
    echo "WARNING: no locale catalog (.mo) found in build/po or ../po."
    echo "         Ensure gettext tools (msgfmt) are installed before building."
fi

if [ -f "$APP_DIR/usr/share/locale/zh_CN/LC_MESSAGES/myterminal.mo" ]; then
    echo "Found locale: zh_CN/LC_MESSAGES/myterminal.mo"
else
    echo "WARNING: missing zh_CN locale catalog (.mo)."
    echo "         Ensure gettext tools (msgfmt) are installed before building."
fi

# Ensure icon is in place for linuxdeploy
mkdir -p "$APP_DIR/usr/share/icons/hicolor/scalable/apps"
cp ../data/com.github.myterminal.svg "$APP_DIR/usr/share/icons/hicolor/scalable/apps/"

# Ensure metainfo is in place for AppStream/AppImageHub
mkdir -p "$APP_DIR/usr/share/metainfo"
cp ../data/com.github.myterminal.metainfo.xml "$APP_DIR/usr/share/metainfo/"

# Create an empty GIO modules dir so AppRun's GIO_MODULE_DIR points at a real
# (empty) directory instead of falling back to scanning host gvfs modules,
# which triggers "undefined symbol" warnings on some systems.
mkdir -p "$APP_DIR/usr/lib/gio/modules"
# Placeholder so the directory survives AppImage packing.
echo "Intentionally empty: prevents host gvfs module loading" > "$APP_DIR/usr/lib/gio/modules/.keep"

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
