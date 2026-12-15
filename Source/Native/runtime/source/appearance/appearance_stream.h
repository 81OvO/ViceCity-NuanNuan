#include <stdarg.h>

enum Step { Inactive=1, AwaitPlayer, OtherPlayer, AwaitDraw, AwaitComponent, AwaitSelection,
    FindModel, RequestModel, LoadModel, FindPreset, RequestPreset, FindContainer,
    LoadPreset, ReadParts, ReadSelection, MatchSelection, RetireDraw, SubmitDraw, Applied };
static enum Step last_step;
static ULONGLONG step_since, next_line;

static void step_log(enum Step step, const char *label, const char *format, ...)
{
    ULONGLONG now=GetTickCount64();
    if (step!=last_step) { last_step=step; step_since=now; }
    else if (step==Applied || step==Inactive || step==OtherPlayer || now<next_line) return;
    next_line=now+15000;
    SYSTEMTIME t;
    GetLocalTime(&t);
    char detail[320], message[448];
    va_list args;
    va_start(args,format);
    vsnprintf(detail,sizeof(detail),format,args);
    va_end(args);
    snprintf(message,sizeof(message),"[%02u:%02u:%02u] [NuanNuan/%s] %s (%.1f s)",
             t.wHour,t.wMinute,t.wSecond,label,detail,(double)(now-step_since)/1000.0);
    log_line(message);
}

typedef uint8_t *(*GetAsset)(LookRequest *);
typedef void (*ReleaseLook)(LookRequest *);
typedef void (*ReleaseModel)(uint16_t *);
#ifdef NPC038
typedef struct { uint32_t preset,variant; } Npc038Candidate;
enum { Npc038CandidateLimit=128 };
typedef struct {
    Npc038Candidate items[Npc038CandidateLimit];
    unsigned count,cursor,best,best_score;
    ULONGLONG deadline;
    bool capped,face_only,selected;
} Npc038Catalog;
#endif
typedef struct {
    uint32_t id;
    uint16_t word;
    unsigned route, round, model_retries;
    uint32_t preset_name,skin_bank;
    uint64_t skin_keys[256];
    ULONGLONG skin_retry;
    LookRequest look, high;
    ULONGLONG retry, expiry, upgrade_retry;
    bool used;
#ifdef NPC038
    Npc038Catalog npc038;
#endif
} AppearanceStream;
static AppearanceStream stream;
#ifdef NUANNUAN_FACE
/* Pricilla's logged default outfit is a resolved kit, not a catalog group.
   Keep the exact identity separate from every authored preset/variation. */
static bool studio_pricilla_default_ready;
static bool studio_pricilla_key(void)
{
    return DONOR_MODEL==UINT64_C(0x60c2ed33168ca0ab) && DONOR_OUTFIT==0xfbc7c9a2u;
}
static bool studio_pricilla_template(void)
{
    return studio_pricilla_key() && nuannuan_face.state==DONOR_STATE &&
           npc038_kits[Head]==0xe4bd82d4u && npc038_kits[Eyes]==0xe56f0ff0u &&
           npc038_kits[Hair]==0x9e2dd625u;
}
static bool studio_pricilla_look(LookRequest look)
{
    return look.kit==0xfbc7c9a2u && look.family==0x12bfefadu;
}
typedef LookRequest *(*StudioDefaultLook)(LookRequest *,uint64_t,void *);
static LookRequest resolve_studio_pricilla(StudioDefaultLook get_default)
{
    LookRequest result={0};
    if (!studio_pricilla_template() || !studio_pricilla_default_ready || !get_default) return result;
    get_default(&result,DONOR_MODEL,NULL);
    if (!studio_pricilla_look(result)) return (LookRequest){0};
    /* One candidate with the native default's actual preset and variant (zero).
       The regular request, retention and retirement paths own all references. */
    stream.npc038.count=1;
    stream.npc038.cursor=0;
    stream.npc038.items[0]=(Npc038Candidate){0};
    stream.preset_name=0;
    return result;
}
#endif
#ifdef NPC038
static const char *stream_route_name(void)
{
#ifdef NUANNUAN_FACE
    if (studio_pricilla_key()) return "cs_pricilla_pace/model-default";
#endif
    const Npc038Catalog *list=&stream.npc038;
    if (!list->count) return DONOR_NAME "/catalog";
    return list->items[list->cursor].variant ? DONOR_NAME "/authored-variation" : DONOR_NAME "/authored-group";
}
#else
#ifdef PRICILLA
static const char *const routes[]={DONOR_NAME "/model-default",DONOR_NAME "/authored-variation",DONOR_NAME "/authored-group"};
#else
static const char *const routes[]={"Mandy/default-variation","Mandy/default-group","Mandy/model-default"};
#endif
static const char *stream_route_name(void) { return routes[stream.route]; }
#endif

