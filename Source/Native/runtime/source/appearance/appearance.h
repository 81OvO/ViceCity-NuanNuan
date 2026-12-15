/* Render-only Lucia cosmetics. Engine data is borrowed only for a synchronous draw. */
#include "face_ids.h"

enum { Head, Eyes, Brows, Lashes, Hair, BrowColour, LashColour, HairColour, Blush, EyeShadow, Lipstick, SkinTone, EyeCaps, Teeth, SlotCount };
/* cs_valentina preset 31979dc0 / variation d99fa62e (valentina-probe.log). */
static const uint32_t mandy_kit[SlotCount] = {
    0xcc0ba891, 0x58be41ae, 0x32e6191c, 0x8ee41e40,
    0x999e33c4, 0x25931df4, 0x72c83830, 0x1a3985c4,
    0x444fd895, 0x09b38f1f, 0xf4501057, 0x69967828, 0xadb206b7, 0x9a20772d
};
static const uint32_t face_category[SlotCount] = {
    0x378ad10c, 0xea24b45e, 0x7c50ad43, 0x83a664e7,
    0x864b03ae, 0xbc5d1108, 0xbb5a1e47, 0x83bc550a,
    0x83973cba, 0x8cbffd53, 0x9f7ce58f, 0x2b7f9bc8, 0xf87ba513, 0x96edae5c
};
#define LUCIA_MODEL UINT64_C(0x6b13b6b43f959856)
#define MANDY_MODEL UINT64_C(0x95460bfdb3907738)
#define NICOLE_MODEL UINT64_C(0x2d01873c887f0976)
#define VALENTINA_MODEL UINT64_C(0x93c2cf3838498dd7)
#define JASON_MODEL UINT64_C(0xfbf1dae41545b75d)
#if defined(NPC038)
#if defined(NUANNUAN_FACE)
#define DONOR_MODEL (nuannuan_face.model)
#define DONOR_NAME "NuanNuanFace"
#define DONOR_OUTFIT (nuannuan_face.outfit)
#elif defined(STYLIST)
#define DONOR_MODEL UINT64_C(0xa91c77914ab32d95)
#define DONOR_NAME "Stylist"
#define DONOR_OUTFIT UINT32_C(0x13b56228)
#else
#define DONOR_MODEL UINT64_C(0x8050969beb47098f)
#define DONOR_NAME "NPC-000038"
#define DONOR_OUTFIT UINT32_C(0xe6b50a84)
#endif
#define DONOR_STATE UINT32_C(0x44e21c90)
#define Npc038NativeTone UINT32_C(0x1ed4ab90)
#ifdef NUANNUAN_FACE
enum Npc038SkinOrigin {
    Npc038OriginalTone, StudioMandyTone, StudioPricillaTone, StudioLightTone,
    StudioWarmTone, StudioCoolTone, StudioBrightTone, StudioToneCount,
    StudioPaletteMissing, StudioPaletteInvalid, StudioPaletteLegacy,
};
#else
enum Npc038SkinOrigin { Npc038OriginalTone, PricillaDefaultTone, PricillaNativeViewTone, PricillaCachedTone };
#endif
#ifdef NUANNUAN_FACE
#include "nuannuan_face_config.h"
#define npc038_kits (nuannuan_face.kits)
#else
static const uint32_t npc038_kits[SlotCount]={
#if defined(STYLIST)
    /* NPC-000002 metaped_live wardrobe capture for outfit 13b56228. */
    [Head]=0xedd4ee2e, [Eyes]=0x0247d7bb, [Brows]=0xed030e9a, [Lashes]=0xb5d23a86,
    [Hair]=0x64478c1f, [LashColour]=0x72c83830, [HairColour]=0xb5256ed9,
    [EyeCaps]=0xadb206b7, [Teeth]=0x9a20772d
#else
    [Head]=0xa392aad2, [Eyes]=0x9489247f, [Brows]=0xa6506f23, [Lashes]=0xda4d2c04,
    [Hair]=0x9b192bf8, [BrowColour]=0x534012c7, [LashColour]=0x72c83830,
    [HairColour]=0x308d35fe, [SkinTone]=0xc132b33b, [EyeCaps]=0xadb206b7, [Teeth]=0x9a20772d
#endif
};
#endif
#elif defined(PRICILLA)
#define DONOR_MODEL UINT64_C(0x60c2ed33168ca0ab)
#define DONOR_NAME "cs_pricilla_pace"
#define PRICILLA_HEAD UINT32_C(0xbefb354b)
#define PRICILLA_EYES UINT32_C(0xafb2bfe3)
#elif defined(VALENTINA)
#define DONOR_MODEL VALENTINA_MODEL
#define DONOR_NAME "cs_valentina"
#else
#define DONOR_MODEL NICOLE_MODEL
#define DONOR_NAME "cs_nicole"
#endif
#define FIELD(type,base,offset) (*(type *)((uint8_t *)(base) + (offset)))
static uint8_t *appearance_game;
#define TITLE(type,rva) ((type)(void *)(appearance_game + (rva)))

