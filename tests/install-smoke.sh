#!/data/data/com.termux/files/usr/bin/env bash
# Installer smoke test — dry-run install and uninstall-safety, no root needed.
set -euo pipefail
# Respect $TMPDIR when set (Termux); fall back to /tmp on Linux CI runners.
TMPDIR="${TMPDIR:-/tmp}"
REPO="$(cd "$(dirname "$0")/.." && pwd)"
PREFIX_SANDBOX="$TMPDIR/plusachess-install-test"
rm -rf "$PREFIX_SANDBOX"; mkdir -p "$PREFIX_SANDBOX/bin"

fail=0; pass=0
ok() { pass=$((pass+1)); }
bad() { echo "FAIL: $1"; fail=$((fail+1)); }

# Build first (install.sh --no-build expects a binary).
( cd "$REPO" && make >/dev/null 2>&1 ) || bad "build failed"

# Dry run should not install.
out="$(bash "$REPO/install.sh" --prefix "$PREFIX_SANDBOX" --dry-run 2>&1 || true)"
echo "$out" | grep -q "would install" && ok || bad "dry-run message"

# Real install into the sandbox prefix.
bash "$REPO/install.sh" --prefix "$PREFIX_SANDBOX" >/dev/null 2>&1 || bad "install failed"
[ -x "$PREFIX_SANDBOX/bin/plusachess" ] && ok || bad "binary not installed"

# When a bundled engine exists (after 'make engine'), the installer must place
# it under <prefix>/lib/plusachess/ so the installed binary resolves it.
_m="$(uname -m)"; _a=0; [ -x /system/bin/sh ] && _a=1
case "${PREFIX:-}" in */com.termux/*) _a=1 ;; esac
_p=""
case "$_m" in
    aarch64|arm64) if [ "$_a" = 1 ]; then _p=android-aarch64; else _p=linux-aarch64; fi ;;
    x86_64|amd64) _p=linux-x86-64 ;;
    armv7l|armv8l) if [ "$_a" = 1 ]; then _p=android-armv7l; fi ;;
esac
if [ -n "$_p" ] && [ -x "$REPO/engines/$_p/stockfish" ]; then
    [ -x "$PREFIX_SANDBOX/lib/plusachess/stockfish" ] && ok || bad "engine not installed"
fi

# Uninstall with --yes removes it.
bash "$REPO/install.sh" --prefix "$PREFIX_SANDBOX" --uninstall --yes >/dev/null 2>&1 || bad "uninstall failed"
[ ! -e "$PREFIX_SANDBOX/bin/plusachess" ] && ok || bad "binary still present after uninstall"

rm -rf "$PREFIX_SANDBOX"
echo "install-smoke: $pass passed, $fail failed"
[ "$fail" -eq 0 ] || exit 1