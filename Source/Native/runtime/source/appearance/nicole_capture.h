/* Nicole test build 2: when a real cs_nicole ped is drawn (for example one
   spawned with a trainer), copy her native skin overlays and wardrobe tags,
   log them, and use them for Lucia instead of cs_mandy's values. */
static volatile LONG needs_draw;
/* Valentina build 5 switches, toggled in game with Home / PageDown. */
#if defined(PRICILLA)
static volatile LONG valentina_makeup=1, valentina_face_tags=0, valentina_own_aux=0, valentina_extra_mods=0;
#else
static volatile LONG valentina_makeup=1, valentina_face_tags=1, valentina_own_aux=0, valentina_extra_mods=1;
#endif
static volatile LONG valentina_mandy_overlays=0, valentina_mandy_decal=0;
/* cs_valentina as drawn in game (valentina2.log, 2026-12-11). */
#define VALENTINA_TONE 0x35076946u
static const uint32_t valentina_layers[]={
    0xa7700795,0x7c2a96a1,0x0adbf959,0xc207af86,0x3bf8300a,0xb2727846,0x5b4607df,
    0x722e7801,0x1ad889fa,0xd0aa4976,0x4dc32db8,0xc9b26eef,0x5bb6c6e2,0x166953ae
};
static const uint32_t valentina_opacity[]={35,30,30,41,41,30,35,35,35,20,20,20,100,100};
/* Non-zero entries of her tag table, without skin tone and body profile. */
static const struct { uint32_t key,value; } valentina_tags[]={
    {0xc5984846,0xc5d9aa74},{0xd35f809f,0x6a6b074d},{0x0e56e910,0xbcd99747},{0x66f0e926,0xcc5fd337},
    {0xb2d4d13d,0x00709f57},{0x2454692e,0xf1a1e9b2},{0x7b0e292d,0xd761ec29},{0x1c65c1aa,0x44e21c90},
    {0x928c398d,0x89f230a2},{0x4e31124a,0xc1c15628},{0xdf6c82e6,0xbf9e16b1},{0xa9473ab4,0xe3af1315},
    {0x43854afa,0xe0622b84},{0xefe31adc,0x4b8a3950},{0x86a7e2f6,0xb6beff65},{0x00d8ab67,0x6f2a5fb7},
    {0x2a8cdb1d,0xe3af1315},{0x411ddb33,0x6fa34840},{0x380aab3a,0xfabffbc5},{0x2cd31b46,0x765f8130},
    {0xa752f342,0xb2f35c25},{0x3938f375,0x3f54fb32},{0x60a7ec66,0xc5d9aa74},{0x6ba0d406,0x38080fb6}
};
/* LARP owns F2 and F5-F10, Kerosene F4/F5/F8/F11/F12 and ViceHook ` and Insert. */
#if defined(PRICILLA)
static volatile LONG valentina_hair_on=1;
#ifdef PRICILLA_VALENTINA_BODY
static volatile LONG valentina_body_on=1;
#endif
static enum HairMode valentina_hair_mode(enum HairMode mode)
{
#ifdef NUANNUAN_FACE
    // Only a confirmed haircut/dye preview may override an enabled template.
    // StoryHair describes the native wardrobe, not a user preference.
    if (!nuannuan_face.kits[Hair] || !InterlockedCompareExchange(&valentina_hair_on,0,0))
        return PlayerHair;
    return mode==PreviewHair ? PreviewHair : MandyDefault;
#else
#ifdef NPC038
    if (mode==PreviewHair || mode==StoryHair) return mode;
#endif
    if (InterlockedCompareExchange(&valentina_hair_on,0,0)) return MandyDefault;
    return mode==MandyDefault ? PlayerHair : mode;
#endif
}
#ifndef FACE_CORE
static void valentina_poll_keys(void)
{
#ifdef NPC038
    static const int keys[]={VK_HOME,VK_PRIOR};
    static volatile LONG *const flags[]={&valentina_hair_on,&valentina_body_on};
    static const char *const names[]={"Home " DONOR_NAME " 发型","PageUp 瓦伦蒂娜体型"};
#elif defined(PRICILLA_VALENTINA_BODY)
    static const int keys[]={VK_HOME,VK_NEXT,VK_PRIOR};
    static volatile LONG *const flags[]={&valentina_hair_on,&valentina_makeup,&valentina_body_on};
    static const char *const names[]={"Home 角色发型","PageDown 角色妆容","PageUp 瓦伦蒂娜体型"};
#else
    static const int keys[]={VK_HOME,VK_NEXT};
    static volatile LONG *const flags[]={&valentina_hair_on,&valentina_makeup};
    static const char *const names[]={"Home 角色发型","PageDown 角色妆容"};
#endif
    static bool held[ARRAYSIZE(keys)];
    DWORD owner=0;
    HWND foreground=GetForegroundWindow();
    if (foreground) GetWindowThreadProcessId(foreground,&owner);
    bool focused=owner==GetCurrentProcessId();
    for (unsigned i=0;i<ARRAYSIZE(keys);++i) {
#ifdef PRICILLA_VALENTINA_BODY
        if (!focused && keys[i]==VK_PRIOR) {
            held[i]=true;
            continue;
        }
#endif
        bool down=focused && GetAsyncKeyState(keys[i])<0;
        if (down && !held[i]) {
            LONG value=!InterlockedCompareExchange(flags[i],0,0);
            InterlockedExchange(flags[i],value);
            InterlockedExchange(&needs_draw,1);
            char line[200];
            snprintf(line,sizeof(line),"[NuanNuan/switch] %s=%s",names[i],value ? "开" : "关");
            log_line(line);
            typedef void (*Notify)(const char *);
            HMODULE hook=GetModuleHandleW(L"ViceHook.dll");
            Notify notify=hook ? (Notify)(void *)GetProcAddress(hook,"showNotification") : NULL;
            if (notify) {
                snprintf(line,sizeof(line),"%s：%s",names[i],value ? "开" : "关");
                notify(line);
            }
        }
        held[i]=down;
    }
}
#endif
#elif defined(VALENTINA_BODY)
/* Valentina build 6: her four body items (legs, hips, chest) are on by
   default; Lucia keeps her own height. PageUp toggles the body. */