typedef struct {
    uint8_t *definition, *kit;
    uint8_t source, pad[7];
    uint8_t *geometry, *dependencies;
} RenderPart;
typedef struct { uint8_t kind, layer, flags, index; uint32_t key; } PartOperation;
typedef struct { uint32_t kit, family; uint8_t type, flags, detail, variation; } LookRequest;
_Static_assert(sizeof(RenderPart) == 40 && sizeof(LookRequest) == 12, "title appearance records");
typedef void (*BuildRender)(uint8_t *, uint8_t *, uint8_t *, unsigned, unsigned char);
#ifndef FACE_CORE
typedef void (*RuleHandler)(void *, void *, uint8_t *);
static RuleHandler original_redirect, original_swap;
#endif
static BuildRender original_build;
#ifdef FACE_CORE
void *face_core_input_original;
extern void face_core_input(void);
#else
void *mandy_timer_original;
extern void mandy_appearance_timer(void);
#endif

static int catalog_slot(uint32_t kit)
{
    size_t lo = 0, hi = ARRAYSIZE(face_kits);
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (face_kits[mid].kit < kit) lo = mid + 1;
        else hi = mid;
    }
    return lo < ARRAYSIZE(face_kits) && face_kits[lo].kit == kit ? face_kits[lo].slot : -1;
}
static int category_slot(uint32_t category)
{
    for (unsigned i = 0; i < SlotCount; ++i) if (face_category[i] == category) return (int)i;
    return -1;
}
#ifndef FACE_CORE
static bool story_model(uint64_t model)
{
    return model == JASON_MODEL || model == LUCIA_MODEL;
}
static bool single_story_rule(uint8_t *state)
{
    if (!state || FIELD(size_t,state,0x28) != 1) return false;
    uint8_t *rule=FIELD(uint8_t *,state,0x20);
    return rule && FIELD(int64_t,rule,0)==-1 && story_model(FIELD(uint64_t,rule,8));
}
static void redirect_unless_cosmetic(void *world, void *frame, uint8_t *state)
{
    if (!single_story_rule(state)) original_redirect(world,frame,state);
}
static void swap_unless_cosmetic(void *world, void *frame, uint8_t *state)
{
    if (!single_story_rule(state)) original_swap(world,frame,state);
}
void *mandy_redirect_original;
extern void mandy_redirect_npc_model(void);
typedef void (*DressNearby)(void *,void *,void *,uint8_t *,void *,uint32_t);
static DressNearby original_dress;
#endif
static uint8_t *local_ped(void) { return FIELD(uint8_t *,appearance_game,0xab56e38); }
static uint64_t ped_model(uint8_t *ped)
{
    uint8_t *model=ped ? FIELD(uint8_t *,ped,0x20) : NULL;
    return model ? FIELD(uint64_t,model,0x60) : 0;
}
static void remember_npc_lucia(uint8_t *ped,uint8_t *view);
#ifndef FACE_CORE
static void dress_npc(void *world,void *frame,void *state,uint8_t *record,void *outfit,uint32_t version)
{
    /* Both call sites supply a previously validated nearby-ped record. */
    uint8_t *ped=FIELD(uint8_t *,record,8);
    if (!ped || ped==local_ped()) return;
    uint8_t *model=FIELD(uint8_t *,ped,0x20);
    if (!model || story_model(FIELD(uint64_t,model,0x60))) return;
    original_dress(world,frame,state,record,outfit,version);
}
#endif

static bool is_scene_lucia_player(uint8_t *ped);
static uint8_t *lucia_player(uint8_t *ped)
{
    uint64_t model=ped_model(ped);
    if (!model) return NULL;
    return model==LUCIA_MODEL || (model!=JASON_MODEL && is_scene_lucia_player(ped)) ? ped : NULL;
}

#include "appearance_stream.h"

/* The compiler uses the operation's key for the two streamed lookup tables.
   A bucket is 16 control bytes followed by 16 entries; the first 8 bytes of
   an occupied entry hold its key and padding. */
static uint8_t *stream_value(uint8_t *source, size_t offset, size_t stride, uint32_t key)
{
    uint32_t buckets = FIELD(uint32_t,source,offset);
    uint8_t *table = FIELD(uint8_t *,source,offset+8);
    if (!table || !buckets || buckets > 65536 || (buckets & (buckets-1))) return NULL;
    for (uint32_t i=0; i<buckets; ++i) {
        uint32_t index = ((key >> 7) + i) & (buckets-1);
        uint8_t *bucket = table + (size_t)index * (16 + 16*stride);
        bool empty = false;
        for (unsigned j=0; j<16; ++j) {
            uint8_t *entry = bucket + 16 + j*stride;
            if (bucket[j] == (key & 127) && FIELD(uint32_t,entry,0) == key) return entry+8;
            empty |= bucket[j] == 0x80;
        }
        if (empty) break;
    }
    return NULL;
}

