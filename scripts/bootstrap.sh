#!/usr/bin/env bash
set -Eeuo pipefail
trap 'printf "Error de bootstrap en línea %s (exit %s): %s\n" "$LINENO" "$?" "$BASH_COMMAND" >&2' ERR

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT/build"
INSTALL=1
CONFIGURE_ONLY=0
usage() {
    cat <<'EOF'
Uso: scripts/bootstrap.sh [--no-install] [--configure-only] [--build-dir DIR] [--help]
  --no-install      No instala dependencias; falla si falta una obligatoria.
  --configure-only  Solo instala/verifica dependencias y configura Meson.
  --build-dir DIR   Directorio de construcción (default: build/).
No elimina builds existentes ni instala CUDA/drivers. En macOS usa Homebrew;
en Ubuntu/Debian usa apt. Meson >= 1.1 es obligatorio (meson.options).
EOF
}
while (( $# )); do
    case "$1" in
        --help) usage; exit 0 ;;
        --no-install) INSTALL=0; shift ;;
        --configure-only) CONFIGURE_ONLY=1; shift ;;
        --build-dir)
            if (( $# < 2 )); then echo "--build-dir requiere DIR" >&2; exit 2; fi
            BUILD_DIR="$2"; shift 2 ;;
        *) echo "Opción desconocida: $1" >&2; usage >&2; exit 2 ;;
    esac
done
case "$BUILD_DIR" in /*) ;; *) BUILD_DIR="$ROOT/$BUILD_DIR" ;; esac

missing=()
for cmd in c++ meson ninja pkg-config; do
    command -v "$cmd" >/dev/null 2>&1 || missing+=("$cmd")
done
if ! pkg-config --exists opencv4 2>/dev/null && ! pkg-config --exists opencv5 2>/dev/null; then
    missing+=("OpenCV para C++ (opencv4 u opencv5 pkg-config)")
fi
os="$(uname -s)"
if (( ${#missing[@]} )); then
    echo "Faltan dependencias: ${missing[*]}" >&2
    if (( ! INSTALL )); then exit 1; fi
    case "$os" in
        Darwin)
            if ! command -v brew >/dev/null; then
                echo "Instala Homebrew o usa --no-install después de instalar las dependencias." >&2
                exit 1
            fi
            packages=()
            command -v meson >/dev/null || packages+=(meson)
            command -v ninja >/dev/null || packages+=(ninja)
            command -v pkg-config >/dev/null || packages+=(pkgconf)
            if ! pkg-config --exists opencv4 2>/dev/null &&
               ! pkg-config --exists opencv5 2>/dev/null; then packages+=(opencv); fi
            if (( ${#packages[@]} )); then brew install "${packages[@]}"; fi
            if ! command -v c++ >/dev/null; then
                echo "Se requiere Xcode Command Line Tools (xcode-select --install)." >&2; exit 1
            fi ;;
        Linux)
            if [[ ! -f /etc/os-release ]]; then echo "Distribución no reconocida." >&2; exit 1; fi
            # shellcheck disable=SC1091
            source /etc/os-release
            if [[ "${ID:-}" != "debian" && "${ID:-}" != "ubuntu" &&
                  " ${ID_LIKE:-} " != *" debian "* ]]; then
                echo "Esta distribución no usa apt: instala C++17, Meson >=1.1, Ninja, pkg-config y OpenCV dev manualmente." >&2
                exit 1
            fi
            command -v apt-get >/dev/null || { echo "apt-get no disponible" >&2; exit 1; }
            apt=(apt-get)
            if (( EUID != 0 )); then
                command -v sudo >/dev/null || { echo "Se requiere sudo para apt" >&2; exit 1; }
                apt=(sudo apt-get)
            fi
            "${apt[@]}" update
            "${apt[@]}" install -y build-essential meson ninja-build pkg-config libopencv-dev python3-venv ;;
        *) echo "SO no soportado: $os" >&2; exit 1 ;;
    esac
fi
for cmd in c++ meson ninja pkg-config; do
    command -v "$cmd" >/dev/null || { echo "Falta $cmd" >&2; exit 1; }
done
IFS=. read -r meson_major meson_minor _ <<<"$(meson --version)"
if (( meson_major < 1 || (meson_major == 1 && meson_minor < 1) )); then
    if (( ! INSTALL )); then
        echo "Se requiere Meson >= 1.1; versión instalada: $(meson --version)." >&2
        exit 1
    fi
    command -v python3 >/dev/null || {
        echo "Meson es antiguo y falta Python 3 para crear un entorno actualizado." >&2
        exit 1
    }
    tools_dir="${BUILD_DIR}-tools"
    echo "Meson $(meson --version) es antiguo; preparando Meson/Ninja recientes en $tools_dir."
    python3 -m venv "$tools_dir"
    "$tools_dir/bin/python" -m pip install "meson>=1.1" ninja
    export PATH="$tools_dir/bin:$PATH"
fi
if ! pkg-config --exists opencv4 && ! pkg-config --exists opencv5; then
    echo "OpenCV dev sin opencv4.pc/opencv5.pc; revisa PKG_CONFIG_PATH." >&2; exit 1
fi
if [[ "$os" == Darwin ]] && command -v brew >/dev/null &&
   ! brew list --versions libomp | grep -q . && (( INSTALL )); then
    brew install libomp
fi
if command -v nvcc >/dev/null; then
    echo "nvcc detectado; CUDA se configurará en modo auto (requiere GPU/driver para ejecutarse)."
    cuda_option=auto
else
    echo "nvcc ausente; CUDA desactivado. No se instalarán drivers."
    cuda_option=disabled
fi
if [[ -f "$BUILD_DIR/meson-info/intro-buildoptions.json" ]]; then
    meson setup --reconfigure "$BUILD_DIR" "-Dcuda=$cuda_option"
else
    meson setup "$BUILD_DIR" "-Dcuda=$cuda_option"
fi
if (( ! CONFIGURE_ONLY )); then
    meson compile -C "$BUILD_DIR"
    "$BUILD_DIR/imgrestore" --list-capabilities
fi
