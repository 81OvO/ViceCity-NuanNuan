/* Same native tone property, registered colour IDs, and positive indices as
   038-Palette. Studio native means leaving the receiver's own tag unchanged. */
enum { Npc038ToneTag=0x0d6de047, Npc038RenderColours=0x2c8 };
typedef struct { const char *name; uint32_t tone,index; } StudioTonePreset;
static const StudioTonePreset studio_tones[StudioToneCount]={
    [Npc038OriginalTone]={"native",0,0},
    [StudioMandyTone]={"mandy",MANDY_TONE,27},
    [StudioPricillaTone]={"pricilla",0x93a4f0efu,28},
    [StudioLightTone]={"light",0xa08e070bu,59},
    [StudioWarmTone]={"warm",0xb26c42a5u,117},
    [StudioCoolTone]={"cool",0xd9bacea1u,18},
    [StudioBrightTone]={"bright",0x1fd86488u,100},
};
static bool studio_tone_registry_ready;
static wchar_t studio_palette_path[PATH_CAPACITY];
static enum Npc038SkinOrigin studio_palette_requested=StudioPaletteMissing;

static const char *npc038_tone_origin(enum Npc038SkinOrigin origin)
{
    if ((unsigned)origin<StudioToneCount) return studio_tones[origin].name;
    if (origin==StudioPaletteMissing) return "missing";
    if (origin==StudioPaletteLegacy) return "legacy-mandy";
    return "invalid";
}

static enum Npc038SkinOrigin parse_studio_palette(const char *text,size_t length)
{
    const char prefix[]="preset=";
    if (length && text[length-1]=='\n') {
        --length;
        if (length && text[length-1]=='\r') --length;
    }
    if (length<=sizeof(prefix)-1 || memcmp(text,prefix,sizeof(prefix)-1)) return StudioPaletteInvalid;
    text+=sizeof(prefix)-1;
    length-=sizeof(prefix)-1;
    for (unsigned i=0;i<StudioToneCount;++i) {
        const char *name=studio_tones[i].name;
        if (strlen(name)==length && !memcmp(text,name,length)) return (enum Npc038SkinOrigin)i;
    }
    static const char legacy[]="legacy-mandy";
    if (length==sizeof(legacy)-1 && !memcmp(text,legacy,length)) return StudioPaletteLegacy;
    return StudioPaletteInvalid;
}

static enum Npc038SkinOrigin read_studio_palette(const wchar_t *path,bool *busy)
{
    if (!*path) return StudioPaletteMissing;
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,
                            OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if (file==INVALID_HANDLE_VALUE) {
        DWORD error=GetLastError();
        *busy=error==ERROR_SHARING_VIOLATION || error==ERROR_LOCK_VIOLATION;
        return error==ERROR_FILE_NOT_FOUND ? StudioPaletteMissing : StudioPaletteInvalid;
    }
    BY_HANDLE_FILE_INFORMATION info;
    char text[32];
    DWORD read=0;
    bool ok=GetFileType(file)==FILE_TYPE_DISK && GetFileInformationByHandle(file,&info) &&
            !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) &&
            info.nNumberOfLinks==1 && !info.nFileSizeHigh && info.nFileSizeLow<sizeof(text) &&
            read_config_bytes(file,text,sizeof(text),&read,busy) && read==info.nFileSizeLow;
    CloseHandle(file);
    return ok ? parse_studio_palette(text,read) : StudioPaletteInvalid;
}

/* Read on the serialized appearance tick. The face key detects tone changes
   and requests a fresh native render from its verified wardrobe owner. */
static void poll_studio_palette(ULONGLONG now)
{
    if (!config_read_due(PaletteFile,studio_palette_path,now)) return;
    bool busy=false;
    enum Npc038SkinOrigin preset=read_studio_palette(studio_palette_path,&busy);
    if (!busy) studio_palette_requested=preset;
    config_read_result(PaletteFile,now,busy);
}

typedef struct StudioToneEntry { uint32_t name,index; const struct StudioToneEntry *next; } StudioToneEntry;
static bool exact_studio_tone(const StudioTonePreset *preset,const StudioToneEntry *const *buckets,unsigned count)
{
    if (!preset->tone || !preset->index || !buckets || !count || count>65536) return false;
    uintptr_t address=(uintptr_t)buckets;
    size_t offset=(size_t)(preset->tone%count)*sizeof(*buckets);
    if (address>UINTPTR_MAX-offset) return false;
    StudioToneEntry record;
    const StudioToneEntry *entry;
    if (!read_npc038_memory((const void *)(address+offset),&entry,sizeof(entry))) return false;
    for (unsigned i=0;entry && i<256;++i) {
        if (!read_npc038_memory(entry,&record,sizeof(record))) return false;
        if (record.name==preset->tone) return record.index==preset->index;
        entry=record.next;
    }
    return false;
}

static bool registered_studio_tone(const StudioTonePreset *preset)
{
    const StudioToneEntry *const *buckets;
    unsigned count;
    return appearance_game &&
           read_npc038_memory(appearance_game+0xa9d61e0,&buckets,sizeof(buckets)) &&
           read_npc038_memory(appearance_game+0xa9d61e8,&count,sizeof(count)) &&
           exact_studio_tone(preset,buckets,count);
}

static const char *select_studio_tone(DonorFace *face,enum Npc038SkinOrigin request,
                                     bool layout,bool (*registered)(const StudioTonePreset *))
{
    face->skin_tone=0;
    face->skin_tone_origin=Npc038OriginalTone;
    if (request==Npc038OriginalTone) return "player-native";
    if (request==StudioPaletteLegacy) return "legacy-role-marker";
    if (request==StudioPaletteMissing) return "config-missing";
    if ((unsigned)request>=StudioToneCount) return "fallback-invalid-config";
    if (!layout) return "fallback-layout";
    const StudioTonePreset *preset=&studio_tones[request];
    if (!registered(preset)) return "fallback-unregistered";
    face->skin_tone=preset->tone;
    face->skin_tone_origin=request;
    return "registered";
}

static void choose_studio_tone(DonorFace *face,ULONGLONG now)
{
    poll_studio_palette(now);
    const char *status=select_studio_tone(face,studio_palette_requested,studio_tone_registry_ready,registered_studio_tone);
    static const char *last_status;
    static enum Npc038SkinOrigin last_requested;
    if (last_status==status && last_requested==studio_palette_requested) return;
    char line[156];
    snprintf(line,sizeof(line),"[NuanNuanFace/palette.selection] preset=%s tone=%08x status=%s",
             npc038_tone_origin(studio_palette_requested),face->skin_tone,status);
    log_line(line);
    last_status=status;
    last_requested=studio_palette_requested;
}
