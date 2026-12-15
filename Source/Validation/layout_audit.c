/* SPDX-License-Identifier: GPL-3.0-only
 * Offline check only. Read the known file as data into non-executable pages.
 * Record requests instead of creating hooks. No title code is invoked. */
#define WIN32_LEAN_AND_MEAN
#define PSAPI_VERSION 2
#include <stdint.h>
#include <stdio.h>
#include <windows.h>
#include "MinHook.h"
static uint8_t *image;
static DWORD span, requested, inputs;
static MH_STATUS WINAPI record_site(LPVOID target, LPVOID handler, LPVOID *original);
#define MH_CreateHook record_site
#include "runtime.c"
#undef MH_CreateHook

static MH_STATUS WINAPI record_site(LPVOID target, LPVOID handler, LPVOID *original) {
    (void)original;
    uintptr_t index=(uintptr_t)target-(uintptr_t)image;
    if (index>=span || !handler) {
        fputs("Invalid target in registration list.\n",stderr);
        exit(5);
    }
    ++requested;
    if (index==GAME_INPUT_RVA) ++inputs;
    return MH_OK;
}

static void check(int ok, const char *message) {
    if (!ok) {
        fprintf(stderr,"FAIL %s\n",message);
        exit(4);
    }
}

static void copy_data(HANDLE f, DWORD offset, void *to, DWORD bytes) {
    DWORD got=0;
    check(SetFilePointer(f,(LONG)offset,NULL,FILE_BEGIN)==offset &&
          ReadFile(f,to,bytes,&got,NULL) && got==bytes,"could not read file data");
}

int wmain(int argc, wchar_t **argv) {
    check(argc==3,"expected title and generated configuration file");
    HANDLE file=CreateFileW(argv[1],GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    check(file!=INVALID_HANDLE_VALUE,"open title for reading");
    uint8_t header[4096];
    copy_data(file,0,header,sizeof(header));
    IMAGE_DOS_HEADER *dos=(void *)header;
    check(dos->e_magic==IMAGE_DOS_SIGNATURE && dos->e_lfanew>0 &&
          (size_t)dos->e_lfanew<=sizeof(header)-sizeof(IMAGE_NT_HEADERS64),"DOS header");
    IMAGE_NT_HEADERS64 *nt=(void *)(header+dos->e_lfanew);
    check(nt->Signature==IMAGE_NT_SIGNATURE && nt->FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64 &&
          nt->FileHeader.TimeDateStamp==1794606036u &&
          nt->FileHeader.SizeOfOptionalHeader==sizeof(nt->OptionalHeader) &&
          nt->OptionalHeader.Magic==IMAGE_NT_OPTIONAL_HDR64_MAGIC,"title file version");
    const IMAGE_SECTION_HEADER *section=IMAGE_FIRST_SECTION(nt);
    unsigned count=nt->FileHeader.NumberOfSections;
    check(count && ((const uint8_t *)section-header)+count*sizeof(*section)<=sizeof(header),"sections");
    span=nt->OptionalHeader.SizeOfImage;
    check(span>=sizeof(header) && span<512*1024*1024u,"image size");
    image=VirtualAlloc(NULL,span,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    check(image!=NULL,"data allocation");
    memcpy(image,header,sizeof(header));
    for (unsigned i=0;i<count;i++) {
        DWORD start=section[i].VirtualAddress, bytes=section[i].SizeOfRawData;
        check(start>=sizeof(header) && start<span && bytes<=span-start,"section bounds");
        if (bytes) copy_data(file,section[i].PointerToRawData,image+start,bytes);
    }
    CloseHandle(file);
    DWORD old;
    check(VirtualProtect(image,span,PAGE_READONLY,&old),"read-only data");
    check(matches_title_layout(image,nt),"title layout");
    check(!memcmp(image+GAME_INPUT_RVA,game_input_signature,sizeof(game_input_signature)),"input signature");
    file=CreateFileW(argv[2],GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    char cfg[NuanNuanFaceConfigCapacity+1];
    DWORD size;
    check(file!=INVALID_HANDLE_VALUE && ReadFile(file,cfg,sizeof(cfg),&size,NULL) &&
          parse_nuannuan_face(cfg,size,&nuannuan_face),"native configuration parser");
    CloseHandle(file);
    check(create_appearance_hooks(image)==MH_OK && inputs==1 && requested>1,"core signatures");
    printf("PASS offline matching layout, model=%016llX preset=%08X, %lu validated sites (%lu input), no hooks installed.\n",
           (unsigned long long)nuannuan_face.model,nuannuan_face.outfit,
           (unsigned long)requested,(unsigned long)inputs);
    /* Change a single byte in the private data copy and rule out a false positive. */
    check(VirtualProtect(image,span,PAGE_READWRITE,&old),"data copy");
    image[GAME_INPUT_RVA]^=1;
    inputs=requested=0;
    check(create_appearance_hooks(image)!=MH_OK && !inputs,"mismatched input must fail");
    puts("PASS changed input rejected on private data copy.");
    VirtualFree(image,0,MEM_RELEASE);
    return 0;
}