static volatile LONG valentina_body_on=1, valentina_hair_on=1;
static enum HairMode valentina_hair_mode(enum HairMode mode)
{
    if (InterlockedCompareExchange(&valentina_hair_on,0,0)) return MandyDefault;
    return mode==MandyDefault ? PlayerHair : mode;
}
static void valentina_poll_keys(void)
{
    static const int keys[]={VK_HOME,VK_PRIOR,VK_NEXT};
    static volatile LONG *const flags[]={&valentina_hair_on,&valentina_body_on,&valentina_makeup};
    static const char *const names[]={"Home 瓦伦蒂娜默认发型","PageUp 瓦伦蒂娜身材","PageDown 瓦伦蒂娜默认妆"};
    static bool held[3];
    DWORD owner=0;
    HWND foreground=GetForegroundWindow();
    if (foreground) GetWindowThreadProcessId(foreground,&owner);
    bool focused=owner==GetCurrentProcessId();
    for (unsigned i=0;i<ARRAYSIZE(keys);++i) {
        bool down=focused && GetAsyncKeyState(keys[i])<0;
        if (down && !held[i]) {
            LONG value=!InterlockedCompareExchange(flags[i],0,0);
            InterlockedExchange(flags[i],value);
            InterlockedExchange(&needs_draw,1);
            char line[200];
            snprintf(line,sizeof(line),"[NuanNuan/switch] %s=%s 当前 默认发型=%ld 身材=%ld 默认妆=%ld",names[i],value ? "开" : "关",
                     valentina_hair_on,valentina_body_on,valentina_makeup);
            log_line(line);
            typedef void (*Notify)(const char *);
            HMODULE hook=GetModuleHandleW(L"ViceHook.dll");
            Notify notify=hook ? (Notify)(void *)GetProcAddress(hook,"showNotification") : NULL;
            if (notify) {
                snprintf(line,sizeof(line),"%s：%s",names[i],value ? "开" : "关");
                notify(line);
            }
        }
        held[i]=down;
    }
}
#else
static void valentina_poll_keys(void)
{
    static const int keys[]={VK_HOME,VK_NEXT};
    static volatile LONG *const flags[]={&valentina_mandy_decal,&valentina_makeup};
    static const char *const names[]={"Home 旧版妆容贴花(曼迪)","PageDown 瓦伦蒂娜默认妆"};
    static bool held[2];
    DWORD owner=0;
    HWND foreground=GetForegroundWindow();
    if (foreground) GetWindowThreadProcessId(foreground,&owner);
    bool focused=owner==GetCurrentProcessId();
    for (unsigned i=0;i<ARRAYSIZE(keys);++i) {
        bool down=focused && GetAsyncKeyState(keys[i])<0;
        if (down && !held[i]) {
            LONG value=!InterlockedCompareExchange(flags[i],0,0);
            InterlockedExchange(flags[i],value);
            InterlockedExchange(&needs_draw,1);
            char line[200];
            snprintf(line,sizeof(line),"[NuanNuan/switch] %s=%s 当前 曼迪贴花=%ld 默认妆=%ld",names[i],value ? "开" : "关",
                     valentina_mandy_decal,valentina_makeup);
            log_line(line);
            typedef void (*Notify)(const char *);
            HMODULE hook=GetModuleHandleW(L"ViceHook.dll");
            Notify notify=hook ? (Notify)(void *)GetProcAddress(hook,"showNotification") : NULL;
            if (notify) {
                snprintf(line,sizeof(line),"%s：%s",names[i],value ? "开" : "关");
                notify(line);
            }
        }
        held[i]=down;
    }
}
#endif
enum { NicoleLayerMax=64 };
typedef struct { bool present; uint32_t count; uint32_t data[NicoleLayerMax]; } CapturedValues;
static struct {
    SRWLOCK lock;
    bool skin, tone, profile, view_logged;
    CapturedValues values[4];
    uint32_t tone_value, profile_value;
    uint64_t models[8];
    unsigned model_count;
} nicole_capture={.lock=SRWLOCK_INIT};