static void release_looks(void)
{
    if (stream.skin_bank & 0x1fffffffu) {
        typedef void (*Drop)(uint32_t *);
        TITLE(Drop,0x4e3af50)(&stream.skin_bank);
    }
    stream.skin_retry=0;
    if (stream.high.kit) TITLE(ReleaseLook,0xc3c670)(&stream.high);
    if (stream.look.kit) TITLE(ReleaseLook,0xc3c670)(&stream.look);
    stream.high=(LookRequest){0};
    stream.look=(LookRequest){0};
    stream.used=false;
    stream.upgrade_retry=0;
}
static void end_stream(void)
{
    release_looks();
    if (stream.word & 0x3fff) TITLE(ReleaseModel,0x52d56f0)(&stream.word);
    stream=(AppearanceStream){0};
}
static bool looks_in_use(void);
static bool lookup_look_model(uint64_t model,uint32_t *id)
{
    typedef uint8_t *(*Lookup)(uint64_t,uint32_t *,void *);
    *id=0x3fffff;
    return TITLE(Lookup,0xbf810)(model,id,NULL) && (*id&0x3fffff)!=0x3fffff;
}
static bool request_look_model(const uint32_t *id,uint16_t *word)
{
    typedef void (*Issue)(uint16_t *,const uint32_t *,const void *,const uint32_t *,
                          uint8_t,uint8_t,uint8_t,const void *);
    const uint32_t zero=0;
    _Alignas(16) uint8_t extra[16]={0};
    *word=0;
    TITLE(Issue,0x7a0f90)(word,id,appearance_game+0xaaeb6ec,&zero,6,1,0,extra);
    return (*word&0x3fff)!=0;
}
static bool look_model_loaded(uint32_t id)
{
    typedef uint8_t (*Ready)(uint32_t);
    return TITLE(Ready,0x4f16110)(id)!=0;
}
static bool model_ready(ULONGLONG now)
{
    if (!(stream.word & 0x3fff)) {
        if (now<stream.retry) return false;
        stream.retry=now+2000;
        if (!lookup_look_model(DONOR_MODEL,&stream.id)) {
            step_log(FindModel,"model.lookup",DONOR_NAME " 模型条目尚未注册");
            return false;
        }
        if (!request_look_model(&stream.id,&stream.word)) {
            step_log(RequestModel,"model.request","模型请求被拒绝 id=%08x word=%04x",stream.id,stream.word);
            return false;
        }
        stream.retry=0;
        stream.expiry=now+(30000u << stream.model_retries);
    }
    if (!look_model_loaded(stream.id)) {
        step_log(LoadModel,"model.load","等待 " DONOR_NAME " 基础模型 id=%08x word=%04x",stream.id,stream.word);
        if (now>=stream.expiry && (!stream.used || !looks_in_use())) {
            release_looks();
            if (stream.model_retries<3) ++stream.model_retries;
            TITLE(ReleaseModel,0x52d56f0)(&stream.word);
            stream.word=0;
            stream.retry=now+1000;
        }
        return false;
    }
    return true;
}
/* The preset name and the authored variation are different keys. Resolve them
   in the donor's catalog before building the native outfit reference. */
#ifdef NPC038
static bool read_npc038_memory(const void *address,void *out,size_t size)
{
    SIZE_T got=0;
    return address && ReadProcessMemory(GetCurrentProcess(),address,out,size,&got) && got==size;
}

static void append_npc038_candidate(Npc038Catalog *list,uint32_t preset,uint32_t variant)
{
    for (unsigned i=0;i<list->count;++i)
        if (list->items[i].preset==preset && list->items[i].variant==variant) return;
    if (list->count==ARRAYSIZE(list->items)) {
        list->capped=true;
        return;
    }
    list->items[list->count++]=(Npc038Candidate){preset,variant};
}

#ifdef NUANNUAN_FACE
static bool nuannuan_face_candidate_identity(void)
{
    const Npc038Catalog *list=&stream.npc038;
    if (!DONOR_OUTFIT || !stream.look.kit || list->cursor>=list->count) return false;
    const Npc038Candidate *candidate=&list->items[list->cursor];
    if (studio_pricilla_key())
        return studio_pricilla_template() && studio_pricilla_look(stream.look) &&
               !stream.preset_name && !candidate->preset && !candidate->variant && list->count==1;
    return candidate->preset==stream.preset_name &&
           (candidate->preset==DONOR_OUTFIT || candidate->variant==DONOR_OUTFIT);
}
#endif

