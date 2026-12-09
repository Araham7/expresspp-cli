#!/usr/bin/env bash
# Install the expresspp CLI:
#   curl -fsSL https://raw.githubusercontent.com/Araham7/expresspp-cli/main/install.sh | bash
# Puts `expresspp` in ~/.local/bin (or PREFIX=/usr/local with sudo). Needs: git, cmake, g++ (C++17).
set -euo pipefail
REPO="${EXPRESSPP_CLI_REPO:-https://github.com/Araham7/expresspp-cli.git}"
PREFIX="${PREFIX:-$HOME/.local}"

for tool in git cmake g++; do
  command -v "$tool" >/dev/null || { echo "❌ $tool is missing. Ubuntu/Debian: sudo apt-get install -y git cmake build-essential"; exit 1; }
done

tag=$(git ls-remote --tags --refs "$REPO" | sed 's#.*refs/tags/##' | grep -E '^v[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -1 || true)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
echo "⬇  expresspp-cli ${tag:-(main)}"
git -c advice.detachedHead=false clone --quiet --depth 1 ${tag:+--branch "$tag"} "$REPO" "$tmp/src"
cmake -S "$tmp/src" -B "$tmp/build" -DCMAKE_BUILD_TYPE=Release -DEXPRESSPP_CLI_TESTS=OFF -DCMAKE_INSTALL_PREFIX="$PREFIX" >/dev/null
cmake --build "$tmp/build" -j"$(nproc 2>/dev/null || echo 2)" >/dev/null
if [ -w "$PREFIX" ] || mkdir -p "$PREFIX/bin" 2>/dev/null; then
  cmake --install "$tmp/build" >/dev/null
else
  sudo cmake --install "$tmp/build" >/dev/null
fi
echo "✔ installed $PREFIX/bin/expresspp ($("$PREFIX/bin/expresspp" --version))"
case ":$PATH:" in
  *":$PREFIX/bin:"*) ;;
  *) echo "ℹ  add it to PATH:  echo 'export PATH=\"$PREFIX/bin:\$PATH\"' >> ~/.bashrc && source ~/.bashrc" ;;
esac
echo "Next: expresspp doctor   then   expresspp init my-app"
