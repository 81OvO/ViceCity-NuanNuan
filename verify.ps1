# SPDX-License-Identifier: GPL-3.0-only
# PowerShell 7. Read the ZIP in memory without executing any payload.
param([string]$Zip = "$PSScriptRoot/release/NuanNuan-v1.0.1.zip")
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
function Read-Hashes([string[]]$Lines) {
    $map = @{}
    foreach ($line in $Lines) {
        if (!$line) { continue }
        if ($line -cnotmatch '^([A-F0-9]{64})  ([^\\:]+)$') { throw "Malformed entry $line" }
        $map.Add($Matches[2], $Matches[1])
    }
    return $map
}
function Confirm-Map($Actual, $Expected) {
    if ($Actual.Count -ne $Expected.Count) { throw "Entry count $($Actual.Count) vs $($Expected.Count)" }
    foreach ($key in $Expected.Keys) {
        if ($Actual[$key] -cne $Expected[$key]) { throw "Mismatch $key" }
    }
}
$outside = Read-Hashes (Get-Content -LiteralPath "$Zip.sha256")
Confirm-Map @{([IO.Path]::GetFileName($Zip))=(Get-FileHash -LiteralPath $Zip).Hash} $outside
$expected = Read-Hashes (Get-Content "$PSScriptRoot/release/installed.sha256")
if ($expected.Count -ne 10) { throw 'Manager plus nine files expected' }
$payload = Read-Hashes (Get-Content "$PSScriptRoot/Source/Release-Studio.sha256")
if ($payload.Count -ne 9) { throw 'Expected nine payload entries' }
$binding = Get-Content "$PSScriptRoot/Source/Manager/Manifest.cs" -Raw
foreach ($name in $payload.Keys) {
    $key = "Studio/$name"
    if ($expected[$key] -cne $payload[$name] -or !$binding.Contains(('@"' + $key.Replace('/','\') + '","' + $payload[$name] + '"'))) { throw "Binding $name" }
}
$source = @{}
foreach ($dir in 'Source') {
    foreach ($file in Get-ChildItem "$PSScriptRoot/$dir" -Force -Recurse -File) {
        $name = [IO.Path]::GetRelativePath($PSScriptRoot,$file.FullName).Replace('\','/')
        $hash = (Get-FileHash -LiteralPath $file.FullName).Hash
        $expected.Add($name,$hash)
        if ($dir -eq 'Source' -and $name -ne 'Source/SHA256SUMS.txt') { $source.Add($name.Substring(7),$hash) }
    }
}
Confirm-Map $source (Read-Hashes (Get-Content "$PSScriptRoot/Source/SHA256SUMS.txt"))
foreach ($name in 'README.md','使用说明.md','换版指南.md','功能速查.md','CHANGELOG.md','AI-DEPLOY.md','LICENSE') {
    $expected.Add($name,(Get-FileHash -LiteralPath "$PSScriptRoot/$name").Hash)
}
$zipFile = [IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $Zip).Path)
try {
    $actual = @{}
    $inner = $null
    foreach ($entry in $zipFile.Entries) {
        $name = $entry.FullName
        $stream = $entry.Open()
        try {
            if ($name -ceq 'SHA256SUMS.txt' -and $null -eq $inner) {
                $reader = [IO.StreamReader]::new($stream)
                try { $inner = Read-Hashes ($reader.ReadToEnd() -split '\r?\n') } finally { $reader.Dispose() }
            } else {
                if ($expected.Keys -cnotcontains $name) { throw "Unexpected entry $name" }
                $actual.Add($name,(Get-FileHash -InputStream $stream).Hash)
            }
        } finally { $stream.Dispose() }
    }
    Confirm-Map $actual $expected
    Confirm-Map $actual $inner
    Write-Output "OK v1.0.1 / $($actual.Count) checked files + SHA256SUMS.txt / $($source.Count) source entries / 9 payload files + manager"
} finally { $zipFile.Dispose() }

