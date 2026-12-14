# SPDX-License-Identifier: GPL-3.0-only
# Exercise the packaged PowerShell entry points against a disposable test directory.
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$studio = Join-Path $PSScriptRoot 'build\Studio'
if (!(Test-Path -LiteralPath "$studio\人物工作台\VodkaStudio.exe" -PathType Leaf)) {
    throw 'Run Build-Studio.ps1 first.'
}
$root = Join-Path $PSScriptRoot ('build\脚本 验证-' + [guid]::NewGuid().ToString('N'))
$null = [IO.Directory]::CreateDirectory($root)
foreach ($path in '人物工作台\Apply.ps1','人物工作台\Studio.Common.ps1','人物工作台\Palette.ps1',
                  '人物版本\roles.json','人物版本\Vodka038Palette.ps1','人物版本\VodkaRole.Common.ps1',
                  '人物版本\Studio\MandyLarpRuntime.dll','mods\MandyLarpRuntime.dll') {
    $destination = Join-Path $root $path
    $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($destination))
    [IO.File]::Copy((Join-Path $studio $path), $destination, $false)
}
# Presence check only. This stand-in is never executed.
[IO.File]::WriteAllText((Join-Path $root 'vodka.exe'), 'Offline test placeholder')
$windowsPowerShell = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
function Invoke-OfflineStudio([string]$script, [string[]]$options) {
    $path = Join-Path $root ("人物工作台\" + $script)
    $reply = & $windowsPowerShell -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $path @options
    if ($LASTEXITCODE -ne 0) { throw "Script failed: $script $reply" }
    return $reply
}
$originalModules = $env:PSModulePath
try {
    $env:PSModulePath = $null
    $palette = Join-Path $root 'mods\npc038-palette.cfg'
    $face = Join-Path $root 'mods\vodka-face.cfg'
    $state = Invoke-OfflineStudio 'Palette.ps1' @('-Action','Status') | ConvertFrom-Json
    if (!$state.ok -or !$state.isDefault -or !$state.canApply -or $state.role -cne 'Studio') { throw 'Initial palette state' }
    $state = Invoke-OfflineStudio 'Palette.ps1' @('-Action','Apply','-Preset','warm','-ExpectedToken',$state.token) | ConvertFrom-Json
    if (!$state.canUndo -or [IO.File]::ReadAllText($palette).Trim() -cne 'preset=warm') { throw 'Palette apply' }
    $state = Invoke-OfflineStudio 'Palette.ps1' @('-Action','Undo','-ExpectedToken',$state.token) | ConvertFrom-Json
    if (!$state.isDefault -or (Test-Path -LiteralPath $palette)) { throw 'Palette rollback' }

    $data = @('model=1000000000000001','state=44E21C90','preset=10000002','head=10000003','eyes=10000004') -join [char]10
    $encoded = [Convert]::ToBase64String([Text.Encoding]::ASCII.GetBytes($data))
    $null = Invoke-OfflineStudio 'Apply.ps1' @('-Action','Apply','-Data',$encoded)
    if (![IO.File]::ReadAllText($face).StartsWith($data)) { throw 'Face apply' }
    $null = Invoke-OfflineStudio 'Apply.ps1' @('-Action','Undo')
    if (Test-Path -LiteralPath $face) { throw 'Face rollback' }
    Write-Host 'PASS scripted palette and face apply/undo without a game or personal profile.'
    # Simulate completed records left by preview.8, without touching pending transactions.
    $previous='1DF05E47CB537C58DBB5B381A7F2C895F6A8C6603B4C8745D40E41533F50C79B'
    $active=(Get-FileHash -LiteralPath "$studio/mods/MandyLarpRuntime.dll").Hash
    function Set-PreviousRecord([string]$name){
        $file=Join-Path $root "人物工作台/$name-undo.json"
        $receipt=[IO.File]::ReadAllText($file)
        if(!$receipt.Contains($active)){throw "Missing active hash in $name receipt"}
        [IO.File]::WriteAllText($file,$receipt.Replace($active,$previous),[Text.UTF8Encoding]::new($false))
    }
    $state = Invoke-OfflineStudio 'Palette.ps1' @('-Action','Apply','-Preset','warm','-ExpectedToken',$state.token) | ConvertFrom-Json
    Set-PreviousRecord 'palette'
    $state = Invoke-OfflineStudio 'Palette.ps1' @('-Action','Status') | ConvertFrom-Json
    if (!$state.canUndo) {throw 'Previous palette not recognized'}
    $state = Invoke-OfflineStudio 'Palette.ps1' @('-Action','Undo','-ExpectedToken',$state.token) | ConvertFrom-Json
    if (!$state.isDefault -or (Test-Path -LiteralPath $palette)){throw 'Previous palette rollback'}
    $null = Invoke-OfflineStudio 'Apply.ps1' @('-Action','Apply','-Data',$encoded)
    Set-PreviousRecord 'face'
    $null = Invoke-OfflineStudio 'Apply.ps1' @('-Action','Undo')
    if (Test-Path -LiteralPath $face) {throw 'Previous face rollback'}
    Write-Host 'PASS completed preview.8 palette and face rollback after runtime upgrade.'
} finally {
    $env:PSModulePath = $originalModules
}