typedef struct {
    RenderPart parts[SlotCount], body[2];
    uint8_t *modifiers[SlotCount], *face_groups[2], *face_extra[2];
    uint8_t seen[SlotCount], geometry[SlotCount];
    uint32_t kits[SlotCount];
#ifdef NUANNUAN_FACE
    uint8_t *makeup_sources[NuanNuanMakeupSlots];
#endif
    uint32_t rig, maps[4], texture_hits, texture_count;
    uint64_t defined_skin, texture_signature;
    uint8_t *skin, *upper, *lower;
    uint8_t *surface[3][5];
    unsigned base_hits, base_count, variant_hits, variant_count;
    uint32_t texture_bank;
#ifdef NPC038
    uint32_t skin_tone;
    enum Npc038SkinOrigin skin_tone_origin;
#endif
    bool red_dress_equipped;
    const char *waiting;
} DonorFace;
static uint64_t mix_wardrobe(uint64_t hash,uint64_t value)
{
    return (hash ^ value)*UINT64_C(0x100000001b3);
}
static const char *part_status(const DonorFace *face,unsigned slot)
{
    if (face->parts[slot].definition) return "就绪";
    if (face->geometry[slot]) return "缺少依赖";
    if (face->seen[slot]) return "缺少网格";
    return "缺少部件记录";
}
static int donor_slot(uint32_t a, uint32_t b)
{
#ifdef PRICILLA
    int slot=catalog_slot(a);
    return slot>=0 ? slot : catalog_slot(b);
#else
    for (unsigned i=0; i<SlotCount; ++i) if (a==mandy_kit[i] || b==mandy_kit[i]) return (int)i;
    return -1;
#endif
}
#ifdef PRICILLA
#ifdef NPC038
static int npc038_kit_slot(uint32_t kit)
{
    for (unsigned i=0;kit && i<SlotCount;++i)
        if (npc038_kits[i]==kit) return (int)i;
    return -1;
}
#else
static int pricilla_named_slot(uint32_t kit,uint32_t definition_kit,uint32_t operation_key)
{
    if (kit==PRICILLA_HEAD || definition_kit==PRICILLA_HEAD || operation_key==PRICILLA_HEAD) return Head;
    if (kit==PRICILLA_EYES || definition_kit==PRICILLA_EYES || operation_key==PRICILLA_EYES) return Eyes;
    return -1;
}
#endif
#ifdef STYLIST
static bool stylist_makeup_slot(int slot)
{
#ifdef NUANNUAN_FACE
    return slot>=Blush && slot<=Lipstick && nuannuan_face_candidate_identity();
#else
    const Npc038Catalog *list=&stream.npc038;
    if (slot<Blush || slot>Lipstick || stream.look.kit!=DONOR_OUTFIT ||
        list->cursor>=list->count ||
        list->items[list->cursor].preset!=stream.preset_name) return false;
    return stream.preset_name==DONOR_OUTFIT || list->items[list->cursor].variant==DONOR_OUTFIT;
#endif
}
#endif
static void read_pricilla_modifiers(uint8_t *source,DonorFace *face,uint32_t ops,uint8_t *mods,unsigned count)
{
    if (!mods || count>512) return;
    for (uint32_t i=0;i<ops;++i) {
        PartOperation *block=FIELD(PartOperation *,source,0x358+(i/16)*8);
        PartOperation op=block[i%16];
        if ((op.flags&1) || op.kind!=3 || op.index>=count) continue;
        uint8_t *modifier=mods+(size_t)op.index*80;
        uint32_t kit=FIELD(uint32_t,modifier,0);
#ifdef NPC038
        int slot=npc038_kit_slot(kit);
#ifdef NUANNUAN_FACE
        if (slot<0 && studio_pricilla_template()) {
            slot=donor_slot(kit,op.key);
            for (int i=BrowColour;kit && i<=HairColour;++i)
                if (kit==face->kits[i]) slot=i;
        }
#endif
        if (slot>=BrowColour && slot<=HairColour)
            face->modifiers[slot]=modifier;
#ifdef STYLIST
        /* A colour or otherwise unclassified modifier alone cannot establish makeup. */
        for (int cosmetic=Blush;cosmetic<=Lipstick;++cosmetic)
            if (kit && face->kits[cosmetic]==kit) face->modifiers[cosmetic]=modifier;
#endif
#else
        int slot=donor_slot(kit,op.key);
        /* An authored modifier can use a new kit ID that was identified by
           category in the geometry pass. Verify it against that same kit. */
        for (int candidate=BrowColour;candidate<=Lipstick;++candidate) {
            uint32_t known=face->kits[candidate];
            if (known && (kit==known || op.key==known)) {
                slot=candidate;
                break;
            }
        }
        if (slot>=BrowColour && slot<=Lipstick) face->modifiers[slot]=modifier;
#endif
    }
}
#endif
static BOOL read_donor(uint8_t *source, DonorFace *face)
{
#ifdef NUANNUAN_FACE
    if (!nuannuan_face_candidate_identity()) return FALSE;
    const bool pricilla=studio_pricilla_template();
#endif
    uint32_t ops = FIELD(uint32_t,source,0x350);
    uint32_t refs = FIELD(uint32_t,source,0x18c);
    uint32_t definitions = FIELD(uint32_t,source,0x274);
    uint8_t *kits = FIELD(uint8_t *,source,0x190), *defs = FIELD(uint8_t *,source,0x278);
    if (!kits || !defs || !ops || ops>256 || !refs || !definitions) return FALSE;
    unsigned m=FIELD(uint32_t,source,0x284);
    uint8_t *mods=FIELD(uint8_t *,source,0x288);
#if defined(PRICILLA) && !defined(NPC038)
    bool named_part[SlotCount]={0};
#elif !defined(PRICILLA)
    if (mods && m<=512) {
        for (unsigned i=0;i<m;++i) {
            uint8_t *record=mods+(size_t)i*80;
            uint32_t kit=FIELD(uint32_t,record,0);
            /* cs_valentina's head, eyes, eye caps and teeth reference f170c7b7;
               her lashes, brows and colour items reference 877467c9. */
            if (kit==0xf170c7b7) face->face_groups[0]=record;
            if (kit==0x877467c9) face->face_groups[1]=record;
            /* Her view also carries these two; Lucia's copy had neither. */
            if (kit==0xafec3f81) face->face_extra[0]=record;
            if (kit==0xf7a8ee4e) face->face_extra[1]=record;
        }
    }
#endif
#ifdef STYLIST
    uint32_t makeup_found[3]={0};
    unsigned makeup_ambiguous=0;
#endif
    for (uint32_t i=0; i<ops; ++i) {
        PartOperation *block = FIELD(PartOperation *,source,0x358+(i/16)*8);
        if (!block) return FALSE;
        PartOperation op = block[i%16];
        if (op.flags & 1) continue;
#ifndef PRICILLA
        if (op.kind==3 && mods && m<=512 && op.index<m) {
            uint8_t *modifier = mods + (size_t)op.index*80;
            int slot = donor_slot(FIELD(uint32_t,modifier,0),op.key);
            if (slot>=BrowColour && slot<=SkinTone) face->modifiers[slot]=modifier;
        }
#endif
        if (op.kind!=4 || op.index>=refs || op.index>=definitions) continue;
        uint8_t *def=defs + (size_t)op.index*128, *kit=kits + (size_t)op.index*24;
        uint32_t kit_id=FIELD(uint32_t,kit,0), definition_kit=FIELD(uint32_t,def,0x50);
#ifdef NPC038
        int slot=category_slot(FIELD(uint32_t,def,0x54));
#ifdef NUANNUAN_FACE
        if (pricilla && (slot==Head || slot==Eyes || slot==Hair) &&
            (kit_id!=npc038_kits[slot] || definition_kit!=kit_id ||
             (slot==Head && FIELD(uint64_t,def,0x18)!=UINT64_C(0x020847eaa89941f5)))) return FALSE;
#endif
        if (slot<0 || !kit_id || kit_id!=definition_kit ||
#ifdef NUANNUAN_FACE
            FIELD(uint32_t,def,0x3c)!=nuannuan_face.state) continue;
#else
            FIELD(uint32_t,def,0x3c)!=DONOR_STATE) continue;
#endif
#ifdef STYLIST
        if (stylist_makeup_slot(slot)) {
            unsigned cosmetic=(unsigned)(slot-Blush);
#ifdef NUANNUAN_FACE
            NuanNuanMakeupChoice selection=nuannuan_face.makeup[cosmetic];
            if (selection.model || (selection.kit && selection.kit!=kit_id)) continue;
#endif
            if (makeup_found[cosmetic] && makeup_found[cosmetic]!=kit_id)
                makeup_ambiguous|=1u<<cosmetic;
            makeup_found[cosmetic]=kit_id;
        } else
#endif
        if (npc038_kits[slot]!=kit_id) {
#ifdef NUANNUAN_FACE
            /* Only the verified default can supply its own uncaptured face
               details. Never take clothing, skin tone or a body from it. */
            if (!pricilla || npc038_kits[slot] ||
                !(slot==Brows || slot==Lashes || slot==Teeth || slot==EyeCaps ||
                  (slot>=BrowColour && slot<=HairColour))) continue;
#else
            continue;
#endif
        }
#elif defined(PRICILLA)
        int named=pricilla_named_slot(kit_id,definition_kit,op.key);
        int slot=category_slot(FIELD(uint32_t,def,0x54));
        if (slot<0) slot=named>=0 ? named : donor_slot(kit_id,definition_kit);
        if (!kit_id || slot==SkinTone) continue;
#else
        int slot=donor_slot(kit_id,definition_kit);
        if ((kit_id==0x806b7d17 || kit_id==0x2d338191) && kit_id==definition_kit) {
            RenderPart *body=&face->body[kit_id==0x2d338191];
            uint8_t *g=stream_value(source,0x1a8,0x68,op.key);
            uint8_t *dep=stream_value(source,0x1b8,0x48,op.key);
            if (g && FIELD(void *,g,0) && dep && FIELD(void *,dep,0) && FIELD(unsigned,dep,8) &&
                (!body->definition || FIELD(uint32_t,def,0x3c)==0x44e21c90))
                *body=(RenderPart){.definition=def,.kit=kit,.geometry=g,.dependencies=dep};
            continue;
        }
#endif
        if (slot<0) continue;
        face->seen[slot]=1;
        uint8_t *geometry=stream_value(source,0x1a8,0x68,op.key);
        uint8_t *dependencies=stream_value(source,0x1b8,0x48,op.key);
        if (geometry && FIELD(void *,geometry,0)) face->geometry[slot]=1;
        if (FIELD(void *,def,0x10) && (!geometry || !FIELD(void *,geometry,0))) continue;
        if ((slot<=Hair || slot>=EyeCaps) && (!geometry || !FIELD(void *,geometry,0) || !dependencies || !FIELD(void *,dependencies,0) || !FIELD(uint32_t,dependencies,8))) continue;
#ifdef NPC038
        if (face->parts[slot].definition) continue;
#elif defined(PRICILLA)
        /* The stream can hold more than one active record for a category.
           Prefer a ready named mesh when its asset key is present in the record. */
        if (named_part[slot] && named!=slot) continue;
        named_part[slot]=named==slot;
#else
        uint8_t *previous=face->parts[slot].definition;
        if (previous && FIELD(uint32_t,previous,0x3c)==0x44e21c90 &&
            FIELD(uint32_t,def,0x3c)!=0x44e21c90) continue;
#endif
        face->parts[slot]=(RenderPart){.definition=def,.kit=kit,.geometry=geometry,.dependencies=dependencies};
        face->kits[slot]=kit_id;
    }
