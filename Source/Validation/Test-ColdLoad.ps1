# SPDX-License-Identifier: GPL-3.0-only
# The only native library loaded by this test is a verified copy of this build.
[CmdletBinding()]
param([string]$Dll = "$PSScriptRoot\..\build\Studio\mods\NuanNuanRuntime.dll")
$ErrorActionPreference = 'Stop'
$source = (Get-Item -LiteralPath "$PSScriptRoot\..").FullName
$pin = (Get-Content -LiteralPath "$source\Studio\人物版本\roles.json" -Encoding UTF8 -Raw | ConvertFrom-Json).Studio
$test = Join-Path $source ("build\no-title-" + [guid]::NewGuid().ToString('N'))
$null = [IO.Directory]::CreateDirectory("$test\mods")
$copy = "$test\mods\NuanNuanRuntime.dll"
[IO.File]::Copy((Get-Item -LiteralPath $Dll).FullName, $copy)
if ((Get-FileHash -LiteralPath $copy).Hash -cne $pin) { throw 'Unreviewed runtime.' }
& "$PSScriptRoot\Test-Imports.ps1" -Dll $copy
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /platform:x64 /warnaserror+ "/out:$test\ColdLoad.exe" "$PSScriptRoot\ColdLoad.cs"
if ($LASTEXITCODE) { throw 'Could not compile the isolated loader test.' }
& "$test\ColdLoad.exe"
if ($LASTEXITCODE) { throw 'Unexpected cold load state.' }
