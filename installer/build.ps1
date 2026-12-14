$ErrorActionPreference="Stop"
Push-Location $PSScriptRoot
try {
& "$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /platform:x64 /optimize+ /codepage:65001 /win32icon:JingHui.ico /win32manifest:app.manifest /r:System.Web.Extensions.dll /out:NuanNuan.exe Mirror.cs Install.cs Manifest.cs
if ($LASTEXITCODE){throw "compile"}
}finally{Pop-Location}
