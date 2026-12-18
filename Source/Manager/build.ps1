param([string] $OutFile = (Join-Path $PSScriptRoot 'NuanNuan.exe'))
$ErrorActionPreference="Stop"
$OutFile = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutFile)
Push-Location $PSScriptRoot
try {
& "$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /platform:x64 /optimize+ /codepage:65001 /win32icon:NuanNuan.ico /win32manifest:app.manifest "/out:$OutFile" Mirror.cs Vise.cs Versions.cs Install.cs Manifest.cs
if ($LASTEXITCODE){throw "compile"}
}finally{Pop-Location}