#ifdef PRICILLA
#ifdef STYLIST
    for (unsigned i=0;i<ARRAYSIZE(makeup_found);++i) {
        if (!(makeup_ambiguous&(1u<<i))) continue;
        face->parts[Blush+i]=(RenderPart){0};
        face->kits[Blush+i]=0;
    }
#endif
    read_pricilla_modifiers(source,face,ops,mods,m);
    return face->parts[Head].definition && face->parts[Eyes].definition;
#else
    return face->parts[Hair].definition || face->parts[Head].definition;
#endif
}

#ifdef NPC038
static unsigned npc038_matched_slots(const DonorFace *face)
{
    unsigned matched=0;
    for (unsigned i=0;i<SlotCount;++i)
        if (face->parts[i].definition || face->modifiers[i]) matched|=1u<<i;
    return matched;
}

static bool npc038_accept_candidate(const DonorFace *face)
{
    Npc038Catalog *list=&stream.npc038;
    if (!list->count || face->waiting || face->kits[Head]!=npc038_kits[Head] ||
        face->kits[Eyes]!=npc038_kits[Eyes]) return false;
#ifdef NUANNUAN_FACE
    if (!nuannuan_face_candidate_identity()) return false;
    if (studio_pricilla_key() && (face->kits[Hair]!=npc038_kits[Hair] ||
        !face->parts[Head].definition ||
        FIELD(uint64_t,face->parts[Head].definition,0x18)!=UINT64_C(0x020847eaa89941f5))) return false;
    unsigned wanted=0;
    for (unsigned slot=0;slot<SlotCount;++slot)
        if (npc038_kits[slot]) wanted|=1u<<slot;
    unsigned local_makeup=0;
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i)
        if (nuannuan_face.makeup[i].kit && !nuannuan_face.makeup[i].model) local_makeup|=1u<<(Blush+i);
    wanted|=local_makeup;
    const unsigned primary=wanted&((1u<<Hair)|(1u<<Brows)|(1u<<Lashes));
