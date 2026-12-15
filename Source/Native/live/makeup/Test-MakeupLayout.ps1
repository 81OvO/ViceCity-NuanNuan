# SPDX-License-Identifier: GPL-3.0-only
# Static check only. No executable is loaded or started.
param([Parameter(Mandatory)][string] $Image)
$ErrorActionPreference = 'Stop'
$source = [IO.File]::ReadAllText((Join-Path $PSScriptRoot game.hpp))
$bytes = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Image).Path)
function Get-Field32([int]$offset) { [BitConverter]::ToUInt32($bytes,$offset) }
$nt = Get-Field32 60
if ((Get-Field32 $nt) -ne 0x4550 -or (Get-Field32 ($nt+8)) -ne 1794606036 -or
    (Get-Field32 ($nt+80)) -ne 184995840 -or [BitConverter]::ToUInt16($bytes,$nt+4) -ne 0x8664) {
    throw 'Unsupported title image.'
}
$section = $nt+24+[BitConverter]::ToUInt16($bytes,$nt+20)
if ([Text.Encoding]::ASCII.GetString($bytes,$section,5) -cne '.text') { throw 'No title text.' }
$base = Get-Field32 ($section+12)
$size = Get-Field32 ($section+16)
$raw = Get-Field32 ($section+20)
function Get-TextOffset([string]$rva) {
    $offset = [Convert]::ToInt32($rva,16) - $base
    if ($offset -lt 0 -or $offset+64 -gt $size) { throw "Bad text RVA $rva." }
    $raw + $offset
}
$sites = [regex]::Matches($source, '\{"([^"]+)", (0x[0-9A-F]+), 0x([0-9A-F]+)ull\}')
if ($sites.Count -ne 12) { throw 'Missing makeup sites.' }
foreach ($site in $sites) {
    $offset = Get-TextOffset $site.Groups[2].Value
    $hash = [Convert]::ToUInt64($site.Groups[3].Value,16)
    $name = $site.Groups[1].Value
    $match = $false
    for ($i=0; $i -le 28; $i++) {
        if ((Get-Field32 ($offset+$i)) -ne 0x00107983) { continue }
        for ($j=$i+4; $j -lt $i+16 -and $j -le 42; $j++) {
            $branch = $offset+$j
            if ($bytes[$branch] -eq 0x78) {
                $target = $branch + 2 + (([int]$bytes[$branch+1] + 128) % 256 - 128)
            } elseif ($bytes[$branch] -eq 15 -and $bytes[$branch+1] -eq 0x88) {
                $target = $branch + 6 + [BitConverter]::ToInt32($bytes,$branch+2)
            } else { continue }
            for ($k=$target; $k -le $target+22; $k++) {
                if ($bytes[$k] -eq 0x48 -and $bytes[$k+1] -ge 0xB8 -and $bytes[$k+1] -le 0xBF -and
                    [BitConverter]::ToUInt64($bytes,$k+2) -eq $hash) { $match = $true }
            }
            break
        }
        break
    }
    if (!$match) { throw "Handler mismatch $name" }
    "PASS $name"
}
$signatures = [regex]::Matches($source, 'textAt\(image_ \+ (\w+), \{([^}]+)\}\)')
if ($signatures.Count -ne 9) { throw 'Missing makeup signatures.' }
foreach ($signature in $signatures) {
    $key = $signature.Groups[1].Value
    $rva = if ($key -like '0x*') { $key } else {
        [regex]::Match($source,"uintptr_t $key = (0x[0-9A-F]+);").Groups[1].Value
    }
    $offset = Get-TextOffset $rva
    foreach ($value in $signature.Groups[2].Value.Split(',')) {
        if ($bytes[$offset] -ne [byte]$value) { throw "Mismatch at $key" }
        $offset++
    }
    "PASS $key"
}
'PASS static makeup layout, 12 native handlers and 9 signatures. No live calls.'
