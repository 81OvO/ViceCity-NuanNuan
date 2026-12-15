/* Read once before appearance hooks are published. */
enum { NuanNuanMakeupSlots=3 };
static const char *const nuannuan_makeup_keys[NuanNuanMakeupSlots]={"blush","eyeShadow","lipstick"};
typedef struct {
    uint64_t model;
    uint32_t preset,kit;
} NuanNuanMakeupChoice;
typedef struct {
    uint64_t model;
    uint32_t state, outfit, kits[SlotCount];
    NuanNuanMakeupChoice makeup[NuanNuanMakeupSlots];
} NuanNuanFaceConfig;

static NuanNuanFaceConfig nuannuan_face;
enum { NuanNuanFaceConfigCapacity=512 };

static bool face_config_hex(const char **cursor,const char *end,unsigned digits,char terminator,uint64_t *value)
{
    const char *p=*cursor;
    if ((size_t)(end-p)<digits+1) return false;
    uint64_t number=0;
    for (unsigned i=0;i<digits;++i) {
        unsigned char c=(unsigned char)*p++;
        if (c>='0' && c<='9') number=number*16+(c-'0');
        else if (c>='A' && c<='F') number=number*16+(c-'A'+10);
        else return false;
    }
    if (*p++!=terminator) return false;
    *cursor=p;
    *value=number;
    return true;
}

static bool face_config_key(const char **cursor,const char *end,const char *key)
{
    size_t length=strlen(key);
    if ((size_t)(end-*cursor)<length+1 || memcmp(*cursor,key,length) || (*cursor)[length]!='=')
        return false;
    *cursor+=length+1;
    return true;
}

static bool face_config_value(const char **cursor,const char *end,const char *key,
                              unsigned digits,uint64_t *value)
{
    return face_config_key(cursor,end,key) && face_config_hex(cursor,end,digits,'\n',value);
}

static bool invalid_face_model(uint64_t model)
{
    return model==UINT64_MAX || model==LUCIA_MODEL || model==JASON_MODEL;
}

static bool parse_nuannuan_face(const char *bytes,size_t length,NuanNuanFaceConfig *config)
{
    *config=(NuanNuanFaceConfig){0};
    if (!length || length>NuanNuanFaceConfigCapacity) return false;
    static const struct { const char *key; unsigned slot; } parts[]={
        {"head",Head}, {"eyes",Eyes}, {"brows",Brows}, {"lashes",Lashes}, {"hair",Hair},
        {"browColor",BrowColour}, {"hairColor",HairColour}, {"lashColor",LashColour},
        {"skinKit",SkinTone}, {"teeth",Teeth}, {"eyeMask",EyeCaps},
    };
    NuanNuanFaceConfig parsed={0};
    const char *p=bytes,*end=bytes+length;
    uint64_t value;
    if (!face_config_value(&p,end,"model",16,&parsed.model) || !parsed.model ||
        invalid_face_model(parsed.model) ||
        !face_config_value(&p,end,"state",8,&value) || value!=DONOR_STATE) return false;
    parsed.state=(uint32_t)value;
    if (!face_config_value(&p,end,"preset",8,&value) || !value) return false;
    parsed.outfit=(uint32_t)value;
    for (unsigned i=0;i<ARRAYSIZE(parts);++i) {
        if (!face_config_value(&p,end,parts[i].key,8,&value) || (i<2 && !value)) return false;
        parsed.kits[parts[i].slot]=(uint32_t)value;
        for (unsigned j=0;value && j<i;++j)
            if (parsed.kits[parts[j].slot]==value) return false;
    }
    if (p!=end) {
        for (unsigned i=0;i<NuanNuanMakeupSlots;++i) {
            uint64_t kit,model,preset;
            if (!face_config_key(&p,end,nuannuan_makeup_keys[i]) ||
                !face_config_hex(&p,end,8,':',&kit) || !face_config_hex(&p,end,16,':',&model) ||
                !face_config_hex(&p,end,8,'\n',&preset) || !!model!=!!preset ||
                (!kit && model) || invalid_face_model(model)) return false;
            for (unsigned j=0;kit && j<SlotCount;++j)
                if (parsed.kits[j]==kit) return false;
            for (unsigned j=0;kit && j<i;++j)
                if (parsed.makeup[j].kit==kit) return false;
            parsed.makeup[i]=(NuanNuanMakeupChoice){.model=model,.preset=(uint32_t)preset,.kit=(uint32_t)kit};
        }
    }
    if (p!=end) return false;
    *config=parsed;
    return true;
}

static void load_nuannuan_face(HMODULE self)
{
#ifdef FACE_CORE
    nuannuan_face=(NuanNuanFaceConfig){0};
#endif
    wchar_t path[PATH_CAPACITY];
    if (!sibling_path(path,self,L"nuannuan-face.cfg")) {
        log_line("[NuanNuanFace/config] status=path-unavailable face=disabled");
        return;
    }
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,
                            OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if (file==INVALID_HANDLE_VALUE) {
        DWORD error=GetLastError();
        log_line(error==ERROR_FILE_NOT_FOUND ? "[NuanNuanFace/config] status=missing face=disabled" :
                                             "[NuanNuanFace/config] status=unreadable face=disabled");
        return;
    }
    BY_HANDLE_FILE_INFORMATION attributes;
    char data[NuanNuanFaceConfigCapacity+1];
    DWORD count=0;
    bool valid=GetFileType(file)==FILE_TYPE_DISK && GetFileInformationByHandle(file,&attributes) &&
               !(attributes.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) &&
#ifdef FACE_CORE
               attributes.nNumberOfLinks==1 && !attributes.nFileSizeHigh &&
               attributes.nFileSizeLow<=NuanNuanFaceConfigCapacity &&
#endif
               ReadFile(file,data,sizeof(data),&count,NULL) &&
#ifdef FACE_CORE
               count==attributes.nFileSizeLow &&
#endif
               parse_nuannuan_face(data,count,&nuannuan_face);
    CloseHandle(file);
    if (!valid) {
        log_line("[NuanNuanFace/config] status=invalid face=disabled");
        return;
    }
    char line[184];
    snprintf(line,sizeof(line),"[NuanNuanFace/config] status=loaded model=%016llx preset=%08x state=%08x head=%08x eyes=%08x",
             (unsigned long long)nuannuan_face.model,nuannuan_face.outfit,nuannuan_face.state,
             nuannuan_face.kits[Head],nuannuan_face.kits[Eyes]);
    log_line(line);
}
