#!/usr/bin/env bash
# Builds "EWS-4-<version>-macOS.pkg" from a Release build. Signing and notarisation run only when their variables are set:
#   MAC_APP_SIGN_ID        "Developer ID Application: Name (TEAMID)"  - signs the plugins and the app
#   MAC_INSTALLER_SIGN_ID  "Developer ID Installer: Name (TEAMID)"    - signs the installer
#   MAC_NOTARY_PROFILE     keychain profile made with: xcrun notarytool store-credentials <profile> ...
# Usage: packaging/macos/package.sh <build dir> <version>
set -euo pipefail
BUILD="${1:-build}"; VERSION="${2:-1.0.0}"
ART="$BUILD/EWS4_artefacts/Release"; OUT="$BUILD/package"; ROOT="$OUT/root"
rm -rf "$OUT"; mkdir -p "$ROOT/vst3" "$ROOT/au" "$ROOT/app" "$OUT/pkgs"
cp -R "$ART/VST3/EWS-4.vst3" "$ROOT/vst3/"
cp -R "$ART/AU/EWS-4.component" "$ROOT/au/"
cp -R "$ART/Standalone/EWS-4.app" "$ROOT/app/"
if [ -n "${MAC_APP_SIGN_ID:-}" ]; then
  for b in "$ROOT/vst3/EWS-4.vst3" "$ROOT/au/EWS-4.component" "$ROOT/app/EWS-4.app"; do
    codesign --force --deep --options runtime --timestamp --sign "$MAC_APP_SIGN_ID" "$b"
  done
fi
pkgbuild --root "$ROOT/vst3" --install-location "/Library/Audio/Plug-Ins/VST3" --identifier com.ewsaudio.ews4.vst3 --version "$VERSION" "$OUT/pkgs/vst3.pkg"
pkgbuild --root "$ROOT/au" --install-location "/Library/Audio/Plug-Ins/Components" --identifier com.ewsaudio.ews4.au --version "$VERSION" "$OUT/pkgs/au.pkg"
pkgbuild --root "$ROOT/app" --install-location "/Applications" --identifier com.ewsaudio.ews4.app --version "$VERSION" "$OUT/pkgs/app.pkg"
cat > "$OUT/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
  <title>EWS-4 $VERSION</title>
  <options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
  <choices-outline><line choice="vst3"/><line choice="au"/><line choice="app"/></choices-outline>
  <choice id="vst3" title="VST3 plugin"><pkg-ref id="com.ewsaudio.ews4.vst3"/></choice>
  <choice id="au" title="Audio Unit (Logic Pro, GarageBand)"><pkg-ref id="com.ewsaudio.ews4.au"/></choice>
  <choice id="app" title="Standalone application"><pkg-ref id="com.ewsaudio.ews4.app"/></choice>
  <pkg-ref id="com.ewsaudio.ews4.vst3">vst3.pkg</pkg-ref>
  <pkg-ref id="com.ewsaudio.ews4.au">au.pkg</pkg-ref>
  <pkg-ref id="com.ewsaudio.ews4.app">app.pkg</pkg-ref>
</installer-gui-script>
XML
PKG="$OUT/EWS-4-$VERSION-macOS.pkg"
if [ -n "${MAC_INSTALLER_SIGN_ID:-}" ]; then
  productbuild --distribution "$OUT/distribution.xml" --package-path "$OUT/pkgs" --sign "$MAC_INSTALLER_SIGN_ID" "$PKG"
else
  productbuild --distribution "$OUT/distribution.xml" --package-path "$OUT/pkgs" "$PKG"
fi
if [ -n "${MAC_NOTARY_PROFILE:-}" ]; then
  xcrun notarytool submit "$PKG" --keychain-profile "$MAC_NOTARY_PROFILE" --wait
  xcrun stapler staple "$PKG"
fi
echo "$PKG"
