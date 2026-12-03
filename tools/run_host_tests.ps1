$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$fw = Join-Path $root "firmware"
$clang = Get-Command clang++ -ErrorAction SilentlyContinue
if (-not $clang) {
  $fallback = "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\MartinStorsjo.LLVM-MinGW.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\llvm-mingw-20261117-ucrt-x86_64\bin\clang++.exe"
  if (Test-Path $fallback) { $clang = $fallback } else { throw "clang++ not found" }
} else {
  $clang = $clang.Source
}
New-Item -ItemType Directory -Force -Path (Join-Path $fw "build") | Out-Null
$exe = Join-Path $fw "build\sky_tests.exe"
& $clang -std=c++17 -Wall -Wextra -I (Join-Path $fw "include") -I (Join-Path $fw "sim") -o $exe `
  (Join-Path $fw "test\host_main.cpp") `
  (Join-Path $fw "test\screen_host.cpp") `
  (Join-Path $fw "src\codec.cpp") `
  (Join-Path $fw "src\ring_log.cpp") `
  (Join-Path $fw "src\bme280_math.cpp") `
  (Join-Path $fw "src\screen_codec.cpp") `
  (Join-Path $fw "src\screen_log.cpp")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $exe
exit $LASTEXITCODE
