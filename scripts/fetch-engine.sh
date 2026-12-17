#!/data/data/com.termux/files/usr/bin/env bash
# Fetch the official Stockfish binary for this machine into engines/<platform>/.
#
# The download is the UNMODIFIED upstream release build (Stockfish is GPLv3 —
# see README.md "Engine licensing"); the sha256 below is pinned to the
# official sf_19 release assets, so a corrupt or swapped download fails closed.
# The binary stays out of git (engines/ is gitignored): the repo carries the
# fetcher + pin, not 80 MB of executable per platform.
set -euo pipefail
TMPDIR="${TMPDIR:-/data/data/com.termux/files/usr/tmp}"
export TMPDIR
REPO="$(cd "$(dirname "$0")/.." && pwd)"

VERSION=19
TAG="sf_19"
BASE="https://github.com/official-stockfish/Stockfish/releases/download/$TAG"

# Platform detection — mirrors bundledPlatform() in src/uci.h.
M="$(uname -m)"
ANDROID=0
[ -x /system/bin/sh ] && ANDROID=1
case "${PREFIX:-}" in */com.termux/*) ANDROID=1 ;; esac
case "$M" in
    aarch64|arm64)
        if [ "$ANDROID" = 1 ]; then
            PLAT=android-aarch64; ASSET=stockfish-android-arm64-universal.tar.gz
        else
            PLAT=linux-aarch64;   ASSET=stockfish-linux-arm64-universal.tar.gz
        fi
        ;;
    x86_64|amd64) PLAT=linux-x86_64; ASSET=stockfish-linux-x86-64-universal.tar.gz ;;
    armv7l|armv8l)
        if [ "$ANDROID" = 1 ]; then
            PLAT=android-armv7l;  ASSET=stockfish-android-armv7-neon.tar.gz
        else
            echo "No official Stockfish binary for linux/armv7." >&2
            echo "Build one (see stockfishchess.org/download) or put 'stockfish' on PATH." >&2
            exit 1
        fi
        ;;
    *) echo "Unsupported architecture: $M" >&2; exit 1 ;;
esac

# sha256 of the pinned sf_19 release assets.
case "$ASSET" in
    stockfish-android-arm64-universal.tar.gz)
        SHA=ebb24051aa4a222b4daaf049b882ecf1163d370c128fe02316602643f4d5e426 ;;
    stockfish-android-armv7-neon.tar.gz)
        SHA=47c34963f1cdf4a6af34c1b5294f7a4e2679b3eb52698c324855af2c6486024b ;;
    stockfish-linux-arm64-universal.tar.gz)
        SHA=fe26cfd1d9db4c8af3d21e24d9ff34cacb31c1f940085a7583da11796f2bac01 ;;
    stockfish-linux-x86-64-universal.tar.gz)
        SHA=9defc0d4e55d49c65a6d042f3e571a39fcea499ade6dbe741b53b8c65e03611f ;;
    *) echo "No pinned digest for $ASSET — update scripts/fetch-engine.sh." >&2; exit 1 ;;
esac

URL="$BASE/$ASSET"
DOWN=""
if command -v curl >/dev/null 2>&1; then
    DOWN="curl -fL --retry 2 -o"
elif command -v wget >/dev/null 2>&1; then
    DOWN="wget -O"
else
    echo "Need curl or wget to download the engine." >&2
    exit 1
fi

WORK="$(mktemp -d "$TMPDIR/pcs-engine.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

echo "Fetching Stockfish $VERSION ($PLAT, ~80 MB) ..."
# shellcheck disable=SC2086
$DOWN "$WORK/engine.tar.gz" "$URL"
echo "$SHA  $WORK/engine.tar.gz" | sha256sum -c - > /dev/null || {
    echo "sha256 mismatch — aborting (do not run a partial download)." >&2
    exit 1
}
tar -xzf "$WORK/engine.tar.gz" -C "$WORK"
BIN="$(find "$WORK" -type f -name 'stockfish*' -perm -u+x | head -1)"
[ -n "$BIN" ] || { echo "No stockfish binary inside the tarball." >&2; exit 1; }

mkdir -p "$REPO/engines/$PLAT"
install -m 0755 "$BIN" "$REPO/engines/$PLAT/stockfish"
echo "Installed engines/$PLAT/stockfish (Stockfish $VERSION, unmodified official build)."
echo "PlusaChess finds it automatically; Pass & Play and the rules never needed it."