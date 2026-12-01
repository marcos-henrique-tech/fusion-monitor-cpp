#!/usr/bin/env bash
# Gera out/installer/NyFusionMonitor-<versão>-macos-intel.dmg (Intel x86_64, ad hoc).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"

export PATH="/usr/bin:/bin:/usr/sbin:/sbin:/usr/local/bin:${PATH:-}"

QT_PREFIX="${CMAKE_PREFIX_PATH:-}"
if [[ -z "$QT_PREFIX" && -n "${Qt6_DIR:-}" ]]; then
    QT_PREFIX="$(cd "${Qt6_DIR}/../../.." && pwd)"
fi
if [[ -z "$QT_PREFIX" ]]; then
    for cand in "$HOME"/Qt/6.*/macos; do
        if [[ -f "$cand/lib/cmake/Qt6/Qt6Config.cmake" ]]; then
            QT_PREFIX="$cand"
        fi
    done
fi
if [[ -z "$QT_PREFIX" || ! -x "$QT_PREFIX/bin/macdeployqt" ]]; then
    echo "Não achei o Qt 6 (macdeployqt). Defina CMAKE_PREFIX_PATH ou instale em ~/Qt/6.x/macos." >&2
    exit 1
fi

CMAKE_BIN="${CMAKE_BIN:-}"
if [[ -z "$CMAKE_BIN" ]]; then
    if [[ -x /Users/nyfari/Applications/CLion.app/Contents/bin/cmake/mac/x64/bin/cmake ]]; then
        CMAKE_BIN="/Users/nyfari/Applications/CLion.app/Contents/bin/cmake/mac/x64/bin/cmake"
    elif command -v cmake >/dev/null 2>&1; then
        CMAKE_BIN="$(command -v cmake)"
    else
        echo "cmake não encontrado." >&2
        exit 1
    fi
fi

BUILD_DIR="${BUILD_DIR:-$ROOT/cmake-build-release}"
if [[ ! -f "$BUILD_DIR/CMakeCache.txt" ]]; then
    echo "==> Configurando Release em $BUILD_DIR"
    "$CMAKE_BIN" -S "$ROOT" -B "$BUILD_DIR" -G "Unix Makefiles" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_PREFIX_PATH="$QT_PREFIX" \
        -DCMAKE_C_COMPILER=/Library/Developer/CommandLineTools/usr/bin/clang \
        -DCMAKE_CXX_COMPILER=/Library/Developer/CommandLineTools/usr/bin/clang++
fi
echo "==> Compilando Release"
"$CMAKE_BIN" --build "$BUILD_DIR" --target ny_fusion_monitor -j "$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

BIN=""
for cand in "$ROOT/bin/Release/ny_fusion_monitor" "$BUILD_DIR/bin/Release/ny_fusion_monitor"; do
    if [[ -x "$cand" ]]; then
        BIN="$cand"
        break
    fi
done
if [[ -z "$BIN" ]]; then
    echo "Binário Release não encontrado." >&2
    exit 1
fi

# Versão a partir do ny_version.hpp gerado pelo CMake.
GEN="$BUILD_DIR/generated/ny_version.hpp"
if [[ ! -f "$GEN" ]]; then
    echo "ny_version.hpp gerado não encontrado em $GEN" >&2
    exit 1
fi
VERSION_NUMERIC="$(sed -n 's/.*NY_VERSION_NUMERIC "\(.*\)".*/\1/p' "$GEN" | head -1)"
PRERELEASE="$(sed -n 's/.*NY_VERSION_PRERELEASE "\(.*\)".*/\1/p' "$GEN" | head -1)"
VERSION_DISPLAY="$(sed -n 's/.*NY_VERSION_DISPLAY "\(.*\)".*/\1/p' "$GEN" | head -1)"
[[ -n "$VERSION_NUMERIC" ]] || { echo "Falha ao ler a versão."; exit 1; }
TAG="$VERSION_NUMERIC"
if [[ -n "$PRERELEASE" ]]; then
    TAG="${VERSION_NUMERIC}-$(echo "$PRERELEASE" | tr '[:upper:]' '[:lower:]')"
fi

STAGING="/tmp/ny-fusion-monitor-dmg-staging"
DMG_ROOT="$STAGING/dmg"
APP="$DMG_ROOT/NyFusion Monitor.app"
rm -rf "$STAGING"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources" "$APP/Contents/Resources/iconset.iconset"

