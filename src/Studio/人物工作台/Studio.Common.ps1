function New-StudioMutex {
    param([string] $GameRoot)

    $hasher = [Security.Cryptography.SHA256]::Create()
    try {
        $rootHash = [BitConverter]::ToString($hasher.ComputeHash(
            [Text.Encoding]::UTF8.GetBytes($GameRoot.ToUpperInvariant())
        )).Replace('-', '')
    } finally {
        $hasher.Dispose()
    }
    return [Threading.Mutex]::new($false, "Local\VodkaCharacter-$rootHash")
}

function Enter-StudioMutex {
    param([Threading.Mutex] $Mutex)

    try {
        if (!$Mutex.WaitOne(0)) {
            throw '另一个 VODKA 人物入口正在切换，请稍后重试。'
        }
    } catch [Threading.AbandonedMutexException] {
        # The calling thread owns a mutex abandoned by an interrupted operation.
    }
}

function Read-StudioRoles {
    param([string] $ManifestPath)

    $manifest = Get-Content -LiteralPath (Get-OrdinaryFile -Path $ManifestPath) -Raw -Encoding UTF8 |
        ConvertFrom-Json
    $roles = [ordered] @{}
    $required = @('Pricilla', 'NPC-000038', 'NPC-000038-NativeSkin', 'NPC-000038-AdjustableSkin',
        'NPC-000038-PricillaTone', 'Stylist')
    foreach ($entry in $manifest.PSObject.Properties) {
        if ($entry.Name -cnotin ($required + 'Studio' + 'NPC-000038-MandyTone' + 'NPC-000038-Palette') -or $entry.Value -isnot [string] -or
            $entry.Value -notmatch '\A[0-9a-f]{64}\z' -or $entry.Value -in $roles.Values) {
            throw "人物版本的 SHA-256 清单无效：$($entry.Name)"
        }
        $roles.Add($entry.Name, $entry.Value.ToUpperInvariant())
    }
    foreach ($name in $required) {
        if (!$roles.Contains($name)) {
            throw "人物清单缺少原有版本：$name"
        }
    }
    return $roles
}

function Get-StudioArchive {
    param([string] $Bundle, [string] $Role, [string] $Hash)

    $archive = Join-Path (Join-Path $Bundle $Role) 'MandyLarpRuntime.dll'
    Confirm-RoleHash -Path $archive -Expected $Hash
    return $archive
}

function Get-StudioFileContent {
    param([string] $Path, [int] $MaxBytes)

    $item = Get-Item -LiteralPath $Path -Force -ErrorAction SilentlyContinue
    if ($null -eq $item) {
        return $null
    }
    $ordinaryPath = Get-OrdinaryFile -Path $Path
    $source = [IO.File]::Open($ordinaryPath, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::ReadWrite)
    try {
        if ($source.Length -gt $MaxBytes) {
            throw "文件超过工作台支持的大小：$Path"
        }
        $buffer = New-Object byte[] ($MaxBytes + 1)
        $bytesRead = 0
        do {
            $read = $source.Read($buffer, $bytesRead, $buffer.Length - $bytesRead)
            $bytesRead += $read
        } while ($read -gt 0 -and $bytesRead -lt $buffer.Length)
        if ($bytesRead -gt $MaxBytes) {
            throw "文件超过工作台支持的大小：$Path"
        }
        return [Convert]::ToBase64String($buffer, 0, $bytesRead)
    } finally {
        $source.Dispose()
    }
}

function Set-StudioFileContent {
    param([string] $Path, [AllowNull()] $Content)

    $parent = Get-OrdinaryDirectory -Path ([IO.Path]::GetDirectoryName($Path))
    $exists = $null -ne (Get-Item -LiteralPath $Path -Force -ErrorAction SilentlyContinue)
    if ($exists) {
        $null = Get-OrdinaryFile -Path $Path
    }
    if ($null -eq $Content) {
        if ($exists) {
            [IO.File]::Delete($Path)
        }
        return
    }

    $stage = Join-Path $parent ('.vodka-studio-' + [Guid]::NewGuid().ToString('N') + '.tmp')
    try {
        $bytes = [Convert]::FromBase64String($Content)
        $stream = [IO.File]::Open($stage, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
        try {
            $stream.Write($bytes, 0, $bytes.Length)
            $stream.Flush($true)
        } finally {
            $stream.Dispose()
        }
        if ($exists) {
            [IO.File]::Replace($stage, $Path, [NullString]::Value)
        } else {
            [IO.File]::Move($stage, $Path)
        }
    } finally {
        [IO.File]::Delete($stage)
    }
}

function ConvertTo-StudioJsonContent {
    param($Record)

    $json = ConvertTo-Json -InputObject $Record -Depth 4 -Compress
    return [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($json))
}

function ConvertFrom-StudioJsonContent {
    param([string] $Content)

    $utf8 = [Text.UTF8Encoding]::new($false, $true)
    return $utf8.GetString([Convert]::FromBase64String($Content)) | ConvertFrom-Json
}

function Assert-StudioBase64Content {
    param([AllowNull()] $Content, [int] $Limit)

    if ($null -ne $Content -and ($Content -isnot [string] -or $Content.Length -gt 2 * $Limit -or
        [Convert]::FromBase64String($Content).Length -gt $Limit -or
        [Convert]::ToBase64String([Convert]::FromBase64String($Content)) -cne $Content)) {
        throw '工作台恢复记录的文件内容无效。'
    }
}
