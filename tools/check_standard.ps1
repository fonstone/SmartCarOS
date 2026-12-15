# SmartCarOs coding-standard scan (Phase R3).
#
# Checks: UTF-8 BOM, tab indentation, line width > 120, final newline,
#         and historical monitoring naming.
# Line endings: enforced by .gitattributes (eol=lf). With core.autocrlf=true
# the working tree may legitimately contain CRLF, so CRLF is skipped.

$ErrorActionPreference = "Stop"

$root = Split-Path $PSScriptRoot -Parent
Set-Location $root

$violations = 0

function Report([string]$file, [string]$rule, [string]$detail) {
    $script:violations++
    Write-Host ("[{0}] {1} :: {2}" -f $rule, $file, $detail) -ForegroundColor Red
}

$files = @()
$files += Get-ChildItem "LIB", "BSW", "tests", "tools" -Recurse -File -Include *.c, *.h, *.ps1
$files += Get-Item "SmartCarOs.h", "README.md", "NOTICE.md", ".gitattributes"
$files += Get-ChildItem "pkg/drivers" -Recurse -File -Include *.c, *.h
$files += Get-ChildItem "pkg/std/kernel" -Recurse -File -Include *.c, *.h
$files += Get-ChildItem "pkg/kernel/oo" -File -Filter "ee_os_*"
$files += Get-ChildItem "pkg/arch/cortex-m" -Recurse -File -Include *.c, *.h
$files += Get-Item "pkg/kernel/oo/ee_oo_spinlock.c", "pkg/kernel/oo/ee_oo_spinlock.h"
$files += Get-Item "pkg/kernel/oo/ee_oo_protection.c", "pkg/kernel/oo/ee_oo_protection.h"
$files += Get-Item "pkg/kernel/oo/ee_oo_schedule_table.c", "pkg/kernel/oo/ee_oo_schedule_table.h"
$files += Get-Item "pkg/kernel/oo/ee_oo_ioc.c", "pkg/kernel/oo/ee_oo_ioc.h"
$files += Get-Item "pkg/kernel/oo/ee_oo_counter_api.c"
$files += Get-Item "pkg/kernel/oo/ee_oo_multicore.c", "pkg/kernel/oo/ee_oo_multicore.h"
$files += Get-Item "pkg/kernel/oo/ee_oo_rpc.c", "pkg/kernel/oo/ee_oo_rpc.h"
$files += Get-Item "pkg/kernel/oo/ee_oo_tp.c", "pkg/kernel/oo/ee_oo_tp.h"
$files += Get-Item "pkg/kernel/oo/ee_oo_trace.c", "pkg/kernel/oo/ee_oo_trace.h"
$files += Get-Item "pkg/std/kernel/ee_std_dfx.c", "pkg/std/kernel/ee_std_dfx.h"
$files += Get-Item "pkg/std/kernel/ee_std_mp.c"
$files += Get-ChildItem "doc" -File -Filter "SmartCarOs-*.md"

$autocrlf = (git config --get core.autocrlf)
$checkCrlf = ($autocrlf -ne "true")

$legacyPattern = ([string][char]86) + "OS|" + ([string][char]86) + "osm"

foreach ($file in $files) {
    $path = $file.FullName
    $bytes = [System.IO.File]::ReadAllBytes($path)
    if ($bytes.Length -eq 0) { continue }

    if (($bytes.Length -ge 3) -and ($bytes[0] -eq 0xEF) -and ($bytes[1] -eq 0xBB) -and
        ($bytes[2] -eq 0xBF)) {
        Report $path "BOM" "UTF-8 BOM present"
    }

    $text = [System.Text.Encoding]::UTF8.GetString($bytes)
    if ($checkCrlf -and $text.Contains("`r`n")) {
        Report $path "CRLF" "CRLF line ending"
    }

    if ($text.Contains("`t")) {
        Report $path "TAB" "tab character"
    }

    $lines = $text -split "`n"
    for ($i = 0; $i -lt $lines.Length; $i++) {
        if ($lines[$i].Length -gt 120) {
            Report $path "WIDTH" ("line {0} length {1}" -f ($i + 1), $lines[$i].Length)
        }
    }

    if ($bytes[$bytes.Length - 1] -ne 0x0A) {
        Report $path "EOF" "missing final newline"
    }

    if ($path -notlike "*check_standard.ps1") {
        $hits = Select-String -Path $path -Pattern $legacyPattern -CaseSensitive -AllMatches
        if ($hits) {
            foreach ($hit in $hits) {
                Report $path "NAMING" ("line {0}" -f $hit.LineNumber)
            }
        }
    }
}

Write-Host ""
Write-Host ("Checked {0} file(s), {1} violation(s)" -f $files.Count, $violations)
if ($violations -ne 0) { exit 1 }
