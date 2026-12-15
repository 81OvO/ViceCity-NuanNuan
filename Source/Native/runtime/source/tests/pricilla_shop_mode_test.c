#undef NDEBUG
#include <assert.h>
#include "../runtime.c"
static void touch(const wchar_t *path)
{
    HANDLE f=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    assert(f!=INVALID_HANDLE_VALUE);
    assert(CloseHandle(f));
}
#ifdef STUDIO_CORE
#define shop_mode pricilla_shop_mode_for_module
static void test_session(const wchar_t *path)
{
    HMODULE self=GetModuleHandleW(NULL); /* address of this synthetic test only */
    StudioSessionOwner rival={0};
    HANDLE exclusive=CreateFileW(path,GENERIC_READ,0,NULL,OPEN_EXISTING,0,NULL);
    assert(exclusive!=INVALID_HANDLE_VALUE);
    assert(!studio_claim_session(path,self,&studio_session));
    assert(CloseHandle(exclusive));
    assert(studio_claim_session(path,self,&studio_session));
    const StudioSessionV1 *v=studio_session.view;
    assert(v->magic==0x31534e4e && v->version==1 && v->pid==GetCurrentProcessId());
    assert(!v->ready && v->module64k==((uintptr_t)self>>16));
    guard_set_available(true);
    assert(v->ready==1);
    assert(!studio_claim_session(path,self,&rival) && !rival.view && v->ready==1);
    assert(CreateFileW(path,GENERIC_READ,0,NULL,OPEN_EXISTING,0,NULL)==INVALID_HANDLE_VALUE);
    wchar_t name[96];
    assert(swprintf(name,ARRAYSIZE(name),L"Local\\NuanNuanSessionV1_%08lX_%08lX%08lX",
                    v->volume,v->index_hi,v->index_lo)>0);
    HANDLE reader=OpenFileMappingW(FILE_MAP_READ,FALSE,name);
    assert(reader);
    guard_set_available(false);
    assert(v->ready==0);
    assert(UnmapViewOfFile(studio_session.view) && CloseHandle(studio_session.map) && CloseHandle(studio_session.file));
    studio_session=(StudioSessionOwner){0};
    assert(!studio_claim_session(path,self,&rival) && !rival.view);
    assert(CloseHandle(reader));
    HANDLE early=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,256,name);
    assert(early && GetLastError()!=ERROR_ALREADY_EXISTS && !studio_claim_session(path,self,&rival));
    assert(CloseHandle(early));
    assert(studio_claim_session(path,self,&rival) && !rival.view->ready);
    assert(UnmapViewOfFile(rival.view) && CloseHandle(rival.map) && CloseHandle(rival.file));
    puts("Session PASS: exclusive lock, startup, ready/revoke, second owner, stale reader, preclaim, restart.");
}
#else
#define shop_mode pricilla_shop_mode_for_exe
#endif
int main(void)
{
    wchar_t tmp[PATH_CAPACITY],root[PATH_CAPACITY],plugins[PATH_CAPACITY];
    wchar_t exe[PATH_CAPACITY],other[PATH_CAPACITY],core[PATH_CAPACITY],plugin[PATH_CAPACITY];
    assert(GetTempPathW(ARRAYSIZE(tmp),tmp)>0);
    assert(swprintf(root,ARRAYSIZE(root),L"%lspricilla-shop-test-%lu-%llu",tmp,
                    (unsigned long)GetCurrentProcessId(),(unsigned long long)GetTickCount64())>0);
    assert(swprintf(plugins,ARRAYSIZE(plugins),L"%ls\\plugins",root)>0);
#ifdef STUDIO_CORE
    wchar_t mods[PATH_CAPACITY];
    assert(swprintf(mods,ARRAYSIZE(mods),L"%ls\\mods",root)>0);
    assert(swprintf(exe,ARRAYSIZE(exe),L"%ls\\NuanNuanRuntime.dll",mods)>0);
#else
    assert(swprintf(exe,ARRAYSIZE(exe),L"%ls\\vodka.exe",root)>0);
#endif
    assert(swprintf(other,ARRAYSIZE(other),L"%ls\\other.exe",root)>0);
    assert(swprintf(core,ARRAYSIZE(core),L"%ls\\vise_core.dll",root)>0);
    assert(swprintf(plugin,ARRAYSIZE(plugin),L"%ls\\ExtendedShops.asi",plugins)>0);
    assert(CreateDirectoryW(root,NULL));
    assert(CreateDirectoryW(plugins,NULL));
#ifdef STUDIO_CORE
    assert(CreateDirectoryW(mods,NULL));
    touch(exe);
    test_session(exe);
#endif
    assert(!shop_mode(exe));
    touch(core);
    assert(!shop_mode(exe));
    touch(plugin);
    assert(shop_mode(exe));
    assert(!shop_mode(other));
    assert(DeleteFileW(core));
    assert(!shop_mode(exe));
#ifdef STUDIO_CORE
    assert(DeleteFileW(exe));
    assert(RemoveDirectoryW(mods));
#endif
    assert(DeleteFileW(plugin));
    assert(RemoveDirectoryW(plugins));
    assert(RemoveDirectoryW(root));
    assert(valentina_hair_on==1 && valentina_makeup==1);
    pricilla_shop_defaults(false);
    assert(valentina_hair_on==1 && valentina_makeup==1);
    pricilla_shop_defaults(true);
    assert(valentina_hair_on==0 && valentina_makeup==0);
#ifdef STUDIO_CORE
    nuannuan_face.kits[Hair]=0x64478c1f;
    assert(valentina_hair_mode(PreviewHair)==PlayerHair);
#else
    assert(valentina_hair_mode(PreviewHair)==PreviewHair);
#endif
    assert(valentina_hair_mode(MandyDefault)==PlayerHair);
    valentina_hair_on=1; valentina_makeup=1;
#ifdef STUDIO_CORE
    /* A confirmed salon preview keeps the trial hair in the workbench. */
    assert(valentina_hair_mode(PreviewHair)==PreviewHair && valentina_makeup==1);
    assert(valentina_hair_mode(StoryHair)==MandyDefault);
#else
    assert(valentina_hair_mode(PreviewHair)==MandyDefault && valentina_makeup==1);
#endif
    puts("Pricilla shop mode fixtures passed: markers, deployment, defaults and preview hair.");
    return 0;
}
