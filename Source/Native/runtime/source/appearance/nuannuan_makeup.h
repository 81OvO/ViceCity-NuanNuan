/* Cross-outfit parts borrow game records for the lifetime of their look requests. */
typedef struct {
    uint8_t *source,*modifier;
    RenderPart part;
    bool waiting_for_geometry;
} NuanNuanMakeupPart;

static NuanNuanMakeupPart read_requested_makeup(uint8_t *source,unsigned slot,uint32_t kit_id)
{
    if (!source || slot<Blush || slot>Lipstick || !kit_id || FIELD(uint8_t,source,0x184)>7)
        return (NuanNuanMakeupPart){0};
    uint32_t count=FIELD(uint32_t,source,0x350), refs=FIELD(uint32_t,source,0x18c);
    uint32_t definitions=FIELD(uint32_t,source,0x274), modifiers=FIELD(uint32_t,source,0x284);
    uint8_t *kits=FIELD(uint8_t *,source,0x190),*defs=FIELD(uint8_t *,source,0x278),
            *mods=FIELD(uint8_t *,source,0x288);
    NuanNuanMakeupPart found={0};
    if (!count || count>256 || !refs || !definitions || !kits || !defs) return found;
    for (unsigned i=0;i<count;++i) {
        PartOperation *block=FIELD(PartOperation *,source,0x358+(i/16)*8);
        if (!block) return (NuanNuanMakeupPart){0};
        PartOperation op=block[i%16];
        if (op.flags&1) continue;
        if (op.kind==3 && mods && modifiers<=512 && op.index<modifiers) {
            uint8_t *modifier=mods+(size_t)op.index*80;
            if (FIELD(uint32_t,modifier,0)==kit_id) found.modifier=modifier;
        }
        if (found.source || op.kind!=4 || op.index>=refs || op.index>=definitions) continue;
        uint8_t *definition=defs+(size_t)op.index*128,*kit=kits+(size_t)op.index*24;
        if (FIELD(uint32_t,kit,0)!=kit_id || FIELD(uint32_t,definition,0x50)!=kit_id ||
            FIELD(uint32_t,definition,0x54)!=face_category[slot] ||
            FIELD(uint32_t,definition,0x3c)!=DONOR_STATE) continue;
        uint8_t *geometry=stream_value(source,0x1a8,0x68,op.key);
        if (FIELD(void *,definition,0x10) && (!geometry || !FIELD(void *,geometry,0))) {
            found.waiting_for_geometry=true;
            continue;
        }
        found.source=source;
        found.part=(RenderPart){.definition=definition,.kit=kit,.geometry=geometry,
                                .dependencies=stream_value(source,0x1b8,0x48,op.key)};
    }
    if (found.source) found.waiting_for_geometry=false;
    else found.modifier=NULL;
    return found;
}

typedef struct {
    bool (*lookup_model)(uint64_t,uint32_t *);
    bool (*request_model)(const uint32_t *,uint16_t *);
    bool (*model_loaded)(uint32_t);
    uint8_t *(*catalog)(uint64_t);
    LookRequest (*resolve)(uint64_t,uint32_t,Npc038Candidate);
    LookRequest (*request)(LookRequest);
    uint8_t *(*ready_source)(LookRequest *);
    ReleaseLook drop_look;
    ReleaseModel drop_model;
} NuanNuanMakeupEngine;

static uint8_t *makeup_source_catalog(uint64_t model)
{
    return TITLE(uint8_t *(*)(uint64_t),0xfb4c70)(model);
}
static uint8_t *ready_makeup_source(LookRequest *look)
{
    if (!look->kit || !TITLE(uint8_t (*)(LookRequest *),0x19e4dd0)(look)) return NULL;
    return TITLE(GetAsset,0x2778940)(look);
}
static void drop_makeup_look(LookRequest *look) { TITLE(ReleaseLook,0xc3c670)(look); }
static void drop_makeup_model(uint16_t *word) { TITLE(ReleaseModel,0x52d56f0)(word); }
static const NuanNuanMakeupEngine nuannuan_makeup_engine={
    .lookup_model=lookup_look_model,.request_model=request_look_model,.model_loaded=look_model_loaded,
    .catalog=makeup_source_catalog,.resolve=resolve_authored_look,.request=request_look,
    .ready_source=ready_makeup_source,.drop_look=drop_makeup_look,.drop_model=drop_makeup_model,
};

