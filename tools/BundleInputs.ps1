# SPDX-License-Identifier: GPL-3.0-only
function Get-BundleInputs {
    $repo = Split-Path $PSScriptRoot
    $items = @{}
    function Add-InputFile($name,$hash) {
        if ($name -match '(^/|:|\\|//|(^|/)\.{1,2}(/|$))' -or $items.ContainsKey($name)) { throw "Invalid path $name" }
        $items.Add($name,$hash)
    }
    foreach ($line in Get-Content "$repo/installer/Manifest.cs") {
        if ($line -cmatch '^\{@"((?:Studio|Framework)\\[^"]+)","([A-F0-9]{64})"\},$') {
            Add-InputFile ($Matches[1].Replace('\','/')) $Matches[2]
        }
    }
    if ($items.Count -ne 16) {throw 'Unexpected install manifest'}
    foreach ($list in 'src/SHA256SUMS.txt','tools/ScriptHookVI.sha256') {
        foreach ($line in Get-Content "$repo/$list") {
            if ($line -cnotmatch '^([0-9A-F]{64})  (.+)$'){throw "Invalid $list row"}
            $name=$Matches[2]
            $hash=$Matches[1]
            if ($list.StartsWith('src/')) {
                if ($name -match '\.(exe|asi|dll|zip|jsonl|db|log|bak|pdb|lnk)$' -or $name -notmatch '^(Native/|Studio/|UI/|[^/]+$)'){throw "Forbidden $name"}
                if ((Get-FileHash -LiteralPath "$repo/src/$name").Hash -cne $hash){throw "Source drift $name"}
                if ($name.StartsWith('Studio/') -and $items[$name] -cne $hash){throw "Script drift $name"}
                Add-InputFile "Source/$name" $hash
            } else { Add-InputFile "Source/ScriptHookVI/$name" $hash }
        }
    }
    Add-InputFile 'Source/SHA256SUMS.txt' (Get-FileHash "$repo/src/SHA256SUMS.txt").Hash
    foreach($name in 'app.manifest','build.ps1','Install.cs','JingHui.ico','Manifest.cs','Mirror.cs','InstallTests.ps1','InstallTests.cs'){
        Add-InputFile "Source/Manager/$name" (Get-FileHash "$repo/installer/$name").Hash
    }
    Add-InputFile '使用说明.txt' (Get-FileHash "$repo/使用说明.txt").Hash
    Add-InputFile '功能速查.md' (Get-FileHash "$repo/功能速查.md").Hash
    return $items
}
