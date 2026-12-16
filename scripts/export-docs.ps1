# export-docs.ps1 — KiCad 10 (kicad-cli) ile hw/exports/ çıktılarını üretir.
# Kullanım:  powershell -ExecutionPolicy Bypass -File scripts\export-docs.ps1
# Kaynak doğruluk: hw/BMT_Hidrocar_AKS.kicad_sch (BOM + şema PDF).
param(
    [string]$KiCadCli = ""
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$hwDir    = Join-Path $repoRoot "hw"
$outDir   = Join-Path $hwDir "exports"
$schFile  = Join-Path $hwDir "BMT_Hidrocar_AKS.kicad_sch"

if (-not (Test-Path $schFile)) {
    throw "Şema bulunamadı: $schFile"
}

if ([string]::IsNullOrWhiteSpace($KiCadCli)) {
    $cmd = Get-Command "kicad-cli" -ErrorAction SilentlyContinue
    if ($cmd) {
        $KiCadCli = $cmd.Source
    } else {
        $candidates = @(
            "C:\Users\mertk\AppData\Local\Programs\KiCad\10.0\bin\kicad-cli.exe",
            "C:\Program Files\KiCad\10.0\bin\kicad-cli.exe"
        )
        $KiCadCli = $candidates | Where-Object { Test-Path $_ } | Select-Object -First 1
    }
}

if ([string]::IsNullOrWhiteSpace($KiCadCli) -or -not (Test-Path $KiCadCli)) {
    throw "kicad-cli bulunamadı. KiCad 10 kurulumunu veya -KiCadCli parametresini kontrol edin."
}

New-Item -ItemType Directory -Force -Path $outDir | Out-Null

$bomOut = Join-Path $outDir "bom.csv"
$pdfOut = Join-Path $outDir "schematic.pdf"

Write-Host "KiCad CLI : $KiCadCli"
Write-Host "BOM       : $bomOut"
& $KiCadCli sch export bom --output $bomOut $schFile
if ($LASTEXITCODE -ne 0) { throw "BOM export başarısız (exit $LASTEXITCODE)" }

Write-Host "Şema PDF  : $pdfOut"
& $KiCadCli sch export pdf --output $pdfOut $schFile
if ($LASTEXITCODE -ne 0) { throw "PDF export başarısız (exit $LASTEXITCODE)" }

Write-Host "Tamamlandı."
