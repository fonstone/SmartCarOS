# SmartCarOs Cortex-M syntax check (core + ISA + 5 SoC ports).
# Usage: powershell -ExecutionPolicy Bypass -File tools/check_cortex_m_syntax.ps1
$ErrorActionPreference = "Stop"

$gcc = Get-Command gcc -ErrorAction Stop
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root

$cfgRoot = Join-Path $root "build/cortex_m_cfg"
$singleDir = Join-Path $cfgRoot "single"
$multiDir = Join-Path $cfgRoot "multi"
New-Item -ItemType Directory -Force -Path $singleDir, $multiDir | Out-Null

$featureLines = @(
    "#define OSEE_HAS_COUNTERS",
    "#define OSEE_HAS_ALARMS",
    "#define OSEE_HAS_EVENTS",
    "#define OSEE_HAS_RESOURCES",
    "#define OSEE_HAS_SPINLOCKS",
    "#define OSEE_HAS_MEMORY_PROTECTION",
    "#define OSEE_HAS_SERVICE_PROTECTION",
    "#define OSEE_HAS_PROTECTION_HOOK",
    "#define OSEE_HAS_OS_APPLICATIONS",
    "#define OSEE_HAS_TRUSTED_FUNCTION",
    "#define OSEE_HAS_MPU",
    "#define OSEE_HAS_PERIPHERAL_PROTECTION",
    "#define OSEE_HAS_SYSTEM_TIMER",
    "#define OSEE_HAS_TIMING_PROTECTION",
    "#define OSEE_HAS_ARTI",
    "#define OSEE_HAS_DFX",
    "#define OSEE_HAS_STACK_MONITORING",
    "#define OSEE_EXTENDED_STATUS"
)
$single = @("#ifndef OSEE_OSCFG_H", "#define OSEE_OSCFG_H", "#define OSEE_SINGLECORE") +
    $featureLines + @("#endif")
$multi = @("#ifndef OSEE_OSCFG_H", "#define OSEE_OSCFG_H") +
    $featureLines + @("#define OSEE_USED_CORES 3U", "#define OSEE_CORE_ID_VALID_MASK 0x07U",
    "#endif")
[IO.File]::WriteAllText((Join-Path $singleDir "ee_oscfg.h"), ($single -join "`n") + "`n")
[IO.File]::WriteAllText((Join-Path $multiDir "ee_oscfg.h"), ($multi -join "`n") + "`n")

$baseDirs = @("pkg/arch/cortex-m", "pkg/common/cfg", "pkg/common/compilers",
    "pkg/common/utils", "pkg/kernel/oo", "pkg/std/kernel", "LIB/MemMap")
$coreFiles = @(Get-ChildItem "pkg/arch/cortex-m" -Filter "*.c" | ForEach-Object { $_.FullName })
$stdFiles = @(
    "pkg/std/kernel/ee_std_change_context.c",
    "pkg/std/kernel/ee_std_stack_monitoring.c",
    "pkg/std/kernel/ee_std_init_stack.c",
    "pkg/std/kernel/ee_std_activation_cb.c"
)

$failed = 0
$checked = 0

function Run-Check([string]$cfgDir, [string]$socDir, [string]$socDef,
                   [string[]]$files) {
    $inc = @("-DOS_EE_BUILD", "-DOSTICKDURATION=1000U", "-D$socDef", "-I", $cfgDir)
    $dirs = @($baseDirs)
    if ($socDir -ne "") {
        $dirs += $socDir
    }
    foreach ($d in $dirs) {
        $inc += "-I"
        $inc += $d
    }
    foreach ($f in $files) {
        $script:checked++
        $prev = $ErrorActionPreference
        $ErrorActionPreference = "Continue"
        $out = & $gcc -std=c99 -Wall -Wextra -Wno-unused-parameter @inc -fsyntax-only $f 2>&1
        $ErrorActionPreference = $prev
        if ($LASTEXITCODE -ne 0) {
            $script:failed++
            Write-Host "FAILED [$socDef]: $f" -ForegroundColor Red
            $out | Select-Object -First 12 | ForEach-Object { Write-Host "  $_" }
        }
    }
}

$socs = @(
    @("s32k1xx", "OS_EE_ARCH_CORTEX_M_S32K1XX", $true),
    @("s32k3xx", "OS_EE_ARCH_CORTEX_M_S32K3XX", $false),
    @("s32gxx", "OS_EE_ARCH_CORTEX_M_S32GXX", $false),
    @("hi7xxx", "OS_EE_ARCH_CORTEX_M_HI7XXX", $true),
    @("hc32f4xx", "OS_EE_ARCH_CORTEX_M_HC32F4XX", $true)
)

foreach ($s in $socs) {
    $name = $s[0]
    $def = $s[1]
    $isSingle = $s[2]
    $cfg = if ($isSingle) { $singleDir } else { $multiDir }
    $socDir = "pkg/arch/cortex-m/soc/$name"
    $files = @()
    $files += $coreFiles
    $files += $stdFiles
    $files += Get-ChildItem $socDir -Filter "*.c" | ForEach-Object { $_.FullName }
    if ($name -eq "s32k1xx") {
        $files += "pkg/arch/cortex-m/ISA/nxp-s32k1xx/ee_cortex_m_mpu_internal.c"
    }
    Run-Check $cfg $socDir $def $files
}

Run-Check $singleDir "pkg/arch/cortex-m/ISA/armv7-m" "OSEE_ARCH_CORTEX_M_ARMV7_M" @(
    "pkg/arch/cortex-m/ISA/armv7-m/ee_cortex_m_mpu_internal.c"
)
Run-Check $singleDir "pkg/arch/cortex-m/ISA/armv8-m" "OSEE_ARCH_CORTEX_M_ARMV8_M" @(
    "pkg/arch/cortex-m/ISA/armv8-m/ee_cortex_m_mpu_internal.c"
)

# Start/shutdown kernel sources under both single-core and multicore configs.
$kernelFiles = @(
    "pkg/kernel/oo/ee_os_start_and_down_kernel.c",
    "pkg/kernel/oo/ee_oo_api_osek.c",
    "pkg/kernel/oo/ee_oo_multicore.c",
    "pkg/kernel/oo/ee_oo_rpc.c",
    "pkg/kernel/oo/ee_oo_schedule_table.c",
    "pkg/kernel/oo/ee_oo_protection.c",
    "pkg/kernel/oo/ee_oo_tp.c",
    "pkg/kernel/oo/ee_oo_trace.c",
    "pkg/std/kernel/ee_std_dfx.c"
)
Run-Check $singleDir "pkg/arch/cortex-m/soc/s32k1xx" "OS_EE_ARCH_CORTEX_M_S32K1XX" $kernelFiles
Run-Check $multiDir "pkg/arch/cortex-m/soc/s32k3xx" "OS_EE_ARCH_CORTEX_M_S32K3XX" $kernelFiles

Write-Host ""
Write-Host ("Cortex-M syntax: checked {0} file(s), {1} failure(s)" -f $checked, $failed)
if ($failed -ne 0) { exit 1 }
