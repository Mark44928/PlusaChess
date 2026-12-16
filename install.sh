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

do_uninstall() {
    if [ ! -f "$MANIFEST" ]; then
        echo "nothing recorded in $MANIFEST" >&2
        exit 1
    fi
    local installed
    installed="$(awk -F'\t' -v b="$BIN_NAME" '$2==b{print $1}' "$MANIFEST")"
    if [ -z "$installed" ]; then
        echo "$BIN_NAME is not recorded as installed" >&2
        exit 1
    fi
    if [ "$FORCE" -eq 0 ] && [ -f "$installed" ]; then
        local recorded now
        recorded="$(awk -F'\t' -v b="$BIN_NAME" '$2==b{print $3}' "$MANIFEST")"
        now="$(sha256sum "$installed" | awk '{print $1}')"
        if [ "$recorded" != "$now" ]; then
            echo "installed binary changed since install; use --force to remove" >&2
            exit 1
        fi
    fi
    if [ "$YES" -eq 0 ]; then
        printf "Remove %s? [y/N] " "$installed"
        read -r reply
        case "$reply" in y|Y) ;; *) echo "aborted"; exit 0 ;; esac
    fi
    if [ "$DRY" -eq 1 ]; then echo "would remove $installed"; exit 0; fi
    rm -f "$installed"
    awk -F'\t' -v b="$BIN_NAME" '$2!=b' "$MANIFEST" > "$MANIFEST.tmp" && mv "$MANIFEST.tmp" "$MANIFEST"
    echo "removed $installed"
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
    exit 0
fi

install -m 0755 "$REPO_DIR/$BIN_NAME" "$DEST"
HASH="$(sha256sum "$DEST" | awk '{print $1}')"
# Replace any prior plusachess entry (awk: Termux grep lacks -P).
awk -F'\t' -v b="$BIN_NAME" '$2!=b' "$MANIFEST" > "$MANIFEST.tmp" 2>/dev/null || true
printf '%s\t%s\t%s\n' "$DEST" "$BIN_NAME" "$HASH" >> "$MANIFEST.tmp"
mv "$MANIFEST.tmp" "$MANIFEST"
echo "installed $DEST"