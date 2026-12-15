# SPDX-License-Identifier: GPL-3.0-only
#Requires -Version 7.0
param([Parameter(Mandatory)][string]$Dll)
$ErrorActionPreference = 'Stop'
$data = [IO.File]::ReadAllBytes((Get-Item -LiteralPath $Dll).FullName)
$stream = [IO.MemoryStream]::new($data, $false)
$pe = [Reflection.PortableExecutable.PEReader]::new($stream)
try {
    $headers = $pe.PEHeaders
    if (!$headers.IsDll -or $headers.CoffHeader.Machine -ne 'Amd64' -or $headers.PEHeader.DelayImportTableDirectory.Size) {
        throw 'Expected a native x64 DLL without delay imports.'
    }
    function Read-Offset([int]$Rva) {
        $i = $headers.GetContainingSectionIndex($Rva)
        if ($i -lt 0) { throw 'Invalid section.' }
        $s = $headers.SectionHeaders[$i]
        $s.PointerToRawData + $Rva - $s.VirtualAddress
    }
    function Read-Name([int]$Rva) {
        $start = Read-Offset $Rva
        $end = [Array]::IndexOf($data, [byte]0, $start)
        if ($end -le $start -or $end-$start -gt 256) { throw 'Invalid import/export name.' }
        [Text.Encoding]::ASCII.GetString($data, $start, $end-$start)
    }
    $imports = $headers.PEHeader.ImportTableDirectory
    $table = Read-Offset $imports.RelativeVirtualAddress
    $names = @(for ($i = $table; $i+20 -le $table+$imports.Size; $i += 20) {
        $name = [BitConverter]::ToInt32($data, $i+12)
        if (!$name) { break }
        Read-Name $name
    })
    # The V2 session uses BCryptGenRandom. The linked C++ runtime uses UCRT conversion and locale.
    $allowed = '^(?:kernel32|user32|bcrypt|api-ms-win-crt-(?:heap|math|private|runtime|string|stdio|convert|locale)-l1-1-0)\.dll$'
    if (!$names.Count -or ($names | Where-Object { $_ -notmatch $allowed })) {
        throw "Unexpected import set: $names"
    }
    $exports = Read-Offset $headers.PEHeader.ExportTableDirectory.RelativeVirtualAddress
    $count = [BitConverter]::ToUInt32($data, $exports+24)
    $dir = Read-Offset ([BitConverter]::ToInt32($data, $exports+32))
    $symbols = @(for ($i=0; $i -lt $count; ++$i) { Read-Name ([BitConverter]::ToInt32($data, $dir+4*$i)) })
    if ([BitConverter]::ToUInt32($data, $exports+20) -ne 1 -or $symbols.Count -ne 1 -or $symbols[0] -cne 'NuanNuanStudioCoreV1') { throw "Unexpected exports: $symbols" }
    $plain = [Text.Encoding]::ASCII.GetString($data)
    foreach ($token in 'VIPER_LINK','viper_input_hook','viper_queue_action','viper_everyone_is_mandy.dll',
                       'ViceHook.dll','ScriptHookVI.dll','NuanNuanNpcReader.asi','NuanNuanMakeupGuard.asi',
                       'NuanNuanLiveMakeup.asi','NuanNuanFaceCoreV1','NuanNuanNativeMakeupV1','shvi_plugin_load') {
        $wide = [Text.Encoding]::ASCII.GetString([Text.Encoding]::Unicode.GetBytes($token))
        if ($plain.Contains($token,[StringComparison]::OrdinalIgnoreCase) -or
            $plain.Contains($wide,[StringComparison]::OrdinalIgnoreCase)) { throw "Found '$token'." }
    }
    $guard = [Text.Encoding]::ASCII.GetString([Text.Encoding]::Unicode.GetBytes('Local\NuanNuanMakeupGuardV2_'))
    if (!$plain.Contains($guard)) { throw 'Missing built-in guard channel.' }
    foreach ($token in 'Local\NuanNuanLiveMakeupV2_', 'Local\NuanNuanLiveMakeupV2Writer_', '\NuanNuanNpcReader', '\makeup-request.txt') {
        if (!$plain.Contains([Text.Encoding]::ASCII.GetString([Text.Encoding]::Unicode.GetBytes($token)))) {
            throw "Missing capture or makeup channel: $token"
        }
    }
    "PASS AMD64; imports = $($names -join ', '); sole export = $symbols; guard, reader and live makeup present."
} finally {
    $pe.Dispose()
    $stream.Dispose()
}
