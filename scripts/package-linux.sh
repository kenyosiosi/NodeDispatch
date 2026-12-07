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
NAME="NodeDispatch-$VERSION-linux-x86_64"
# SFML y DeSiGNAR se compilan enteros: en WSL, un cc1plus por nucleo agota la
# memoria del VM y lo deja sin responder. Cuatro es suficiente y seguro.
JOBS="${JOBS:-4}"

echo "==> Configurando (Release, SFML estatico)"
cmake -S . -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release -DBUILD_SFML=ON

echo "==> Compilando la GUI"
cmake --build "$BUILD_DIR" --target nodedispatch_gui --parallel "$JOBS"

echo "==> Armando dist/$NAME"
rm -rf "dist/$NAME" "dist/$NAME.zip"
mkdir -p "dist/$NAME"
cp "$BUILD_DIR/nodedispatch_gui" "dist/$NAME/"
cp -r assets "dist/$NAME/"

cat > "dist/$NAME/run.sh" <<'EOF'
#!/usr/bin/env bash
# Abre NodeDispatch desde su carpeta: ahi viven assets/ y los datos.
cd "$(dirname "$0")"
exec ./nodedispatch_gui "$@"
EOF
chmod +x "dist/$NAME/run.sh"

cat > "dist/$NAME/LEEME.txt" <<EOF
NodeDispatch $VERSION - logistica en memoria

Requisitos
  Linux de escritorio con glibc 2.38 o superior: Ubuntu 24.04+, Debian 13+,
  Fedora 39+. X11 o Wayland. No hace falta instalar nada mas.

Como abrirlo
  1. Descomprime este ZIP.
  2. Ejecuta ./run.sh   (o doble clic si tu gestor de archivos lo permite)

Datos
  Se guardan en nodedispatch.dat, en esta misma carpeta. Borralo para volver a
  los datos de demostracion.

Controles
  F1-F4 cambian de pantalla, Tab pasa de campo, Enter ejecuta la accion
  principal y Esc sale guardando. El raton tambien funciona.
EOF

(cd dist && cmake -E tar cf "$NAME.zip" --format=zip "$NAME")

echo "Listo: dist/$NAME.zip"
