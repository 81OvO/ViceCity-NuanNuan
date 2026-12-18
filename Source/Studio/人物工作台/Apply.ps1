[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidateSet('Apply', 'Undo')]
    [string] $Action,

    [string] $Data
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)

$configLimit = 4096
$undoLimit = 16384
$transactionLimit = 65536

function ConvertTo-FaceConfig {
    param([string] $InputData)

    if ([string]::IsNullOrEmpty($InputData) -or $InputData.Length -gt 2048 -or
        $InputData -cnotmatch '\A[A-Za-z0-9+/]+={0,2}\z') {
        throw '面部配置不是受支持的 Base64 数据。'
    }
    $bytes = [Convert]::FromBase64String($InputData)
    $ascii = [Text.Encoding]::GetEncoding(20127, [Text.EncoderFallback]::ExceptionFallback,
        [Text.DecoderFallback]::ExceptionFallback)
    $configText = $ascii.GetString($bytes).Replace("`r`n", "`n").TrimEnd("`n")
    $faceKeys = @('model', 'state', 'preset', 'head', 'eyes', 'brows', 'lashes', 'hair', 'browColor',
        'hairColor', 'lashColor', 'skinKit', 'teeth', 'eyeMask')
    $makeupKeys = @('blush', 'eyeShadow', 'lipstick')
    $invalidModels = @('FFFFFFFFFFFFFFFF', '6B13B6B43F959856', 'FBF1DAE41545B75D')
    $emptyMakeup = '00000000:0000000000000000:00000000'
    $values = @{}
    foreach ($line in $configText.Split("`n")) {
        $parts = [regex]::Match($line, '\A([A-Za-z]+)=([0-9A-Fa-f:]+)\z')
        if (!$parts.Success) {
            throw '面部配置含无效行。'
        }
        $key = $parts.Groups[1].Value
        $value = $parts.Groups[2].Value.ToUpperInvariant()
        if ($key -cnotin ($faceKeys + $makeupKeys) -or $values.ContainsKey($key)) {
            throw "面部字段重复、未知或位数不符：$key"
        }
        if ($key -cin $makeupKeys) {
            if ($value -cnotmatch '\A[0-9A-F]{8}:[0-9A-F]{16}:[0-9A-F]{8}\z') {
                throw "妆容字段应为部件、供体模型和供体预设三个固定长度的十六进制值：$key"
            }
            $makeup = $value.Split(':')
            $hasModel = $makeup[1] -cne '0000000000000000'
            $hasPreset = $makeup[2] -cne '00000000'
            if (($makeup[0] -ceq '00000000' -and $value -cne $emptyMakeup) -or
                $hasModel -ne $hasPreset -or $makeup[1] -cin $invalidModels) {
                throw "妆容的部件或供体来源无效：$key"
            }
        } elseif (($key -ceq 'model' -and $value -cnotmatch '\A[0-9A-F]{16}\z') -or
            ($key -cne 'model' -and $value -cnotmatch '\A[0-9A-F]{8}\z')) {
            throw "面部字段位数不符：$key"
        }
        $values.Add($key, $value)
    }
    foreach ($key in $faceKeys[0..4]) {
        if (!$values.ContainsKey($key) -or $values[$key] -match '\A0+\z') {
            throw "缺少有效的面部必填字段：$key"
        }
    }
    if ($values['state'] -cne '44E21C90') {
        throw '当前换模路径只支持状态 44E21C90。'
    }
    if ($values['model'] -cin $invalidModels) {
        throw '该模型 ID 无效，或属于玩家角色。'
    }

    $providedMakeup = @($makeupKeys | Where-Object { $values.ContainsKey($_) })
    if ($providedMakeup.Count -ne 0 -and $providedMakeup.Count -ne $makeupKeys.Length) {
        throw '妆容配置需要腮红、眼影和口红三项，默认项使用全零。'
    }
    $kitNames = @{}
    foreach ($key in ($faceKeys[3..13] + $providedMakeup)) {
        if ($values.ContainsKey($key)) {
            $kit = $values[$key].Substring(0, 8)
            if ($kit -ceq '00000000') { continue }
            if ($kitNames.ContainsKey($kit)) {
                throw "同一部件 ID 出现在两个位置：$($kitNames[$kit])、$key。"
            }
            $kitNames.Add($kit, $key)
        }
    }
    $lines = foreach ($key in ($faceKeys + $providedMakeup)) {
        $value = $values[$key]
        if ($null -eq $value) { $value = '00000000' }
        "$key=$value"
    }
    return [Convert]::ToBase64String($ascii.GetBytes(($lines -join "`n") + "`n"))
}

