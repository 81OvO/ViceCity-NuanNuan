param([switch]$Test, [switch]$Render, [switch]$ProtectionOnly)

$ErrorActionPreference = 'Stop'
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$source = @(Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'Source') -Filter '*.cs' -File | ForEach-Object FullName)
$manifest = Join-Path $PSScriptRoot 'Source\app.manifest'
$makeupCatalog = Join-Path $PSScriptRoot 'Source\LiveMakeupCatalog.tsv'
$target = Join-Path $PSScriptRoot $(if ($ProtectionOnly) { '人物工作台-防花妆' } else { '人物工作台' })
$exe = Join-Path $target 'VodkaStudio.exe'
$null = [IO.Directory]::CreateDirectory($target)
$options = @('/nologo','/optimize+','/warnaserror+','/unsafe','/codepage:65001','/platform:anycpu',
    '/r:System.Windows.Forms.dll','/r:System.Drawing.dll','/r:System.Web.Extensions.dll',
    '/r:System.Runtime.Serialization.dll','/r:System.Xml.Linq.dll',"/win32manifest:$manifest")
$icon = Join-Path $PSScriptRoot 'Source\JingHui.ico'
$options += @("/win32icon:$icon", "/resource:$icon,JingHui.ico")
if ($ProtectionOnly) { $options += '/define:STUDIO_PROTECTION_ONLY' }
else { $options += "/resource:$makeupCatalog,Vodka.LiveMakeupCatalog.tsv" }

& $compiler @options '/target:winexe' '/main:StudioProgram' "/out:$exe" @source
if ($LASTEXITCODE -ne 0) { throw 'Studio build failed.' }

if ($Test -or $Render) {
    $fixtures = Join-Path $PSScriptRoot 'tests'
    $testExe = Join-Path $fixtures 'StudioTests.exe'
    $tests = Join-Path $fixtures 'StudioTests.cs'
    & $compiler @options '/target:exe' '/main:StudioTests' '/define:STUDIO_TEST' "/out:$testExe" @source $tests
    if ($LASTEXITCODE -ne 0) { throw 'Studio test build failed.' }
    if ($Render) { & $testExe $fixtures '--render' }
    else { & $testExe $fixtures }
    if ($LASTEXITCODE -ne 0) { throw 'Studio tests failed.' }
}
Get-FileHash -LiteralPath $exe -Algorithm SHA256
