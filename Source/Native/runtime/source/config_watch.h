/* The pinned runtime owns one overlapped request for the mods directory.
   Only the serialized appearance tick consumes it. Idle ticks inspect the
   completion word in memory, without file opens, waits or a worker thread. */
enum { ShapeFile, PaletteFile, ScaleFile, WatchedFiles, ConfigSettleMs=80 };
typedef struct {
    const wchar_t *name;
    size_t length;
    ULONGLONG due;
    unsigned retries;
    bool pending;
#ifdef CONFIG_WATCH_TEST
    unsigned attempts;
#endif
} WatchedConfig;
typedef struct {
    HANDLE directory;
    OVERLAPPED io;
    _Alignas(8) unsigned char changes[16384];
    WatchedConfig file[WatchedFiles];
    ULONGLONG reopen;
    bool failed;
} ConfigWatch;
static ConfigWatch config_watch;

static bool read_config_bytes(HANDLE file,char *text,DWORD capacity,DWORD *read,bool *busy)
{
    if (ReadFile(file,text,capacity,read,NULL)) return true;
    DWORD error=GetLastError();
    *busy=error==ERROR_LOCK_VIOLATION || error==ERROR_SHARING_VIOLATION;
    return false;
}

static void mark_config_change(WatchedConfig *file,ULONGLONG now)
{
    if (!file->name) return;
    if (!file->pending || file->retries) file->due=now+ConfigSettleMs;
    file->pending=true;
    file->retries=0;
}

static void resync_configs(ULONGLONG now)
{
    for (unsigned i=0;i<WatchedFiles;++i) mark_config_change(&config_watch.file[i],now);
}

static void accept_config_changes(const unsigned char *data,DWORD size,ULONGLONG now)
{
    const DWORD header=offsetof(FILE_NOTIFY_INFORMATION,FileName);
    while (size>=header) {
        const FILE_NOTIFY_INFORMATION *info=(const FILE_NOTIFY_INFORMATION *)data;
        DWORD bytes=info->FileNameLength,step=info->NextEntryOffset;
        if ((bytes&1) || bytes>size-header || !bytes) break;
        for (unsigned i=0;i<WatchedFiles;++i) {
            WatchedConfig *file=&config_watch.file[i];
            if (file->name && bytes==file->length*sizeof(wchar_t) &&
                CompareStringOrdinal(info->FileName,(int)file->length,file->name,(int)file->length,TRUE)==CSTR_EQUAL)
                mark_config_change(file,now);
        }
        if (!step) return;
        if ((step&3) || step<header+bytes || step>size) break;
        data+=step;
        size-=step;
    }
    /* Overflow or truncated events lose filename information. */
    resync_configs(now);
}

static bool arm_config_watch(void)
{
    ConfigWatch *w=&config_watch;
    w->io=(OVERLAPPED){.hEvent=w->io.hEvent};
    return ReadDirectoryChangesW(w->directory,w->changes,sizeof(w->changes),FALSE,
                FILE_NOTIFY_CHANGE_FILE_NAME|FILE_NOTIFY_CHANGE_SIZE|FILE_NOTIFY_CHANGE_LAST_WRITE,
                NULL,&w->io,NULL)!=0;
}

static void service_config_watch(const wchar_t *path,ULONGLONG now)
{
    ConfigWatch *w=&config_watch;
    if (w->directory) {
        if (!HasOverlappedIoCompleted(&w->io)) return;
        DWORD bytes=0;
        BOOL ok=GetOverlappedResult(w->directory,&w->io,&bytes,FALSE);
        DWORD error=ok ? ERROR_SUCCESS : GetLastError();
        if (error==ERROR_IO_INCOMPLETE) return;
        if (ok || error==ERROR_NOTIFY_ENUM_DIR) {
            accept_config_changes(w->changes,ok ? bytes : 0,now);
            if (arm_config_watch()) return;
        }
    } else {
        if (now<w->reopen) return;
        const wchar_t *leaf=wcsrchr(path,L'\\');
        if (!leaf || leaf-path>=PATH_CAPACITY) return;
        wchar_t directory[PATH_CAPACITY];
        size_t n=(size_t)(leaf-path);
        memcpy(directory,path,n*sizeof(wchar_t));
        directory[n]=0;
        if (!w->io.hEvent) w->io.hEvent=CreateEventW(NULL,TRUE,FALSE,NULL);
        if (w->io.hEvent) {
            w->directory=CreateFileW(directory,FILE_LIST_DIRECTORY,
                FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,
                FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OVERLAPPED,NULL);
            if (w->directory!=INVALID_HANDLE_VALUE && arm_config_watch()) {
                if (w->failed) {
                    log_line("[NuanNuanFace/config] directory notifications restored");
                    resync_configs(now);
                }
                w->failed=false;
                return;
            }
        }
    }
    /* No outstanding request on this path. Only a failed subscription
       permits a slow recovery read while attempting to subscribe again. */
    if (w->directory && w->directory!=INVALID_HANDLE_VALUE) CloseHandle(w->directory);
    w->directory=NULL;
    if (!w->failed) log_line("[NuanNuanFace/config] directory notification unavailable, retrying");
    w->failed=true;
    w->reopen=now+10000;
    resync_configs(now);
}

static bool config_read_due(unsigned index,const wchar_t *path,ULONGLONG now)
{
    if (!path[0]) return false;
    WatchedConfig *file=&config_watch.file[index];
    service_config_watch(path,now);
    if (!file->name) {
        const wchar_t *leaf=wcsrchr(path,L'\\');
        file->name=leaf ? leaf+1 : path;
        file->length=wcslen(file->name);
        return true;
    }
    if (!file->pending || now<file->due) return false;
    file->pending=false;
    return true;
}

static void config_read_result(unsigned index,ULONGLONG now,bool busy)
{
    WatchedConfig *file=&config_watch.file[index];
#ifdef CONFIG_WATCH_TEST
    file->attempts++;
#endif
    if (!busy) { file->retries=0; return; }
    /* Editors can briefly hold an exclusive handle across a rename. */
    static const DWORD delay[]={120,400,1200,3500,10000};
    file->pending=true;
    file->due=now+delay[file->retries];
    if (file->retries+1<ARRAYSIZE(delay)) ++file->retries;
}