function Get-StudioSnapshot {
    Confirm-StudioGate -Gate $runtimeGate -Expected $roles['Studio']
    return [pscustomobject] @{
        Role = 'Studio'
        Hash = $roles['Studio']
        Config = Get-StudioFileContent -Path $configPath -MaxBytes $configLimit
        Undo = Get-StudioFileContent -Path $undoPath -MaxBytes $undoLimit
    }
}

function Assert-StudioRoleRecord {
    param($Record)

    if ($Record.Role -cne 'Studio' -or $roles['Studio'] -cne $Record.Hash) {
        throw '旧版恢复记录与当前 Studio 不兼容。已保留当前模板。'
    }
    Assert-StudioBase64Content -Content $Record.Config -Limit $configLimit
}

function Set-StudioSnapshot {
    param($Current, $Target)

    Assert-StudioRoleRecord -Record $Current
    Assert-StudioRoleRecord -Record $Target
    Confirm-StudioGate -Gate $runtimeGate -Expected $roles['Studio']
    if ($Current.Config -cne $Target.Config) {
        Set-StudioFileContent -Path $configPath -Content $Target.Config
    }
    if ($Current.Undo -cne $Target.Undo) {
        Set-StudioFileContent -Path $undoPath -Content $Target.Undo
    }
}
function Repair-StudioTransaction {
    $content = Get-StudioFileContent -Path $transactionPath -MaxBytes $transactionLimit
    if ($null -eq $content) { return }

    $record = ConvertFrom-StudioJsonContent -Content $content
    if ($record.Version -ne 1) {
        throw '工作台恢复记录的版本无效。'
    }
    foreach ($state in @($record.Before, $record.After)) {
        Assert-StudioRoleRecord -Record $state
        Assert-StudioBase64Content -Content $state.Undo -Limit $undoLimit
    }

    $current = Get-StudioSnapshot
    if ($current.Hash -cnotin @($record.Before.Hash, $record.After.Hash) -or
        $current.Config -cnotin @($record.Before.Config, $record.After.Config) -or
        $current.Undo -cnotin @($record.Before.Undo, $record.After.Undo)) {
        throw '上次工作台操作中断，人物版本或面部配置之后又被更改，无法自动恢复。'
    }
    Set-StudioSnapshot -Current $current -Target $record.Before
    Set-StudioFileContent -Path $transactionPath -Content $null
}

function Invoke-StudioTransaction {
    param($Before, $After)

    Assert-StudioRoleRecord -Record $Before
    Assert-StudioRoleRecord -Record $After
    $null = Get-StudioArchive -Bundle $bundle -Role 'Studio' -Hash $roles['Studio']
    $record = [ordered] @{ Version = 1; Before = $Before; After = $After }
    Set-StudioFileContent -Path $transactionPath -Content (ConvertTo-StudioJsonContent -Record $record)
    try {
        Set-StudioSnapshot -Current $Before -Target $After
        Set-StudioFileContent -Path $transactionPath -Content $null
    } catch {
        $failure = $_.Exception.Message
        try {
            Repair-StudioTransaction
        } catch {
            throw "$failure`n自动恢复失败：$($_.Exception.Message)"
        }
        throw "$failure`n已恢复为此次操作前的状态。"
    }
}

