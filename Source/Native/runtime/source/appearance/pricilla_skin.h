#define PricillaSkinModel UINT64_C(0x60c2ed33168ca0ab)
#define PricillaDefaultKit UINT32_C(0xfbc7c9a2)
#define PricillaDefaultFamily UINT32_C(0x12bfefad)
#define PricillaHeadSkin UINT64_C(0x020847eaa89941f5)
enum { Npc038ToneTag=0x0d6de047, Npc038RenderColours=0x2c8 };
static const uint32_t pricilla_face_kits[]={0xe4bd82d4,0xe56f0ff0,0x9e2dd625};
static const int pricilla_face_slots[]={Head,Eyes,Hair};

typedef void (*ReadKitTone)(uint32_t *,unsigned,uint32_t,uint32_t);
static ReadKitTone pricilla_read_kit_tone;
static bool pricilla_tone_registry_ready,pricilla_default_ready;
static wchar_t pricilla_tone_cache_path[PATH_CAPACITY];
static SRWLOCK pricilla_tone_lock=SRWLOCK_INIT;
static volatile LONG pricilla_native_requested,pricilla_native_logged;
static struct {
    uint32_t tone;
    enum Npc038SkinOrigin origin;
    const uint8_t *default_source;
} pricilla_tone;
static struct {
    LookRequest look,high;
    ULONGLONG retry,deadline,hold_until;
    uint32_t model_id;
    uint16_t model_word;
    bool cache_checked, saved, searched, high_requested;
} pricilla_tone_stream;

static const char *npc038_tone_origin(enum Npc038SkinOrigin origin)
{
    switch (origin) {
    case PricillaDefaultTone: return "pricilla-default-kit";
    case PricillaNativeViewTone: return "pricilla-native-view";
    case PricillaCachedTone: return "pricilla-cached";
#ifdef STYLIST
    default: return "player-native";
#else
    default: return "npc038-native";
#endif
    }
}

#ifdef STYLIST
#define PRICILLA_TONE_FALLBACK "player-native"
#else
#define PRICILLA_TONE_FALLBACK "npc038-native"
#endif

typedef struct ToneEntry { uint32_t name,index; const struct ToneEntry *next; } ToneEntry;

static bool exact_registered_tone(uint32_t tone,const ToneEntry *const *buckets,unsigned count)
{
    if (!tone || !buckets || !count || count>65536) return false;
    ToneEntry record;
    const ToneEntry *entry;
    if (!read_npc038_memory(buckets+tone%count,&entry,sizeof(entry))) return false;
    for (unsigned i=0;entry && i<256;++i) {
        if (!read_npc038_memory(entry,&record,sizeof(record))) break;
        if (record.name==tone) return record.index>0;
        entry=record.next;
    }
    return false;
}

static bool registered_pricilla_tone(uint32_t tone)
{
    /* Native 0x27BE610 hashes by bucket count and falls back to another
       preset on misses. Check for the exact name in its read-only registry. */
    if (!tone || !pricilla_tone_registry_ready) return false;
    const ToneEntry *const *buckets;
    unsigned count;
    if (!read_npc038_memory(appearance_game+0xa9d61e0,&buckets,sizeof(buckets)) ||
        !read_npc038_memory(appearance_game+0xa9d61e8,&count,sizeof(count))) return false;
    return exact_registered_tone(tone,buckets,count);
}

typedef struct { unsigned family; uint32_t skin_kit; } PricillaSkinKit;