enum NuanNuanMakeupStatus {
    MakeupUnreported, MakeupDefault, MakeupLoadingModel, MakeupLoadingPreset, MakeupModelUnavailable,
    MakeupPresetAbsent, MakeupPresetUnavailable, MakeupKitAbsent, MakeupReady,
};
typedef struct {
    Npc038Catalog catalog;
    LookRequest look,high;
    ULONGLONG retry,expiry;
    uint32_t id;
    uint16_t word;
    bool catalog_checked,saw_asset,high_requested,pinned,use_high;
    enum NuanNuanMakeupStatus status;
} NuanNuanMakeupStream;
static NuanNuanMakeupStream nuannuan_makeup_streams[NuanNuanMakeupSlots];

static void report_nuannuan_makeup(NuanNuanMakeupStream *makeup,unsigned index,NuanNuanMakeupChoice choice,
                               enum NuanNuanMakeupStatus status)
{
    static const char *const names[]={NULL,"legacy-default","loading-model","loading-preset","model-unavailable",
                                      "preset-not-in-catalog","preset-unavailable","kit-not-verified","kit-verified"};
    if (makeup->status==status) return;
    makeup->status=status;
    char line[208];
    snprintf(line,sizeof(line),"[NuanNuanFace/makeup] slot=%s kit=%08x model=%016llx preset=%08x status=%s",
             nuannuan_makeup_keys[index],choice.kit,(unsigned long long)(choice.model ? choice.model : DONOR_MODEL),
             choice.preset ? choice.preset : DONOR_OUTFIT,names[status]);
    log_line(line);
}

static void release_makeup_looks(NuanNuanMakeupStream *makeup,const NuanNuanMakeupEngine *engine)
{
    if (makeup->high.kit) engine->drop_look(&makeup->high);
    if (makeup->look.kit) engine->drop_look(&makeup->look);
    makeup->high=makeup->look=(LookRequest){0};
    makeup->high_requested=false;
}
static void reset_makeup_stream(NuanNuanMakeupStream *makeup,const NuanNuanMakeupEngine *engine)
{
    release_makeup_looks(makeup,engine);
    if (makeup->word&0x3fff) engine->drop_model(&makeup->word);
    *makeup=(NuanNuanMakeupStream){.status=makeup->status};
}

static void makeup_stream_failed(NuanNuanMakeupStream *makeup,unsigned index,NuanNuanMakeupChoice choice,
                                 const NuanNuanMakeupEngine *engine,ULONGLONG now,enum NuanNuanMakeupStatus status)
{
    report_nuannuan_makeup(makeup,index,choice,status);
    reset_makeup_stream(makeup,engine);
    makeup->retry=now+30000;
}

