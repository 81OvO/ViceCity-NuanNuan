# SPDX-License-Identifier: GPL-3.0-only
# pwsh -File ./tools/Test-Manager.ps1 [-Manager <已解压的 NuanNuan.exe>]
param([string] $Manager = (Join-Path $PSScriptRoot '..\installer\NuanNuan.exe'))
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$Manager = (Get-Item -LiteralPath $Manager).FullName

# 管理器用 .NET Framework 的 System.Web.Extensions 读取 launcher-config.json。
if ($PSEdition -eq 'Core') {
    & "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -NonInteractive -File $PSCommandPath -Manager $Manager
    if ($LASTEXITCODE) { throw "Manager tests failed ($LASTEXITCODE)" }
    return
}

$assembly = [Reflection.Assembly]::Load([IO.File]::ReadAllBytes($Manager))
$resolve = $assembly.GetType('Mirror', $true).GetMethod('ResolveSelection', [Reflection.BindingFlags]'Static,NonPublic')
if (!$resolve) { throw '找不到 Mirror.ResolveSelection，请检查管理器版本。' }

function Assert-Selection([string[]] $Paths, $ExpectedHost, $ExpectedGame, [bool] $Explicit, [switch] $KeepGame) {
    $initial = if ($KeepGame) { $ExpectedGame } else { '' }
    $values = [object[]]@($Paths, '', $initial, '', $KeepGame.IsPresent)
    $selected = $resolve.Invoke($null, $values)
    if ($values[1] -ne $ExpectedHost -or $values[2] -ne $ExpectedGame -or $values[3] -ne '' -or $selected -ne $Explicit) {
        throw "路径选择不符 [$Paths]，实际返回 [$($values[1])] [$($values[2])] [$($values[3])] [$selected]"
    }
}

function Assert-Conflict([string[]] $Paths, $First, $Second) {
    try {
        $null = $resolve.Invoke($null, [object[]]@($Paths, '', '', '', $false))
    } catch {
        $errorInfo = $_.Exception.GetBaseException()
        if ($errorInfo -is [IO.IOException] -and $errorInfo.Message.Contains($First) -and $errorInfo.Message.Contains($Second)) { return }
        throw
    }
    throw "未拒绝冲突的批量选择 [$Paths]"
}

$temp = [IO.Path]::GetFullPath([IO.Path]::GetTempPath())
$name = 'NuanNuan-' + [guid]::NewGuid().ToString('N')
$root = (New-Item -ItemType Directory -Path (Join-Path $temp $name)).FullName
try {
    $runtime = "$root\运行 环境\已改名"
    $other = "$root\运行 环境\其他版本"
    $source = "$root\游戏 仓库\原件 A"
    $linked = "$root\游戏 仓库\原件 B"
    $exe = "$runtime\vodka.exe"
    $launcher = "$runtime\vodka-launcher.exe"
    $game = "$source\game_scarlett_master.exe"
    $pluginA = "$root\A.dll"
    $pluginB = "$root\B.dll"
    foreach ($file in $exe, $launcher, $game, "$other\vodka.exe", "$linked\game_scarlett_master.exe", $pluginA, $pluginB) {
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($file))
        [IO.File]::WriteAllText($file, '')
    }
    [IO.File]::WriteAllText("$runtime\launcher-config.json", '{"gameDir":"../../游戏 仓库/原件 B"}')
    [void][IO.Directory]::CreateDirectory("$runtime\人物工作台")

    Assert-Selection @($launcher) $runtime $linked $false
    Assert-Selection @("$runtime\人物工作台") $runtime $linked $false
    Assert-Selection @($exe, $game) $runtime $source $true
    Assert-Selection @($game, $exe) $runtime $source $true
    Assert-Selection @($source, $runtime, $launcher, $game) $runtime $source $true
    Assert-Selection @($launcher) $runtime $source $false -KeepGame
    Assert-Conflict @($exe, $game, $other) $runtime $other
    Assert-Conflict @($game, $launcher, $linked) $source $linked
    Assert-Conflict @($pluginA, $exe, $pluginB) $pluginA $pluginB
    'Manager selection tests passed (6 selections, 3 conflicts).'
} finally {
    $resolved = (Resolve-Path -LiteralPath $root).ProviderPath
    if ($resolved -ne (Join-Path $temp $name)) { throw "临时目录路径异常，已停止清理 $resolved" }
    Remove-Item -LiteralPath $resolved -Recurse -Force
}