# Ícone a partir dos tiles quadrados (256 é a maior fonte fiel).
TILE="$ROOT/src/ui/resources/icons"
ICONSET="$APP/Contents/Resources/iconset.iconset"
sips -z 16 16     "$TILE/fm-tile-dark-32.png"  --out "$ICONSET/icon_16x16.png" >/dev/null
sips -z 32 32     "$TILE/fm-tile-dark-32.png"  --out "$ICONSET/icon_16x16@2x.png" >/dev/null
sips -z 32 32     "$TILE/fm-tile-dark-32.png"  --out "$ICONSET/icon_32x32.png" >/dev/null
sips -z 64 64     "$TILE/fm-tile-dark-64.png"  --out "$ICONSET/icon_32x32@2x.png" >/dev/null
sips -z 128 128   "$TILE/fm-tile-dark-128.png" --out "$ICONSET/icon_128x128.png" >/dev/null
sips -z 256 256   "$TILE/fm-tile-dark-256.png" --out "$ICONSET/icon_128x128@2x.png" >/dev/null
sips -z 256 256   "$TILE/fm-tile-dark-256.png" --out "$ICONSET/icon_256x256.png" >/dev/null
sips -z 512 512   "$TILE/fm-tile-dark-256.png" --out "$ICONSET/icon_256x256@2x.png" >/dev/null
sips -z 512 512   "$TILE/fm-tile-dark-256.png" --out "$ICONSET/icon_512x512.png" >/dev/null
sips -z 1024 1024 "$TILE/fm-tile-dark-256.png" --out "$ICONSET/icon_512x512@2x.png" >/dev/null
iconutil -c icns -o "$APP/Contents/Resources/AppIcon.icns" "$ICONSET"
rm -rf "$ICONSET"

# Info.plist com a versão do CMake.
sed -e "s/@PROJECT_VERSION@/${VERSION_NUMERIC}/g" \
    -e "s/@NY_VERSION_DISPLAY@/${VERSION_DISPLAY}/g" \
    "$ROOT/packaging/macos/Info.plist.in" > "$APP/Contents/Info.plist"

cp "$BIN" "$APP/Contents/MacOS/NyFusionMonitor"
chmod +x "$APP/Contents/MacOS/NyFusionMonitor"
cp "$ROOT/LICENSE" "$APP/Contents/Resources/LICENSE"
cp "$ROOT/THIRD_PARTY.md" "$APP/Contents/Resources/THIRD_PARTY.md"
cp "$ROOT/packaging/macos/uninstall.sh" "$APP/Contents/Resources/uninstall.sh"
cp "$ROOT/packaging/macos/com.nyfari.NyFusionMonitor.plist" "$APP/Contents/Resources/com.nyfari.NyFusionMonitor.plist"
chmod +x "$APP/Contents/Resources/uninstall.sh"

echo "==> macdeployqt"
"$QT_PREFIX/bin/macdeployqt" "$APP" -always-overwrite -no-codesign

# No macOS recente, com.apple.macl no diretório do projeto faz o codesign
# recusar ("resource fork, Finder information, or similar detritus").
# O staging já está em /tmp; ditto extra descarta macl/ACL antes de assinar.
CLEAN_ROOT="/tmp/ny-fusion-monitor-app-clean"
CLEAN_APP="$CLEAN_ROOT/NyFusion Monitor.app"
rm -rf "$CLEAN_ROOT"
mkdir -p "$CLEAN_ROOT"
ditto --norsrc --noextattr --noqtn --noacl "$APP" "$CLEAN_APP"
rm -rf "$APP"
mv "$CLEAN_APP" "$APP"
rm -rf "$CLEAN_ROOT"

echo "==> codesign ad hoc"
codesign --sign - --force --deep --timestamp=none "$APP"
codesign --verify --verbose=2 "$APP"

# Disco: app + atalho Aplicativos + licença + desinstalador na raiz do volume.
ln -s /Applications "$DMG_ROOT/Aplicativos"
cp "$ROOT/LICENSE" "$DMG_ROOT/LICENSE"
cp "$ROOT/packaging/macos/uninstall.sh" "$DMG_ROOT/uninstall.sh"
cp "$ROOT/packaging/macos/README.md" "$DMG_ROOT/LEIA-ME.txt"
chmod +x "$DMG_ROOT/uninstall.sh"

OUT_DIR="$ROOT/out/installer"
mkdir -p "$OUT_DIR"
DMG="$OUT_DIR/NyFusionMonitor-${TAG}-macos-intel.dmg"
rm -f "$DMG"
VOLNAME="NyFusion Monitor"
echo "==> hdiutil $DMG"
hdiutil create -volname "$VOLNAME" -srcfolder "$DMG_ROOT" -ov -format UDZO -imagekey zlib-level=9 "$DMG"
ls -lh "$DMG"
echo "Pronto: $DMG"
