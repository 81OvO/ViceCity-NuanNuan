# SPDX-License-Identifier: GPL-3.0-only
[CmdletBinding()]
param([string]$ReleaseStudio, [string]$BuiltStudio, [switch]$UiOnly)
$ErrorActionPreference = 'Stop'
if (!$BuiltStudio) {
    $BuiltStudio = if ($UiOnly) { Join-Path $PSScriptRoot 'UI' } else { Join-Path $PSScriptRoot 'build\Studio' }
}
$ui = '人物工作台/NuanNuanStudio.exe'
$body = '30DF8DB3E2F2AE6B7C7BE273356ADC877E4D5F3C83C53C2AF786D7BBECD4B197'

# This desktop CSC embeds the module GUID twice. Read bytes only, never execute the compared file.
function Get-NormalizedUiHash([string]$file) {
    $data = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $file).Path)
    $pe = [BitConverter]::ToUInt32($data, 60)
    if ([BitConverter]::ToUInt32($data, $pe) -ne 0x4550) { throw 'Invalid PE signature.' }
    $match = [regex]::Match([Text.Encoding]::ASCII.GetString($data),
        '<PrivateImplementationDetails>\{([0-9A-F]{8}-(?:[0-9A-F]{4}-){3}[0-9A-F]{12})\}')
    if (!$match.Success) { throw 'Unexpected compiler metadata. Use desktop .NET Framework csc.exe.' }
    $text = $match.Groups[1]
    $guid = [Guid]::Parse($text.Value)
    $needle = [BitConverter]::ToString($guid.ToByteArray())
    $hex = [BitConverter]::ToString($data)
    $offset = $hex.IndexOf($needle, [StringComparison]::Ordinal)
    if ($offset -lt 0 -or $offset % 3 -ne 0 -or $hex.LastIndexOf($needle, [StringComparison]::Ordinal) -ne $offset) {
        throw 'Expected exactly one binary MVID.'
    }
    [Array]::Clear($data, $pe + 8, 4)
    [Array]::Clear($data, $offset / 3, 16)
    [Array]::Clear($data, $text.Index, 36)
    $sha = [Security.Cryptography.SHA256]::Create()
    try { return [BitConverter]::ToString($sha.ComputeHash($data)).Replace('-', '') }
    finally { $sha.Dispose() }
}
$seen = @{}
foreach ($row in Get-Content -LiteralPath (Join-Path $PSScriptRoot 'Release-Studio.sha256') -Encoding UTF8) {
    if ($row -cnotmatch '^([0-9A-F]{64})  ([\w./-]+)$') { throw "Invalid entry: $row" }
    $sha = $Matches[1]
    $rel = $Matches[2]
    if ($rel.Contains('..') -or $rel.StartsWith('/') -or $seen.ContainsKey($rel)) { throw "Invalid path: $rel" }
    $seen.Add($rel,$sha)
    if ($UiOnly -and $rel -cne $ui) { continue }
    if ($ReleaseStudio) {
        $file = Join-Path $ReleaseStudio $rel
        if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -cne $sha) { throw "Released file differs: $rel" }
        if ($rel -ceq $ui -and (Get-NormalizedUiHash $file) -cne $body) { throw 'Unexpected released UI body.' }
    }
    $file = Join-Path $BuiltStudio $rel
    if ($rel -ceq $ui) {
        if ((Get-NormalizedUiHash $file) -cne $body) { throw 'Rebuilt UI differs beyond timestamp and MVID.' }
        Write-Host "PASS $rel (timestamp and MVID normalized)"
    } else {
        if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -cne $sha) { throw "Rebuilt file differs: $rel" }
        Write-Host "PASS $rel"
    }
}
if ($seen.Count -ne 9 -or !$seen.ContainsKey($ui)) { throw 'Incomplete release list.' }