static bool scan_pricilla_default_source(const uint8_t *source,PricillaSkinKit *result)
{
    _Alignas(8) uint8_t header[0x3d8];
    if (!read_npc038_memory(source,header,sizeof(header))) return false;
    uint32_t ops=FIELD(uint32_t,header,0x350), refs=FIELD(uint32_t,header,0x18c);
    uint32_t definitions=FIELD(uint32_t,header,0x274);
    const uint8_t *kits=FIELD(uint8_t *,header,0x190), *defs=FIELD(uint8_t *,header,0x278);
    if (!ops || ops>256 || !refs || !definitions || !kits || !defs) return false;
    uint32_t found=0, skin_kit=0;
    bool ambiguous_skin=false;
    for (unsigned i=0;i<ops;i+=16) {
        PartOperation block[16];
        unsigned count=ops-i<16 ? ops-i : 16;
        const PartOperation *native=FIELD(PartOperation *,header,0x358+(i/16)*8);
        if (!read_npc038_memory(native,block,count*sizeof(*block))) return false;
        for (unsigned j=0;j<count;++j) {
            PartOperation op=block[j];
            if ((op.flags&1) || op.kind!=4 || op.index>=refs || op.index>=definitions) continue;
            _Alignas(8) uint8_t definition[0x58];
            uint32_t kit;
            if (!read_npc038_memory(kits+(size_t)op.index*24,&kit,sizeof(kit)) ||
                !read_npc038_memory(defs+(size_t)op.index*128,definition,sizeof(definition))) return false;
            if (!kit || kit!=FIELD(uint32_t,definition,0x50)) continue;
            int slot=category_slot(FIELD(uint32_t,definition,0x54));
            if (slot==SkinTone) {
                if (skin_kit && skin_kit!=kit) ambiguous_skin=true;
                skin_kit=kit;
                continue;
            }
            for (unsigned n=0;n<ARRAYSIZE(pricilla_face_slots);++n) {
                if (slot!=pricilla_face_slots[n]) continue;
                if (kit!=pricilla_face_kits[n] ||
                    (slot==Head && FIELD(uint64_t,definition,0x18)!=PricillaHeadSkin)) return false;
                found|=1u<<n;
            }
        }
    }
    if (found!=7) return false;
    *result=(PricillaSkinKit){FIELD(uint8_t,header,0x184),ambiguous_skin ? 0 : skin_kit};
    return true;
}

static uint32_t read_pricilla_kit_value(unsigned family,uint32_t kit)
{
    uint32_t tone=0;
    if (pricilla_read_kit_tone && kit && family<=7) pricilla_read_kit_tone(&tone,family,kit,Npc038ToneTag);
    return tone;
}

static uint32_t calibrated_pricilla_kit_tone(unsigned native_family,const DonorFace *face,
                                             const PricillaSkinKit *pricilla)
{
#ifdef STYLIST
    (void)face;
    /* The calibration kit and property come from the separately verified
       NPC-000038. A different wardrobe family can fail this lookup safely. */
    const uint32_t calibration_kit=0xc132b33bu;
#else
    const uint32_t calibration_kit=face->kits[SkinTone];
#endif
    if (!pricilla->skin_kit ||
        read_pricilla_kit_value(native_family,calibration_kit)!=Npc038NativeTone) return 0;
    return read_pricilla_kit_value(pricilla->family,pricilla->skin_kit);
}

typedef struct {
    uint32_t format,title_timestamp;
    uint64_t model, material;
    uint32_t kit, family, head, eyes, hair, origin, reserved, tone;
} PricillaToneCache;
_Static_assert(sizeof(PricillaToneCache)==56,"Pricilla skin cache layout");
static const PricillaToneCache pricilla_cache_identity={
    1,1794606036u,PricillaSkinModel,PricillaHeadSkin,PricillaDefaultKit,PricillaDefaultFamily,
    0xe4bd82d4,0xe56f0ff0,0x9e2dd625,0,0,0
};

static uint32_t read_pricilla_tone_cache(void)
{
    if (!pricilla_tone_cache_path[0]) return 0;
    HANDLE file=CreateFileW(pricilla_tone_cache_path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,
                            OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if (file==INVALID_HANDLE_VALUE) return 0;
    BY_HANDLE_FILE_INFORMATION info;
    PricillaToneCache record;
    DWORD read=0;
    bool valid=GetFileType(file)==FILE_TYPE_DISK && GetFileInformationByHandle(file,&info) &&
               !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) &&
               !info.nFileSizeHigh && info.nFileSizeLow==sizeof(record) &&
               ReadFile(file,&record,sizeof(record),&read,NULL) && read==sizeof(record) &&
               !memcmp(&record,&pricilla_cache_identity,offsetof(PricillaToneCache,origin)) && !record.reserved &&
               (record.origin==PricillaDefaultTone || record.origin==PricillaNativeViewTone);
    CloseHandle(file);
    return valid ? record.tone : 0;
}