#else
    const unsigned primary=(1u<<Hair)|(1u<<Brows)|(1u<<Lashes);
    unsigned wanted=primary|(1u<<LashColour)|(1u<<HairColour)|(1u<<EyeCaps)|(1u<<Teeth);
#ifndef STYLIST
    wanted|=1u<<BrowColour;
#endif
#endif
    unsigned matched=npc038_matched_slots(face)&wanted;
#ifdef STYLIST
    if ((matched&primary)!=primary) return false;
#endif
#ifndef NUANNUAN_FACE
    if (list->selected) return true;
#endif
    if (matched!=wanted && !list->face_only) {
        unsigned score=1u+(unsigned)__builtin_popcount(matched)+
                       8u*(unsigned)__builtin_popcount(matched&primary);
#ifdef NUANNUAN_FACE
        score+=8u*(unsigned)__builtin_popcount(matched&local_makeup);
#endif
        if (score>list->best_score) {
            list->best_score=score;
            list->best=list->cursor;
        }
        return false;
    }
#ifdef NUANNUAN_FACE
    if (list->selected) return true;
#endif
    list->selected=true;
    char line[224];
    snprintf(line,sizeof(line),"[" DONOR_NAME "/parts.verified] outfit=%08x preset=%08x variant=%08x head=%08x eyes=%08x matched=%04x missing=%04x skinToneKit=%08x",
             DONOR_OUTFIT,stream.preset_name,list->items[list->cursor].variant,face->kits[Head],face->kits[Eyes],
             npc038_matched_slots(face),wanted&~matched,face->kits[SkinTone]);
    log_line(line);
    return true;
}

