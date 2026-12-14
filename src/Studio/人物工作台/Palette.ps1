[CmdletBinding()]
param(
    [string] $Action,
    [string] $Preset,
    [string] $ExpectedToken
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

$palette038Hash = 'D3C11A99381A97EEC8BAB9D5FC17EAF5E5B552E12DA74BC248E838B9A696B364'
$studioPaletteHash = '067E14317EFF746A1B31F5172094448F5C837888C8FF56D72A6C970F6DE48D70'
$settingsLimit = 64
$undoLimit = 4096
$transactionLimit = 16384
$reply = [ordered] @{
    ok = $true
    supported = $false
    role = $null
    running = $false
    canApply = $false
    canUndo = $false
    preset = $null
    defaultPreset = $null
    isDefault = $false
    legacy = $false
    token = $null
    runtimeLoaded = $false
    loadedPreset = $null
    runtimeMessage = ''
    message = ''
}

function Confirm-PaletteText {
    param($Text)

    if ($Text -isnot [string] -or $Text.Length -gt $settingsLimit -or
        ($Text -cne '' -and ($Text -cnotmatch '\Apreset=([a-z0-9-]+)(?:\r?\n)?\z' -or
        ($Matches[1] -cnotin $paletteChoices.Keys -and $Matches[1] -cne 'legacy-mandy')))) {
        throw '肤色恢复记录包含无法识别的配置。'
    }
}

function Test-VerifiedPaletteLoaded {
    param([string] $ExpectedHash)

    try {
        if ($null -eq ('VodkaPaletteModuleIdentity' -as [type])) {
            Add-Type -TypeDefinition @'
using System;
using System.Diagnostics;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;

public static class VodkaPaletteModuleIdentity
{
    private const uint QueryAndRead = 0x0410;

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr OpenProcess(uint access, bool inheritHandle, int processId);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool CloseHandle(IntPtr handle);

    [DllImport("kernel32.dll")]
    private static extern IntPtr GetCurrentProcess();

    [DllImport("psapi.dll", CharSet = CharSet.Unicode, ExactSpelling = true, SetLastError = true)]
    private static extern uint GetMappedFileNameW(IntPtr process, IntPtr address, StringBuilder name, uint count);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool ReadProcessMemory(IntPtr process, IntPtr address, [Out] byte[] output,
                                                 UIntPtr bytes, out UIntPtr bytesRead);

    private static string MappedName(IntPtr process, IntPtr address)
    {
        var name = new StringBuilder(32768);
        uint count = GetMappedFileNameW(process, address, name, (uint)name.Capacity);
        return count == 0 || count >= name.Capacity ? null : name.ToString();
    }

    private static bool SameBytes(IntPtr process, IntPtr address, byte[] disk, int offset, int length)
    {
        if (length <= 0 || offset < 0 || offset > disk.Length - length)
            return false;

        var mapped = new byte[length];
        UIntPtr count;
        if (!ReadProcessMemory(process, address, mapped, (UIntPtr)(uint)length, out count) ||
            count.ToUInt64() != (ulong)length)
            return false;

        for (int i = 0; i < length; i++)
            if (mapped[i] != disk[offset + i])
                return false;
        return true;
    }

    private static bool SameImage(IntPtr process, ProcessModule module, byte[] disk)
    {
        if (disk.Length < 64 || BitConverter.ToUInt16(disk, 0) != 0x5a4d)
            return false;
        int pe = BitConverter.ToInt32(disk, 60);
        if (pe < 64 || pe > disk.Length - 88 || BitConverter.ToUInt32(disk, pe) != 0x4550)
            return false;

        int sections = BitConverter.ToUInt16(disk, pe + 6);
        int opt = pe + 24;
        int optSize = BitConverter.ToUInt16(disk, pe + 20);
        int table = opt + optSize;
        int imageSize = BitConverter.ToInt32(disk, opt + 56);
        int headers = BitConverter.ToInt32(disk, opt + 60);
        int imageBaseField = opt + 24;
        if (sections == 0 || optSize < 64 || BitConverter.ToUInt16(disk, opt) != 0x20b ||
            imageSize != module.ModuleMemorySize || headers < table + sections * 40 ||
            headers > imageSize || !SameBytes(process, module.BaseAddress, disk, 0, imageBaseField) ||
            !SameBytes(process, IntPtr.Add(module.BaseAddress, imageBaseField + 8), disk, imageBaseField + 8,
                       headers - imageBaseField - 8))
            return false;

        // ASLR may write the mapped base back into the optional header's ImageBase field.
        var mappedBase = new byte[8];
        UIntPtr baseBytes;
        if (!ReadProcessMemory(process, IntPtr.Add(module.BaseAddress, imageBaseField), mappedBase,
                               (UIntPtr)8u, out baseBytes) || baseBytes.ToUInt64() != 8)
            return false;
        ulong loadedBase = BitConverter.ToUInt64(mappedBase, 0);
        if (loadedBase != BitConverter.ToUInt64(disk, imageBaseField) &&
            loadedBase != unchecked((ulong)module.BaseAddress.ToInt64()))
            return false;

        // The two supported builds do not relocate their executable code or build ID.
        // A future image that changes these bytes on load must be reviewed before it can be allowed.
        bool sawCode = false;
        for (int i = 0; i < sections; i++) {
            int entry = table + i * 40;
            uint flags = BitConverter.ToUInt32(disk, entry + 36);
            bool executable = (flags & 0x20000000) != 0;
            bool buildId = Encoding.ASCII.GetString(disk, entry, 8) == ".buildid";
            if (!executable && !buildId)
                continue;

            int length = Math.Min(BitConverter.ToInt32(disk, entry + 8), BitConverter.ToInt32(disk, entry + 16));
            int rva = BitConverter.ToInt32(disk, entry + 12);
            int offset = BitConverter.ToInt32(disk, entry + 20);
            if (length <= 0 || rva < headers || rva > imageSize - length ||
                !SameBytes(process, IntPtr.Add(module.BaseAddress, rva), disk, offset, length))
                return false;
            sawCode |= executable;
        }
        return sawCode;
    }

    public static bool Matches(int pid, ProcessModule module, string file, string expectedHash)
    {
        // Keep the current disk file open and pinned while checking its identity, hash and image bytes.
        using (var diskFile = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.Read)) {
            if (diskFile.Length <= 0 || diskFile.Length > 4 * 1024 * 1024)
                return false;
            byte[] disk;
            using (var reader = new BinaryReader(diskFile, Encoding.UTF8, true))
                disk = reader.ReadBytes((int)diskFile.Length);
            using (var sha = SHA256.Create())
                if (BitConverter.ToString(sha.ComputeHash(disk)).Replace("-", "") != expectedHash)
                    return false;

            using (var map = MemoryMappedFile.CreateFromFile(diskFile, null, 0, MemoryMappedFileAccess.Read,
                    HandleInheritability.None, true))
            using (var view = map.CreateViewAccessor(0, 0, MemoryMappedFileAccess.Read)) {
                string currentName = MappedName(GetCurrentProcess(), view.SafeMemoryMappedViewHandle.DangerousGetHandle());
                if (currentName == null)
                    return false;
                IntPtr process = OpenProcess(QueryAndRead, false, pid);
                if (process == IntPtr.Zero)
                    return false;
                try {
                    string liveName = MappedName(process, module.BaseAddress);
                    return liveName != null && String.Equals(liveName, currentName, StringComparison.OrdinalIgnoreCase)
                        && SameImage(process, module, disk);
                } finally {
                    CloseHandle(process);
                }
            }
        }
    }
}
'@
        }

        $found = $false
        foreach ($process in @(Get-Process -Name 'vodka' -ErrorAction SilentlyContinue)) {
            try {
                if ($process.HasExited) { continue }
                $path = $process.Path
                if ([string]::IsNullOrEmpty($path)) { return $false }
                if ($path -ine $gameExe) { continue }
                if ($found) { return $false }
                $modules = @($process.Modules | Where-Object FileName -IEQ $liveDll)
                if ($modules.Count -ne 1 -or
                    ![VodkaPaletteModuleIdentity]::Matches($process.Id, $modules[0], $liveDll, $ExpectedHash)) {
                    return $false
                }
                $found = $true
            } finally {
                $process.Dispose()
            }
        }
        return $found
    } catch {
        return $false
    }
}

