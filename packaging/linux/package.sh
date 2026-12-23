#!/usr/bin/env bash
# Builds "EWS-4-<version>-Linux-x64.tar.gz" with an install script for the current user.
# Usage: packaging/linux/package.sh <build dir> <version>
set -euo pipefail
BUILD="${1:-build}"; VERSION="${2:-1.0.0}"
ART="$BUILD/EWS4_artefacts/Release"; NAME="EWS-4-$VERSION-Linux-x64"; OUT="$BUILD/package/$NAME"
rm -rf "$BUILD/package"; mkdir -p "$OUT"
cp -R "$ART/VST3/EWS-4.vst3" "$OUT/"
cp "$ART/Standalone/EWS-4" "$OUT/"
cat > "$OUT/install.sh" <<'SH'
#!/usr/bin/env bash
# Installs for the current user: VST3 into ~/.vst3, the standalone app into ~/.local/bin
set -e
cd "$(dirname "$0")"
mkdir -p ~/.vst3 ~/.local/bin
rm -rf ~/.vst3/EWS-4.vst3 && cp -R EWS-4.vst3 ~/.vst3/
cp EWS-4 ~/.local/bin/ && chmod +x ~/.local/bin/EWS-4
echo "Installed. Rescan plugins in your DAW."
SH
chmod +x "$OUT/install.sh"
tar -C "$BUILD/package" -czf "$BUILD/package/$NAME.tar.gz" "$NAME"
echo "$BUILD/package/$NAME.tar.gz"
