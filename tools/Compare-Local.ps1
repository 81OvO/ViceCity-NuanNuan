# SPDX-License-Identifier: GPL-3.0-only
<#
.SYNOPSIS
只读核对运行目录中的 12 个工作台文件，不检查框架、个人配置或其他插件。
.PARAMETER Root
VODKA 根目录，也可以是解压包中的 Studio 文件夹。
.PARAMETER Manifest
安装器生成的 Manifest.cs，默认使用仓库中的清单。只读取文本，不编译或运行。
.EXAMPLE
.\tools\Compare-Local.ps1 -Root .\Studio | Where-Object Status -ne Match
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidateNotNullOrEmpty()]
    [string] $Root,
    [ValidateNotNullOrEmpty()]
    [string] $Manifest = (Join-Path $PSScriptRoot '..\installer\Manifest.cs')
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Get-LocalPath([string] $Path) {
    $full = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Path)
    if ($full -notmatch '^[A-Za-z]:\\') { throw "仅支持本地盘符路径：$Path" }
    return [IO.Path]::GetFullPath($full)
}

function Test-OrdinaryPath([string] $Path, [switch] $Directory) {
    # 先检查父级，再检查子级。权限错误或目录类型冲突不能当作文件缺失。
    $current = [IO.Path]::GetPathRoot($Path)
    $parts = $Path.Substring($current.Length).Split([char[]]'\', [StringSplitOptions]::RemoveEmptyEntries)
    for ($i = 0; $i -lt $parts.Length; $i++) {
        $current = [IO.Path]::Combine($current, $parts[$i])
        try {
            $attrs = [IO.File]::GetAttributes($current)
        } catch [IO.FileNotFoundException], [IO.DirectoryNotFoundException] {
            return $false
        }
        if ($attrs -band [IO.FileAttributes]::ReparsePoint) {
            throw "拒绝重解析点：$current"
        }
        $isDirectory = [bool]($attrs -band [IO.FileAttributes]::Directory)
        if ($isDirectory -ne ($Directory -or $i -lt $parts.Length - 1)) {
            throw "文件或目录类型不符：$current"
        }
    }
    return $true
}

$rootPath = Get-LocalPath $Root
$manifestPath = Get-LocalPath $Manifest
if (!(Test-OrdinaryPath $rootPath -Directory)) { throw "根目录不存在：$Root" }
if (!(Test-OrdinaryPath $manifestPath)) { throw "清单不存在：$Manifest" }

$paths = @(
    '人物版本\roles.json'
    '人物版本\Studio\MandyLarpRuntime.dll'
    '人物版本\Vodka038Palette.ps1'
    '人物版本\VodkaRole.Common.ps1'
    '人物工作台\Apply.ps1'
    '人物工作台\Palette.ps1'
    '人物工作台\Studio.Common.ps1'
    '人物工作台\VodkaStudio.exe'
    'mods\MandyLarpRuntime.dll'
    'shvi\plugins\NpcTargetReader.asi'
    'shvi\plugins\VodkaLiveMakeup.asi'
    'shvi\plugins\VodkaMakeupGuard.asi'
)
$hashes = @{}
foreach ($line in [IO.File]::ReadLines($manifestPath, [Text.Encoding]::UTF8)) {
    if ($line -notmatch '@"Studio[\\/]') { continue }
    if ($line -cnotmatch '^\s*\{\s*@"Studio\\([^"]+)"\s*,\s*"([a-fA-F0-9]{64})"\s*\},?\s*$') {
        throw '清单中的 Studio 记录格式无效。'
    }
    $relative = $Matches[1]
    if ($relative -cnotin $paths -or $hashes.ContainsKey($relative)) {
        throw "清单有未授权或重复的路径：$relative"
    }
    $hashes.Add($relative, $Matches[2].ToUpperInvariant())
}
if ($hashes.Count -ne $paths.Count) { throw '清单未完整列出 12 个工作台文件。' }

# 只使用本脚本中的固定路径读取文件。全部检查完成后再输出，防止错误时产生部分结果。
$results = foreach ($relative in $paths) {
    $file = [IO.Path]::Combine($rootPath, $relative)
    $expected = $hashes[$relative]
    $actual = $null
    $status = 'Missing'
    if (Test-OrdinaryPath $file) {
        $actual = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash
        $status = if ($actual -ceq $expected) { 'Match' } else { 'Changed' }
    }
    [pscustomobject]@{
        RelativePath = $relative
        Expected     = $expected
        Actual       = $actual
        Status       = $status
    }
}
$results
