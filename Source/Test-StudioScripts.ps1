# SPDX-License-Identifier: GPL-3.0-only
# Exercise the packaged PowerShell entry points against a disposable test directory.
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$studio = Join-Path $PSScriptRoot 'build\Studio'
if (!(Test-Path -LiteralPath "$studio\mods\NuanNuanRuntime.dll" -PathType Leaf)) {
    throw 'Run Build-Studio.ps1 first.'
}
$root = Join-Path $PSScriptRoot ('build\脚本 验证-' + [guid]::NewGuid().ToString('N'))
$null = [IO.Directory]::CreateDirectory($root)
foreach ($path in '人物工作台\Apply.ps1','人物工作台\Studio.Common.ps1','人物工作台\Palette.ps1',
                  '人物版本\roles.json','人物版本\NuanNuan038Palette.ps1','人物版本\NuanNuanRole.Common.ps1',
                  '人物版本\Studio\NuanNuanRuntime.dll','mods\NuanNuanRuntime.dll') {
    $destination = Join-Path $root $path
    $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($destination))
    [IO.File]::Copy((Join-Path $studio $path), $destination, $false)
}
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
    $palette = Join-Path $root 'mods\nuannuan-palette.cfg'
    $face = Join-Path $root 'mods\nuannuan-face.cfg'
    $state = Invoke-OfflineStudio 'Palette.ps1' @('-Action','Status') | ConvertFrom-Json
    if (!$state.ok -or !$state.isDefault -or !$state.canApply -or $state.role -cne 'Studio') { throw 'Initial palette state' }
    $state = Invoke-OfflineStudio 'Palette.ps1' @('-Action','Apply','-Preset','warm','-ExpectedToken',$state.token) | ConvertFrom-Json
    if (!$state.canUndo -or [IO.File]::ReadAllText($palette).Trim() -cne 'preset=warm') { throw 'Palette apply' }
    $state = Invoke-OfflineStudio 'Palette.ps1' @('-Action','Undo','-ExpectedToken',$state.token) | ConvertFrom-Json
    if (!$state.isDefault -or (Test-Path -LiteralPath $palette)) { throw 'Palette rollback' }

    $data = @('model=1000000000000001','state=44E21C90','preset=10000002','head=10000003','eyes=10000004') -join [char]10
    $encoded = [Convert]::ToBase64String([Text.Encoding]::ASCII.GetBytes($data))
    # An unrelated reader is not an active workbench session. Both operations must fail.
    $held = [IO.File]::Open((Join-Path $root 'mods\NuanNuanRuntime.dll'), 'Open', 'Read', 'Read')
    try {
        $null = & $windowsPowerShell -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File (Join-Path $root '人物工作台\Palette.ps1') -Action Apply -Preset warm -ExpectedToken $state.token 2>&1
        if ($LASTEXITCODE -ne 1 -or (Test-Path -LiteralPath $palette)) { throw 'Unverified palette lock' }
        $null = & $windowsPowerShell -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File (Join-Path $root '人物工作台\Apply.ps1') -Action Apply -Data $encoded 2>&1
        if ($LASTEXITCODE -ne 1 -or (Test-Path -LiteralPath $face)) { throw 'Busy face lock' }
    } finally { $held.Dispose() }
    Write-Host 'PASS refused both writes with an unverified shared file owner.'
    $null = Invoke-OfflineStudio 'Apply.ps1' @('-Action','Apply','-Data',$encoded)
    if (![IO.File]::ReadAllText($face).StartsWith($data)) { throw 'Face apply' }
    $null = Invoke-OfflineStudio 'Apply.ps1' @('-Action','Undo')
    if (Test-Path -LiteralPath $face) { throw 'Face rollback' }
    Write-Host 'PASS scripted palette and face apply/undo without a game or personal profile.'
    # Simulate completed records, without touching pending transactions.
    $active=(Get-FileHash -LiteralPath "$studio/mods/NuanNuanRuntime.dll").Hash
    function Set-PreviousRecord([string]$name){
        $file=Join-Path $root "人物工作台/$name-undo.json"
        $receipt=[IO.File]::ReadAllText($file)
        if(!$receipt.Contains($active)){throw "Missing active hash in $name receipt"}
        [IO.File]::WriteAllText($file,$receipt.Replace($active,$previous),[Text.UTF8Encoding]::new($false))
    }
    foreach ($previous in '1FFB694534589B21384D4243EFF5D55CDBAED9D695FC64695587A705708CCA64','FEF98F178CB7A2FD7E4F6BD6675BEFD54D2EB2CD79078FAB6594206A3A3A7668','360E2FA697B8AAC173F64001102FAB35D6110182D2E79FE8B4FFD3AABC021388','15E5A5DBC02DCE3DCDF6FFB2B1D17949D84E57CDA32965572AC4BB01A2146A46','9C693D7B8F71C0F9986FE265D72F98BC1B7EF182B0FE3A5288B4FFAC49F10824','F2270170F758A44B4CD53A55A38023ABB8F5CFE47D373DB01508D8FA5D2D1DB7','1DF05E47CB537C58DBB5B381A7F2C895F6A8C6603B4C8745D40E41533F50C79B',
                           '067E14317EFF746A1B31F5172094448F5C837888C8FF56D72A6C970F6DE48D70') {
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
        Write-Host "PASS completed palette and face rollback for $previous"
    }
} finally {
    $env:PSModulePath = $originalModules
}