static Npc038Catalog find_authored_look_candidates(const uint8_t *catalog,uint32_t outfit)
{
    Npc038Catalog list={0};
    uint8_t header[16];
    if (!read_npc038_memory(catalog,header,sizeof(header))) return list;
    uint32_t count=FIELD(uint32_t,header,4);
    const uint8_t *rows=FIELD(uint8_t *,header,8);
    if (!rows || !count || count>4096) return list;
    /* The equipped-outfit key can be the preset or one of its variations.
       Try that key first, then only other variations belonging to that row. */
    for (unsigned pass=0;pass<2 && !list.capped;++pass) {
        for (unsigned i=0;i<count;++i) {
            uint8_t row[32];
            uintptr_t offset=(uintptr_t)i*sizeof(row);
            if ((uintptr_t)rows>UINTPTR_MAX-offset ||
                !read_npc038_memory((const void *)((uintptr_t)rows+offset),row,sizeof(row))) break;
            uint32_t preset=FIELD(uint32_t,row,0), primary=FIELD(uint32_t,row,4);
            unsigned n=FIELD(uint32_t,row,12);
            const uint32_t *variants=FIELD(uint32_t *,row,16);
            if (!preset) continue;
            uint32_t values[4096];
            if (n>ARRAYSIZE(values) || (n && !read_npc038_memory(variants,values,n*sizeof(*values)))) n=0;
            bool direct=primary==outfit;
            for (unsigned j=0;!direct && j<n;++j) direct=values[j]==outfit;
            if (preset!=outfit && !direct) continue;
            if (!pass) {
                if (direct) append_npc038_candidate(&list,preset,outfit);
                if (preset==outfit && primary) append_npc038_candidate(&list,preset,primary);
                if (preset==outfit) append_npc038_candidate(&list,preset,0);
                continue;
            }
#ifdef NUANNUAN_FACE
            /* A group ID authorizes its authored variants. A variant ID
               authorizes only that variant, even when its parent is known. */
            if (preset!=outfit) continue;
#endif
            if (primary) append_npc038_candidate(&list,preset,primary);
            for (unsigned j=0;j<n && !list.capped;++j)
                if (values[j]) append_npc038_candidate(&list,preset,values[j]);
            append_npc038_candidate(&list,preset,0);
            if (list.capped) break;
        }
    }
    return list;
}
static Npc038Catalog find_npc038_candidates(const uint8_t *catalog)
{
    return find_authored_look_candidates(catalog,DONOR_OUTFIT);
}
static LookRequest resolve_authored_look(uint64_t model,uint32_t id,Npc038Candidate item)
{
    typedef LookRequest *(*Variation)(LookRequest *,uint32_t,uint32_t,uint32_t);
    typedef LookRequest *(*Group)(LookRequest *,uint64_t,uint32_t);
    LookRequest result={0};
    if (item.variant) TITLE(Variation,0x2794850)(&result,id,item.preset,item.variant);
    else TITLE(Group,0x27946f0)(&result,model,item.preset);
    return result;
}
#elif defined(PRICILLA)
static uint32_t donor_variant;
#else
static uint32_t donor_variant=0x8241e9c0;
#endif
#ifndef NPC038
static uint32_t find_default_preset(void)
{
    typedef uint8_t *(*Catalog)(uint64_t);
    uint8_t *catalog=TITLE(Catalog,0xfb4c70)(DONOR_MODEL);
    if (!catalog) return 0;
    uint32_t count=FIELD(uint32_t,catalog,4);
    uint8_t *rows=FIELD(uint8_t *,catalog,8);
    if (!rows || !count || count>4096) return 0;
#if defined(PRICILLA)
    for (unsigned i=0;i<count;++i) {
        const uint8_t *row=rows+(size_t)i*32;
        uint32_t preset=FIELD(uint32_t,row,0);
        if (!preset) continue;
        donor_variant=FIELD(uint32_t,row,4);
        return preset;
    }
    return 0;
#elif defined(NICOLE_PROBE)
    /* The donor's default variation is unknown. Use the first authored row. */
    donor_variant=FIELD(uint32_t,rows,4);
    return FIELD(uint32_t,rows,0);
#else
    /* The donor's first authored row (cs_valentina: preset 31979dc0 /
       variation d99fa62e) is the one the diagnostic build read. */
    for (unsigned i=0;i<count;++i) {
        uint8_t *row=rows+(size_t)i*32;
        if (FIELD(uint32_t,row,4)==0xd99fa62e) {
            donor_variant=0xd99fa62e;
            return FIELD(uint32_t,row,0);
        }
    }
    donor_variant=FIELD(uint32_t,rows,4);
    return FIELD(uint32_t,rows,0);
#endif
}
#endif
static LookRequest resolve_look(void)
{
#ifndef NPC038
    typedef LookRequest *(*Variation)(LookRequest *,uint32_t,uint32_t,uint32_t);
    typedef LookRequest *(*Group)(LookRequest *,uint64_t,uint32_t);
#endif
    LookRequest result={0};
#ifdef NPC038
#ifdef NUANNUAN_FACE
    if (studio_pricilla_key()) return resolve_studio_pricilla(TITLE(StudioDefaultLook,0x27aa9e0));
#endif
    Npc038Catalog *list=&stream.npc038;
    if (!list->count) {
        typedef uint8_t *(*Catalog)(uint64_t);
        *list=find_npc038_candidates(TITLE(Catalog,0xfb4c70)(DONOR_MODEL));
        if (!list->count) return result;
        char line[176];
        snprintf(line,sizeof(line),"[" DONOR_NAME "/catalog] model=%016llx outfit=%08x candidates=%u capped=%u",
                 (unsigned long long)DONOR_MODEL,DONOR_OUTFIT,list->count,(unsigned)list->capped);
        log_line(line);
    }
    Npc038Candidate item=list->items[list->cursor];
    stream.preset_name=item.preset;
    result=resolve_authored_look(DONOR_MODEL,stream.id,item);
#else
    typedef LookRequest *(*Default)(LookRequest *,uint64_t,void *);
#ifdef PRICILLA
    stream.preset_name=donor_variant=0;
    if (!stream.route) {
        TITLE(Default,0x27aa9e0)(&result,DONOR_MODEL,NULL);
        return result;
    }
    stream.preset_name=find_default_preset();
    if (stream.preset_name) {
        if (stream.route==1 && donor_variant)
            TITLE(Variation,0x2794850)(&result,stream.id,stream.preset_name,donor_variant);
        if (stream.route==2)
            TITLE(Group,0x27946f0)(&result,DONOR_MODEL,stream.preset_name);
    }
#else
    stream.preset_name=find_default_preset();
#ifndef NICOLE_PROBE
    if (!stream.preset_name) stream.preset_name=0x31979dc0;
#endif
    switch (stream.route) {
    case 0: TITLE(Variation,0x2794850)(&result,stream.id,stream.preset_name,donor_variant); break;
    case 1: TITLE(Group,0x27946f0)(&result,DONOR_MODEL,stream.preset_name); break;
    default: TITLE(Default,0x27aa9e0)(&result,DONOR_MODEL,NULL); break;
    }
#endif
#endif
    return result;
}
static LookRequest request_look(LookRequest wanted)
{
    typedef void (*Issue)(LookRequest *,LookRequest *,uint8_t,void *,void *,void *);
    _Alignas(32) uint8_t pos[16]={0},done[32]={0},fail[32]={0};
    LookRequest result={0};
    TITLE(Issue,0x7a0e80)(&result,&wanted,0x1d,pos,done,fail);
    return result;
}
static void next_look(ULONGLONG now)
{
    release_looks();
#ifdef NPC038
    Npc038Catalog *list=&stream.npc038;
    if (!list->face_only && now<list->deadline && list->cursor<list->count) ++list->cursor;
    else list->cursor=list->count;
    if (!list->face_only && list->count && list->cursor>=list->count && list->best_score) {
        /* Replay the strongest candidate with verified face and skin. The
           previous asset was released while the remaining rows were tried. */
        list->cursor=list->best;
        list->face_only=true;
    }
    if (list->cursor<list->count) {
        list->selected=false;
        stream.retry=now+250;
    } else {
        const bool exhausted=list->count!=0;
#ifdef NUANNUAN_FACE
        step_log(ReadParts,"face.unavailable","model=%016llx preset=%08x candidates=%u status=%s",
                 (unsigned long long)DONOR_MODEL,DONOR_OUTFIT,list->count,
                 exhausted ? "no-compatible-streamed-look" : "not-in-model-catalog");
#endif
        *list=(Npc038Catalog){0};
        stream.retry=now+(exhausted ? 30000 : 4500);
    }
#else
    stream.route=(stream.route+1)%ARRAYSIZE(routes);
    if (stream.route==0 && stream.round<3) ++stream.round;
    stream.retry=now+(stream.route==0 ? 4500 : 500);
#endif
    stream.expiry=0;
}

