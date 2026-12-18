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
$studioPaletteHash = 'BD423CF3FA8A63C04157732E4DB92167C87D25940FE99D494BB7B07D77743220'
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

function Get-PaletteContext {
    $liveHash = $runtimeGate.Hash
    $role = $null
    foreach ($name in $roles.Keys) {
        if ($roles[$name] -ceq $liveHash) {
            $role = $name
            break
        }
    }
    $reply.role = $role
    $reply.running = [bool]$runtimeGate.Session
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
    $reply.runtimeLoaded = $reply.running -and $role -ceq 'Studio'
    $reply.canApply = !$reply.running -or $reply.runtimeLoaded
    if (!$reply.running) {
        $reply.runtimeMessage = '未发现当前工作台活动会话。保存值将在下次读取配置时生效。'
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
    $payload = (ConvertTo-StudioJsonContent -Record $snapshot) + '|' + $runtimeGate.Session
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
            $record.Hash -cin @('2B02F8243A7E76B415EDDCE9111BD5AEF3DE49C03CF145B44343B00E0BC73C5E','CC5CC06279289D434F8EE266C0E73BA100581B711883AAA62C5E7B4387F597B7','1FFB694534589B21384D4243EFF5D55CDBAED9D695FC64695587A705708CCA64','FEF98F178CB7A2FD7E4F6BD6675BEFD54D2EB2CD79078FAB6594206A3A3A7668','360E2FA697B8AAC173F64001102FAB35D6110182D2E79FE8B4FFD3AABC021388','15E5A5DBC02DCE3DCDF6FFB2B1D17949D84E57CDA32965572AC4BB01A2146A46','9C693D7B8F71C0F9986FE265D72F98BC1B7EF182B0FE3A5288B4FFAC49F10824','F2270170F758A44B4CD53A55A38023ABB8F5CFE47D373DB01508D8FA5D2D1DB7','067E14317EFF746A1B31F5172094448F5C837888C8FF56D72A6C970F6DE48D70','9F6BAA13237BD615D8A709D848F536B601406994BB447D83398D44D8C58333C5','66B440155D865C451D400DF12CA904B3876AB4B4E2F8BC295FCF3E86759FD2FF','1DF05E47CB537C58DBB5B381A7F2C895F6A8C6603B4C8745D40E41533F50C79B')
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

    Confirm-StudioGate -Gate $runtimeGate -Expected $Current.Hash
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
                Hash = $runtimeGate.Hash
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
    . (Join-Path $bundle 'NuanNuanRole.Common.ps1')
    . (Join-Path $bundle 'NuanNuan038Palette.ps1')
    . (Join-Path $PSScriptRoot 'Studio.Common.ps1')
    $game = Get-OrdinaryDirectory -Path $game
    $bundle = Get-OrdinaryDirectory -Path $bundle
    $studio = Get-OrdinaryDirectory -Path $PSScriptRoot
    $mods = Get-OrdinaryDirectory -Path (Join-Path $game 'mods')
    $liveDll = Get-OrdinaryFile -Path (Join-Path $mods 'NuanNuanRuntime.dll')
    $configPath = Join-Path $mods 'nuannuan-palette.cfg'
    $undoPath = Join-Path $studio 'palette-undo.json'
    $journalPath = Join-Path $studio 'palette-transaction.json'
    $mutex = New-StudioMutex -GameRoot $game
    $locked = $false
    $runtimeGate = $null
    try {
        Enter-StudioMutex -Mutex $mutex
        $locked = $true
        $roles = Read-StudioRoles -ManifestPath (Join-Path $bundle 'roles.json')
        $runtimeGate = Open-StudioGate -Path $liveDll -AllowActive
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
            Confirm-StudioGate -Gate $runtimeGate -Expected $current.Hash
            $message = Invoke-PaletteRequest -Current $current
            $reply.message = ''
            $null = Get-PaletteContext
            $reply.message = $message
        }
    } finally {
        if ($null -ne $runtimeGate) { $runtimeGate.File.Dispose() }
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
