# SPDX-License-Identifier: GPL-3.0-only
# Only compiles and runs pure policy tests. No game directory or installed package is required.
[CmdletBinding()]
param([string]$OutDir=(Join-Path (Split-Path -Parent $PSScriptRoot) 'tests'))
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
$folder=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutDir)
$null=[IO.Directory]::CreateDirectory($folder)
$test=Join-Path $folder 'ManagerPolicyTests.exe'
$log=Join-Path $folder 'ManagerPolicyTests.log'
foreach($path in @($test,$log)){
    if([IO.File]::Exists($path)){throw "Output already exists. Choose a new -OutDir: $path"}
}
$inputs=@('Versions.cs','Vise.cs','Mirror.cs','Install.cs','Manifest.cs','StudioManagerTests.cs','InstallTests.cs') |
    ForEach-Object { Join-Path $PSScriptRoot $_ }
$compiler=Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$before=Get-FileHash -LiteralPath $inputs -Algorithm SHA256
& $compiler /nologo /target:exe /main:StudioManagerTests /warnaserror+ /platform:x64 /codepage:65001 "/out:$test" @inputs
if($LASTEXITCODE){throw 'Policy test build failed.'}
$proof=foreach($file in $before){
    if((Get-FileHash -LiteralPath $file.Path -Algorithm SHA256).Hash -cne $file.Hash){throw 'Source changed during compilation.'}
    "$($file.Hash)  $([IO.Path]::GetFileName($file.Path))"
}
$proof += "$((Get-FileHash -LiteralPath $test -Algorithm SHA256).Hash)  ManagerPolicyTests.exe"
$proof | Set-Content -LiteralPath $log -Encoding UTF8
& $test | Tee-Object -FilePath $log -Append
if($LASTEXITCODE){throw "Manager policy tests failed ($LASTEXITCODE)."}
