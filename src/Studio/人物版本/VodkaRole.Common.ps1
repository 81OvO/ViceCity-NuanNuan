function Get-OrdinaryDirectory {
    param([string] $Path)

    $directory = Get-Item -LiteralPath $Path -Force
    if ($directory -isnot [IO.DirectoryInfo]) {
        throw "需要目录：$Path"
    }
    for ($ancestor = $directory; $null -ne $ancestor; $ancestor = $ancestor.Parent) {
        if ($ancestor.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "目录含重解析点：$($ancestor.FullName)"
        }
    }
    return $directory.FullName
}

function Get-OrdinaryFile {
    param([string] $Path)

    $null = Get-OrdinaryDirectory -Path ([IO.Path]::GetDirectoryName($Path))
    $file = Get-Item -LiteralPath $Path -Force
    if ($file -isnot [IO.FileInfo] -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "需要普通文件：$Path"
    }
    return $file.FullName
}

function Get-RoleHash {
    param([string] $Path)

    return (Get-FileHash -LiteralPath (Get-OrdinaryFile -Path $Path) -Algorithm SHA256).Hash
}

function Confirm-RoleHash {
    param([string] $Path, [string] $Expected)

    $actual = Get-RoleHash -Path $Path
    if ($actual -ne $Expected) {
        throw "SHA-256 校验失败：$Path`n预期：$Expected`n实际：$actual"
    }
}

function Test-VodkaProcess {
    param([string] $ExecutablePath)

    $processName = [IO.Path]::GetFileNameWithoutExtension($ExecutablePath)
    foreach ($process in @(Get-Process -Name $processName -ErrorAction SilentlyContinue)) {
        if ($process.HasExited) {
            continue
        }
        $runningPath = $process.Path
        if ([string]::IsNullOrEmpty($runningPath) -or $runningPath -ieq $ExecutablePath) {
            return $true
        }
    }
    return $false
}
