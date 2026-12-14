#undef NDEBUG
#include <assert.h>
#include "../runtime.c"
static void touch(const wchar_t *path)
{
    HANDLE f=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    assert(f!=INVALID_HANDLE_VALUE);
    assert(CloseHandle(f));
}
int main(void)
{
    wchar_t tmp[PATH_CAPACITY],root[PATH_CAPACITY],plugins[PATH_CAPACITY];
    wchar_t exe[PATH_CAPACITY],other[PATH_CAPACITY],core[PATH_CAPACITY],plugin[PATH_CAPACITY];
    assert(GetTempPathW(ARRAYSIZE(tmp),tmp)>0);
    assert(swprintf(root,ARRAYSIZE(root),L"%lspricilla-shop-test-%lu-%llu",tmp,
                    (unsigned long)GetCurrentProcessId(),(unsigned long long)GetTickCount64())>0);
    assert(swprintf(plugins,ARRAYSIZE(plugins),L"%ls\\plugins",root)>0);
    assert(swprintf(exe,ARRAYSIZE(exe),L"%ls\\vodka.exe",root)>0);
    assert(swprintf(other,ARRAYSIZE(other),L"%ls\\other.exe",root)>0);
    assert(swprintf(core,ARRAYSIZE(core),L"%ls\\vise_core.dll",root)>0);
    assert(swprintf(plugin,ARRAYSIZE(plugin),L"%ls\\ExtendedShops.asi",plugins)>0);
    assert(CreateDirectoryW(root,NULL));
    assert(CreateDirectoryW(plugins,NULL));
    assert(!pricilla_shop_mode_for_exe(exe));
    touch(core);
    assert(!pricilla_shop_mode_for_exe(exe));
    touch(plugin);
    assert(pricilla_shop_mode_for_exe(exe));
    assert(!pricilla_shop_mode_for_exe(other));
    assert(DeleteFileW(core));
    assert(!pricilla_shop_mode_for_exe(exe));
    assert(DeleteFileW(plugin));
    assert(RemoveDirectoryW(plugins));
    assert(RemoveDirectoryW(root));
    assert(valentina_hair_on==1 && valentina_makeup==1);
    pricilla_shop_defaults(false);
    assert(valentina_hair_on==1 && valentina_makeup==1);
    pricilla_shop_defaults(true);
    assert(valentina_hair_on==0 && valentina_makeup==0);
    assert(valentina_hair_mode(PreviewHair)==PreviewHair);
    assert(valentina_hair_mode(MandyDefault)==PlayerHair);
    valentina_hair_on=1; valentina_makeup=1;
    assert(valentina_hair_mode(PreviewHair)==MandyDefault && valentina_makeup==1);
    puts("Pricilla shop mode fixtures passed: markers, process name, defaults and preview hair.");
    return 0;
}
