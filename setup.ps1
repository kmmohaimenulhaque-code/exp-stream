# Berkelium Chess setup (Windows): download net, build with MSYS2/MinGW make, run UI.
$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot
$Net = "nn-6abd563d6cfa.nnue"
if (-not (Test-Path "engine/src/$Net")) {
  Invoke-WebRequest "https://tests.stockfishchess.org/api/nn/$Net" -OutFile "engine/src/$Net"
}
if (-not (Get-Command make -ErrorAction SilentlyContinue)) {
  Write-Host "Install MSYS2 (https://www.msys2.org), then: pacman -S mingw-w64-x86_64-gcc make"
  exit 1
}
make -C engine/src -j4 profile-build ARCH=x86-64-avx2
Copy-Item engine/src/stockfish.exe ./berkelium-engine.exe -ErrorAction SilentlyContinue
$env:ENGINE_PATH = "$PWD/berkelium-engine.exe"; $env:PORT = "10000"
Start-Process python -ArgumentList "render/engine/server.py"
Write-Host "Berkelium Chess UI: http://localhost:8000/?engine=http://localhost:10000"
python -m http.server 8000 --directory render/ui