function Get-PaletteContext {
    $liveHash = Get-RoleHash -Path $liveDll
    $role = $null
    foreach ($name in $roles.Keys) {
        if ($roles[$name] -ceq $liveHash) {
            $role = $name
            break
        }
    }
    $reply.role = $role
    $reply.running = Test-VodkaProcess -ExecutablePath $gameExe
    $reply.supported = ($role -ceq 'NPC-000038-Palette' -and $liveHash -ceq $palette038Hash) -or
        ($role -ceq 'Studio' -and $liveHash -ceq $studioPaletteHash)
    if (!$reply.supported) {
        $reply.runtimeMessage = '当前角色的运行库未启用工作台肤色预设。'
        $reply.message = '当前角色版本不支持工作台肤色调整。'
        return $null
    }
    if ((Get-Item -LiteralPath $liveDll -Force).LinkType -eq 'HardLink') {
        throw '当前角色运行库是硬链接，已停止肤色操作。'
    }
    $null = Get-StudioArchive -Bundle $bundle -Role $role -Hash $liveHash

    $reply.defaultPreset = if ($role -ceq 'Studio') { 'native' } else { 'light' }
    $reply.runtimeLoaded = $reply.running -and (Test-VerifiedPaletteLoaded -ExpectedHash $liveHash)
    $reply.canApply = !$reply.running -or $reply.runtimeLoaded
    if (!$reply.running) {
        $reply.runtimeMessage = '游戏未运行。保存值将在游戏读取这份配置时生效。'
    } elseif ($reply.runtimeLoaded) {
        $reply.runtimeMessage = '已核对本局加载的角色运行库，实际画面肤色尚未确认。'
    } else {
        $reply.runtimeMessage = '尚未确认本局加载了匹配的运行库，请在游戏退出后再保存。'
    }

    $selection = Read-PaletteState -Path $configPath
    $undo = Get-StudioFileContent -Path $undoPath -MaxBytes $undoLimit
    $journal = Get-StudioFileContent -Path $journalPath -MaxBytes $transactionLimit
    $reply.isDefault = $selection.Text -ceq ''
    $reply.legacy = $selection.Id -ceq 'legacy-mandy'
    $reply.preset = if ($reply.isDefault) { $reply.defaultPreset } elseif (!$reply.legacy) { $selection.Id } else { $null }

    $snapshot = [pscustomobject] @{
        Hash = $liveHash
        Config = $selection.Text
        Undo = $undo
        Journal = $journal
    }
    $payload = ConvertTo-StudioJsonContent -Record $snapshot
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $reply.token = [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::ASCII.GetBytes($payload))).Replace('-', '')
    } finally {
        $sha.Dispose()
    }

    $reply.canUndo = $false
    if ($null -ne $journal) {
        $reply.canUndo = $reply.canApply
        $reply.message = '上次肤色操作尚未完成。再次保存或撤回时会先恢复到当时的状态。'
    } elseif ($null -ne $undo) {
        $record = ConvertFrom-StudioJsonContent -Content $undo
        Confirm-PaletteUndo -Record $record
        $previousStudio = $role -ceq 'Studio' -and $liveHash -ceq $studioPaletteHash -and
            $record.Hash -cin @('9F6BAA13237BD615D8A709D848F536B601406994BB447D83398D44D8C58333C5','66B440155D865C451D400DF12CA904B3876AB4B4E2F8BC295FCF3E86759FD2FF','1DF05E47CB537C58DBB5B381A7F2C895F6A8C6603B4C8745D40E41533F50C79B')
        $reply.canUndo = $reply.canApply -and ($record.Hash -ceq $liveHash -or $previousStudio) -and
            $record.After -ceq $selection.Text
    }
    return $snapshot
}

