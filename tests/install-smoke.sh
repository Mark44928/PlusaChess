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

# Uninstall with --yes removes it.
bash "$REPO/install.sh" --prefix "$PREFIX_SANDBOX" --uninstall --yes >/dev/null 2>&1 || bad "uninstall failed"
[ ! -e "$PREFIX_SANDBOX/bin/plusachess" ] && ok || bad "binary still present after uninstall"

rm -rf "$PREFIX_SANDBOX"
echo "install-smoke: $pass passed, $fail failed"
[ "$fail" -eq 0 ] || exit 1