static NuanNuanMakeupPart poll_makeup_stream(NuanNuanMakeupStream *makeup,unsigned index,NuanNuanMakeupChoice choice,
                                         const NuanNuanMakeupEngine *engine,ULONGLONG now)
{
    NuanNuanMakeupPart result={0};
    if (makeup->pinned) {
        LookRequest *look=makeup->use_high ? &makeup->high : &makeup->look;
        uint8_t *source=engine->ready_source(look);
        if (source) result=read_requested_makeup(source,Blush+index,choice.kit);
        report_nuannuan_makeup(makeup,index,choice,!source || result.waiting_for_geometry ? MakeupLoadingPreset :
                            result.source ? MakeupReady : MakeupKitAbsent);
        /* A previous draw may still reference this request. Keep it until
           render retirement even if this update cannot use the asset. */
        return result;
    }
    if (now<makeup->retry) return result;
    if (!(makeup->word&0x3fff)) {
        if (!engine->lookup_model(choice.model,&makeup->id) || !engine->request_model(&makeup->id,&makeup->word)) {
            makeup_stream_failed(makeup,index,choice,engine,now,MakeupModelUnavailable);
            return result;
        }
        makeup->expiry=now+15000;
    }
    if (!engine->model_loaded(makeup->id)) {
        if (now>=makeup->expiry) makeup_stream_failed(makeup,index,choice,engine,now,MakeupModelUnavailable);
        else report_nuannuan_makeup(makeup,index,choice,MakeupLoadingModel);
        return result;
    }
    Npc038Catalog *catalog=&makeup->catalog;
    if (!makeup->catalog_checked) {
        *catalog=find_authored_look_candidates(engine->catalog(choice.model),choice.preset);
        makeup->catalog_checked=true;
        catalog->deadline=now+45000;
    }
    if (!catalog->count || catalog->cursor>=catalog->count || now>=catalog->deadline) {
        enum NuanNuanMakeupStatus status=!catalog->count ? MakeupPresetAbsent :
                                      makeup->saw_asset ? MakeupKitAbsent : MakeupPresetUnavailable;
        makeup_stream_failed(makeup,index,choice,engine,now,status);
        return result;
    }
    report_nuannuan_makeup(makeup,index,choice,MakeupLoadingPreset);
    if (!makeup->look.kit) {
        LookRequest wanted=engine->resolve(choice.model,makeup->id,catalog->items[catalog->cursor]);
        if (wanted.kit) makeup->look=engine->request(wanted);
        makeup->expiry=now+6000;
    }
    uint8_t *source=engine->ready_source(&makeup->look);
    if (source) {
        makeup->saw_asset=true;
        result=read_requested_makeup(source,Blush+index,choice.kit);
        if (result.source) {
            makeup->pinned=true;
            report_nuannuan_makeup(makeup,index,choice,MakeupReady);
            return result;
        }
        if (!makeup->high_requested && makeup->look.detail!=15 && donor_detail(source)>0) {
            LookRequest high=makeup->look;
            high.detail=15;
            makeup->high=engine->request(high);
            makeup->high_requested=true;
            if (makeup->high.kit && (makeup->high.kit!=makeup->look.kit || makeup->high.family!=makeup->look.family)) {
                engine->drop_look(&makeup->high);
                makeup->high=(LookRequest){0};
            }
        }
        uint8_t *high=engine->ready_source(&makeup->high);
        bool waiting_for_geometry=result.waiting_for_geometry;
        if (high) {
            result=read_requested_makeup(high,Blush+index,choice.kit);
            if (result.source) {
                makeup->pinned=makeup->use_high=true;
                report_nuannuan_makeup(makeup,index,choice,MakeupReady);
                return result;
            }
        }
        if (!waiting_for_geometry && !result.waiting_for_geometry && donor_detail(high ? high : source)==0)
            makeup->expiry=now;
    }
    if (!makeup->look.kit || now>=makeup->expiry) {
        release_makeup_looks(makeup,engine);
        ++catalog->cursor;
        makeup->retry=now+250;
    }
    return result;
}

static void merge_nuannuan_makeup(DonorFace *face,ULONGLONG now)
{
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i) {
        unsigned slot=Blush+i;
        NuanNuanMakeupChoice choice=nuannuan_face.makeup[i];
        NuanNuanMakeupStream *makeup=&nuannuan_makeup_streams[i];
        if (!choice.model) {
            report_nuannuan_makeup(makeup,i,choice,!choice.kit ? MakeupDefault :
                                face->kits[slot]==choice.kit ? MakeupReady : MakeupKitAbsent);
            continue;
        }
        NuanNuanMakeupPart part=poll_makeup_stream(makeup,i,choice,&nuannuan_makeup_engine,now);
        if (!part.source) continue;
        face->parts[slot]=part.part;
        face->modifiers[slot]=part.modifier;
        face->kits[slot]=choice.kit;
        face->makeup_sources[i]=part.source;
    }
}

static void retire_nuannuan_makeup(bool visible,const NuanNuanMakeupEngine *engine)
{
    if (visible || looks_in_use()) return;
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i)
        reset_makeup_stream(&nuannuan_makeup_streams[i],engine);
}