static bool save_pricilla_tone_cache(uint32_t tone,enum Npc038SkinOrigin origin)
{
    if (!pricilla_tone_cache_path[0]) return false;
    wchar_t temp[PATH_CAPACITY];
    int length=swprintf(temp,ARRAYSIZE(temp),L"%ls.%08lx.tmp",pricilla_tone_cache_path,(unsigned long)GetCurrentProcessId());
    if (length<0 || (size_t)length>=ARRAYSIZE(temp)) return false;
    HANDLE file=CreateFileW(temp,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if (file==INVALID_HANDLE_VALUE) return false;
    PricillaToneCache record=pricilla_cache_identity;
    record.tone=tone;
    record.origin=origin;
    DWORD written=0;
    bool ok=WriteFile(file,&record,sizeof(record),&written,NULL) && written==sizeof(record);
    CloseHandle(file);
    if (ok && MoveFileExW(temp,pricilla_tone_cache_path,MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(temp);
    return false;
}

static bool select_pricilla_tone(uint32_t tone,enum Npc038SkinOrigin origin)
{
    if (!registered_pricilla_tone(tone)) return false;
    AcquireSRWLockExclusive(&pricilla_tone_lock);
    bool selected=!pricilla_tone.tone;
    if (selected) {
        pricilla_tone.tone=tone;
        pricilla_tone.origin=origin;
    }
    ReleaseSRWLockExclusive(&pricilla_tone_lock);
    if (selected) {
        char line[192];
        snprintf(line,sizeof(line),"[" DONOR_NAME "/pricilla.tone] source=%s tone=%08x model=%016llx kit=%08x family=%08x",
                 npc038_tone_origin(origin),tone,(unsigned long long)PricillaSkinModel,PricillaDefaultKit,PricillaDefaultFamily);
        log_line(line);
        InterlockedExchange(&needs_draw,1);
    }
    return true;
}

static bool is_pricilla_native_default_view(const uint8_t *view,const uint8_t *source)
{
    if (!source || FIELD(uint8_t,view,0x288) || FIELD(uint32_t,view,0x8c)!=1) return false;
    uint8_t *const *sources=FIELD(uint8_t **,view,0x90);
    unsigned parts=FIELD(uint32_t,view,0x98), mask=0;
    if (!sources || sources[0]!=source || !parts || parts>MaxParts) return false;
    for (unsigned row=0;row<parts;++row) {
        const RenderPart *group=FIELD(RenderPart *,view,0xa0+(row/3)*8);
        if (!group || group[row%3].source) return false;
        const RenderPart *part=&group[row%3];
        if (!part->definition || !part->kit) continue;
        int slot=category_slot(FIELD(uint32_t,part->definition,0x54));
        for (unsigned i=0;i<ARRAYSIZE(pricilla_face_slots);++i) {
            if (slot!=pricilla_face_slots[i]) continue;
            if (FIELD(uint32_t,part->kit,0)!=pricilla_face_kits[i] ||
                FIELD(uint32_t,part->definition,0x50)!=pricilla_face_kits[i] ||
                (slot==Head && FIELD(uint64_t,part->definition,0x18)!=PricillaHeadSkin)) return false;
            mask|=1u<<i;
        }
    }
    return mask==7;
}

static const char *native_pricilla_view_tone(const uint8_t *view,uint32_t *tone)
{
    unsigned buckets=FIELD(uint32_t,view,0x208), entries=FIELD(uint32_t,view,0x20c);
    const TagBucket *tags=FIELD(TagBucket *,view,0x210);
    if (!buckets && !entries) return "native-view-missing-tone";
    if (!tags || !buckets || buckets>4096 || (buckets&(buckets-1)) || entries>buckets*16)
        return "native-view-invalid-tags";
    unsigned count=0;
    bool found=false;
    uint32_t value=0;
    for (unsigned i=0;i<buckets;++i) {
        TagBucket bucket;
        if (!read_npc038_memory(tags+i,&bucket,sizeof(bucket))) return "native-view-unreadable-tags";
        for (unsigned j=0;j<16;++j) {
            if (bucket.ctrl[j]>=128) continue;
            ++count;
            if (bucket.entry[j].key!=Npc038ToneTag) continue;
            if (found || bucket.ctrl[j]!=(Npc038ToneTag&127)) return "native-view-invalid-tags";
            found=true;
            value=bucket.entry[j].value;
        }
    }
    if (count!=entries) return "native-view-invalid-tags";
    if (!found || !value) return "native-view-missing-tone";
    *tone=value;
    return NULL;
}

static void observe_pricilla_native_skin(const uint8_t *view)
{
    AcquireSRWLockShared(&pricilla_tone_lock);
    bool selected=pricilla_tone.tone!=0;
    const uint8_t *source=pricilla_tone.default_source;
    ReleaseSRWLockShared(&pricilla_tone_lock);
    if (selected) return;
    if (!source) {
        InterlockedExchange(&pricilla_native_requested,1);
        return;
    }
    if (!is_pricilla_native_default_view(view,source)) {
        if (!(InterlockedOr(&pricilla_native_logged,1)&1))
            log_line("[" DONOR_NAME "/pricilla.tone] status=native-view-identity-unconfirmed fallback=" PRICILLA_TONE_FALLBACK);
        return;
    }
    uint32_t tone=0;
    const char *reason=native_pricilla_view_tone(view,&tone);
    if (reason) {
        if (!(InterlockedOr(&pricilla_native_logged,2)&2)) {
            char line[160];
            snprintf(line,sizeof(line),"[" DONOR_NAME "/pricilla.tone] status=%s fallback=" PRICILLA_TONE_FALLBACK,reason);
            log_line(line);
        }
    } else if (!select_pricilla_tone(tone,PricillaNativeViewTone) && !(InterlockedOr(&pricilla_native_logged,4)&4)) {
        log_line("[" DONOR_NAME "/pricilla.tone] status=native-view-tone-unregistered fallback=" PRICILLA_TONE_FALLBACK);
    }
}

static void release_pricilla_tone_look(void)
{
    AcquireSRWLockExclusive(&pricilla_tone_lock);
    pricilla_tone.default_source=NULL;
    ReleaseSRWLockExclusive(&pricilla_tone_lock);
    if (pricilla_tone_stream.high.kit) TITLE(ReleaseLook,0xc3c670)(&pricilla_tone_stream.high);
    if (pricilla_tone_stream.look.kit) TITLE(ReleaseLook,0xc3c670)(&pricilla_tone_stream.look);
    if (pricilla_tone_stream.model_word & 0x3fff) TITLE(ReleaseModel,0x52d56f0)(&pricilla_tone_stream.model_word);
    pricilla_tone_stream.high=pricilla_tone_stream.look=(LookRequest){0};
    pricilla_tone_stream.model_word=0;
    pricilla_tone_stream.hold_until=0;
    pricilla_tone_stream.high_requested=false;
}

static bool pricilla_probe_model_ready(ULONGLONG now)
{
    typedef uint8_t *(*Lookup)(uint64_t,uint32_t *,void *);
    typedef void (*Issue)(uint16_t *,const uint32_t *,const void *,const uint32_t *,
                          uint8_t,uint8_t,uint8_t,const void *);
    typedef uint8_t (*Ready)(uint32_t);
    if (!(pricilla_tone_stream.model_word & 0x3fff)) {
        pricilla_tone_stream.model_id=0x3fffff;
        if (!TITLE(Lookup,0xbf810)(PricillaSkinModel,&pricilla_tone_stream.model_id,NULL) ||
            (pricilla_tone_stream.model_id&0x3fffff)==0x3fffff) {
            log_line("[" DONOR_NAME "/pricilla.tone] status=model-unregistered fallback=" PRICILLA_TONE_FALLBACK);
            pricilla_tone_stream.retry=now+15000;
            return false;
        }
        const uint32_t zero=0;
        _Alignas(16) uint8_t extra[16]={0};
        TITLE(Issue,0x7a0f90)(&pricilla_tone_stream.model_word,&pricilla_tone_stream.model_id,
                             appearance_game+0xaaeb6ec,&zero,6,1,0,extra);
        if (!(pricilla_tone_stream.model_word & 0x3fff)) {
            log_line("[" DONOR_NAME "/pricilla.tone] status=model-request-rejected fallback=" PRICILLA_TONE_FALLBACK);
            pricilla_tone_stream.retry=now+15000;
            return false;
        }
        pricilla_tone_stream.deadline=now+25000;
        log_line("[" DONOR_NAME "/pricilla.tone] status=loading-native-model");
    }
    if (TITLE(Ready,0x4f16110)(pricilla_tone_stream.model_id)) return true;
    if (now>=pricilla_tone_stream.deadline) {
        release_pricilla_tone_look();
        pricilla_tone_stream.retry=now+15000;
        log_line("[" DONOR_NAME "/pricilla.tone] status=model-load-timeout fallback=" PRICILLA_TONE_FALLBACK);
    }
    return false;
}

static void poll_pricilla_default_tone(ULONGLONG now,unsigned native_family,const DonorFace *face)
{
    typedef LookRequest *(*DefaultLook)(LookRequest *,uint64_t,void *);
    typedef uint8_t (*Loaded)(LookRequest *);
    if (!pricilla_tone_registry_ready || !pricilla_default_ready || now<pricilla_tone_stream.retry) return;
    if (pricilla_tone_stream.searched) {
        if (pricilla_tone_stream.hold_until || !InterlockedExchange(&pricilla_native_requested,0)) return;
        pricilla_tone_stream.searched=false;
    }
    pricilla_tone_stream.retry=now+1000;
    if (!pricilla_probe_model_ready(now)) return;
    if (!pricilla_tone_stream.look.kit) {
        LookRequest wanted={0};
        TITLE(DefaultLook,0x27aa9e0)(&wanted,PricillaSkinModel,NULL);
        if (wanted.kit!=PricillaDefaultKit || wanted.family!=PricillaDefaultFamily) {
            release_pricilla_tone_look();
            log_line("[" DONOR_NAME "/pricilla.tone] status=default-preset-identity-unconfirmed fallback=" PRICILLA_TONE_FALLBACK);
            pricilla_tone_stream.retry=now+15000;
            return;
        }
        pricilla_tone_stream.look=request_look(wanted);
        if (pricilla_tone_stream.look.kit!=PricillaDefaultKit ||
            pricilla_tone_stream.look.family!=PricillaDefaultFamily) {
            release_pricilla_tone_look();
            log_line("[" DONOR_NAME "/pricilla.tone] status=default-preset-request-rejected fallback=" PRICILLA_TONE_FALLBACK);
            pricilla_tone_stream.retry=now+15000;
            return;
        }
        pricilla_tone_stream.deadline=now+25000;
    }
    uint8_t *source=TITLE(GetAsset,0x2778940)(&pricilla_tone_stream.look);
    if (!source || !TITLE(Loaded,0x19e4dd0)(&pricilla_tone_stream.look)) {
        if (now>=pricilla_tone_stream.deadline) {
            release_pricilla_tone_look();
            pricilla_tone_stream.retry=now+15000;
            log_line("[" DONOR_NAME "/pricilla.tone] status=default-source-timeout fallback=" PRICILLA_TONE_FALLBACK);
        }
        return;
    }
    PricillaSkinKit candidate={0};
    bool matched=scan_pricilla_default_source(source,&candidate);
    if (!matched || !candidate.skin_kit) {
        if (!pricilla_tone_stream.high_requested && pricilla_tone_stream.look.detail!=15) {
            pricilla_tone_stream.high_requested=true;
            LookRequest high=pricilla_tone_stream.look;
            high.detail=15;
            pricilla_tone_stream.high=request_look(high);
            if (pricilla_tone_stream.high.kit && (pricilla_tone_stream.high.kit!=PricillaDefaultKit ||
                                                 pricilla_tone_stream.high.family!=PricillaDefaultFamily)) {
                TITLE(ReleaseLook,0xc3c670)(&pricilla_tone_stream.high);
                pricilla_tone_stream.high=(LookRequest){0};
            }
        }
        if (pricilla_tone_stream.high.kit) {
            bool high_ready=TITLE(Loaded,0x19e4dd0)(&pricilla_tone_stream.high);
            if (!high_ready && now<pricilla_tone_stream.deadline) return;
            uint8_t *high=high_ready ? TITLE(GetAsset,0x2778940)(&pricilla_tone_stream.high) : NULL;
            PricillaSkinKit complete={0};
            if (high && scan_pricilla_default_source(high,&complete) && (!matched || complete.skin_kit)) {
                source=high;
                candidate=complete;
                matched=true;
            }
        }
    }
    if (!matched) {
        if (now>=pricilla_tone_stream.deadline) {
            release_pricilla_tone_look();
            pricilla_tone_stream.searched=true;
            log_line("[" DONOR_NAME "/pricilla.tone] status=default-source-identity-unconfirmed fallback=" PRICILLA_TONE_FALLBACK);
        }
        return;
    }
    pricilla_tone_stream.searched=true;
    pricilla_tone_stream.hold_until=now+45000;
    AcquireSRWLockExclusive(&pricilla_tone_lock);
    pricilla_tone.default_source=source;
    ReleaseSRWLockExclusive(&pricilla_tone_lock);
    uint32_t tone=calibrated_pricilla_kit_tone(native_family,face,&candidate);
    if (!select_pricilla_tone(tone,PricillaDefaultTone)) {
        char line[160];
        snprintf(line,sizeof(line),"[" DONOR_NAME "/pricilla.tone] status=%s fallback=" PRICILLA_TONE_FALLBACK,
                 !candidate.skin_kit ? "no-default-skin-kit-waiting-for-native-view" :
                 !tone ? "unconfirmed-default-skin-value-waiting-for-native-view" :
                         "unregistered-default-skin-value-waiting-for-native-view");
        log_line(line);
    }
}

static void choose_pricilla_skin(ULONGLONG now,const uint8_t *npc_source,DonorFace *face)
{
#ifndef STYLIST
    if (!face->skin_tone) return;
    bool can_check_cache=registered_pricilla_tone(Npc038NativeTone);
#else
    /* The shared cache establishes Pricilla's identity. Stylist has no
       verified native skin override of her own; leave the player tag intact
       until a Pricilla tone has been validated against the current registry. */
    bool can_check_cache=pricilla_tone_registry_ready;
#endif
    if (!pricilla_tone_stream.cache_checked && can_check_cache) {
        pricilla_tone_stream.cache_checked=true;
        uint32_t cached=read_pricilla_tone_cache();
        if (cached) select_pricilla_tone(cached,PricillaCachedTone);
    }
    AcquireSRWLockShared(&pricilla_tone_lock);
    uint32_t tone=pricilla_tone.tone;
    enum Npc038SkinOrigin origin=pricilla_tone.origin;
    ReleaseSRWLockShared(&pricilla_tone_lock);
    if (!tone) {
        poll_pricilla_default_tone(now,FIELD(uint8_t,npc_source,0x184),face);
        AcquireSRWLockShared(&pricilla_tone_lock);
        tone=pricilla_tone.tone;
        origin=pricilla_tone.origin;
        ReleaseSRWLockShared(&pricilla_tone_lock);
    }
    if (!tone) return;
    if (pricilla_tone_stream.look.kit) release_pricilla_tone_look();
    if (origin!=PricillaCachedTone && !pricilla_tone_stream.saved) {
        pricilla_tone_stream.saved=true;
        if (!save_pricilla_tone_cache(tone,origin)) log_line("[" DONOR_NAME "/pricilla.tone] status=cache-write-unavailable");
    }
    face->skin_tone=tone;
    face->skin_tone_origin=origin;
}