function Invoke-StudioAction {
    Repair-StudioTransaction
    $before = Get-StudioSnapshot
    if ($Action -eq 'Apply') {
        if ($before.Role -ceq 'Studio' -and $before.Config -ceq $faceConfig) {
            return '这份面部配置已应用。下次游戏读取配置时生效。'
        }

        $restore = [ordered] @{
            Version = 1
            Role = $before.Role
            Hash = $before.Hash
            Config = $before.Config
            AppliedConfig = $faceConfig
        }
        $after = [pscustomobject] @{
            Role = 'Studio'
            Hash = $roles['Studio']
            Config = $faceConfig
            Undo = ConvertTo-StudioJsonContent -Record $restore
        }
        Invoke-StudioTransaction -Before $before -After $after
        return '已应用面部配置。下次游戏读取配置时生效。'
    }

    if ($null -eq $before.Undo) {
        throw '没有可撤回的工作台应用。'
    }
    $restore = ConvertFrom-StudioJsonContent -Content $before.Undo
    # Rebind only completed face undo records from the known compatible older runtimes.
    # Rebind this in-memory copy after checking the active runtime and applied bytes.
    # Recovery still validates both transaction snapshots against the current build.
    if ($before.Hash -ceq 'BD423CF3FA8A63C04157732E4DB92167C87D25940FE99D494BB7B07D77743220' -and
        $restore.Hash -is [string] -and (
            $restore.Hash.Equals('2B02F8243A7E76B415EDDCE9111BD5AEF3DE49C03CF145B44343B00E0BC73C5E') -or $restore.Hash.Equals('CC5CC06279289D434F8EE266C0E73BA100581B711883AAA62C5E7B4387F597B7') -or $restore.Hash.Equals('1FFB694534589B21384D4243EFF5D55CDBAED9D695FC64695587A705708CCA64') -or $restore.Hash.Equals('FEF98F178CB7A2FD7E4F6BD6675BEFD54D2EB2CD79078FAB6594206A3A3A7668') -or $restore.Hash.Equals('360E2FA697B8AAC173F64001102FAB35D6110182D2E79FE8B4FFD3AABC021388') -or $restore.Hash.Equals('15E5A5DBC02DCE3DCDF6FFB2B1D17949D84E57CDA32965572AC4BB01A2146A46') -or $restore.Hash.Equals('9C693D7B8F71C0F9986FE265D72F98BC1B7EF182B0FE3A5288B4FFAC49F10824') -or
            $restore.Hash.Equals('F2270170F758A44B4CD53A55A38023ABB8F5CFE47D373DB01508D8FA5D2D1DB7') -or
            $restore.Hash.Equals('067E14317EFF746A1B31F5172094448F5C837888C8FF56D72A6C970F6DE48D70') -or
            $restore.Hash.Equals('66B440155D865C451D400DF12CA904B3876AB4B4E2F8BC295FCF3E86759FD2FF') -or
            $restore.Hash.Equals('1DF05E47CB537C58DBB5B381A7F2C895F6A8C6603B4C8745D40E41533F50C79B')) -and
        $restore.Role -is [string] -and $restore.Role.Equals('Studio') -and
        ($restore.Version -is [int] -or $restore.Version -is [long]) -and $restore.Version -eq 1) {
        if ($restore.AppliedConfig -isnot [string] -or !$restore.AppliedConfig.Length -or
            !$restore.AppliedConfig.Equals($before.Config)) {
            throw '面部配置已被其他程序更改，已保留目前的配置。'
        }
        $restore.Hash = $before.Hash
    }
    Assert-StudioRoleRecord -Record $restore
    if ($restore.Version -ne 1 -or $before.Config -cne $restore.AppliedConfig) {
        throw '面部配置已被其他程序更改，已保留目前的配置。'
    }
    $after = [pscustomobject] @{
        Role = $restore.Role
        Hash = $restore.Hash
        Config = $restore.Config
        Undo = $null
    }
    Invoke-StudioTransaction -Before $before -After $after
    return '已回退上次应用，恢复之前的面部配置。'
}

try {
    if ($Action -eq 'Apply') {
        $faceConfig = ConvertTo-FaceConfig -InputData $Data
    } elseif ($PSBoundParameters.ContainsKey('Data')) {
        throw '此操作无需面部配置。'
    }
    $root = [IO.Path]::GetDirectoryName($PSScriptRoot)
    $bundle = Join-Path $root '人物版本'
    . (Join-Path $bundle 'NuanNuanRole.Common.ps1')
    . (Join-Path $PSScriptRoot 'Studio.Common.ps1')
    $root = Get-OrdinaryDirectory -Path $root
    $bundle = Get-OrdinaryDirectory -Path $bundle
    $mods = Get-OrdinaryDirectory -Path (Join-Path $root 'mods')
    $activeDll = Join-Path $mods 'NuanNuanRuntime.dll'
    $configPath = Join-Path $mods 'nuannuan-face.cfg'
    $undoPath = Join-Path $PSScriptRoot 'face-undo.json'
    $transactionPath = Join-Path $PSScriptRoot 'face-transaction.json'

    $mutex = New-StudioMutex -GameRoot $root
    $locked = $false
    try {
        Enter-StudioMutex -Mutex $mutex
        $locked = $true
        $runtimeGate = Open-StudioGate -Path $activeDll
        try {
            $roles = Read-StudioRoles -ManifestPath (Join-Path $bundle 'roles.json')
            if (!$roles.Contains('Studio') -or $roles['Studio'] -cne 'BD423CF3FA8A63C04157732E4DB92167C87D25940FE99D494BB7B07D77743220') {
                throw '工作台运行库与本版清单不符。'
            }
            Confirm-StudioGate -Gate $runtimeGate -Expected $roles['Studio']
            $null = Get-StudioArchive -Bundle $bundle -Role 'Studio' -Hash $runtimeGate.Hash
            $message = Invoke-StudioAction
        } finally {
            $runtimeGate.File.Dispose()
        }
    } finally {
        if ($locked) { $mutex.ReleaseMutex() }
        $mutex.Dispose()
    }
    [Console]::Out.WriteLine($message)
    exit 0
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1
}

