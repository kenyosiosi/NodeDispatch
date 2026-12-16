#!/usr/bin/env bash
# -----------------------------------------------------------------------------
# NodeDispatch - ZIP portable para Linux (S4.12)
#
# Compila en Release con SFML y libstdc++ estaticos, y deja en dist/ un ZIP con
# el binario, la fuente y un LEEME. No requiere sudo ni instalar nada.
# Uso: bash scripts/package-linux.sh
# -----------------------------------------------------------------------------
set -euo pipefail
cd "$(dirname "$0")/.."

BUILD_DIR=build-release
VERSION=$(awk '/^project\(NodeDispatch/{f=1} f && /VERSION/ {print $2; exit}' CMakeLists.txt)
# El enunciado pide literalmente NodeDispatch.zip con un ejecutable NodeDispatch.
NAME="NodeDispatch"
# SFML y DeSiGNAR se compilan enteros: en WSL, un cc1plus por nucleo agota la
# memoria del VM y lo deja sin responder. Cuatro es suficiente y seguro.
JOBS="${JOBS:-4}"

echo "==> Configurando (Release, SFML estatico)"
cmake -S . -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release -DBUILD_SFML=ON

echo "==> Compilando la GUI"
cmake --build "$BUILD_DIR" --target nodedispatch_gui --parallel "$JOBS"

echo "==> Armando dist/$NAME"
rm -rf "dist/$NAME" "dist/$NAME.zip" "dist/assets" "dist/LEEME.txt" "dist/run.sh"
mkdir -p dist
cp "$BUILD_DIR/nodedispatch_gui" "dist/$NAME"
cp -r assets "dist/assets"

cat > "dist/run.sh" <<'EOF'
#!/usr/bin/env bash
# Abre NodeDispatch desde su carpeta: ahi viven assets/ y los datos.
cd "$(dirname "$0")"
exec ./NodeDispatch "$@"
EOF
chmod +x "dist/run.sh"

cat > "dist/LEEME.txt" <<EOF
NodeDispatch $VERSION - logistica en memoria

Requisitos
  Linux de escritorio con glibc 2.38 o superior: Ubuntu 24.04+, Debian 13+,
  Fedora 39+. X11 o Wayland. No hace falta instalar nada mas.

  Compilado para GNU/Linux x86-64 con glibc 2.38 (Ubuntu 24.04 o posterior).
  Si tu distribucion es mas antigua, compila desde el codigo fuente con
  instrucciones_compilacion.md.

Como abrirlo
  1. Descomprime este ZIP.
  2. Ejecuta ./run.sh   (o doble clic si tu gestor de archivos lo permite)

Datos
  Se guardan en nodedispatch.dat, en esta misma carpeta. Borralo para volver a
  los datos de demostracion.

Controles
  F1-F7 cambian de pantalla, Tab pasa de campo, Enter ejecuta la accion
  principal y Esc sale guardando. El raton tambien funciona.
EOF

(cd dist && cmake -E tar cf "$NAME.zip" --format=zip "$NAME" assets LEEME.txt run.sh)

echo "Listo: dist/$NAME.zip"

# --- AppImage ----------------------------------------------------------------
# No se bundlean X11, freetype, udev ni compañía: cualquier escritorio ya los
# trae. Solo se empaqueta el binario, assets/ y el icono.
APPIMAGE="NodeDispatch-$VERSION-x86_64.AppImage"
APPDIR="dist/NodeDispatch.AppDir"
# appimagetool continuous, commit 5735cc5 (2023-03-08). La URL es movil:
# el hash fija la version y falla en vez de ejecutar un binario distinto.
TOOL_SHA256="b90f4a8b18967545fda78a445b27680a1642f1ef9488ced28b65398f2be7add2"
TOOL_DIR=$(mktemp -d)
trap 'rm -rf "$TOOL_DIR"' EXIT
TOOL="$TOOL_DIR/appimagetool-x86_64.AppImage"

echo "==> Descargando appimagetool (5735cc5)"
curl -fsSL -o "$TOOL" \
    https://github.com/AppImage/AppImageKit/releases/download/continuous/appimagetool-x86_64.AppImage
echo "$TOOL_SHA256  $TOOL" | sha256sum -c -
chmod +x "$TOOL"

echo "==> Armando dist/$APPIMAGE"
rm -rf "$APPDIR" "dist/$APPIMAGE"
mkdir -p "$APPDIR/usr/bin/assets"
cp "$BUILD_DIR/nodedispatch_gui" "$APPDIR/usr/bin/"
cp assets/DejaVuSans.ttf assets/LICENSE-DejaVuSans.txt "$APPDIR/usr/bin/assets/"
cp assets/nodedispatch.png "$APPDIR/"
ln -s nodedispatch.png "$APPDIR/.DirIcon"

cat > "$APPDIR/nodedispatch.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Version=1.0
Name=NodeDispatch
Comment=Motor de logistica en memoria
Exec=nodedispatch_gui
Icon=nodedispatch
StartupWMClass=nodedispatch_gui
Categories=Office;
Terminal=false
EOF

cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
# Los datos van a XDG_DATA_HOME (o ~/.local/share) y el CWD es esa carpeta:
# ahi escribe GuiModel su nodedispatch.dat. Con HOME de solo lectura se usa
# un temporal: se abre en modo demo en vez de fallar al guardar.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$(readlink -f -- "$0")")" && pwd)
DATA="${XDG_DATA_HOME:-${HOME:-/tmp}/.local/share}/nodedispatch"
if ! mkdir -p "$DATA" 2>/dev/null || [ ! -w "$DATA" ]; then
    DATA="${TMPDIR:-/tmp}/nodedispatch-demo-$$"
    mkdir -p "$DATA"
fi
cd "$DATA"
exec "$HERE/usr/bin/nodedispatch_gui" "$@"
EOF
chmod +x "$APPDIR/AppRun"

# FUSE2 no está en WSL ni en CI: el propio appimagetool se extrae antes de
# usar la APPDIR, y el AppImage resultante admite --appimage-extract-and-run.
APPIMAGE_EXTRACT_AND_RUN=1 "$TOOL" --appimage-extract-and-run \
    "$APPDIR" "dist/$APPIMAGE"

echo "Listo: dist/$APPIMAGE"
