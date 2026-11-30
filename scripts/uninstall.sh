#!/usr/bin/env bash
# Elimina únicamente el ejecutable instalado; conserva dependencias y fuentes.
set -Eeuo pipefail

PREFIX="/usr/local"
usage() {
    cat <<'EOF'
Uso: scripts/uninstall.sh [--prefix DIR] [--help]
  --prefix DIR  Prefijo usado durante la instalación (default: /usr/local).

Ejemplos:
  scripts/uninstall.sh
  scripts/uninstall.sh --prefix "$HOME/.local"
EOF
}
while (( $# )); do
    case "$1" in
        --help) usage; exit 0 ;;
        --prefix)
            if (( $# < 2 )); then echo "--prefix requiere DIR" >&2; exit 2; fi
            PREFIX="$2"; shift 2 ;;
        *) echo "Opción desconocida: $1" >&2; usage >&2; exit 2 ;;
    esac
done
case "$PREFIX" in /*) ;; *) echo "--prefix debe ser una ruta absoluta" >&2; exit 2 ;; esac

BINARY="$PREFIX/bin/imgrestore"
if [[ ! -e "$BINARY" ]]; then
    echo "imgrestore no está instalado en $BINARY"
    exit 0
fi
if [[ -w "$BINARY" && -w "$(dirname "$BINARY")" ]]; then
    rm -f "$BINARY"
else
    command -v sudo >/dev/null || {
        echo "No hay permisos para eliminar $BINARY y sudo no está disponible." >&2
        exit 1
    }
    sudo rm -f "$BINARY"
fi
echo "Eliminado: $BINARY"
echo "No se eliminaron OpenCV, Meson, Ninja, compiladores ni archivos fuente."
