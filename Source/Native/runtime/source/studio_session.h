/* SPDX-License-Identifier: GPL-3.0-or-later
 * File identity, not launcher identity. Hold both handles for the lifetime
 * of this pinned runtime. Never adopt an existing section or stale reader. */
typedef struct {
    DWORD magic,version,pid,created_lo,created_hi,volume,index_hi,index_lo;
    volatile LONG ready;
    DWORD module64k;
} StudioSessionV1;
_Static_assert(sizeof(StudioSessionV1)==40 && offsetof(StudioSessionV1,ready)==32,"Studio session V1");
typedef struct { HANDLE file,map; StudioSessionV1 *view; } StudioSessionOwner;
static StudioSessionOwner studio_session;

static size_t studio_root_prefix(const wchar_t *path)
{
    static const wchar_t suffix[]=L"mods\\NuanNuanRuntime.dll";
    size_t length=wcslen(path);
    if (length>=PATH_CAPACITY || length<ARRAYSIZE(suffix)) return 0;
    size_t prefix=length-(ARRAYSIZE(suffix)-1);
    if (path[prefix-1]!=L'\\' || _wcsicmp(path+prefix,suffix)) return 0;
    if (!((path[1]==L':' && path[2]==L'\\') || (path[0]==L'\\' && path[1]==L'\\'))) return 0;
    wchar_t mods[PATH_CAPACITY];
    memcpy(mods,path,(prefix+4)*sizeof(*mods));
    mods[prefix+4]=0;
    DWORD attrs=GetFileAttributesW(mods);
    return attrs!=INVALID_FILE_ATTRIBUTES && (attrs&FILE_ATTRIBUTE_DIRECTORY) &&
           !(attrs&FILE_ATTRIBUTE_REPARSE_POINT) ? prefix : 0;
}

static bool studio_claim_session(const wchar_t *path,HMODULE self,StudioSessionOwner *owner)
{
    uintptr_t address=(uintptr_t)self;
    if (owner->view || !address || (address&0xffff) || (address>>16)>UINT32_MAX ||
        !studio_root_prefix(path)) return false;
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if (file==INVALID_HANDLE_VALUE) return false;
    BY_HANDLE_FILE_INFORMATION info;
    FILETIME created,ended,kernel,user;
    HANDLE map=NULL;
    wchar_t name[96];
    if (GetFileType(file)!=FILE_TYPE_DISK || !GetFileInformationByHandle(file,&info) ||
        info.nNumberOfLinks!=1 || (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) ||
        !(info.nFileIndexHigh|info.nFileIndexLow) || !GetProcessTimes(GetCurrentProcess(),&created,&ended,&kernel,&user))
        goto failed;
    int length=swprintf(name,ARRAYSIZE(name),L"Local\\NuanNuanSessionV1_%08lX_%08lX%08lX",
                        info.dwVolumeSerialNumber,info.nFileIndexHigh,info.nFileIndexLow);
    if (length<=0 || (size_t)length>=ARRAYSIZE(name)) goto failed;
    map=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(StudioSessionV1),name);
    if (!map || GetLastError()==ERROR_ALREADY_EXISTS) goto failed;
    StudioSessionV1 *view=MapViewOfFile(map,FILE_MAP_WRITE,0,0,sizeof(*view));
    if (!view) goto failed;
    *view=(StudioSessionV1){0x31534e4eu,1,GetCurrentProcessId(),created.dwLowDateTime,created.dwHighDateTime,
                            info.dwVolumeSerialNumber,info.nFileIndexHigh,info.nFileIndexLow,0,(DWORD)(address>>16)};
    *owner=(StudioSessionOwner){file,map,view};
    return true;
failed:
    if (map) CloseHandle(map);
    CloseHandle(file);
    return false;
}
