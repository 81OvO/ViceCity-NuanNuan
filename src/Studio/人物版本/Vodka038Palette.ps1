$paletteChoices = [ordered] @{
    light    = @('自然浅白', '推荐 · 比原色浅，红黄感较弱', 'A08E070B', '#B5927A', '#BCA087')
    warm     = @('暖白', '偏暖，保留红润感', 'B26C42A5', '#C99273', '#D1A07F')
    cool     = @('柔冷', '轻微提亮，色调偏冷', 'D9BACEA1', '#AA8878', '#B19685')
    bright   = @('极亮', '亮度最高，强光下可能过曝', '1FD86488', '#FFC49D', '#FFD7AE')
    native   = @('038 原色', '不替换原生肤色', '1ED4AB90', '#A27960', '#A8856B')
    mandy    = @('曼迪', '比 038 原色深', 'C9575610', '#916850', '#977359')
    pricilla = @('Pricilla', '与曼迪接近，略浅', '93A4F0EF', '#926951', '#98745A')
}
function Read-PaletteState {
    param([string] $Path)
    $null = Get-OrdinaryDirectory -Path ([IO.Path]::GetDirectoryName($Path))
    $file = Get-Item -LiteralPath $Path -Force -ErrorAction SilentlyContinue
    if ($null -eq $file) { return [pscustomobject]@{ Id = 'light'; Text = '' } }
    $null = Get-OrdinaryFile -Path $Path
    if ($file.LinkType -eq 'HardLink' -or $file.Length -gt 64) {
        throw '肤色配置是硬链接或大小异常。已保留原文件。'
    }
    $value = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($Path))
    if ($value -cnotmatch '\Apreset=([a-z0-9-]+)(?:\r?\n)?\z' -or
        ($Matches[1] -cnotin $paletteChoices.Keys -and $Matches[1] -cne 'legacy-mandy')) {
        throw "肤色配置格式有误。已保留原文件。`n$Path"
    }
    return [pscustomobject]@{ Id = $Matches[1]; Text = $value }
}

function Set-PaletteText {
    param([string] $Path, [string] $Previous, [string] $Text)
    $stage = Join-Path ([IO.Path]::GetDirectoryName($Path)) ('.vodka-palette-' + [Guid]::NewGuid().ToString('N') + '.tmp')
    try {
        if ($Text) { [IO.File]::WriteAllBytes($stage, [Text.Encoding]::ASCII.GetBytes($Text)) }
        if ((Read-PaletteState $Path).Text -cne $Previous) { throw '肤色配置已更改，请重新打开选择器。' }
        if (!$Text) {
            [IO.File]::Delete($Path)
        } elseif ($Previous) {
            [IO.File]::Replace($stage, $Path, [NullString]::Value)
        } else {
            [IO.File]::Move($stage, $Path)
        }
    } finally {
        [IO.File]::Delete($stage)
    }
}

function Test-PaletteLoaded {
    param([string] $GamePath, [string] $DllPath)
    foreach ($process in @(Get-Process -Name 'vodka' -ErrorAction SilentlyContinue)) {
        if ($process.HasExited -or $process.Path -ine $GamePath) { continue }
        foreach ($module in $process.Modules) {
            if ($module.FileName -ieq $DllPath) { return $true }
        }
    }
    return $false
}
