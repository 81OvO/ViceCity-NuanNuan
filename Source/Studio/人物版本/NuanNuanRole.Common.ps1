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

# The file handle is also the transaction lock. Only the installed runtime's file
# identity can select a session. Never discover a target from an executable name.
function Initialize-StudioSessionType {
    if ($null -eq ('NuanNuanFileSession' -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;

public static class NuanNuanFileSession {
    [StructLayout(LayoutKind.Sequential)]
    struct Identity {
        public uint Attributes, CreationLo, CreationHi, AccessLo, AccessHi,
                    WriteLo, WriteHi, Volume, SizeHi, SizeLo, Links, IndexHi, IndexLo;
    }
    [DllImport("kernel32.dll")]
    static extern bool GetFileInformationByHandle(SafeFileHandle handle, out Identity id);
    [DllImport("kernel32.dll")]
    static extern bool K32EnumProcessModules(IntPtr process, out IntPtr first, int bytes, out int needed);
    [DllImport("kernel32.dll", ExactSpelling=true, CharSet=CharSet.Unicode)]
    static extern int K32GetModuleFileNameExW(IntPtr process, IntPtr module, StringBuilder path, int size);
    [DllImport("kernel32.dll")]
    static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32.dll")]
    static extern bool CloseHandle(IntPtr handle);

    [DllImport("kernel32.dll")]
    static extern bool GetProcessTimes(IntPtr handle, out long creation, out long exit, out long kernel, out long user);
    [DllImport("kernel32.dll")]
    static extern bool ProcessIdToSessionId(uint pid, out uint session);
    [DllImport("kernel32.dll")]
    static extern uint GetCurrentProcessId();
    [DllImport("kernel32.dll")]
    static extern uint WaitForSingleObject(IntPtr handle, uint milliseconds);

    static void Require(bool ok) {
        if (!ok) throw new IOException("无法确认当前工作台运行库的活动会话。");
    }
    static uint[] Sample(MemoryMappedViewAccessor view) {
        uint[] row = new uint[10];
        Require(view.ReadArray<uint>(0, row, 0, row.Length)==row.Length);
        return row;
    }
    public static string Read(FileStream file) {
        Identity id=new Identity();
        Require(IntPtr.Size==8 && GetFileInformationByHandle(file.SafeFileHandle,out id)
            && id.Links==1 && (id.IndexHi!=0 || id.IndexLo!=0));
        string name=String.Format(@"Local\NuanNuanSessionV1_{0:X8}_{1:X8}{2:X8}", id.Volume,id.IndexHi,id.IndexLo);
        MemoryMappedFile map;
        try { map=MemoryMappedFile.OpenExisting(name,MemoryMappedFileRights.Read); }
        catch (FileNotFoundException) { return ""; }
        using (map)
        using (var view=map.CreateViewAccessor(0,40,MemoryMappedFileAccess.Read)) {
            uint[] row=Sample(view);
            Require(row[0]==0x31534E4E && row[1]==1 && row[2]>0 && row[2]<=Int32.MaxValue &&
                row[5]==id.Volume && row[6]==id.IndexHi && row[7]==id.IndexLo && row[8]==1 && row[9]!=0);
            int pid=(int)row[2];
            long started=(long)(((ulong)row[4]<<32)|row[3]);
            uint owner, current;
            Require(ProcessIdToSessionId(row[2],out owner) &&
                ProcessIdToSessionId(GetCurrentProcessId(),out current) && owner==current);
            // Query the reported workbench library only. Never obtain the main image name.
            IntPtr handle=OpenProcess(0x100410,false,pid);
            Require(handle!=IntPtr.Zero);
            try {
                long time,exit,kernel,user;
                Require(GetProcessTimes(handle,out time,out exit,out kernel,out user) && time==started &&
                    WaitForSingleObject(handle,0)==258);
                IntPtr first; int bytes;
                IntPtr module=new IntPtr((long)row[9]<<16);
                Require(K32EnumProcessModules(handle,out first,IntPtr.Size,out bytes) &&
                    bytes>=IntPtr.Size*2 && first!=IntPtr.Zero && first!=module);
                var path=new StringBuilder(32768);
                int length=K32GetModuleFileNameExW(handle,module,path,path.Capacity);
                Require(length>0 && length<path.Capacity-1 &&
                    String.Equals(path.ToString(),file.Name,StringComparison.OrdinalIgnoreCase));
                uint[] end=Sample(view);
                for (int i=0;i<row.Length;++i) Require(row[i]==end[i]);
                Require(WaitForSingleObject(handle,0)==258);
            } finally { CloseHandle(handle); }
            return name+":"+pid+":"+started+":"+row[9];
        }
    }
}
'@
    }
}

function Get-StudioSession {
    param([IO.FileStream] $File)
    return [NuanNuanFileSession]::Read($File)
}

function Open-StudioGate {
    param([string] $Path, [switch] $AllowActive)
    Initialize-StudioSessionType
    $file = Get-OrdinaryFile -Path $Path
    $stream = $null
    $shared = $false
    try {
        # A mapped image can permit an exclusive read. Request write access solely
        # to detect it, never write to this stream or open a new file.
        try {
            $stream = [IO.File]::Open($file, [IO.FileMode]::Open, [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
        } catch [IO.IOException] {
            if (!$AllowActive) { throw '工作台运行库正在使用。请退出游戏后再应用或撤回。' }
        }
        if (!$stream) {
            $stream = [IO.File]::Open($file, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::Read)
            $shared = $true
        }
        $session = Get-StudioSession -File $stream
        if ($shared -ne [bool]$session -or ($session -and !$AllowActive)) {
            throw '工作台运行库被占用或会话状态不一致，请退出游戏后重试。'
        }
        $sha = [Security.Cryptography.SHA256]::Create()
        try { $hash = [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '') }
        finally { $sha.Dispose() }
        return [pscustomobject]@{ File = $stream; Hash = $hash; Session = $session }
    } catch {
        if ($stream) { $stream.Dispose() }
        throw
    }
}

function Confirm-StudioGate {
    param($Gate, [string] $Expected)
    if (!$Gate.File.CanRead -or $Gate.Hash -cne $Expected -or
        (Get-StudioSession -File $Gate.File) -cne $Gate.Session) {
        throw '工作台运行库或活动会话已改变，请刷新后重试。'
    }
}
