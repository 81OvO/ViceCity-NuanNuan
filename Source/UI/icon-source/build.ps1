$ErrorActionPreference = 'Stop'
$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$exe = Join-Path $PSScriptRoot 'DrawIcon.exe'
& $csc /nologo /optimize+ /target:exe /r:System.Drawing.dll "/out:$exe" (Join-Path $PSScriptRoot 'DrawIcon.cs')
if ($LASTEXITCODE) { throw 'Drawing program failed to compile.' }
& $exe $PSScriptRoot
if ($LASTEXITCODE) { throw 'Icon generation failed.' }
Get-FileHash -Algorithm SHA256 (Join-Path $PSScriptRoot NuanNuan.ico)
