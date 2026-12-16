# build-fw.ps1 — fw/ için STM32CubeIDE Debug makefile'ını (varsa) çalıştırmayı dener.
# Not: Tek resmi doğrulama STM32CubeIDE içinde fw/ projesinin Debug build'idir.
# Bu betik IDE'nin ürettiği fw/Debug/makefile hazır olduğunda komut satırından
# tekrar derleme kolaylığı sağlar. fw/Debug/ üretilen çıktıdır ve commit edilmez.
param(
    [switch]$Clean,
    [int]$Jobs = 4
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $PSScriptRoot
$dbgDir   = Join-Path $repoRoot "fw\Debug"
$makefile = Join-Path $dbgDir "makefile"

if (-not (Test-Path $makefile)) {
    Write-Host "fw\Debug\makefile bulunamadı."
    Write-Host "Önce STM32CubeIDE'de fw/ projesini açıp Debug yapılandırmasıyla bir kez"
    Write-Host "build/Generate makefile yapın. Ardından bu betiği tekrar çalıştırabilirsiniz."
    exit 1
}

$make = (Get-Command "make" -ErrorAction SilentlyContinue).Source
if (-not $make) {
    $make = Get-ChildItem "C:\ST\STM32CubeIDE_*" -Recurse -Filter "make.exe" -ErrorAction SilentlyContinue |
            Select-Object -First 1 -ExpandProperty FullName
}
if (-not $make) {
    Write-Host "make.exe bulunamadı (PATH veya STM32CubeIDE eklentileri)."
    Write-Host "Lütfen STM32CubeIDE içinden Debug build çalıştırın."
    exit 1
}

$gcc = Get-Command "arm-none-eabi-gcc" -ErrorAction SilentlyContinue
if ($gcc) { Write-Host "arm-none-eabi-gcc: $($gcc.Source)" }

$targets = @("-j$Jobs", "all")
if ($Clean) { $targets = @("clean") + $targets }

Write-Host "make: $make"
Write-Host "dizin: $dbgDir"
& $make -C $dbgDir @targets
exit $LASTEXITCODE
