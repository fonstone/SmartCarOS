# SmartCarOs 全量语法检查（gcc -fsyntax-only）。
#
# 用法：
#   powershell -ExecutionPolicy Bypass -File tools/check_syntax.ps1

$ErrorActionPreference = "Stop"

$gcc = Get-Command gcc -ErrorAction Stop
$gccBin = Split-Path $gcc.Source

$root = Split-Path $PSScriptRoot -Parent
Set-Location $root

$include = @("-I", "LIB/libc", "-I", "LIB/bmc", "-I", "LIB/MemMap",
             "-I", "BSW/Common/api",
             "-I", "pkg/drivers/mmu", "-I", "pkg/drivers/smmu")

$apiDirs = Get-ChildItem -Path "BSW" -Recurse -Directory -Filter "api" |
    ForEach-Object { $_.FullName }
foreach ($dir in $apiDirs) {
    $include += "-I"
    $include += $dir
}

$failed = 0
$checked = 0

Get-ChildItem "LIB", "BSW" -Recurse -Filter "*.c" | ForEach-Object {
    $checked++
    & gcc -B $gccBin -std=c99 -Wall -Wextra -Wshadow $include -fsyntax-only $_.FullName
    if ($LASTEXITCODE -ne 0) {
        $failed++
        Write-Host "FAILED: $($_.FullName)" -ForegroundColor Red
    }
}

Get-ChildItem "pkg/drivers" -Recurse -Filter "*.c" | ForEach-Object {
    $checked++
    & gcc -B $gccBin -std=c99 -Wall -Wextra $include -fsyntax-only $_.FullName
    if ($LASTEXITCODE -ne 0) {
        $failed++
        Write-Host "FAILED: $($_.FullName)" -ForegroundColor Red
    }
}

Write-Host ""
Write-Host "Checked $checked file(s), $failed failure(s)"
if ($failed -ne 0) { exit 1 }