function Confirm-PaletteUndo {
    param($Record)

    if ($Record.Version -ne 1 -or $Record.Hash -isnot [string] -or $Record.Hash -cnotmatch '\A[A-F0-9]{64}\z' -or
        $Record.After -isnot [string] -or $Record.After -cnotmatch '\Apreset=([a-z0-9-]+)\r\n\z' -or
        $Matches[1] -cnotin $paletteChoices.Keys) {
        throw '肤色撤回记录无效。'
    }
    Confirm-PaletteText -Text $Record.Before
}

function Write-PaletteSnapshot {
    param($Current, $Target)

    Confirm-RoleHash -Path $liveDll -Expected $Current.Hash
    if ($Current.Config -cne $Target.Config) {
        Set-PaletteText -Path $configPath -Previous $Current.Config -Text $Target.Config
    }
    if ($Current.Undo -cne $Target.Undo) {
        $observedUndo = Get-StudioFileContent -Path $undoPath -MaxBytes $undoLimit
        if ($observedUndo -cne $Current.Undo) {
            throw '肤色撤回记录已被更改，请刷新状态。'
        }
        Set-StudioFileContent -Path $undoPath -Content $Target.Undo
    }
}

function Repair-PaletteChange {
    param($Current)

    $record = ConvertFrom-StudioJsonContent -Content $Current.Journal
    if ($record.Version -ne 1 -or $record.Hash -cne $Current.Hash) {
        throw '上次肤色操作中断后人物版本已改变，无法自动恢复。'
    }
    foreach ($state in @($record.Before, $record.After)) {
        Confirm-PaletteText -Text $state.Config
        Assert-StudioBase64Content -Content $state.Undo -Limit $undoLimit
    }
    if ($Current.Config -cnotin @($record.Before.Config, $record.After.Config) -or
        $Current.Undo -cnotin @($record.Before.Undo, $record.After.Undo)) {
        throw '上次肤色操作中断后配置又被更改，已保留目前的配置。'
    }
    Write-PaletteSnapshot -Current $Current -Target $record.Before
    Set-StudioFileContent -Path $journalPath -Content $null
}

