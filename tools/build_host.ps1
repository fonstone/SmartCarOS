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
             "-I", "BSW/Common/api",
             "-I", "tests/host/os_arch", "-I", "tests/host",
             "-I", "pkg/kernel/oo", "-I", "pkg/std/kernel",
             "-I", "pkg/drivers/mmu", "-I", "pkg/drivers/smmu",
             "-I", "pkg/drivers/mpu", "-I", "pkg/drivers/pmp",
             "-I", "pkg/common/cfg", "-I", "pkg/common/compilers",
             "-I", "pkg/common/utils")
foreach ($dir in $apiDirs) {
    $include += "-I"
    $include += $dir
}

$sources = @()
$sources += Get-ChildItem "LIB/libc" -Filter "*.c" | ForEach-Object { $_.FullName }
$sources += Get-ChildItem "LIB/bmc" -Filter "*.c" | ForEach-Object { $_.FullName }
$sources += Get-ChildItem "BSW" -Recurse -Filter "*.c" | ForEach-Object { $_.FullName }
$sources += Get-ChildItem "tests/host" -Filter "test_*.c" | ForEach-Object { $_.FullName }
$osSources = @(
    "pkg/kernel/oo/ee_os_start_and_down_kernel.c",
    "pkg/kernel/oo/ee_oo_api_osek.c",
    "pkg/kernel/oo/ee_oo_scheduler.c",
    "pkg/kernel/oo/ee_oo_sched_partitioned.c",
    "pkg/kernel/oo/ee_oo_counter.c",
    "pkg/kernel/oo/ee_oo_alarm.c",
    "pkg/kernel/oo/ee_oo_schedule_table.c",
    "pkg/kernel/oo/ee_oo_protection.c",
    "pkg/kernel/oo/ee_oo_spinlock.c",
    "pkg/kernel/oo/ee_oo_ioc.c",
    "pkg/kernel/oo/ee_oo_sched_entry_points.c",
    "pkg/kernel/oo/ee_oo_tp.c",
    "pkg/kernel/oo/ee_oo_trace.c",
    "pkg/kernel/oo/ee_oo_multicore.c",
    "pkg/kernel/oo/ee_oo_rpc.c",
    "pkg/std/kernel/ee_std_change_context.c",
    "pkg/std/kernel/ee_std_activation_cb.c",
    "pkg/std/kernel/ee_std_mp.c",
    "pkg/std/kernel/ee_std_stack_monitoring.c",
    "pkg/std/kernel/ee_std_dfx.c",
    "pkg/drivers/mmu/Mm_Mmu.c",
    "pkg/drivers/smmu/Mm_Smmu.c",
    "pkg/drivers/mpu/Mm_Mpu.c",
    "pkg/drivers/pmp/Mm_Pmp.c"
)
foreach ($f in $osSources) {
    $sources += (Resolve-Path $f).Path
}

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
