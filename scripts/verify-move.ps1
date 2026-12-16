# verify-move.ps1 — Taşıma sonrası kaynak dosyaların SHA256 doğrulaması.
# Yeni monorepo ağacındaki (fw/) dosyaları, karantinadaki orijinal proje klasörüyle
# ortak göreli yollar üzerinden karşılaştırır.
# Kullanım:
#   powershell -ExecutionPolicy Bypass -File scripts\verify-move.ps1
#   powershell -ExecutionPolicy Bypass -File scripts\verify-move.ps1 -OldRoot "C:\...\orijinal" -NewRoot fw
param(
    [string]$OldRoot = "",
    [string]$NewRoot = "fw",
    [string[]]$ExcludeDirs = @(".git", ".metadata", ".settings", ".superpowers", "Debug", "Release", "build"),
    # Monorepo köküne taşınan/ayrıştırılan dosyalar ve test stub'ları (fw/ içinde beklenmez)
    [string[]]$ExcludeRelPrefixes = @("docs\", ".gitignore", "AGENTS.md", "CLAUDE.md"),
    [string[]]$ExcludePatterns = @("*.su")
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $PSScriptRoot

if ([string]::IsNullOrWhiteSpace($OldRoot)) {
    $OldRoot = Join-Path (Split-Path -Parent $repoRoot) "_trash_2026-12-16\BMT_Hidrocar_AKS_STM32F407VGT6"
}
if (-not [System.IO.Path]::IsPathRooted($NewRoot)) {
    $NewRoot = Join-Path $repoRoot $NewRoot
}

if (-not (Test-Path $OldRoot)) { throw "Eski kök bulunamadı: $OldRoot" }
if (-not (Test-Path $NewRoot)) { throw "Yeni kök bulunamadı: $NewRoot" }

function Get-FileHashes([string]$Root, [string[]]$Excludes, [string[]]$Prefixes, [string[]]$Patterns) {
    $map = @{}
    $rootFull = (Resolve-Path $Root).Path.TrimEnd('\') + '\'
    Get-ChildItem -Path $Root -Recurse -File -Force | ForEach-Object {
        $rel = $_.FullName.Substring($rootFull.Length)
        $skip = $false
        foreach ($pre in $Prefixes) {
            if ($rel.StartsWith($pre, [System.StringComparison]::OrdinalIgnoreCase)) { $skip = $true; break }
        }
        if (-not $skip) {
            foreach ($pat in $Patterns) {
                if ($_.Name -like $pat) { $skip = $true; break }
            }
        }
        if ($skip) { return }
        $parts = $rel -split '[\\/]'
        if ($parts.Length -gt 1) {
            foreach ($p in $parts[0..($parts.Length - 2)]) {
                if ($Excludes -contains $p) { return }
            }
        }
        $map[$rel] = (Get-FileHash -Algorithm SHA256 -Path $_.FullName).Hash
    }
    return $map
}

$old = Get-FileHashes $OldRoot $ExcludeDirs $ExcludeRelPrefixes $ExcludePatterns
$new = Get-FileHashes $NewRoot $ExcludeDirs $ExcludeRelPrefixes $ExcludePatterns

$matched = 0; $mismatch = @(); $missing = @(); $extra = @()
foreach ($rel in $old.Keys) {
    if (-not $new.ContainsKey($rel)) { $missing += $rel; continue }
    if ($old[$rel] -eq $new[$rel]) { $matched++ } else { $mismatch += $rel }
}
foreach ($rel in $new.Keys) {
    if (-not $old.ContainsKey($rel)) { $extra += $rel }
}

Write-Host "Eski kök : $OldRoot ($($old.Count) dosya)"
Write-Host "Yeni kök : $NewRoot ($($new.Count) dosya)"
Write-Host "Eşleşen  : $matched"
Write-Host "Farklı   : $($mismatch.Count)"
Write-Host "Eksik    : $($missing.Count)"
Write-Host "Yeni ek  : $($extra.Count)"

if ($mismatch.Count) { Write-Host "`nFarklı dosyalar:"; $mismatch | ForEach-Object { Write-Host "  $_" } }
if ($missing.Count)  { Write-Host "`nEksik dosyalar:";  $missing  | ForEach-Object { Write-Host "  $_" } }
if ($extra.Count)    { Write-Host "`nYeni dosyalar:";   $extra    | ForEach-Object { Write-Host "  $_" } }

if ($mismatch.Count -or $missing.Count) {
    Write-Error "Doğrulama BAŞARISIZ: $($mismatch.Count) farklı, $($missing.Count) eksik dosya var."
    exit 1
}
Write-Host "`nDoğrulama BAŞARILI: ortak dosyaların tamamı SHA256 ile aynı."