function Invoke-PaletteChange {
    param($Before, $After)

    $entry = [ordered] @{
        Version = 1
        Hash = $Before.Hash
        Before = [ordered] @{ Config = $Before.Config; Undo = $Before.Undo }
        After = $After
    }
    Set-StudioFileContent -Path $journalPath -Content (ConvertTo-StudioJsonContent -Record $entry)
    try {
        Write-PaletteSnapshot -Current $Before -Target $After
        Set-StudioFileContent -Path $journalPath -Content $null
    } catch {
        $failure = $_.Exception.Message
        try {
            $snapshot = [pscustomobject] @{
                Hash = Get-RoleHash -Path $liveDll
                Config = (Read-PaletteState -Path $configPath).Text
                Undo = Get-StudioFileContent -Path $undoPath -MaxBytes $undoLimit
                Journal = Get-StudioFileContent -Path $journalPath -MaxBytes $transactionLimit
            }
            Repair-PaletteChange -Current $snapshot
        } catch {
            throw "$failure`n自动恢复失败：$($_.Exception.Message)"
        }
        throw "$failure`n已恢复此次操作前的肤色配置。"
    }
}

function Invoke-PaletteRequest {
    param($Current)

    if ($null -ne $Current.Journal) {
        Repair-PaletteChange -Current $Current
        return '已恢复上次未完成的肤色操作。请重新确认后再保存或撤回。'
    }
    if ($Action -ceq 'Apply') {
        $text = "preset=$Preset`r`n"
        if ($Current.Config -ceq $text) { return '已保存这一档肤色。' }
        $receipt = [ordered] @{ Version = 1; Hash = $Current.Hash; Before = $Current.Config; After = $text }
        $new = [ordered] @{ Config = $text; Undo = ConvertTo-StudioJsonContent -Record $receipt }
        Invoke-PaletteChange -Before $Current -After $new
        if ($reply.runtimeLoaded) { return '已保存肤色，请回到游戏查看实际效果。' }
        return '已保存肤色。下次游戏读取配置时使用这一档。'
    }
    if (!$reply.canUndo) {
        throw '没有适用于当前角色和当前配置的肤色撤回记录。'
    }
    $receipt = ConvertFrom-StudioJsonContent -Content $Current.Undo
    $new = [ordered] @{ Config = $receipt.Before; Undo = $null }
    Invoke-PaletteChange -Before $Current -After $new
    return '已恢复上一次保存前的肤色配置。'
}

