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

# OS start/shutdown kernel syntax check under the host test configuration.
$osInclude = @(
    "-I", "LIB/MemMap", "-I", "LIB/bmc",
    "-I", "tests/host/os_arch", "-I", "tests/host",
    "-I", "pkg/kernel/oo", "-I", "pkg/std/kernel",
    "-I", "pkg/drivers/mmu", "-I", "pkg/drivers/smmu",
    "-I", "pkg/drivers/mpu", "-I", "pkg/drivers/pmp",
    "-I", "pkg/common/cfg", "-I", "pkg/common/compilers",
    "-I", "pkg/common/utils"
)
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
    "pkg/std/kernel/ee_std_dfx.c"
)

$osChecked = 0
$osFailed = 0
foreach ($src in $osSources) {
    $osChecked++
    & gcc -B $gccBin -std=c99 -Wall -Wextra -Wshadow @osInclude -fsyntax-only $src
    if ($LASTEXITCODE -ne 0) {
        $osFailed++
        Write-Host "FAILED (OS): $src" -ForegroundColor Red
    }
}

Write-Host ""
Write-Host "OS kernel syntax: checked $osChecked file(s), $osFailed failure(s)"
if ($osFailed -ne 0) { exit 1 }

# Multicore OS kernel syntax check (3-core host test configuration).
$mcInclude = @("-I", "tests/mc") + $osInclude
$mcChecked = 0
$mcFailed = 0
foreach ($src in ($osSources + @("tests/mc/test_os_multicore.c"))) {
    $mcChecked++
    & gcc -B $gccBin -std=c99 -Wall -Wextra -Wshadow `
        -include tests/mc/ee_oscfg.h @mcInclude -fsyntax-only $src
    if ($LASTEXITCODE -ne 0) {
        $mcFailed++
        Write-Host "FAILED (MC): $src" -ForegroundColor Red
    }
}

Write-Host ""
Write-Host "OS multicore syntax: checked $mcChecked file(s), $mcFailed failure(s)"
if ($mcFailed -ne 0) { exit 1 }
