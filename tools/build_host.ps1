# SmartCarOs 主机构建脚本（Windows / MinGW gcc）。
#
# 用法：
#   powershell -ExecutionPolicy Bypass -File tools/build_host.ps1
#   powershell -ExecutionPolicy Bypass -File tools/build_host.ps1 -Run
#
# 说明：本机若被 Device Guard 限制执行未签名程序，-Run 会失败；
# 此时构建成功即视为编译验收通过。

param(
    [switch]$Run,
    [string]$OutDir = "build"
)

$ErrorActionPreference = "Stop"

$gcc = Get-Command gcc -ErrorAction Stop
$gccBin = Split-Path $gcc.Source

$root = Split-Path $PSScriptRoot -Parent
Set-Location $root

$apiDirs = Get-ChildItem -Path "BSW" -Recurse -Directory -Filter "api" |
    ForEach-Object { $_.FullName }

$include = @("-I", "LIB/libc", "-I", "LIB/bmc", "-I", "LIB/MemMap",
             "-I", "BSW/Common/api")
foreach ($dir in $apiDirs) {
    $include += "-I"
    $include += $dir
}

$sources = @()
$sources += Get-ChildItem "LIB/libc" -Filter "*.c" | ForEach-Object { $_.FullName }
$sources += Get-ChildItem "LIB/bmc" -Filter "*.c" | ForEach-Object { $_.FullName }
$sources += Get-ChildItem "BSW" -Recurse -Filter "*.c" | ForEach-Object { $_.FullName }
$sources += Get-ChildItem "tests/host" -Filter "test_*.c" | ForEach-Object { $_.FullName }

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$target = Join-Path $OutDir "smartcaros_tests.exe"

Write-Host "SmartCarOs host build: $($sources.Count) source file(s)"
& gcc -B $gccBin -std=c99 -Wall -Wextra -Wshadow $include $sources -o $target

if ($LASTEXITCODE -ne 0) {
    Write-Error "Build failed with exit code $LASTEXITCODE"
}

Write-Host "Built: $target"

if ($Run) {
    $env:PATH = "$gccBin;$env:PATH"
    & $target
    exit $LASTEXITCODE
}
