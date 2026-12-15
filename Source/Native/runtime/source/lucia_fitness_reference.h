enum { FitnessFatPairs=10, FitnessHeightReference=FitnessFatPairs, FitnessReferenceCount,
       FitnessReferenceMagic=0x31465250u }; /* PRF1 */

typedef struct {
    uint32_t magic, groups;
    float value[FitnessReferenceCount][2];
} FitnessReference;
_Static_assert(sizeof(FitnessReference)==96,"fitness reference file layout");

static wchar_t lucia_fitness_reference_path[PATH_CAPACITY];
static FitnessReference lucia_fitness_reference;

static bool read_fitness_reference(FitnessReference *reference)
{
    HANDLE file=CreateFileW(lucia_fitness_reference_path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,
                            OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if (file==INVALID_HANDLE_VALUE) {
        DWORD error=GetLastError();
        if (error!=ERROR_FILE_NOT_FOUND && error!=ERROR_PATH_NOT_FOUND) return false;
        *reference=(FitnessReference){.magic=FitnessReferenceMagic};
        return true;
    }
    BY_HANDLE_FILE_INFORMATION info;
    FitnessReference parsed;
    DWORD read=0;
    bool ok=GetFileType(file)==FILE_TYPE_DISK && GetFileInformationByHandle(file,&info) &&
            !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) &&
            !info.nFileSizeHigh && info.nFileSizeLow==sizeof(parsed) &&
            ReadFile(file,&parsed,sizeof(parsed),&read,NULL) && read==sizeof(parsed);
    CloseHandle(file);
    if (!ok || parsed.magic!=FitnessReferenceMagic || parsed.groups>>FitnessReferenceCount) return false;
    for (unsigned i=0;i<FitnessReferenceCount;++i) {
        if (!(parsed.groups&(1u<<i))) continue;
        for (unsigned side=0;side<2;++side) {
            float value=parsed.value[i][side];
            if (!isfinite(value) || value<(i==FitnessHeightReference ? 0.f : -0.5f) || value>1.5f) return false;
        }
    }
    *reference=parsed;
    return true;
}

static bool write_fitness_reference(const FitnessReference *reference)
{
    wchar_t temp[PATH_CAPACITY+40];
    if (swprintf(temp,ARRAYSIZE(temp),L"%ls.tmp.%lu.%llu",lucia_fitness_reference_path,
                 (unsigned long)GetCurrentProcessId(),(unsigned long long)GetTickCount64())<0) return false;
    HANDLE file=CreateFileW(temp,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if (file==INVALID_HANDLE_VALUE) return false;
    DWORD written=0;
    bool ok=WriteFile(file,reference,sizeof(*reference),&written,NULL) && written==sizeof(*reference) &&
            FlushFileBuffers(file);
    if (!CloseHandle(file)) ok=false;
    if (ok) ok=MoveFileExW(temp,lucia_fitness_reference_path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    if (!ok) DeleteFileW(temp);
    return ok;
}

static bool save_fitness_reference(const FitnessReference *sample)
{
    /* Serialize short read/merge/replace operations across game instances. */
    HANDLE mutex=CreateMutexW(NULL,FALSE,L"Local\\NuanNuanFitnessReferenceV1");
    if (!mutex) return false;
    DWORD status=WaitForSingleObject(mutex,0);
    bool saved=false;
    if (status==WAIT_OBJECT_0 || status==WAIT_ABANDONED) {
        FitnessReference merged;
        if (read_fitness_reference(&merged)) {
            unsigned added=sample->groups&~merged.groups;
            for (unsigned i=0;i<FitnessReferenceCount;++i)
                if (added&(1u<<i)) memcpy(merged.value[i],sample->value[i],sizeof(merged.value[i]));
            merged.groups|=added;
            if (!added || write_fitness_reference(&merged)) {
                lucia_fitness_reference=merged;
                saved=true;
            }
        }
        ReleaseMutex(mutex);
    }
    CloseHandle(mutex);
    return saved;
}