/* Game render objects borrow source records after submission. Their native
   references and our streaming requests stay alive until retirement. */
static void retry_stalled_look(ULONGLONG now)
{
    if (now>=stream.expiry && (!stream.used || !looks_in_use())) next_look(now);
}
#ifdef NPC038
static void reject_ready_npc038_look(ULONGLONG now)
{
    if (!stream.used || !looks_in_use()) next_look(now);
}
#endif
static uint8_t *get_donor(ULONGLONG now)
{
    typedef uint8_t (*Loaded)(LookRequest *);
    if (!model_ready(now) || now<stream.retry) return NULL;
    if (!stream.look.kit) {
        LookRequest wanted=resolve_look();
        const char *route=stream_route_name();
#ifdef NPC038
        if (stream.npc038.count && !stream.npc038.deadline) stream.npc038.deadline=now+45000;
#endif
        if (!wanted.kit) {
            step_log(FindPreset,"preset.lookup","基础模型已就绪，预设不存在 route=%s id=%08x",route,stream.id);
            next_look(now);
            return NULL;
        }
        stream.look=request_look(wanted);
#ifdef NUANNUAN_FACE
        if (studio_pricilla_key() && !studio_pricilla_look(stream.look)) {
            step_log(RequestPreset,"preset.request","Pricilla default request did not match the verified outfit");
            next_look(now);
            return NULL;
        }
#endif
        if (!stream.look.kit) {
            step_log(RequestPreset,"preset.request","引擎拒绝外观请求 route=%s kit=%08x family=%08x",route,wanted.kit,wanted.family);
            next_look(now);
            return NULL;
        }
        stream.expiry=now+(15000u << stream.round);
#ifdef NPC038
        if (!stream.npc038.face_only && stream.expiry>stream.npc038.deadline) stream.expiry=stream.npc038.deadline;
#endif
        char line[224];
#ifdef NPC038
        snprintf(line,sizeof(line),"[" DONOR_NAME "/preset.requested] route=%s outfit=%08x preset=%08x variant=%08x kit=%08x family=%08x detail=%02x",
                 route,DONOR_OUTFIT,stream.preset_name,stream.npc038.items[stream.npc038.cursor].variant,
                 stream.look.kit,stream.look.family,stream.look.detail);
#else
        snprintf(line,sizeof(line),"[NuanNuan/preset.accepted] 引擎已接收请求 route=%s model=%08x word=%04x preset=%08x kit=%08x family=%08x detail=%02x",
                 route,stream.id,stream.word,stream.preset_name,stream.look.kit,stream.look.family,stream.look.detail);
#endif
        log_line(line);
    }
    uint8_t *asset=TITLE(GetAsset,0x2778940)(&stream.look);
    if (!asset || !TITLE(Loaded,0x19e4dd0)(&stream.look)) {
        step_log(asset ? LoadPreset : FindContainer,asset ? "preset.detail" : "preset.container",
                 "%s route=%s kit=%08x family=%08x requested=%02x ready=%02x",
                 asset ? "等待基础细节" : "等待外观资源表",stream_route_name(),stream.look.kit,stream.look.family,
                 stream.look.detail,asset ? FIELD(uint8_t,asset,0x39) : 0);
        retry_stalled_look(now);
        return NULL;
    }
    if (!stream.high.kit && stream.look.detail!=15 && now>=stream.upgrade_retry) {
        LookRequest high=stream.look;
        high.detail=15;
        stream.high=request_look(high);
        stream.upgrade_retry=now+15000;
    }
    if (stream.high.kit && TITLE(Loaded,0x19e4dd0)(&stream.high)) {
#ifdef NUANNUAN_FACE
        if (stream.high.kit!=stream.look.kit || stream.high.family!=stream.look.family) return asset;
#endif
        uint8_t *high=TITLE(GetAsset,0x2778940)(&stream.high);
        if (high) return high;
    }
    return asset;
}
static uint8_t donor_detail(uint8_t *source)
{
    unsigned mask=FIELD(uint8_t,source,0x39) & 15;
    if (mask==15) return 0;
    if ((mask & 7)==7) return 1;
    if ((mask & 3)==3) return 2;
    return 3;
}
