$ErrorActionPreference='Stop'
$dir=Join-Path $PSScriptRoot ('install-test-'+[guid]::NewGuid().ToString('N').Substring(0,6))
New-Item -ItemType Directory -Path "$dir\empty" | Out-Null
New-Item -ItemType Junction -Path "$dir\junction" -Target "$dir\empty" | Out-Null
& "$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /codepage:65001 /nologo /target:exe /out:$PSScriptRoot\InstallTests.exe $PSScriptRoot\Install.cs $PSScriptRoot\InstallTests.cs
if ($LASTEXITCODE) {throw "compile failed"}
& "$PSScriptRoot\InstallTests.exe" "$dir" | Tee-Object -FilePath $PSScriptRoot\InstallTests.log
if ($LASTEXITCODE) {throw "test failed"}

