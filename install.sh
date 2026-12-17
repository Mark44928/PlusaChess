#!/data/data/com.termux/files/usr/bin/env bash
# Build and install PlusaChess with a manifest and safe uninstall.
set -euo pipefail

REPO_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [ -n "${PREFIX:-}" ]; then PREFIX_DIR="$PREFIX"; else PREFIX_DIR="$HOME/.local"; fi
NO_BUILD=0
DRY=0
YES=0
UNINSTALL=0
FORCE=0
STATE_DIR="${XDG_STATE_HOME:-$HOME/.local/state}/plusachess"
MANIFEST="$STATE_DIR/installed.tsv"

usage() {
    cat <<EOF
Usage: ./install.sh [options]

Install:
  --prefix DIR   install prefix (default: \$PREFIX, else ~/.local)
  --no-build     install the existing binary without running make
  --dry-run      print what would change

Uninstall:
  --uninstall    remove the installed binary recorded here
  --force        remove it even if it changed since install
  --yes          skip the uninstall confirmation
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --prefix) PREFIX_DIR="$2"; shift 2 ;;
        --no-build) NO_BUILD=1; shift ;;
        --dry-run) DRY=1; shift ;;
        --uninstall) UNINSTALL=1; shift ;;
        --force) FORCE=1; shift ;;
        --yes) YES=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "unknown option: $1" >&2; usage; exit 1 ;;
    esac
done

BIN_NAME="plusachess"
DEST="$PREFIX_DIR/bin/$BIN_NAME"
ENGINE_NAME="plusachess-engine"
ENGINE_DEST="$PREFIX_DIR/lib/plusachess/stockfish"

# Platform tag for the bundled engine (mirrors bundledPlatform() in src/uci.h).
engine_plat() {
    local m a=0
    m="$(uname -m)"
    if [ -x /system/bin/sh ]; then a=1; fi
    case "${PREFIX:-}" in */com.termux/*) a=1 ;; esac
    case "$m" in
        aarch64|arm64) if [ "$a" = 1 ]; then echo android-aarch64; else echo linux-aarch64; fi ;;
        x86_64|amd64)  echo linux-x86-64 ;;
        armv7l|armv8l) if [ "$a" = 1 ]; then echo android-armv7l; fi ;;
    esac
}
ENGINE_SRC=""
_eng_plat="$(engine_plat)"
if [ -n "$_eng_plat" ] && [ -x "$REPO_DIR/engines/$_eng_plat/stockfish" ]; then
    ENGINE_SRC="$REPO_DIR/engines/$_eng_plat/stockfish"
fi

do_uninstall() {
    if [ ! -f "$MANIFEST" ]; then
        echo "nothing recorded in $MANIFEST" >&2
        exit 1
    fi
    local removed=0 name installed
    for name in "$BIN_NAME" "$ENGINE_NAME"; do
        installed="$(awk -F'\t' -v b="$name" '$2==b{print $1}' "$MANIFEST")"
        if [ -z "$installed" ]; then continue; fi
        if [ "$FORCE" -eq 0 ] && [ -f "$installed" ]; then
            local recorded now
            recorded="$(awk -F'\t' -v b="$name" '$2==b{print $3}' "$MANIFEST")"
            now="$(sha256sum "$installed" | awk '{print $1}')"
            if [ "$recorded" != "$now" ]; then
                echo "installed $name changed since install; use --force to remove" >&2
                exit 1
            fi
        fi
        if [ "$YES" -eq 0 ]; then
            printf "Remove %s? [y/N] " "$installed"
            read -r reply
            case "$reply" in y|Y) ;; *) echo "aborted"; exit 0 ;; esac
        fi
        if [ "$DRY" -eq 1 ]; then echo "would remove $installed"; removed=1; continue; fi
        rm -f "$installed"
        awk -F'\t' -v b="$name" '$2!=b' "$MANIFEST" > "$MANIFEST.tmp" && mv "$MANIFEST.tmp" "$MANIFEST"
        echo "removed $installed"
        removed=1
    done
    if [ "$removed" -eq 0 ]; then
        echo "$BIN_NAME is not recorded as installed" >&2
        exit 1
    fi
}

if [ "$UNINSTALL" -eq 1 ]; then
    do_uninstall
    exit 0
fi

if [ "$NO_BUILD" -eq 0 ]; then
    echo "building in $REPO_DIR ..."
    ( cd "$REPO_DIR" && make )
fi

if [ ! -x "$REPO_DIR/$BIN_NAME" ]; then
    echo "binary not found: $REPO_DIR/$BIN_NAME" >&2
    exit 1
fi

mkdir -p "$PREFIX_DIR/bin" "$STATE_DIR"
if [ "$DRY" -eq 1 ]; then
    echo "would install $REPO_DIR/$BIN_NAME -> $DEST"
    if [ -n "$ENGINE_SRC" ]; then echo "would install $ENGINE_SRC -> $ENGINE_DEST"; fi
    exit 0
fi

install -m 0755 "$REPO_DIR/$BIN_NAME" "$DEST"
HASH="$(sha256sum "$DEST" | awk '{print $1}')"
# Replace any prior plusachess/engine entries (awk: Termux grep lacks -P).
awk -F'\t' -v b="$BIN_NAME" '$2!=b' "$MANIFEST" > "$MANIFEST.tmp" 2>/dev/null || true
awk -F'\t' -v b="$ENGINE_NAME" '$2!=b' "$MANIFEST.tmp" > "$MANIFEST.tmp2" 2>/dev/null || true
mv "$MANIFEST.tmp2" "$MANIFEST.tmp"
printf '%s\t%s\t%s\n' "$DEST" "$BIN_NAME" "$HASH" >> "$MANIFEST.tmp"
if [ -n "$ENGINE_SRC" ]; then
    install -d "$PREFIX_DIR/lib/plusachess"
    install -m 0755 "$ENGINE_SRC" "$ENGINE_DEST"
    EHASH="$(sha256sum "$ENGINE_DEST" | awk '{print $1}')"
    printf '%s\t%s\t%s\n' "$ENGINE_DEST" "$ENGINE_NAME" "$EHASH" >> "$MANIFEST.tmp"
    echo "installed engine -> $ENGINE_DEST"
fi
mv "$MANIFEST.tmp" "$MANIFEST"
echo "installed $DEST"