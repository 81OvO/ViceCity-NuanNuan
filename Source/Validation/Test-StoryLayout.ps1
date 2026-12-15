# SPDX-License-Identifier: GPL-3.0-only
#Requires -Version 7.0
# Read the supplied PE as data. Do not load it as a process or a module.
param([Parameter(Mandatory)][string]$Title)
$ErrorActionPreference='Stop'
$stream=[IO.File]::OpenRead((Get-Item -LiteralPath $Title).FullName)
$pe=[Reflection.PortableExecutable.PEReader]::new($stream)
try {
    $h=$pe.PEHeaders
    if ($h.CoffHeader.Machine -ne 'Amd64' -or $h.CoffHeader.TimeDateStamp -ne 1794606036 -or
        $h.PEHeader.SizeOfImage -ne 184995840) { throw 'Unsupported title.' }
    function Get-Code([int]$Address, [int]$Count) {
        $index=$h.GetContainingSectionIndex($Address)
        if ($index -lt 0) { throw 'Missing section.' }
        $s=$h.SectionHeaders[$index]
        $rel=$Address-$s.VirtualAddress
        if ($rel+$Count -gt $s.SizeOfRawData -or !($s.SectionCharacteristics -band 0x20000000)) {
            throw "Not in executable range at $Address"
        }
        $bytes=[byte[]]::new($Count)
        $stream.Position=$s.PointerToRawData+$rel
        $stream.ReadExactly($bytes,0,$Count)
        return ,$bytes
    }
    function Test-Code([int]$Address,[int]$Count,[uint32]$Expected) {
        $tag=2166136261L
        foreach ($byte in (Get-Code $Address $Count)) { $tag=(($tag -bxor $byte)*16777619L) -band 4294967295L }
        if ($tag -ne $Expected) { throw ('Unexpected code at {0:X}' -f $Address) }
    }
    Test-Code 0x3DE1F10 39 0x9b450309u
    Test-Code 0x3DE1F10 21 0xf0ee12c4u
    Test-Code (0x3DE1F10+30) 9 0xebda90e5u
    Test-Code 0x4372D0 32 0x7ea91b43u
    Test-Code 0x2A6520 32 0xb543bd21u
    'PASS Xbox 1.0.2.1 AMD64, timestamp 1794606036, image 184995840, script_call (full 39, split 21/+30:9) and both entity entries.'
    $seen=@{}
    foreach($line in Get-Content -LiteralPath "$PSScriptRoot\..\Native\live\read-list.inc") {
        if ($line.StartsWith('//')) { continue }
        if ($line -notmatch '^\s*\{0x([0-9A-F]+)ULL, 0x([0-9A-F]+), (\d+), 0x([0-9a-f]+), (\d+)\}, // (\w+)$') { throw $line }
        $rva=[Convert]::ToInt32($Matches[2],16)
        $id=[Convert]::ToUInt64($Matches[1],16)
        $name=$Matches[6]
        if ($seen[$id]) { throw "Duplicate $name" }
        $seen[$id]=$true
        Test-Code $rva 24 ([Convert]::ToUInt32($Matches[4],16))
        if ([BitConverter]::ToUInt64((Get-Code ($rva+[int]$Matches[5]) 8)) -ne $id) { throw "Wrong ID for $name" }
        "PASS $name, prefix + 64-bit ID"
    }
    if ($seen.Count -ne 18) { throw 'Expected eighteen read handlers.' }
    'PASS 18/18 checked against the file only. No game code executed.'
} finally {
    $pe.Dispose()
    $stream.Dispose()
}