#ifndef STYLIST
static uint32_t verified_npc038_tone(const DonorFace *face)
{
    /* npc038.log: the native view tags and parts at lines 3431--3462
       match the head, eyes, hair, head skin and tone kit of the authored
       group accepted at lines 16--27. The view property value is distinct
       from the streamed SkinTone kit ID. */
    const Npc038Catalog *list=&stream.npc038;
    if (!list->selected || list->cursor>=list->count || stream.preset_name!=DONOR_OUTFIT ||
        stream.look.kit!=DONOR_OUTFIT || list->items[list->cursor].preset!=DONOR_OUTFIT ||
        list->items[list->cursor].variant || face->waiting ||
        face->defined_skin!=UINT64_C(0xc2baa485578f11c7)) return 0;
    const int slots[]={Head,Eyes,Hair,SkinTone};
    for (unsigned i=0;i<ARRAYSIZE(slots);++i) {
        int slot=slots[i];
        if (!face->parts[slot].definition || face->kits[slot]!=npc038_kits[slot]) return 0;
    }
    return Npc038NativeTone;
}
#endif
#endif

/* cs_valentina head base maps; her nude body kits 806b7d17 / 2d338191 are
   cs_mandy's, so the body maps and upper normals are unchanged. The head's
   channel 3 and 4 assets, tone and hair constants are still cs_mandy's. */
#define MANDY_SKIN UINT64_C(0xc31a86a7ff11d013)
#define MANDY_UPPER UINT64_C(0xd7071f8ba24e3738)
#define RED_SEQUIN_DRESS UINT32_C(0x6970846a)
/* cs_mandy, upper kit 806b7d17, template b52b167e, default state.
   Field order of its four-map normal preset, also used by the surface reader. */
static const uint64_t mandy_upper_normals[]={
    UINT64_C(0x3639210eab791b13),UINT64_C(0x758be53fe5e7c699),
    UINT64_C(0xb3bc26f313204ca2),UINT64_C(0x9d6b09ace2d86289)
};
#define MANDY_LOWER UINT64_C(0x02c1b0930d8c1f3f)
#define MANDY_TONE 0xc9575610u
/* Effective texture assets of the head and two nude body kits in cs_mandy's
   default outfit, including assets inherited from their FR1 templates. */