static void nicole_format(char *out,size_t cap,const CapturedValues *v)
{
    size_t k=(size_t)snprintf(out,cap,"%s(%u)=",v->present ? "" : "null",v->count);
    for (unsigned i=0;i<v->count && k+10<cap;++i)
        k+=(size_t)snprintf(out+k,cap-k,"%08x ",v->data[i]);
}

/* The tag table at view+0x208 holds key/value pairs; 0x0d6de047 is the skin
   tone and 0xc2cfc00a the body profile (see set_skin_tone). */
static void capture_nicole_view(uint8_t *view)
{
    unsigned n=FIELD(uint32_t,view,0x208);
    TagBucket *tags=FIELD(TagBucket *,view,0x210);
    if (!tags || !n || n>4096 || (n&(n-1))) return;
    char list[1200];
    size_t k=0;
    list[0]=0;
    bool tone_found=false, profile_found=false;
    uint32_t tone=0, profile=0;
    for (unsigned i=0;i<n;++i)
        for (unsigned j=0;j<16;++j) {
            if (tags[i].ctrl[j]>=128) continue;
            uint32_t key=tags[i].entry[j].key, value=tags[i].entry[j].value;
            if (key==0x0d6de047) { tone=value; tone_found=true; }
            if (key==0xc2cfc00a) { profile=value; profile_found=true; }
            if (k+20<sizeof(list)) k+=(size_t)snprintf(list+k,sizeof(list)-k,"%08x=%08x ",key,value);
        }
    AcquireSRWLockExclusive(&nicole_capture.lock);
    bool changed=(tone_found && (!nicole_capture.tone || nicole_capture.tone_value!=tone)) ||
                 (profile_found && (!nicole_capture.profile || nicole_capture.profile_value!=profile));
    bool first=!nicole_capture.view_logged;
    nicole_capture.view_logged=true;
    if (tone_found) { nicole_capture.tone=true; nicole_capture.tone_value=tone; }
    if (profile_found) { nicole_capture.profile=true; nicole_capture.profile_value=profile; }
    ReleaseSRWLockExclusive(&nicole_capture.lock);
    if (changed) InterlockedExchange(&needs_draw,1);
    if (!first && !changed) return;
    char line[1400];
    snprintf(line,sizeof(line),"[NuanNuan/view.tags] tone=%08x(%s) profile=%08x(%s) tags=%s",
             tone,tone_found ? "有" : "无",profile,profile_found ? "有" : "无",list);
    log_line(line);
    unsigned mods=FIELD(uint32_t,view,0x1fc);
    uint8_t **items=FIELD(uint8_t **,view,0x200);
    k=0;
    list[0]=0;
    for (unsigned i=0;items && mods<=MaxModifiers && i<mods && k+10<sizeof(list);++i)
        if (items[i]) k+=(size_t)snprintf(list+k,sizeof(list)-k,"%08x ",FIELD(uint32_t,items[i],0));
    snprintf(line,sizeof(line),"[NuanNuan/view.modifiers] count=%u kits=%s",mods,list);
    log_line(line);
    unsigned parts=FIELD(uint32_t,view,0x98);
    for (unsigned i=0;parts<=MaxParts && i<parts;++i) {
        RenderPart *group=FIELD(RenderPart *,view,0xa0+(i/3)*8);
        if (!group) break;
        RenderPart *part=&group[i%3];
        if (!part->kit || !part->definition) continue;
        snprintf(line,sizeof(line),"[NuanNuan/view.part] #%u kit=%08x defKit=%08x category=%08x state=%08x skin=%016llx/%016llx/%016llx",
                 i,FIELD(uint32_t,part->kit,0),FIELD(uint32_t,part->definition,0x50),FIELD(uint32_t,part->definition,0x54),
                 FIELD(uint32_t,part->definition,0x3c),(unsigned long long)FIELD(uint64_t,part->definition,0x18),
                 (unsigned long long)FIELD(uint64_t,part->definition,0x20),(unsigned long long)FIELD(uint64_t,part->definition,0x28));
        log_line(line);
    }
}
