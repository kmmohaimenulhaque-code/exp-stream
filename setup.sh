#!/usr/bin/env bash
# Berkelium Chess setup: download NNUE net, build engine at full power, run UI.
set -euo pipefail
cd "$(dirname "$0")"
NET=nn-6abd563d6cfa.nnue
command -v python3 >/dev/null || { echo "Install Python 3 first: https://www.python.org/downloads/"; exit 1; }
command -v make >/dev/null || { echo "Install build tools (Linux: sudo apt install build-essential; macOS: xcode-select --install)"; exit 1; }
command -v g++ >/dev/null || command -v clang++ >/dev/null || { echo "Install a C++ compiler (g++ or clang++)"; exit 1; }
if [ ! -f "engine/src/$NET" ]; then
  echo "Downloading NNUE net $NET ..."
  curl -fL "https://tests.stockfishchess.org/api/nn/$NET" -o "engine/src/$NET" \
    || wget -O "engine/src/$NET" "https://tests.stockfishchess.org/api/nn/$NET"
fi
ARCH=x86-64
if grep -qm1 avx512 /proc/cpuinfo 2>/dev/null; then ARCH=x86-64-avx512icl
elif grep -qm1 avx2 /proc/cpuinfo 2>/dev/null; then ARCH=x86-64-avx2; fi
[ "$(uname -m)" = "arm64" ] && ARCH=apple-silicon
echo "Building Berkelium engine (ARCH=$ARCH) ..."
make -C engine/src -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 2)" profile-build ARCH="$ARCH"
cp engine/src/stockfish ./berkelium-engine
echo "Built ./berkelium-engine"
exec ./run.sh
