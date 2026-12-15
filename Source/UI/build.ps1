param([switch]$Test, [switch]$Render)

$ErrorActionPreference = 'Stop'
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$source = @(Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'Source') -Filter '*.cs' -File | ForEach-Object FullName)
$manifest = Join-Path $PSScriptRoot 'Source\app.manifest'
$makeupCatalog = Join-Path $PSScriptRoot 'Source\LiveMakeupCatalog.tsv'
$target = Join-Path $PSScriptRoot '人物工作台'
$exe = Join-Path $target 'NuanNuanStudio.exe'
$null = [IO.Directory]::CreateDirectory($target)
$options = @('/nologo','/optimize+','/warnaserror+','/unsafe','/codepage:65001','/platform:anycpu',
    '/r:System.Windows.Forms.dll','/r:System.Drawing.dll','/r:System.Web.Extensions.dll',
    '/r:System.Runtime.Serialization.dll','/r:System.Xml.Linq.dll',"/win32manifest:$manifest")
$icon = Join-Path $PSScriptRoot 'Source\NuanNuan.ico'
$options += @("/win32icon:$icon", "/resource:$icon,NuanNuan.ico")
$options += "/resource:$makeupCatalog,NuanNuan.LiveMakeupCatalog.tsv"

& $compiler @options '/target:winexe' '/main:StudioProgram' "/out:$exe" @source
if ($LASTEXITCODE -ne 0) { throw 'Studio build failed.' }

if ($Test -or $Render) {
    $fixtures = Join-Path $PSScriptRoot 'tests'
    $testExe = Join-Path $fixtures 'StudioTests.exe'
    $tests = @(Get-ChildItem -LiteralPath $fixtures -Filter '*.cs' -File | ForEach-Object FullName)
    & $compiler @options '/target:exe' '/main:StudioTests' '/define:STUDIO_TEST' "/out:$testExe" @source @tests
    if ($LASTEXITCODE -ne 0) { throw 'Studio test build failed.' }
    if ($Render) { & $testExe $fixtures '--render' }
    else { & $testExe $fixtures }
    if ($LASTEXITCODE -ne 0) { throw 'Studio tests failed.' }
}
Get-FileHash -LiteralPath $exe -Algorithm SHA256
