#!/usr/bin/env bash
# Construye únicamente imgrestore y lo instala en un directorio global de PATH.
set -Eeuo pipefail
trap 'printf "Error de instalación en línea %s (exit %s): %s\n" "$LINENO" "$?" "$BASH_COMMAND" >&2' ERR

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT/build-runtime"
PREFIX="/usr/local"
INSTALL_DEPS=1
ENABLE_CUDA=auto

usage() {
    cat <<'EOF'
Uso: scripts/install.sh [opciones]
  --prefix DIR       Prefijo de instalación (default: /usr/local).
  --build-dir DIR    Build separado (default: build-runtime/).
  --no-install-deps  No instala Meson/Ninja/OpenCV; falla si faltan.
  --cuda             Exige compilar CUDA (requiere nvcc configurado).
  --no-cuda          Desactiva CUDA.
  --help             Muestra esta ayuda.

Instala únicamente el objetivo runtime. Puede solicitar sudo para /usr/local.
EOF
}
while (( $# )); do
    case "$1" in
        --help) usage; exit 0 ;;
        --prefix) PREFIX="${2:?--prefix requiere DIR}"; shift 2 ;;
        --build-dir) BUILD_DIR="${2:?--build-dir requiere DIR}"; shift 2 ;;
        --no-install-deps) INSTALL_DEPS=0; shift ;;
        --cuda) ENABLE_CUDA=enabled; shift ;;
        --no-cuda) ENABLE_CUDA=disabled; shift ;;
        *) echo "Opción desconocida: $1" >&2; usage >&2; exit 2 ;;
    esac
done
case "$BUILD_DIR" in /*) ;; *) BUILD_DIR="$ROOT/$BUILD_DIR" ;; esac
case "$PREFIX" in /*) ;; *) echo "--prefix debe ser una ruta absoluta" >&2; exit 2 ;; esac

bootstrap=("$ROOT/scripts/bootstrap.sh" --build-dir "$BUILD_DIR" --configure-only)
if (( ! INSTALL_DEPS )); then bootstrap+=(--no-install); fi
"${bootstrap[@]}"
if [[ -x "${BUILD_DIR}-tools/bin/meson" ]]; then
    export PATH="${BUILD_DIR}-tools/bin:$PATH"
fi

# Reconfigurar como build ligero de distribución. No borrar ni recrear el build.
meson setup --reconfigure "$BUILD_DIR" \
    --prefix "$PREFIX" \
    --buildtype release \
    "-Dcuda=$ENABLE_CUDA"
meson compile -C "$BUILD_DIR"

install_cmd=(meson install -C "$BUILD_DIR" --tags runtime --no-rebuild)
if [[ -d "$PREFIX" && -w "$PREFIX" ]] ||
   [[ ! -e "$PREFIX" && -w "$(dirname "$PREFIX")" ]]; then
    "${install_cmd[@]}"
else
    command -v sudo >/dev/null || {
        echo "No hay permisos para $PREFIX y sudo no está disponible." >&2
        echo "Usa: $0 --prefix \"$HOME/.local\"" >&2
        exit 1
    }
    sudo "${install_cmd[@]}"
fi

binary="$PREFIX/bin/imgrestore"
[[ -x "$binary" ]] || { echo "Meson no instaló $binary" >&2; exit 1; }
"$binary" --list-capabilities
if command -v imgrestore >/dev/null 2>&1 &&
   [[ "$(command -v imgrestore)" == "$binary" ]]; then
    echo "Instalación terminada. Ejecuta 'imgrestore' desde cualquier directorio."
else
    echo "Instalación terminada en: $binary"
    echo "La carpeta $PREFIX/bin no está activa en PATH."
    echo "Agrega esta línea al perfil de tu shell y abre una terminal nueva:"
    echo "  export PATH=\"$PREFIX/bin:\$PATH\""
fi