static const uint64_t mandy_surfaces[3][5]={
    {MANDY_SKIN,UINT64_C(0xb3bc573ef4704696),UINT64_C(0xa450728ca7a3765b),UINT64_C(0x7cd6ebc45cfb1011),UINT64_C(0x683c1fcee90d9766)},
    {MANDY_UPPER,UINT64_C(0x9d337dabca636906),UINT64_C(0x79a6a00eabdb393e),UINT64_C(0x6081d745d023e310),UINT64_C(0xe6d77c79574a3c47)},
    {MANDY_LOWER,UINT64_C(0x5091e86de6196bc3),UINT64_C(0x65208491df9004ae),UINT64_C(0x2ff26598f6fa5297),UINT64_C(0x272e572517e5d3ee)}
};
#define MANDY_HAIR_COLOUR 0x24517bfbu
#define MANDY_HAIR_STYLE 0x13e7598bu
#define RIG_MASK 0x0fffffffu
#define MAP_MASK 0x003fffffu
#ifndef PRICILLA
static unsigned append_wardrobe_normal_textures(uint8_t *view,uint64_t *keys,unsigned count,unsigned capacity);
static unsigned append_reference_normals(uint64_t *keys,unsigned count,unsigned capacity)
{
    for (unsigned i=0;i<ARRAYSIZE(mandy_upper_normals) && count<capacity;++i) {
        unsigned j=0;
        while (j<count && keys[j]!=mandy_upper_normals[i]) ++j;
        if (j==count) keys[count++]=mandy_upper_normals[i];
    }
    return count;
}
#endif
static bool collect_material_textures(uint8_t *material,uint64_t *keys,unsigned *count,unsigned capacity)
{
    if (!material) return true;
    unsigned n=FIELD(uint16_t,material,0x18);
    const uint8_t *layers=FIELD(uint8_t *,material,0x10);
    if (n>capacity || (n && !layers)) return false;
    for (unsigned i=0;i<(n ? n : 1u);++i) {
        uint64_t key=n ? FIELD(uint64_t,layers,16*i+8) : FIELD(uint64_t,material,0);
        if (!key) continue;
        unsigned j=0;
        while (j<*count && keys[j]!=key) ++j;
        if (j<*count) continue;
        if (j==capacity) return false;
        keys[(*count)++]=key;
    }
    return true;
}
static bool skin_resident(DonorFace *face,uint8_t *source,uint8_t *view)
{
    typedef void *(*Texture)(uint32_t,uint64_t);
    typedef struct { const uint64_t *keys; uint32_t count,pad; } TextureKeys;
    typedef void (*Request)(uint32_t *,const TextureKeys *,uint8_t,uint8_t,uint8_t);
#ifndef PRICILLA
    uint8_t *materials[15]={face->skin,face->upper,face->lower};
    for (unsigned zone=0;zone<3;++zone)
        for (unsigned ch=1;ch<5;++ch) materials[3+zone*4+ch-1]=face->surface[zone][ch];
#endif
    uint64_t keys[256];
    unsigned nbanks=FIELD(uint32_t,view,0x244);
    uint32_t *banks=FIELD(uint32_t *,view,0x248);
    if (nbanks>48 || (nbanks && !banks)) return false;
    uint32_t donor=FIELD(uint32_t,source,0x310);
#ifdef PRICILLA
    if (!collect_material_textures(face->skin,keys,&face->texture_count,ARRAYSIZE(keys)) || !face->texture_count)
        return false;
    face->base_count=face->texture_count;
    for (unsigned ch=1;ch<5;++ch)
        if (!collect_material_textures(face->surface[0][ch],keys,&face->texture_count,ARRAYSIZE(keys))) return false;
    const uint8_t *eyes=face->parts[Eyes].geometry;
    for (unsigned ch=0;ch<5;++ch)
        if (!collect_material_textures(FIELD(uint8_t *,eyes,0x10+8*ch),keys,&face->texture_count,ARRAYSIZE(keys))) return false;
    unsigned request_count=face->texture_count;
#else
    for (unsigned m=0;m<ARRAYSIZE(materials);++m) {
        if (m==3) face->base_count=face->texture_count;
        if (!collect_material_textures(materials[m],keys,&face->texture_count,ARRAYSIZE(keys))) return false;
    }
    unsigned request_count=append_wardrobe_normal_textures(view,keys,face->texture_count,ARRAYSIZE(keys));
    if (face->red_dress_equipped) request_count=append_reference_normals(keys,request_count,ARRAYSIZE(keys));
#endif
    face->variant_count=request_count-face->texture_count;
    face->texture_signature=UINT64_C(0xcbf29ce484222325);
    for (unsigned i=0;i<request_count;++i) {
        uint64_t key=keys[i];
        void *texture=NULL;
        if (stream.skin_bank & 0x1fffffffu) texture=TITLE(Texture,0x2e7220)(stream.skin_bank,key);
        if (!texture && (donor & 0x1fffffffu)) texture=TITLE(Texture,0x2e7220)(donor,key);
        for (unsigned j=0;!texture && j<nbanks;++j)
            if ((banks[j]&0x1fffffffu) && banks[j]!=donor) texture=TITLE(Texture,0x2e7220)(banks[j],key);
        /* A streamed replacement can keep the same material and resident count. */
        face->texture_signature=mix_wardrobe(face->texture_signature,key);
        face->texture_signature=mix_wardrobe(face->texture_signature,(uintptr_t)texture);
        if (!texture) continue;
        if (i<face->base_count) ++face->base_hits;
        if (i<face->texture_count) ++face->texture_hits;
        else ++face->variant_hits;
    }
    if (!face->texture_count) return false;
    bool skin_ready=face->texture_hits==face->texture_count;
    if (skin_ready && face->variant_hits==face->variant_count) return true;
    ULONGLONG now=GetTickCount64();
    if (!(stream.skin_bank & 0x1fffffffu) && now>=stream.skin_retry &&
        FIELD(void *,appearance_game,0x98cc208) && FIELD(void *,appearance_game,0x98cc2c8)) {
#ifndef PRICILLA
        /* The first bank is retained across outfit changes. Reserve these
           four textures even if the inventory is still restoring the dress. */
        if (!face->red_dress_equipped) request_count=append_reference_normals(keys,request_count,ARRAYSIZE(keys));
#endif
        memcpy(stream.skin_keys,keys,request_count*sizeof(*keys));
        TextureKeys request={stream.skin_keys,request_count,0};
        /* Same texture request the title uses for its outfit's texture list.
           Keep the bank and the requested keys alive across detail changes. */
        stream.skin_bank=0x80000000u;
        TITLE(Request,0x2eaeb0)(&stream.skin_bank,&request,0,2,0);
        stream.skin_retry=now+2000;
    }
    /* An outfit can subsequently select other normal variants. Its own
       streaming request can satisfy them without hiding the current skin. */
    return skin_ready;
}
#ifndef PRICILLA
static bool reference_skin_ready(const DonorFace *face)
{
    if (!face->body[0].geometry || !face->body[1].geometry ||
        !face->body[0].definition || !face->body[1].definition) return false;
    for (unsigned z=0;z<3;++z)
        for (unsigned ch=0;ch<5;++ch)
            if (!face->surface[z][ch]) return false;
    return true;
}
#endif
static void resolve_face(DonorFace *face, uint8_t *source,uint8_t *view)
{
#ifndef NPC038
    typedef void (*Resolve)(uint32_t *,uint32_t);
#endif
    typedef uint8_t *(*Material)(void *,uint64_t,unsigned);
#ifdef PRICILLA
#ifndef NPC038
    /* The four mesh names follow the title's face LOD naming. Prefer the
       rig and maps carried by the streamed outfit. */
    static const uint32_t map_names[]={PRICILLA_HEAD,0x43f91b10,0xb14a28df,0x09675918};
#endif
    const RenderPart *head=&face->parts[Head];
    if (!head->definition) { face->waiting=part_status(face,Head); return; }
    if (!face->parts[Eyes].definition) { face->waiting=part_status(face,Eyes); return; }
    unsigned level=donor_detail(source);
    if (level>2) { face->waiting="等待 " DONOR_NAME " 面部细节映射"; return; }
    face->defined_skin=FIELD(uint64_t,head->definition,0x18);
    void *catalog=FIELD(void *,appearance_game,0x9dc62c8);
    for (unsigned ch=0;ch<5;++ch) {
        uint8_t *material=FIELD(uint8_t *,head->geometry,0x10+8*ch);
        if (!material && catalog && ch<3) {
            uint64_t key=FIELD(uint64_t,head->definition,0x18+8*ch);
            if (key) material=TITLE(Material,0x257ff60)(catalog,key,ch);
        }
        face->surface[0][ch]=material;
    }
    face->skin=face->surface[0][0];
    if (!face->skin) { face->waiting="等待 " DONOR_NAME " 面部底色材质"; return; }
    face->rig=FIELD(uint32_t,source,0x78);
#ifndef NPC038
    if ((face->rig&RIG_MASK)==RIG_MASK) TITLE(Resolve,0x2bc4950)(&face->rig,PRICILLA_HEAD);
#endif
    if ((face->rig&RIG_MASK)==RIG_MASK) { face->waiting="等待 " DONOR_NAME " 脸型资源"; return; }
    for (unsigned i=0;i<ARRAYSIZE(face->maps);++i) {
        face->maps[i]=FIELD(uint32_t,source,0x7c+i*4);
#ifndef NPC038
        if ((face->maps[i]&MAP_MASK)==MAP_MASK) TITLE(Resolve,0x2bc4bf0)(&face->maps[i],map_names[i]);
#endif
    }
    if ((face->maps[level]&MAP_MASK)==MAP_MASK)
        face->waiting="等待 " DONOR_NAME " 面部细节映射";
    else if (!skin_resident(face,source,view))
        face->waiting="等待 " DONOR_NAME " 脸部和眼睛纹理";
#else
    /* joaat of cs_valentina_head_fr1_cau_000_m_full and its three LOD names. */
    static const uint32_t map_names[]={0x2e57186b,0x13a154d0,0x4b8a3950,0x1a8fd744};
    const RenderPart *head=&face->parts[Head];
    if (!head->definition) { face->waiting=part_status(face,Head); return; }
    face->defined_skin=FIELD(uint64_t,head->definition,0x18);
    void *catalog=FIELD(void *,appearance_game,0x9dc62c8);
    if (catalog) {
        face->skin=TITLE(Material,0x257ff60)(catalog,MANDY_SKIN,0);
        face->upper=TITLE(Material,0x257ff60)(catalog,MANDY_UPPER,0);
        face->lower=TITLE(Material,0x257ff60)(catalog,MANDY_LOWER,0);
        /* Ordered exactly as the native wardrobe compiler: diffuse, normal,
           material and the two auxiliary texture sets (both in catalog 3). */
        for (unsigned zone=0;zone<3;++zone)
            for (unsigned ch=0;ch<5;++ch)
                face->surface[zone][ch]=TITLE(Material,0x257ff60)(catalog,mandy_surfaces[zone][ch],ch<3?ch:3);
    }
    if (!face->upper || !face->lower) { face->waiting="Valentina 上身或下身皮肤材质未登记"; return; }
    if (!face->skin) { face->waiting="Valentina 面部底色贴图未登记"; return; }
    TITLE(Resolve,0x2bc4950)(&face->rig,map_names[0]);
    if ((face->rig & RIG_MASK)==RIG_MASK) { face->waiting="Valentina 脸型资源尚未解析"; return; }
    for (unsigned i=0;i<4;++i) {
        TITLE(Resolve,0x2bc4bf0)(&face->maps[i],map_names[i]);
        if ((face->maps[i]&MAP_MASK)==MAP_MASK)
            face->maps[i]=FIELD(uint32_t,source,0x7c+i*4);
    }
    if (!reference_skin_ready(face)) { face->waiting="等待完整 Valentina 身体和皮肤材质"; return; }
    if (donor_detail(source)>2) face->waiting="等待面部材质绘制层级";
    else if (!skin_resident(face,source,view)) face->waiting="Valentina 脸、上身和下身的皮肤纹理尚未全部驻留";
#endif
    face->texture_bank=stream.skin_bank;
}
