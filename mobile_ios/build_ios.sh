#!/usr/bin/env bash
set -euo pipefail

# Builds two independent native arm64 iOS .ipa packages (Vietnamese & English)
# Requires macOS with Xcode Command Line Tools (runs automatically on GitHub Actions macos-latest)

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
CORE_DIR="$REPO_ROOT/switch_nx/src"
OUT_DIR="$SCRIPT_DIR/out"
mkdir -p "$OUT_DIR"

SDK_PATH="$(xcrun --sdk iphoneos --show-sdk-path)"
CC="$(xcrun --sdk iphoneos --find clang)"

build_edition() {
    local LANG="$1"
    local BUNDLE_ID="$2"
    local DISPLAY_NAME="$3"
    local IPA_NAME="$4"
    local ROMFS_DIR="$5"
    local BEZEL_PNG="$6"
    local ICON_JPG="$7"

    local WORK="$OUT_DIR/work_${LANG}"
    local APP="$WORK/Payload/KRace2001.app"
    rm -rf "$WORK"
    mkdir -p "$APP"

    echo "=== Compiling iOS arm64 binary ($LANG) ==="
    "$CC" -arch arm64 -isysroot "$SDK_PATH" -miphoneos-version-min=14.0 \
        -O2 -Wall -Wextra -fobjc-arc \
        -I"$CORE_DIR" -I"$SCRIPT_DIR" \
        "$SCRIPT_DIR/main.m" \
        "$SCRIPT_DIR/KRaceViewController.m" \
        "$CORE_DIR/z80.c" \
        "$CORE_DIR/ay8910.c" \
        "$CORE_DIR/lzhuf.c" \
        "$CORE_DIR/krace_hw.c" \
        -framework UIKit -framework Foundation -framework CoreGraphics \
        -framework QuartzCore -framework AudioToolbox -lm \
        -o "$APP/KRace2001"

    cp "$ROMFS_DIR/krace.exp" "$APP/krace.exp"
    cp "$ROMFS_DIR/KRACE.DAT" "$APP/KRACE.DAT"
    cp "$BEZEL_PNG" "$APP/bezel.png"

    sips -s format png -z 180 180 "$ICON_JPG" --out "$APP/AppIcon60x60@3x.png" >/dev/null

    cat > "$APP/Info.plist" << PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key><string>KRace2001</string>
    <key>CFBundleIdentifier</key><string>${BUNDLE_ID}</string>
    <key>CFBundleName</key><string>${DISPLAY_NAME}</string>
    <key>CFBundleDisplayName</key><string>${DISPLAY_NAME}</string>
    <key>CFBundleVersion</key><string>1.2.0</string>
    <key>CFBundleShortVersionString</key><string>1.2.0</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>LSRequiresIPhoneOS</key><true/>
    <key>MinimumOSVersion</key><string>14.0</string>
    <key>UIDeviceFamily</key><array><integer>1</integer><integer>2</integer></array>
    <key>UIStatusBarHidden</key><true/>
    <key>UIViewControllerBasedStatusBarAppearance</key><true/>
    <key>UIRequiresFullScreen</key><true/>
    <key>UISupportedInterfaceOrientations</key>
    <array>
        <string>UIInterfaceOrientationLandscapeLeft</string>
        <string>UIInterfaceOrientationLandscapeRight</string>
    </array>
    <key>CFBundleIcons</key>
    <dict>
        <key>CFBundlePrimaryIcon</key>
        <dict>
            <key>CFBundleIconFiles</key>
            <array><string>AppIcon60x60</string></array>
        </dict>
    </dict>
</dict>
</plist>
PLIST

    codesign --force --sign - "$APP" || true

    rm -f "$OUT_DIR/$IPA_NAME"
    (cd "$WORK" && zip -qr "$OUT_DIR/$IPA_NAME" Payload)
    echo "Built $OUT_DIR/$IPA_NAME"
}

build_edition "vi" "com.bonano.krace2001.vi" "Đua Ngựa Xèng" "K-Race_2001_VietHoa_iOS.ipa" \
    "$REPO_ROOT/switch_nx/romfs_vi" \
    "$REPO_ROOT/mobile_android/app/src/vi/assets/bezel.png" \
    "$REPO_ROOT/switch_nx/icon_vi.jpg"

build_edition "en" "com.bonano.krace2001.en" "K-Race 2001" "K-Race_2001_English_iOS.ipa" \
    "$REPO_ROOT/switch_nx/romfs_en" \
    "$REPO_ROOT/mobile_android/app/src/en/assets/bezel.png" \
    "$REPO_ROOT/switch_nx/icon_en.jpg"

ls -lh "$OUT_DIR"/*.ipa