$exitCode = 0
try {
    if ($Action -cnotin @('Status', 'Apply', 'Undo')) {
        throw '肤色操作必须为 Status、Apply 或 Undo。'
    }
    $game = [IO.Path]::GetDirectoryName($PSScriptRoot)
    $bundle = Join-Path $game '人物版本'
    . (Join-Path $bundle 'VodkaRole.Common.ps1')
    . (Join-Path $bundle 'Vodka038Palette.ps1')
    . (Join-Path $PSScriptRoot 'Studio.Common.ps1')
    $game = Get-OrdinaryDirectory -Path $game
    $bundle = Get-OrdinaryDirectory -Path $bundle
    $studio = Get-OrdinaryDirectory -Path $PSScriptRoot
    $mods = Get-OrdinaryDirectory -Path (Join-Path $game 'mods')
    $gameExe = Get-OrdinaryFile -Path (Join-Path $game 'vodka.exe')
    $liveDll = Get-OrdinaryFile -Path (Join-Path $mods 'MandyLarpRuntime.dll')
    $configPath = Join-Path $mods 'npc038-palette.cfg'
    $undoPath = Join-Path $studio 'palette-undo.json'
    $journalPath = Join-Path $studio 'palette-transaction.json'
    $mutex = New-StudioMutex -GameRoot $game
    $locked = $false
    $gameGate = $null
    try {
        Enter-StudioMutex -Mutex $mutex
        $locked = $true
        $roles = Read-StudioRoles -ManifestPath (Join-Path $bundle 'roles.json')
        $current = Get-PaletteContext
        if ($Action -cne 'Status') {
            if (!$reply.supported) { throw $reply.message }
            if (!$reply.canApply) { throw $reply.runtimeMessage }
            if ($ExpectedToken -cnotmatch '\A[A-F0-9]{64}\z' -or $ExpectedToken -cne $reply.token) {
                throw '人物版本或肤色配置已改变，请刷新后再试。'
            }
            if ($Action -ceq 'Apply' -and $Preset -cnotin $paletteChoices.Keys) {
                throw '请选择一档有效的肤色预设。'
            }
            if (!$reply.running) {
                try {
                    $gameGate = [IO.File]::Open($gameExe, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
                } catch [IO.IOException] {
                    throw 'VODKA 游戏程序正被占用，请刷新后再试。'
                }
                if (Test-VodkaProcess -ExecutablePath $gameExe) {
                    throw 'VODKA 游戏刚刚启动，请刷新后再试。'
                }
            } elseif (!(Test-VerifiedPaletteLoaded -ExpectedHash $current.Hash)) {
                throw '当前游戏的工作台肤色运行库状态已改变，请刷新后再试。'
            }
            $message = Invoke-PaletteRequest -Current $current
            $reply.message = ''
            $null = Get-PaletteContext
            $reply.message = $message
        }
    } finally {
        if ($null -ne $gameGate) { $gameGate.Dispose() }
        if ($locked) { $mutex.ReleaseMutex() }
        $mutex.Dispose()
    }
} catch {
    $reply.ok = $false
    $reply.canApply = $false
    $reply.canUndo = $false
    $reply.message = $_.Exception.Message
    $exitCode = 1
}
[Console]::Out.WriteLine((ConvertTo-Json -InputObject $reply -Depth 3 -Compress))
exit $exitCode
