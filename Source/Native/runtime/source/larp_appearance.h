
#ifdef STUDIO_CORE
#include "story_session.h"
#else
#define story_ready() true
#endif
typedef struct { uint32_t kit,colour,state; } HairLook;
enum HairMode { MandyDefault, PlayerHair, PreviewHair, StoryHair };
enum { MaxSources=48, MaxParts=128, MaxModifiers=256, ViewBytes=0x2a0 };
#ifdef NUANNUAN_FACE
#include "nuannuan_makeup.h"
#endif
enum { MaxViewBanks=MaxSources+2 };
#if defined(PRICILLA) && (defined(PRICILLA_VALENTINA_BODY) || defined(FACE_CORE))
#define PRICILLA_HAIR_TINTS
enum { CardTintSeen=1, StrandTintSeen=2, CardTintApplied=4, StrandTintApplied=8 };
#endif
typedef struct {
    uint8_t ctrl[16];
    struct { uint32_t key,value; } entry[16];
} TagBucket;
typedef struct { uint8_t *wardrobe, *previous, *replacement, *old_geometry, *new_geometry; } SkinBinding;
_Static_assert(sizeof(TagBucket)==144,"native property bucket");
typedef struct {
    _Alignas(32) uint8_t view[ViewBytes];
    RenderPart groups[(MaxParts+2)/3][3];
    uint8_t *sources[MaxSources+1], *modifiers[MaxModifiers+SlotCount+4];
    uint8_t detail[MaxSources+1];
    uint32_t banks[2*MaxViewBanks], face_banks[2*MaxViewBanks], maps[4];
#ifdef NUANNUAN_FACE
    unsigned native_sources;
    uint8_t makeup_source[NuanNuanMakeupSlots];
    bool native_makeup;
#endif
    struct { uint32_t capacity,count; uint32_t *data; } face_bank_list;
    _Alignas(16) uint8_t head_geometry[0x60], head_definition[128];
    struct { uint8_t geometry[0x60], definition[128]; uint32_t kit; SkinBinding skin; } body[MaxParts];
    _Alignas(32) uint8_t decal_view[ViewBytes];
    RenderPart decal_groups[(MaxParts+2)/3][3];
    struct { uint8_t kit[24],definition[128]; } decal_items[3];
    SkinBinding face_skin;
    volatile LONG sampler_changes;
    TagBucket *tags;
    unsigned tag_capacity, body_mask;
    LONG64 published;
    volatile LONG groom_mask, makeup_visited, makeup_tags, makeup_layers;
    uint8_t *ped, *owner_view, *draw;
    uint64_t wardrobe;
    LONG actor_generation;
    uint32_t player_handle, local_handle, native_hair, native_head, garments[MaxParts];
    unsigned garment_count;
    unsigned body_meshes, skin_channels, overlay_removed, overlay_applied;
    unsigned red_normal_groups;
    volatile LONG red_normal_reports;
    HairLook native_look;
    enum HairMode hair_mode;
    uint32_t input_rig;
    bool scene_actor;
    DonorFace donor_face;
#ifdef PRICILLA
    unsigned donor_slots;
#endif
#ifdef NPC038
    const char *tone_fallback;
    unsigned tone_slot;
    uint32_t original_tone;
    bool original_tone_found;
#endif
#ifdef PRICILLA_HAIR_TINTS
    volatile LONG hair_colour_stages;
#endif
    bool hair_replaced,face_replaced,reverse_face;
} DisplayCopy;
static unsigned native_display_source_count(const DisplayCopy *copy)
{
#ifdef NUANNUAN_FACE
    return copy->native_sources;
#else
    unsigned count=FIELD(uint32_t,copy->view,0x8c);
    return count ? count-1 : 0;
#endif
}
#include <malloc.h>
#include "nicole_capture.h"
#include "style.h"
#include "render_lifetime.h"
typedef struct { volatile LONG readers; DisplayCopy copy; } RetainedDisplay;
enum { PlayerSlots=16, DisplaySlots=MANDY_DISPLAY_SLOTS };
static RetainedDisplay retained[DisplaySlots];
void *volatile mandy_render_slots[DisplaySlots];
void *mandy_render_retire_resume;
extern void mandy_render_retired(void);
#define RETIRED_RENDER ((void *)(uintptr_t)MANDY_RETIRED_SLOT)
static void *slot_render(size_t i)
{
    return __atomic_load_n(&mandy_render_slots[i],__ATOMIC_ACQUIRE);
}
static void publish_display(RetainedDisplay *slot,uint8_t *render)
{
    static LONG64 sequence;
    if (render) slot->copy.published=InterlockedIncrement64(&sequence);
    InterlockedExchangePointer(&mandy_render_slots[slot-retained],render);
}
static void finish_reading_display(DisplayCopy *copy)
{
    if (copy) InterlockedDecrement(&CONTAINING_RECORD(copy,RetainedDisplay,copy)->readers);
}
static SRWLOCK displays_lock=SRWLOCK_INIT;
#ifdef NUANNUAN_FACE
static NuanNuanMakeupPart current_makeup[NuanNuanMakeupSlots];

static void publish_makeup_sources(const DonorFace *face)
{
    AcquireSRWLockExclusive(&displays_lock);
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i) {
        unsigned slot=Blush+i;
        current_makeup[i]=face && face->makeup_sources[i] ? (NuanNuanMakeupPart){
            .source=face->makeup_sources[i],.part=face->parts[slot],.modifier=face->modifiers[slot],
        } : (NuanNuanMakeupPart){0};
    }
    ReleaseSRWLockExclusive(&displays_lock);
}

/* Call with displays_lock held. The latest title-thread check controls new
   draws. Existing render copies keep their private records until retirement. */
static bool saved_makeup_current(const DonorFace *face)
{
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i) {
        if (!nuannuan_face.makeup[i].model) continue;
        const NuanNuanMakeupPart *part=&current_makeup[i];
        const RenderPart *saved=&face->parts[Blush+i];
        if (face->makeup_sources[i]!=part->source || saved->definition!=part->part.definition ||
            saved->kit!=part->part.kit || saved->geometry!=part->part.geometry ||
            saved->dependencies!=part->part.dependencies || face->modifiers[Blush+i]!=part->modifier) return false;
    }
    return true;
}

static void refresh_preview_makeup(DonorFace *face)
{
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i) {
        unsigned slot=Blush+i;
        if (!nuannuan_face.makeup[i].model) continue;
        const NuanNuanMakeupPart *part=&current_makeup[i];
        face->kits[slot]=part->source ? nuannuan_face.makeup[i].kit : 0;
        face->makeup_sources[i]=part->source;
        face->parts[slot]=part->part;
        face->modifiers[slot]=part->modifier;
    }
}
#endif
static void hold_banks(DisplayCopy *copy)
{
    typedef void (*CopyRef)(uint32_t *,const uint32_t *);
    unsigned n=FIELD(uint32_t,copy->view,0x244);
    for (unsigned i=0;i<n;++i) {
        uint32_t source=copy->banks[i];
        copy->banks[i]=0x80000000u;
        TITLE(CopyRef,0x4e9e0a0)(&copy->banks[i],&source);
    }
}
static void drop_banks(DisplayCopy *copy)
{
    typedef void (*DropRef)(uint32_t *);
    for (unsigned i=0;i<FIELD(uint32_t,copy->view,0x244);++i)
        TITLE(DropRef,0x4e3af50)(&copy->banks[i]);
}
static RetainedDisplay *collect_displays(void)
{
    RetainedDisplay *available=NULL;
    RetainedDisplay *retired[DisplaySlots];
    size_t count=0;
    /* Serialize with preview builders copying an anchor. A retired slot is
       invisible to new readers and stays reserved until its bank handles drop. */
    AcquireSRWLockExclusive(&displays_lock);
    for (size_t i=0;i<ARRAYSIZE(retained);++i) {
        void *render=slot_render(i);
        if (render==RETIRED_RENDER && !InterlockedCompareExchange(&retained[i].readers,0,0))
            retired[count++]=&retained[i];
        if (i<PlayerSlots && !available && !render) available=&retained[i];
    }
    ReleaseSRWLockExclusive(&displays_lock);
    for (size_t i=0;i<count;++i) {
        drop_banks(&retired[i]->copy);
        publish_display(retired[i],NULL);
        if (!available && retired[i]<retained+PlayerSlots) available=retired[i];
    }
    return available;
}
typedef struct {
    unsigned actual_head,rig_row,body_materials,upper_rows,upper_channels;
    unsigned wardrobe_upper_rows, wardrobe_normal_rows, direct_upper_normals;
    uint32_t upper_kits[2];
    uint64_t wardrobe_normals[2];
    unsigned upper_sampler_slots[2];
    uint32_t hair_kit, mesh_handles[3];
#ifdef NPC038
    uint32_t eyes_kit;
#endif
    uint16_t rig;
    bool record,material,mesh,donor_mesh;
} RenderDetails;
typedef struct {
    uint8_t *ped,*original;
    RetainedDisplay *display;
    bool used,refresh_from_owner;
    RenderDetails details;
#ifdef NPC038
    uint8_t *render;
#endif
} DrawScope;
static _Thread_local DrawScope *draw_scope;
static volatile LONG appearance_active, needs_draw, actor_generation;
#ifdef NUANNUAN_FACE
/* Match only the active, generation-bearing wearer handle. The session setting
   changes on explicit requests and never rewrites the native wardrobe. */
static volatile LONG native_makeup_wearer;

static bool native_makeup_for(uint32_t wearer)
{
    return wearer && (uint32_t)InterlockedCompareExchange(&native_makeup_wearer,0,0)==wearer;
}

static void drop_previous_native_makeup(uint32_t wearer)
{
    LONG selected=InterlockedCompareExchange(&native_makeup_wearer,0,0);
    if (wearer && selected && (uint32_t)selected!=wearer)
        InterlockedCompareExchange(&native_makeup_wearer,0,selected);
}
#endif
static uint8_t *previous_ped,*previous_render,*previous_source;
static RetainedDisplay *previous_display;
static uint32_t previous_handle;
static BOOL displayed;
#ifdef STUDIO_CORE
/* The same signature-checked resolver is used by the player, companion,
   fitted body and preview paths. */
static uint8_t *(*face_core_owner)(uint32_t);
#endif
#include "companion_lucia.h"
static int worn_slot(const RenderPart *part)
{
    int slot = part->kit ? catalog_slot(FIELD(uint32_t,part->kit,0)) : -1;
    if (slot<0 && part->kit) slot=donor_slot(FIELD(uint32_t,part->kit,0),0);
    if (slot<0 && part->definition) {
        slot=catalog_slot(FIELD(uint32_t,part->definition,0x50));
        if (slot<0) slot=category_slot(FIELD(uint32_t,part->definition,0x54));
    }
    return slot;
}
/* A store can change items in place while keeping its render object and LOD.
   Track the native worn records, including item variants, separately from the
   cosmetic display copy. The copy is never a source for a later build. */
static bool wardrobe_key(uint8_t *view,uint64_t *key)
{
    uint32_t count=FIELD(uint32_t,view,0x98);
    uint32_t mods=FIELD(uint32_t,view,0x1fc);
    if (!count || count>MaxParts || mods>MaxModifiers) return false;
    uint64_t hash=mix_wardrobe(UINT64_C(0xcbf29ce484222325),count);
    for (unsigned i=0;i<count;++i) {
        RenderPart *group=FIELD(RenderPart *,view,0xa0+(i/3)*8);
        if (!group) return false;
        RenderPart *part=&group[i%3];
        if (part->definition) {
            hash=mix_wardrobe(hash,FIELD(uint64_t,part->definition,0x50));
            hash=mix_wardrobe(hash,FIELD(uint32_t,part->definition,0x5c));
            hash=mix_wardrobe(hash,FIELD(uint32_t,part->definition,0x60));
        }
        if (part->kit) {
            hash=mix_wardrobe(hash,FIELD(uint64_t,part->kit,0));
            hash=mix_wardrobe(hash,FIELD(uint32_t,part->kit,0x10));
        }
        if (part->definition && part->geometry) {
            hash=mix_wardrobe(hash,FIELD(uint64_t,part->definition,0x18));
            hash=mix_wardrobe(hash,(uintptr_t)part->geometry);
            hash=mix_wardrobe(hash,(uintptr_t)FIELD(void *,part->geometry,0x10));
            if ((part->kit && body_slot(FIELD(uint32_t,part->kit,0))==1) ||
                body_skin_id(FIELD(uint64_t,part->definition,0x18))==1) {
                /* Streaming can fill the current wardrobe record in place.
                   Rebuild when its drawables or skin bindings become available. */
                hash=mix_wardrobe(hash,part->source);
                hash=mix_wardrobe(hash,(uintptr_t)part->dependencies);
                hash=mix_wardrobe(hash,FIELD(uint64_t,part->definition,0x10));
                hash=mix_wardrobe(hash,FIELD(uint64_t,part->definition,0x20));
                hash=mix_wardrobe(hash,FIELD(uint32_t,part->definition,0x3c));
                hash=mix_wardrobe(hash,(uintptr_t)FIELD(void *,part->geometry,0));
                hash=mix_wardrobe(hash,(uintptr_t)FIELD(void *,part->geometry,8));
                for (unsigned offset=0x18;offset<=0x30;offset+=8)
                    hash=mix_wardrobe(hash,(uintptr_t)FIELD(void *,part->geometry,offset));
                hash=mix_wardrobe(hash,FIELD(uint64_t,part->geometry,0x38));
                hash=mix_wardrobe(hash,FIELD(uint64_t,part->geometry,0x40));
            }
        }
        if (part->definition && worn_slot(part)==Hair) {
            hash=mix_wardrobe(hash,FIELD(uint32_t,part->definition,0x3c));
            hash=mix_wardrobe(hash,(uintptr_t)part->dependencies);
        }
    }
    uint8_t **items=FIELD(uint8_t **,view,0x200);
    if (mods && !items) return false;
    for (unsigned i=0;i<mods;++i)
        if (items[i]) hash=mix_wardrobe(hash,FIELD(uint32_t,items[i],0));
    *key=hash;
    return true;
}
static uint64_t last_wardrobe_key, last_face_key;
typedef void (*ReadRig)(unsigned,uint8_t **,uint32_t *);
typedef void (*ReadFaceMap)(unsigned,uint8_t **,uint32_t *,unsigned);
typedef void (*BindMaterials)(uint8_t *,void *);
static ReadRig read_native_rig;
static ReadFaceMap read_native_map;
static BindMaterials bind_native_materials;
static _Thread_local DisplayCopy *building;
static _Thread_local uint8_t *building_render;

/* The final surface pass receives four texture IDs at once. It can run
   after the build callback, so use the retirement-tracked render identity. */
typedef uint64_t (*ReadNormalSet)(uint8_t *,uint64_t *,const uint64_t *);
static ReadNormalSet native_normal_set;
static DisplayCopy *pin_normal_display(uint8_t *render)
{
    unsigned i=0;
    while (i<ARRAYSIZE(retained) && slot_render(i)!=render) ++i;
    if (i==ARRAYSIZE(retained)) return NULL;
    DisplayCopy *latest=NULL;
    AcquireSRWLockShared(&displays_lock);
    for (unsigned j=0;j<ARRAYSIZE(retained);++j) {
        if (slot_render(j)!=render) continue;
        DisplayCopy *candidate=&retained[j].copy;
        if (candidate->actor_generation==actor_generation && (!latest || candidate->published>latest->published))
            latest=candidate;
    }
    if (latest && latest->red_normal_groups) InterlockedIncrement(&CONTAINING_RECORD(latest,RetainedDisplay,copy)->readers);
    else latest=NULL;
    ReleaseSRWLockShared(&displays_lock);
    return latest;
}
static uint64_t read_upper_normal_set(uint8_t *render,uint64_t *out,const uint64_t *keys)
{
    uintptr_t offset=(uintptr_t)keys-(uintptr_t)render-0x1a0;
    if (offset>0x60 || (offset&0x1f) || !render || !out)
        return native_normal_set(render,out,keys);
    unsigned group=(unsigned)(offset/0x20);
    DisplayCopy *pinned=NULL;
    DisplayCopy *copy=building_render==render ? building : NULL;
    if (!copy && InterlockedCompareExchange(&appearance_active,0,0))
        copy=pinned=pin_normal_display(render);
    bool ready=false;
    if (copy && (copy->red_normal_groups&(1u<<group)) && story_ready()) {
        /* Resolve from the same retained banks used by Mandy's other skin
           maps. Commit only a complete set, as the native builder does. */
        typedef uintptr_t (*FindTexture)(unsigned,const uint32_t *,uint64_t,uint8_t);
        uintptr_t textures[4];
        unsigned n=0;
        for (;n<ARRAYSIZE(textures);++n) {
            textures[n]=TITLE(FindTexture,0x4d39f0)(copy->face_bank_list.count,copy->face_banks,mandy_upper_normals[n],1);
            if (!textures[n]) break;
        }
        ready=n==ARRAYSIZE(textures);
        if (ready) {
            typedef uint64_t *(*TextureHandle)(uint64_t *,uintptr_t);
            for (unsigned j=0;j<ARRAYSIZE(textures);++j)
                TITLE(TextureHandle,0x52d1b50)(&out[j],textures[j]);
        }
        LONG bit=1L<<(group+(ready ? 4 : 0));
        if (!(InterlockedOr(&copy->red_normal_reports,bit)&bit)) {
            char line[220];
            snprintf(line,sizeof(line),"[NuanNuan/sequin.normals] group=%u resident=%u/4 applied=%u native=%016llx/%016llx/%016llx/%016llx",
                     group,n,(unsigned)ready,(unsigned long long)keys[0],(unsigned long long)keys[1],
                     (unsigned long long)keys[2],(unsigned long long)keys[3]);
            log_line(line);
        }
    }
    finish_reading_display(pinned);
    return ready ? out[3] : native_normal_set(render,out,keys);
}

static bool uses_mandy_face(uint8_t **sources)
{
    return building && building->face_replaced && sources==building->sources;
}
static uint32_t display_donor_kit(const DisplayCopy *copy,unsigned slot)
{
#ifdef PRICILLA
    return copy->donor_face.kits[slot];
#else
    (void)copy;
    return mandy_kit[slot];
#endif
}
static int display_donor_slot(const DisplayCopy *copy,uint32_t kit)
{
#ifdef PRICILLA
    for (unsigned i=0;kit && i<SlotCount;++i)
        if (copy->donor_face.kits[i]==kit) return (int)i;
    return -1;
#else
    return copy->reverse_face ? catalog_slot(kit) : donor_slot(kit,0);
#endif
}
static void choose_rig(unsigned count,uint8_t **sources,uint32_t *out)
{
    if (!count || !uses_mandy_face(sources)) { read_native_rig(count,sources,out); return; }
    /* Keep the actor's facial performance input. The visible mesh has its
       own four LOD maps, selected independently by choose_face_map. */
    read_native_rig(native_display_source_count(building),sources,out);
    InterlockedExchange((volatile LONG *)&building->input_rig,(LONG)*out);
    /* The title attaches the facial animation resource to one render row.
       A mixed outfit must point it at the actual visible head. */
    uint32_t n=FIELD(uint32_t,building_render,0x1c);
    uint8_t *rows=FIELD(uint8_t *,building_render,0x20);
    uint32_t head_kit=display_donor_kit(building,Head);
#ifndef PRICILLA
    if (building->reverse_face) head_kit=0x144e6ee3u;
#endif
    for (unsigned j=0;head_kit && rows && j<n && n<=MaxParts;++j)
        if (FIELD(uint32_t,rows,j*0x110+0x10)==head_kit) {
            FIELD(uint32_t,building_render,0x380)=j;
            break;
        }
}
static void choose_face_map(unsigned count,uint8_t **sources,uint32_t *out,unsigned index)
{
    if (!count || !uses_mandy_face(sources) || index>=4) {
        read_native_map(count,sources,out,index);
        return;
    }
#ifdef PRICILLA
    if ((building->maps[index]&MAP_MASK)==MAP_MASK) {
#ifdef NPC038
        *out=MAP_MASK;
#else
        read_native_map(count-1,sources,out,index);
#endif
        return;
    }
#endif
    *out=building->maps[index];
}
typedef void *(*ResolveSampler)(unsigned,uint32_t *,uint64_t);
static ResolveSampler native_sampler;
static _Thread_local const SkinBinding *binding_skin;
static uint64_t matching_sampler(uint8_t *old,uint8_t *to,uint64_t key)
{
    if (!old || !to || old==to) return key;
    if (key && FIELD(uint64_t,old,0)==key && FIELD(uint64_t,to,0)) return FIELD(uint64_t,to,0);
    unsigned n=FIELD(uint16_t,old,0x18), m=FIELD(uint16_t,to,0x18);
    uint8_t *a=FIELD(uint8_t *,old,0x10), *b=FIELD(uint8_t *,to,0x10);
    if (n>256 || m>256 || !a || !b) return key;
    for (unsigned i=0;i<n;++i) {
        if (FIELD(uint64_t,a,16*i+8)!=key) continue;
        for (unsigned j=0;j<m;++j)
            if (FIELD(uint32_t,b,16*j)==FIELD(uint32_t,a,16*i) && FIELD(uint64_t,b,16*j+8))
                return FIELD(uint64_t,b,16*j+8);
    }
    return key;
}
static void *resolve_sampler(unsigned n,uint32_t *banks,uint64_t key)
{
    DisplayCopy *copy=building;
    if (binding_skin && copy && banks==copy->face_banks) {
        uint64_t next=matching_sampler(binding_skin->wardrobe,binding_skin->replacement,key);
        if (key==next) next=matching_sampler(binding_skin->previous,binding_skin->replacement,key);
        for (unsigned ch=1;next==key && ch<5 && binding_skin->old_geometry && binding_skin->new_geometry;++ch) {
            unsigned offset=0x10+8*ch;
            next=matching_sampler(FIELD(uint8_t *,binding_skin->old_geometry,offset),
                                  FIELD(uint8_t *,binding_skin->new_geometry,offset),key);
        }
        if (next!=key) {
            void *result=native_sampler(n,banks,next);
            if (result) { InterlockedIncrement(&copy->sampler_changes); return result; }
        }
    }
    return native_sampler(n,banks,key);
}
static bool row_uses_geometry(const uint8_t *row,const uint8_t *geometry)
{
    void *drawable=FIELD(void *,row,0x58);
    return drawable && (drawable==FIELD(void *,geometry,0) || drawable==FIELD(void *,geometry,8));
}
static const SkinBinding *body_binding_for_row(const DisplayCopy *copy,const uint8_t *row)
{
    uint32_t kit=FIELD(uint32_t,row,0x10);
    if (!kit || !copy->body_mask) return NULL;
    const SkinBinding *first=NULL;
    for (unsigned i=0;i<MaxParts;++i) {
        if (copy->body[i].kit!=kit) continue;
        const SkinBinding *skin=&copy->body[i].skin;
        if (row_uses_geometry(row,skin->new_geometry)) return skin;
        if (!first) first=skin;
    }
    return first;
}
static void bind_part(uint8_t *record,void *banks)
{
    const SkinBinding *outer=binding_skin;
    binding_skin=NULL;
    DisplayCopy *copy=building;
    if (copy && banks==copy->view+0x240 && copy->face_bank_list.count) {
        int slot=display_donor_slot(copy,FIELD(uint32_t,record,0x10));
#ifdef PRICILLA
        if (slot>=0 && !(copy->donor_slots&(1u<<slot))) slot=-1;
#endif
        if (copy->face_replaced) {
            binding_skin=body_binding_for_row(copy,record);
            if (!binding_skin && slot==Head) binding_skin=&copy->face_skin;
        }
        if (binding_skin || (slot>=0 && (copy->face_replaced || slot==Hair)))
            banks=&copy->face_bank_list;
    }
    bind_native_materials(record,banks);
    binding_skin=outer;
}
static void build_snapshot(uint8_t *render,uint8_t *ped,DisplayCopy *copy,unsigned flags,uint8_t queued)
{
    DisplayCopy *outer=building;
    uint8_t *outer_render=building_render;
    building_render=render;
    building=copy;
    original_build(render,ped,copy->view,flags,queued);
    building=outer;
    building_render=outer_render;
}

/* A wardrobe selection can precede creation of its drawable. Report the
   installed render row only when the title has supplied at least one LOD. */
static uint32_t bound_hair_kit(uint8_t *render,const DisplayCopy *copy)
{
    if (!render) return 0;
    uint32_t kit=copy->hair_replaced ? display_donor_kit(copy,Hair) : copy->native_hair;
    unsigned count=FIELD(uint32_t,render,0x1c);
    uint8_t *rows=FIELD(uint8_t *,render,0x20);
    uint8_t *drawables=FIELD(uint8_t *,render,0x30);
    if (!kit || count>MaxParts || !rows || !drawables) return 0;
    for (unsigned j=0;j<count;++j) {
        uint8_t *drawable=drawables+(size_t)j*0x50;
        if (FIELD(uint32_t,rows,(size_t)j*0x110+0x10)==kit &&
            (FIELD(void *,drawable,0) || FIELD(void *,drawable,0x18) || FIELD(void *,drawable,0x30))) return kit;
    }
    return 0;
}
/* Deferred skin callbacks may receive the native owner view even when this
   render was built with a private copy. Select the most recent published
   snapshot for this exact render, actor and wardrobe, and pin it until done. */
static DisplayCopy *display_for_skin(uint8_t *render,uint8_t *ped,uint8_t *draw,uint8_t *view)
{
    if (!render || !draw || !view || !InterlockedCompareExchange(&appearance_active,0,0)) return NULL;
    /* Unrelated native renders never need a player lookup or registry lock. */
    unsigned i=0;
    while (i<ARRAYSIZE(retained) && slot_render(i)!=render) ++i;
    if (i==ARRAYSIZE(retained)) return NULL;
    uint32_t handle=active_target_handle();
    DisplayCopy *found=NULL;
    AcquireSRWLockShared(&displays_lock);
    for (unsigned i=0;i<ARRAYSIZE(retained);++i) {
        if (slot_render(i)!=render) continue;
        DisplayCopy *copy=&retained[i].copy;
        if (!copy->face_replaced || (!copy->reverse_face && (!handle || copy->actor_generation!=actor_generation || copy->local_handle!=handle)) ||
            copy->draw!=draw || (ped && (copy->ped!=ped || copy->player_handle!=FIELD(uint32_t,ped,0x9c))) ||
            (view!=copy->view && view!=copy->owner_view)) continue;
        if (view==copy->view || !found || copy->published>found->published) found=copy;
        if (view==copy->view) break;
    }
    if (found) InterlockedIncrement(&CONTAINING_RECORD(found,RetainedDisplay,copy)->readers);
    ReleaseSRWLockShared(&displays_lock);
    return found;
}
/* Deferred material builds lose the initiating thread's local scope. The
   engine keeps the render alive while it dispatches its original callback. */
typedef void (*FinishParts)(uint8_t *,uint8_t *,uint8_t *);
static FinishParts native_finish_parts;
static void finish_parts(uint8_t *render,uint8_t *ped,uint8_t *view)
{
    if (!story_ready()) { native_finish_parts(render,ped,view); return; }
    DisplayCopy *outer=building;
    uint8_t *outer_render=building_render;
    if (outer && building_render==render && outer->view==view) {
        native_finish_parts(render,ped,view);
        return;
    }
    DisplayCopy *copy=display_for_skin(render,ped,ped ? FIELD(uint8_t *,ped,0x28) : NULL,view);
    building=copy;
    building_render=copy ? render : NULL;
    native_finish_parts(render,ped,copy ? copy->view : view);
    building=outer;
    building_render=outer_render;
    finish_reading_display(copy);
}
static unsigned add_bank(uint32_t *list,unsigned n,uint32_t handle)
{
    if (!(handle & 0x1fffffffu)) return n;
    for (unsigned i=0;i<n;++i) if (list[i]==handle) return n;
    list[n]=handle;
    return n+1;
}
#include "skin_layers.h"
#include "presentation.h"

#ifdef PRICILLA
static bool display_makeup_enabled(const DisplayCopy *copy,int slot,bool use_default)
{
    if (slot<Blush || slot>Lipstick) return true;
#ifdef NUANNUAN_FACE
    return !copy->native_makeup && (use_default || nuannuan_face.makeup[slot-Blush].kit);
#else
    (void)copy;
    return use_default;
#endif
}
#endif

#ifdef NUANNUAN_FACE
static unsigned append_makeup_sources(DisplayCopy *copy,DonorFace *face,unsigned native_sources,
                                      unsigned *bank_count,unsigned *face_bank_count)
{
    unsigned count=native_sources+1;
    copy->native_sources=native_sources;
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i) {
        uint8_t *source=face->makeup_sources[i];
        unsigned source_index=native_sources;
        /* Keep borrowed costume dictionaries after the original actor and face. */
        if (source) {
            for (source_index=native_sources;source_index<count;++source_index)
                if (copy->sources[source_index]==source) break;
            if (source_index==count) {
                uint32_t bank=FIELD(uint32_t,source,0x310);
                bool adds_bank=(bank&0x1fffffffu) && !has_layer(copy->banks,*bank_count,bank);
                if (count==ARRAYSIZE(copy->sources) || (adds_bank && *bank_count==MaxViewBanks)) {
                    unsigned slot=Blush+i;
                    face->parts[slot]=(RenderPart){0};
                    face->modifiers[slot]=NULL;
                    face->makeup_sources[i]=NULL;
                    copy->makeup_source[i]=(uint8_t)native_sources;
                    continue;
                }
                copy->sources[count]=source;
                copy->detail[count++]=donor_detail(source);
                *bank_count=add_bank(copy->banks,*bank_count,bank);
                *face_bank_count=add_bank(copy->face_banks,*face_bank_count,bank);
            }
        }
        copy->makeup_source[i]=(uint8_t)source_index;
    }
    return count;
}

static uint8_t copied_part_source(const DisplayCopy *copy,unsigned donor_index,int slot)
{
    return slot>=Blush && slot<=Lipstick ? copy->makeup_source[slot-Blush] : (uint8_t)donor_index;
}

static void report_bound_makeup(const DisplayCopy *copy)
{
    if (copy->native_makeup) return;
    static unsigned logged[NuanNuanMakeupSlots];
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i) {
        NuanNuanMakeupChoice choice=nuannuan_face.makeup[i];
        if (!choice.kit) continue;
        unsigned slot=Blush+i;
        unsigned status=(copy->donor_slots&(1u<<slot)) ? 1 : copy->donor_face.kits[slot] ? 2 : 3;
        if (logged[i]==status) continue;
        logged[i]=status;
        char line[128];
        snprintf(line,sizeof(line),"[NuanNuanFace/makeup.bind] slot=%s kit=%08x status=%s",nuannuan_makeup_keys[i],choice.kit,
                 status==1 ? "submitted" : status==2 ? "render-slot-unavailable" : "native-preserved");
        log_line(line);
    }
}
#endif

#ifdef NUANNUAN_FACE
// Recheck the same hair identity and dependencies as read_donor before
// reusing the donor stream in an outfit preview.
static bool studio_groom_ready(const DonorFace *face)
{
    const RenderPart *p=&face->parts[Hair];
    const uint32_t kit=nuannuan_face.kits[Hair];
    return kit && face->kits[Hair]==kit && p->kit && FIELD(uint32_t,p->kit,0)==kit &&
        p->definition && FIELD(uint32_t,p->definition,0x50)==kit &&
        FIELD(uint32_t,p->definition,0x54)==face_category[Hair] &&
        FIELD(uint32_t,p->definition,0x3c)==nuannuan_face.state &&
        p->geometry && FIELD(void *,p->geometry,0) && p->dependencies &&
        FIELD(void *,p->dependencies,0) && FIELD(uint32_t,p->dependencies,8);
}
#endif

static const char *copy_for_drawing(DisplayCopy *copy, uint8_t *original, uint8_t *donor, const DonorFace *face,
                                    bool red_dress_equipped)
{
    uint32_t sources=FIELD(uint32_t,original,0x8c), parts=FIELD(uint32_t,original,0x98);
    uint32_t modifiers=FIELD(uint32_t,original,0x1fc);
    uint8_t **original_sources=FIELD(uint8_t **,original,0x90);
    uint8_t *lod=FIELD(uint8_t *,original,0x238);
    uint8_t **original_mods=FIELD(uint8_t **,original,0x200);
    if (!sources || sources>MaxSources || FIELD(uint32_t,original,0x234)<sources ||
        !original_sources || !lod || !parts || parts>MaxParts || modifiers>MaxModifiers ||
        (modifiers && !original_mods)) return "衣柜来源、细节或部件数无效";
    memcpy(copy->view,original,sizeof(copy->view));
    memcpy(copy->sources,original_sources,sources*sizeof(*original_sources));
    memcpy(copy->detail,lod,sources);
    for (unsigned i=0;i<sources;++i) if (!copy->sources[i] || copy->detail[i]>3) return "衣柜来源未就绪";
    /* Keep all original ordinals, including the primary wardrobe dictionary. */
    copy->sources[sources]=donor;
    copy->detail[sources]=donor_detail(donor);
    copy->reverse_face=false;
    copy->hair_replaced=false;
    FIELD(uint8_t **,copy->view,0x90)=copy->sources;
    FIELD(uint8_t *,copy->view,0x238)=copy->detail;
    unsigned n=FIELD(uint32_t,original,0x244);
    uint32_t *banks=FIELD(uint32_t *,original,0x248);
    if (n>MaxSources || (n && !banks)) return "衣柜材质引用列表无效";
    uint32_t donor_bank=FIELD(uint32_t,donor,0x310);
    if (n) memcpy(copy->banks,banks,n*sizeof(*banks));
    unsigned native_count=add_bank(copy->banks,n,donor_bank);
    native_count=add_bank(copy->banks,native_count,face->texture_bank);
    unsigned k=add_bank(copy->face_banks,0,face->texture_bank);
    k=add_bank(copy->face_banks,k,donor_bank);
    copy->donor_face=*face;
    face=&copy->donor_face;
    unsigned source_count=sources+1;
#ifdef NUANNUAN_FACE
    copy->native_sources=sources;
    if (!copy->native_makeup)
        source_count=append_makeup_sources(copy,&copy->donor_face,sources,&native_count,&k);
#endif
    FIELD(uint32_t,copy->view,0x88)=FIELD(uint32_t,copy->view,0x8c)=source_count;
    FIELD(uint32_t,copy->view,0x230)=FIELD(uint32_t,copy->view,0x234)=source_count;
    for (unsigned i=0;i<n;++i) k=add_bank(copy->face_banks,k,banks[i]);
    copy->face_bank_list.count=copy->face_bank_list.capacity=k;
    copy->face_bank_list.data=copy->face_banks;
    FIELD(uint32_t *,copy->view,0x248)=copy->banks;
    FIELD(uint32_t,copy->view,0x240)=FIELD(uint32_t,copy->view,0x244)=native_count;
    copy->input_rig=RIG_MASK;
    memcpy(copy->maps,face->maps,sizeof(copy->maps));
#ifdef PRICILLA
    copy->donor_slots=0;
    const bool use_donor_makeup=InterlockedCompareExchange(&valentina_makeup,0,0)!=0;
#ifdef PRICILLA_HAIR_TINTS
    copy->hair_colour_stages=0;
#endif
#endif
    copy->face_replaced=false;
    copy->body_mask=0;
    copy->red_normal_groups=0;
    copy->red_normal_reports=0;
    copy->body_meshes=copy->skin_channels=copy->overlay_removed=copy->overlay_applied=0;
    copy->sampler_changes=0;
    copy->groom_mask=copy->makeup_visited=copy->makeup_tags=copy->makeup_layers=0;
    for (unsigned i=0;i<MaxParts;++i) copy->body[i].kit=0;
    bool present[SlotCount]={0}, mod_present[SlotCount]={0}, group_present[2]={0};
#ifdef PRICILLA
    uint32_t worn_cosmetics[SlotCount]={0};
#else
    unsigned own_makeup=0;
    uint32_t own_kits[3]={0};
#endif
    uint32_t actor_rig=RIG_MASK;
    read_native_rig(sources,original_sources,&actor_rig);
    bool face_ready=!face->waiting && (actor_rig&RIG_MASK)!=RIG_MASK;
#ifdef PRICILLA
    if (!face_ready || !face->skin || !face->kits[Head] || !face->parts[Head].definition ||
        !face->parts[Head].geometry || !face->parts[Head].dependencies ||
        !face->kits[Eyes] || !face->parts[Eyes].definition || !face->parts[Eyes].geometry ||
        !face->parts[Eyes].dependencies)
        return "等待 " DONOR_NAME " 头部、眼部和 Lucia 面部动画资源";
#ifdef NPC038
    if (face->kits[Head]!=npc038_kits[Head] || face->kits[Eyes]!=npc038_kits[Eyes])
        return DONOR_NAME " 头眼套件校验失败";
#endif
#else
    if (!face_ready) return "等待完整的 Mandy 皮肤和角色面部资源";
#endif
    bool head=false;
    copy->native_head=0;
    copy->garment_count=0;
    for (unsigned i=0;i<parts;++i) {
        RenderPart *group=FIELD(RenderPart *,original,0xa0+(i/3)*8);
        if (!group) return "原生预览部件未就绪";
        RenderPart *part=&group[i%3];
        int slot=worn_slot(part);
        if (!part->kit) continue;
        uint32_t kit=FIELD(uint32_t,part->kit,0);
        if (kit==RED_SEQUIN_DRESS || (part->definition && FIELD(uint32_t,part->definition,0x50)==RED_SEQUIN_DRESS))
            red_dress_equipped=true;
        if (slot==Head) copy->native_head=kit;
        if (slot<0 && part->geometry && part->dependencies && !body_slot(kit))
            copy->garments[copy->garment_count++]=kit;
    }
    copy->native_hair=copy->native_look.kit;
    bool use_groom=copy->hair_mode==MandyDefault && copy->native_hair;
#ifdef PRICILLA
#ifdef NUANNUAN_FACE
    use_groom=use_groom && studio_groom_ready(face);
#else
    const RenderPart *groom=&face->parts[Hair];
    use_groom=use_groom && face->kits[Hair] && groom->definition && groom->geometry &&
              groom->dependencies && FIELD(uint32_t,groom->dependencies,8);
#endif
    (void)red_dress_equipped;
#endif
    for (unsigned i=0;i<parts;++i) {
        unsigned group=i/3,index=i%3;
        RenderPart *input=FIELD(RenderPart *,original,0xa0+group*8);
        if (!input || input[index].source>=sources) return "衣柜部件的来源无效";
        RenderPart *out=&copy->groups[group][index];
        *out=input[index];
#ifndef PRICILLA
        /* This upper drawable is shared with Mandy's bare upper body.
           The wardrobe compiler can give it a state-selected normal set. */
        if (red_dress_equipped && !copy->scene_actor && out->kit && out->definition && out->geometry &&
            FIELD(uint32_t,out->kit,0)==0x492eee75u &&
            !FIELD(void *,out->geometry,WardrobeNormalOffset)) {
            uint8_t family=FIELD(uint8_t,original_sources[out->source],0x184);
            typedef uint8_t (*SkinRegion)(uint32_t,bool);
            unsigned region=TITLE(SkinRegion,0x874660)(FIELD(uint32_t,out->definition,0x54),family==1);
            if (region==1 || region==2) {
                unsigned normal_group=(region-1)+(FIELD(uint8_t,out->geometry,0x58) ? 2 : 0);
                copy->red_normal_groups|=1u<<normal_group;
            }
        }
#endif
        int slot=worn_slot(out);
        bool visible = out->geometry && out->dependencies && FIELD(uint32_t,out->dependencies,8);
        head |= slot==Head && visible;
        bool cosmetic=(slot>=BrowColour && slot<=SkinTone);
        bool use=slot>=0;
        if ((slot==Hair || slot==HairColour) && !use_groom) use=false;
#ifdef PRICILLA
        if (cosmetic && out->kit) worn_cosmetics[slot]=FIELD(uint32_t,out->kit,0);
        if (slot==SkinTone) use=false;
        if (!display_makeup_enabled(copy,slot,use_donor_makeup)) use=false;
        if (slot==Eyes || slot==EyeCaps) visible=true;
#else
        /* Makeup Lucia wears from the wardrobe wins; the donor's only fills empty slots. */
        if (slot>=Blush && slot<=Lipstick && out->kit) {
            own_makeup|=1u<<(slot-Blush);
            own_kits[slot-Blush]=FIELD(uint32_t,out->kit,0);
            use=false;
        }
#endif
        if (use && face->parts[slot].definition && (cosmetic || visible)) {
            present[slot]=true;
            *out=face->parts[slot];
#ifdef NUANNUAN_FACE
            out->source=copied_part_source(copy,sources,slot);
#else
            out->source=(uint8_t)sources;
#endif
#ifdef PRICILLA
            copy->donor_slots|=1u<<slot;
#endif
            if (slot==Head) {
                copy->face_skin=(SkinBinding){FIELD(uint8_t *,input[index].geometry,0x10),
                    FIELD(uint8_t *,out->geometry,0x10),face->skin,input[index].geometry,copy->head_geometry};
                memcpy(copy->head_definition,out->definition,sizeof(copy->head_definition));
                out->definition=copy->head_definition;
                memcpy(copy->head_geometry,out->geometry,sizeof(copy->head_geometry));
#ifdef PRICILLA
                copy->skin_channels |= apply_donor_face_surface(copy->head_geometry,face);
#else
                FIELD(uint64_t,copy->head_definition,0x18)=MANDY_SKIN;
                copy->skin_channels |= apply_reference_surface(copy->head_geometry,copy->head_definition,face,0);
#endif
                out->geometry=copy->head_geometry;
                copy->face_replaced=true;
            }
            copy->hair_replaced |= slot==Hair;
        }
        FIELD(RenderPart *,copy->view,0xa0+group*8)=copy->groups[group];
    }
    if (!head || !copy->face_replaced) return "当前绘制记录中没有可替换的 Lucia 面部";
#ifdef PRICILLA
#ifdef NPC038
    const unsigned eye_slots[]={Eyes,EyeCaps,Brows,Lashes,Teeth};
#else
    const unsigned eye_slots[]={Eyes,EyeCaps};
#endif
    for (unsigned i=0;i<ARRAYSIZE(eye_slots) && parts<MaxParts;++i) {
        unsigned slot=eye_slots[i];
        const RenderPart *eye=&face->parts[slot];
        if (present[slot] || !eye->definition || !eye->geometry || !eye->dependencies) continue;
        RenderPart *out=&copy->groups[parts/3][parts%3];
        *out=*eye;
        out->source=(uint8_t)sources;
        copy->donor_slots|=1u<<slot;
        FIELD(RenderPart *,copy->view,0xa0+(parts/3)*8)=copy->groups[parts/3];
        ++parts;
    }
    if (!(copy->donor_slots&(1u<<Eyes)))
        return "当前 Lucia 绘制记录无法容纳 " DONOR_NAME " 眼部；保留原生外观";
#else
    if (copy->face_replaced) {
        if (!set_skin_tone(copy,original)) return "无法复制衣柜肤色属性表";
        for (unsigned i=0;i<parts;++i)
            dress_body(copy,&copy->groups[i/3][i%3],i,face);
    }
#endif
    /* Add genuine material-only parts when the original wardrobe had no slot.
       Keep all physical clothing rows and their original ordinal. */
    for (int slot=BrowColour;slot<=SkinTone;++slot) {
        if (!(slot==HairColour ? copy->hair_replaced : copy->face_replaced)) continue;
        if (present[slot] || !face->parts[slot].definition) continue;
#ifdef PRICILLA
        if (slot==SkinTone || !display_makeup_enabled(copy,slot,use_donor_makeup)) continue;
#else
        if (slot>=Blush && slot<=Lipstick &&
            ((own_makeup&(1u<<(slot-Blush))) || !InterlockedCompareExchange(&valentina_makeup,0,0))) continue;
#endif
        if (parts==MaxParts) break;
        RenderPart *out=&copy->groups[parts/3][parts%3];
        *out=face->parts[slot];
#ifdef NUANNUAN_FACE
        out->source=copied_part_source(copy,sources,slot);
        present[slot]=true;
#else
        out->source=(uint8_t)sources;
#endif
#ifdef PRICILLA
        copy->donor_slots|=1u<<slot;
#endif
        FIELD(RenderPart *,copy->view,0xa0+(parts/3)*8)=copy->groups[parts/3];
        ++parts;
    }
    FIELD(uint32_t,copy->view,0x98)=parts;
#ifdef NUANNUAN_FACE
    unsigned copied_modifiers=0;
#endif
    for (unsigned i=0;i<modifiers;++i) {
        uint8_t *modifier=original_mods[i];
        int slot=modifier ? catalog_slot(FIELD(uint32_t,modifier,0)) : -1;
        if (slot<0 && modifier) slot=donor_slot(FIELD(uint32_t,modifier,0),0);
#ifdef PRICILLA
        if (slot<0 && modifier) {
            uint32_t kit=FIELD(uint32_t,modifier,0);
            for (int i=BrowColour;kit && i<=SkinTone;++i)
                if (kit==worn_cosmetics[i]) { slot=i; break; }
        }
        if (slot==SkinTone || !display_makeup_enabled(copy,slot,use_donor_makeup)) slot=-1;
#ifdef NUANNUAN_FACE
        if (slot>=Blush && slot<=Lipstick && nuannuan_face.makeup[slot-Blush].kit) {
            if (!present[slot]) slot=-1;
            else if (!face->modifiers[slot] || mod_present[slot]) continue;
        }
#endif
#else
        if (slot>=Blush && slot<=Lipstick && (own_makeup&(1u<<(slot-Blush)))) mod_present[slot]=true;
        else
#endif
        if (slot>=BrowColour && slot<=SkinTone && (slot==HairColour ? copy->hair_replaced : copy->face_replaced) && face->modifiers[slot]) {
            modifier=face->modifiers[slot];
            mod_present[slot]=true;
#ifdef NPC038
            copy->donor_slots|=1u<<slot;
#endif
        }
        if (modifier && copy->face_replaced) {
            uint32_t id=FIELD(uint32_t,modifier,0);
            int group=(id==0x3a30a5f3 || id==0xde172cc1) ? 0 :
                      (id==0x0bf1ad68 || id==0x918bb8a2) ? 1 : -1;
            if (group>=0 && face->face_groups[group]) {
                modifier=face->face_groups[group];
                group_present[group]=true;
            }
        }
#ifdef NUANNUAN_FACE
        copy->modifiers[copied_modifiers++]=modifier;
#else
        copy->modifiers[i]=modifier;
#endif
    }
#ifdef NUANNUAN_FACE
    modifiers=copied_modifiers;
#endif
    for (int slot=BrowColour;slot<=SkinTone;++slot) {
#ifdef PRICILLA
        if (slot==SkinTone || !display_makeup_enabled(copy,slot,use_donor_makeup)) continue;
#ifdef NUANNUAN_FACE
        if (slot>=Blush && slot<=Lipstick && nuannuan_face.makeup[slot-Blush].kit && !present[slot]) continue;
#endif
#endif
        if ((slot==HairColour ? copy->hair_replaced : copy->face_replaced) && !mod_present[slot] && face->modifiers[slot]) {
            copy->modifiers[modifiers++]=face->modifiers[slot];
#ifdef NPC038
            copy->donor_slots|=1u<<slot;
#endif
        }
    }
    for (unsigned g=0;g<2;++g)
        if (copy->face_replaced && !group_present[g] && face->face_groups[g])
            copy->modifiers[modifiers++]=face->face_groups[g];
    if (copy->face_replaced && InterlockedCompareExchange(&valentina_extra_mods,0,0))
        for (unsigned g=0;g<2;++g) {
            uint8_t *extra=face->face_extra[g];
            bool worn=false;
            for (unsigned i=0;extra && i<modifiers;++i)
                worn |= copy->modifiers[i] && FIELD(uint32_t,copy->modifiers[i],0)==FIELD(uint32_t,extra,0);
            if (extra && !worn) copy->modifiers[modifiers++]=extra;
        }
    FIELD(uint32_t,copy->view,0x1fc)=modifiers;
    FIELD(uint8_t **,copy->view,0x200)=copy->modifiers;
    FIELD(uint32_t,copy->view,0x1f8)=modifiers;
    if (copy->face_replaced) {
        static uint64_t logged_mods;
        uint64_t key=modifiers;
        char list[600];
        size_t k=0;
        list[0]=0;
        for (unsigned i=0;i<modifiers;++i) {
            uint32_t id=copy->modifiers[i] ? FIELD(uint32_t,copy->modifiers[i],0) : 0;
            key=mix_wardrobe(key,id);
            if (k+10<sizeof(list)) k+=(size_t)snprintf(list+k,sizeof(list)-k,"%08x ",id);
        }
        if (key!=logged_mods) {
            logged_mods=key;
            char line[700];
            snprintf(line,sizeof(line),"[" DONOR_NAME "/lucia.modifiers] count=%u groups=%u/%u extra=%u/%u kits=%s",
                     modifiers,face->face_groups[0]!=NULL,face->face_groups[1]!=NULL,
                     face->face_extra[0]!=NULL,face->face_extra[1]!=NULL,list);
            log_line(line);
        }
    }
#ifndef PRICILLA
    if (copy->face_replaced) {
        static unsigned logged_state=~0u;
        static uint32_t logged_kits[3];
        unsigned state=own_makeup|(unsigned)InterlockedCompareExchange(&valentina_makeup,0,0)<<3|
                       (unsigned)InterlockedCompareExchange(&valentina_face_tags,0,0)<<4;
        if (state!=logged_state || memcmp(own_kits,logged_kits,sizeof(own_kits))) {
            logged_state=state;
            memcpy(logged_kits,own_kits,sizeof(own_kits));
            char line[260];
            snprintf(line,sizeof(line),"[NuanNuan/makeup] 露西亚自选 腮红=%08x 眼影=%08x 口红=%08x 瓦伦蒂娜默认妆(PageDown)=%s 面部标签(End)=%s",
                     own_kits[0],own_kits[1],own_kits[2],(state>>3)&1u ? "开" : "关",(state>>4)&1u ? "开" : "关");
            log_line(line);
        }
    }
#endif
#ifdef NPC038
    copy->tone_fallback=copy_npc038_tone(copy);
#endif
    if (copy->face_replaced) prepare_makeup(copy);
    return NULL;
}

#include "story_hair.h"
#if defined(FACE_CORE) && !defined(STUDIO_CORE)
static uint8_t *(*face_core_owner)(uint32_t);
#endif
#if !defined(PRICILLA) || defined(PRICILLA_VALENTINA_BODY)
#include "body_profile.h"
#if defined(PRICILLA) && defined(PRICILLA_VALENTINA_BODY)
#include "lucia_muscle.h"
#include "lucia_shape_snapshot.h"
#endif
#endif
#include "shop_preview.h"
#include "nicole_probe.h"
#ifndef PRICILLA
#include "reverse_nicole.h"
#endif

enum { UpperChannelCount=5, AllUpperChannels=(1u<<UpperChannelCount)-1 };
static void capture_upper_surface(RenderDetails *details,const DisplayCopy *copy,const uint8_t *row)
{
    if (!(copy->body_mask&1u)) return;
    const SkinBinding *skin=body_binding_for_row(copy,row);
    if (!skin || skin->replacement!=copy->donor_face.upper) return;
    uint8_t *native_normal=FIELD(uint8_t *,skin->old_geometry,WardrobeNormalOffset);
    uint8_t *render_normal=FIELD(uint8_t *,row,0x60+8*SkinNormalChannel);
    if (render_normal==native_normal) ++details->wardrobe_normal_rows;
    if (render_normal) ++details->direct_upper_normals;
    if (details->upper_rows<ARRAYSIZE(details->upper_kits)) {
        unsigned i=details->upper_rows;
        details->upper_kits[i]=FIELD(uint32_t,row,0x10);
        details->wardrobe_normals[i]=native_normal ? FIELD(uint64_t,native_normal,0) : 0;
        details->upper_sampler_slots[i]=FIELD(uint32_t,row,0xa4);
    }
    if (row_uses_geometry(row,skin->new_geometry)) ++details->wardrobe_upper_rows;
    unsigned channels=0;
    for (unsigned ch=0;ch<UpperChannelCount;++ch) {
        uint8_t *expected=ch==SkinNormalChannel ? native_normal : copy->donor_face.surface[UpperSkinZone][ch];
        if (FIELD(uint8_t *,row,0x60+8*ch)==expected) channels|=1u<<ch;
    }
    details->upper_channels=details->upper_rows ? details->upper_channels&channels : channels;
    ++details->upper_rows;
}

/* The build callback owns a live render. Copy only its diagnostics out of the
   callback; by the time redraw returns the title may already have retired it. */
static void capture_render_details(RenderDetails *details,uint8_t *render,DisplayCopy *copy)
{
    details->hair_kit=bound_hair_kit(render,copy);
#if defined(PRICILLA) && defined(PRICILLA_VALENTINA_BODY) && !defined(NPC038)
    if (copy->hair_replaced && details->hair_kit==pricilla_hair_kit) {
        LONG stages=InterlockedCompareExchange(&copy->hair_colour_stages,0,0);
        if (!(stages&(CardTintApplied|StrandTintApplied))) {
            static volatile LONG reported;
            LONG mask=1L<<(stages&(CardTintSeen|StrandTintSeen));
            if (!(InterlockedOr(&reported,mask)&mask)) {
                char line[144];
                snprintf(line,sizeof(line),"[NuanNuan/hair.colour] hairKit=9e2dd625 stage=snapshot cardSeen=%u strandSeen=%u status=not-applied-at-build-return",
                         (unsigned)((stages&CardTintSeen)!=0),(unsigned)((stages&StrandTintSeen)!=0));
                log_line(line);
            }
        }
    }
#endif
    const DonorFace *face=&copy->donor_face;
    if (face->waiting) return;
    details->actual_head=UINT32_MAX;
    details->rig=FIELD(uint16_t,render,0xd8);
    details->rig_row=FIELD(uint32_t,render,0x380);
    for (unsigned i=0;i<3;++i) details->mesh_handles[i]=MAP_MASK;
    unsigned count=FIELD(uint32_t,render,0x1c);
    uint8_t *rows=FIELD(uint8_t *,render,0x20);
    uint8_t *drawables=FIELD(uint8_t *,render,0x30);
    for (unsigned j=0;rows && count<=MaxParts && j<count;++j) {
        uint8_t *row=rows+(size_t)j*0x110;
        capture_upper_surface(details,copy,row);
        uint8_t *skin=FIELD(uint8_t *,row,0x60);
        if (face->upper && skin==face->upper) details->body_materials|=1;
        if (face->lower && skin==face->lower) details->body_materials|=2;
#ifdef NPC038
        if (FIELD(uint32_t,row,0x10)==face->kits[Eyes] && FIELD(uint32_t,row,0x1c)==face_category[Eyes] && drawables) {
            const uint8_t *d=drawables+j*0x50;
            if (FIELD(void *,d,0) || FIELD(void *,d,0x18) || FIELD(void *,d,0x30))
                details->eyes_kit=face->kits[Eyes];
        }
#endif
        if (FIELD(uint32_t,row,0x10)!=display_donor_kit(copy,Head)) continue;
        details->actual_head=j;
        memcpy(details->mesh_handles,row+0x28,sizeof(details->mesh_handles));
        if (drawables) {
            uint8_t *d=drawables+j*0x50;
            unsigned lod=FIELD(void *,d,0x30) ? 2 : FIELD(void *,d,0x18) ? 1 : 0;
            details->mesh=FIELD(void *,d,lod*0x18)!=NULL;
            details->donor_mesh=details->mesh && from_donor_head(&face->parts[Head],details->mesh_handles[lod]);
        }
        details->record=true;
        details->material=skin==face->skin;
    }
}

static void observe_build(uint8_t *render,uint8_t *ped,uint8_t *view,unsigned flags,unsigned char queued)
{
    if (!story_ready()) { original_build(render,ped,view,flags,queued); return; }
    DrawScope *scope=draw_scope;
    if (scope && !scope->used && scope->ped==ped && (scope->original==view || scope->display->copy.view==view)) {
        /* The mod requests this extra build on the title thread with all donor
           assets ready. Complete the component conversion on this call. Later
           game-owned callbacks keep their original long-lived wardrobe view. */
        scope->used=true;
        hold_banks(&scope->display->copy);
        publish_display(scope->display,render);
        build_snapshot(render,ped,&scope->display->copy,flags,queued);
        capture_render_details(&scope->details,render,&scope->display->copy);
#ifdef NPC038
        scope->render=render;
#endif
        return;
    }
    if (!building && render && ped && view) {
#if defined(NPC038) && !defined(NUANNUAN_FACE)
        if (!scope && ped_model(ped)==PricillaSkinModel) {
            uint8_t *owner=current_owner(ped);
            if (owner && view==owner+WardrobeViewOffset && InterlockedCompareExchange(&appearance_active,0,0))
                observe_pricilla_native_skin(view);
            original_build(render,ped,view,flags,queued);
            return;
        }
#endif
#ifdef STUDIO_CORE
        if (DONOR_MODEL && ped_model(ped)==DONOR_MODEL) {
#else
        if (ped_model(ped)==DONOR_MODEL) {
#endif
            capture_nicole_view(view);
#ifdef PRICILLA
            original_build(render,ped,view,flags,queued);
            return;
#else
            if (InterlockedCompareExchange(&appearance_active,0,0) && reverse_build(render,ped,view,flags,queued)) return;
#endif
        }
        uint8_t *viewer=local_ped();
        bool jason=ped_model(viewer)==JASON_MODEL;
#if defined(PRICILLA_VALENTINA_BODY)
        if (InterlockedCompareExchange(&body_enabled,0,0) && body_actor(ped,view)) {
            uint8_t *owner=current_owner(ped);
            if (owner && view==owner+WardrobeViewOffset) remember_body_actor(ped);
        }
#elif !defined(PRICILLA)
        if (InterlockedCompareExchange(&body_enabled,0,0) && body_actor(ped,view))
            remember_body_actor(ped);
#endif
        if (!scope && (jason || ped_model(ped)==LUCIA_MODEL)) remember_npc_lucia(ped,view);
        if (InterlockedCompareExchange(&appearance_active,0,0)) {
            uint8_t *target=jason ? NULL : lucia_player(viewer);
            uint32_t target_handle=jason ? (uint32_t)InterlockedCompareExchange(&active_npc_handle,0,0) :
                                           target ? FIELD(uint32_t,target,0x9c) : 0;
            if (jason && ped!=viewer && target_handle && FIELD(uint32_t,ped,0x9c)==target_handle) target=ped;
            bool actor=target_handle && ped!=viewer && ped!=target &&
                (verified_scene_actor(ped,view) || (jason && story_playing() && npc_lucia_identity(ped,view)));
            if (target_handle && (ped==target || actor || (!jason && ped_model(ped)==LUCIA_MODEL))) {
                /* For a separate cinematic actor use only the anchor's handle.
                   Its render callback owns ped, never the other actor. */
                if (build_wardrobe_view(render,ped,view,target,target_handle,actor,flags,queued)) return;
                if (ped==target) InterlockedExchange(&needs_draw,1);
            }
        }
    }
    original_build(render,ped,view,flags,queued);
}

static uint8_t *current_owner(uint8_t *ped)
{
#ifdef FACE_CORE
    uint8_t *component=face_core_owner(FIELD(uint32_t,ped,0x9c));
#else
    typedef uint8_t *(*AppearanceOf)(uint32_t);
    uint8_t *component=TITLE(AppearanceOf,0x50a16e0)(FIELD(uint32_t,ped,0x9c));
#endif
    if (!component) return NULL;
    uint8_t *owner=component;
    if ((FIELD(uintptr_t,owner,8) & ~(uintptr_t)15) != (uintptr_t)ped) return NULL;
    return owner;
}
typedef void (*FinishWardrobeRefresh)(uint8_t *,uint8_t *,unsigned);
static FinishWardrobeRefresh finish_wardrobe_refresh;
typedef void (*RefreshEquippedWardrobe)(uint8_t *owner,unsigned rebuild);
static RefreshEquippedWardrobe refresh_equipped_wardrobe;

static bool redraw(uint8_t *owner)
{
    typedef void (*Refresh)(uint8_t *,uint8_t *,uint8_t *,uint8_t);
    uint8_t *ped=(uint8_t *)(FIELD(uintptr_t,owner,8) & ~(uintptr_t)15);
    uint8_t *draw=FIELD(uint8_t *,ped,0x28);
    if (!draw || !FIELD(uint32_t,owner,0x160)) return false;
    uint8_t *vtable=FIELD(uint8_t *,draw,0);
    Refresh refresh=vtable ? FIELD(Refresh,vtable,0x1a8) : NULL;
    if (!refresh) return false;
    /* A cold wardrobe needs the normal owner's refresh entry. observe_build
       selects the Mandy snapshot before the game builds the actual render. */
    uint8_t *view=draw_scope && !draw_scope->refresh_from_owner ? draw_scope->display->copy.view : owner+0xc8;
    refresh(draw,ped,view,1);

    /* The title's wardrobe refresh also updates the ped's face after
       replacing its render object. Run that step for our private view too. */
    if (FIELD(uint8_t *,ped,0x28)==draw && FIELD(uint8_t *,draw,0x150)) {
        finish_wardrobe_refresh(draw,ped,1);
        if (draw_scope && draw_scope->used)
            log_line("[NuanNuan/face.refresh] 已执行游戏原生的面部刷新。");
        return true;
    }
    return false;
}
#ifdef FACE_CORE
/* A one-frame loss of the player clears the usual generation and display
   cache. Native retirement, not this cache, tells us whether the very same
   render still exists. Compare identities only. Never follow a saved game
   pointer. A reused handle, new view, different draw or retired render must
   not trigger a refresh. Only the serialized input job writes restored[]. */
static bool restore_core_display(uint8_t *ped,uint32_t handle,uint8_t *draw,uint8_t *owner)
{
    static LONG64 restored[DisplaySlots];
    LONG64 pending[DisplaySlots]={0};
    uint8_t *render=FIELD(uint8_t *,draw,0x150);
    if (!handle || !render || render==RETIRED_RENDER) return false;
    bool match=false;
    AcquireSRWLockShared(&displays_lock);
    for (unsigned i=0;i<DisplaySlots;++i) {
        if (slot_render(i)!=render) continue;
        const DisplayCopy *copy=&retained[i].copy;
        if (copy->ped!=ped || copy->draw!=draw || copy->owner_view!=owner+0xc8 ||
            copy->player_handle!=handle || copy->local_handle!=handle ||
            !copy->published || restored[i]==copy->published) continue;
        pending[i]=copy->published;
        match=true;
    }
    ReleaseSRWLockShared(&displays_lock);
    /* The native callback can reenter the renderer. Do not hold the lock or
       acknowledge newer publications arriving during this redraw. */
    if (!match || FIELD(uint8_t *,ped,0x28)!=draw || FIELD(uint8_t *,draw,0x150)!=render ||
        FIELD(uint32_t,ped,0x9c)!=handle || current_owner(ped)!=owner || !redraw(owner)) return false;
    for (unsigned i=0;i<DisplaySlots;++i) if (pending[i]) restored[i]=pending[i];
    return true;
}
#endif
/* A window can open while Mandy is still streaming. Queue only an owned
   wardrobe handle. Re-resolve it on the title thread before refreshing. */
static void refresh_shops(bool enabled,uint8_t *player)
{
    static ULONGLONG next;
    ULONGLONG now=GetTickCount64();
    if (now<next) return;
    next=now+300;
    for (unsigned i=0;i<ARRAYSIZE(shops);++i) {
        AcquireSRWLockExclusive(&shops_lock);
        ShopWardrobe shop=shops[i];
        bool ready=enabled && player && displayed && previous_ped==player;
#ifdef NUANNUAN_FACE
        bool palette_pending=ready && (now<shop.palette_retry_until || now<shop.hair_retry_until);
        bool refresh=shop.ped && ((ready && (!shop.applied || palette_pending)) || ((!enabled || !player) && shop.applied));
        if ((refresh && !palette_pending) || (shop.ped && !shop.applied && !palette_pending && now-shop.touched>30000))
            shops[i]=(ShopWardrobe){0};
#else
        bool refresh=shop.ped && ((ready && !shop.applied) || ((!enabled || !player) && shop.applied));
        if (refresh || (shop.ped && !shop.applied && now-shop.touched>30000)) shops[i]=(ShopWardrobe){0};
#endif
        ReleaseSRWLockExclusive(&shops_lock);
        if (!refresh) continue;
#ifdef STUDIO_CORE
        uint8_t *owner=face_core_owner(shop.handle);
#else
        uint8_t *owner=TITLE(uint8_t *(*)(uint32_t),0x50a16e0)(shop.handle);
#endif
        if (!owner || owner+0xc8!=shop.view ||
            (FIELD(uintptr_t,owner,8)&~(uintptr_t)15)!=(uintptr_t)shop.ped) continue;
        uint8_t *ped=shop.ped;
        if (ped==player || FIELD(uint32_t,ped,0x9c)!=shop.handle || FIELD(uint8_t *,ped,0x28)!=shop.draw ||
            !shop.draw || !FIELD(uint8_t *,shop.draw,0x150)) continue;
        uint8_t *model=FIELD(uint8_t *,ped,0x20);
        bool actor=verified_scene_actor(ped,shop.view) ||
            (ped_model(local_ped())==JASON_MODEL && story_playing() && npc_lucia_identity(ped,shop.view));
        if (!model || (FIELD(uint64_t,model,0x60)!=LUCIA_MODEL && !actor)) continue;
        if (FIELD(uint8_t,shop.view,0x288)) {
#ifdef NUANNUAN_FACE
            if (palette_pending) continue;
#endif
            remember_shop(ped,shop.view,shop.applied);
            continue;
        }
        if (ready && ped_model(local_ped())==JASON_MODEL && !actor) continue;
        if (ready && !actor) {
            bool matched=false;
            AcquireSRWLockShared(&displays_lock);
            for (unsigned j=0;j<PlayerSlots && !matched;++j) {
                DisplayCopy *a=&retained[j].copy;
                void *render=slot_render(j);
                if (render && render!=RETIRED_RENDER && a->actor_generation==actor_generation &&
                    a->ped==player && a->local_handle==FIELD(uint32_t,player,0x9c) && a->face_replaced)
                    matched=preview_of(a,shop.view);
            }
            ReleaseSRWLockShared(&displays_lock);
            if (!matched) continue;
        }
        retrying_shop=true;
        redraw(owner);
        retrying_shop=false;
    }
}
static bool looks_in_use(void)
{
    for (size_t i=0;i<ARRAYSIZE(retained);++i) if (slot_render(i)) return true;
    return false;
}
#ifdef NUANNUAN_FACE
static bool nuannuan_face_female_route(const uint8_t *source,uint8_t *view)
{
    /* These model/head identities are separately recorded female donors.
       Their catalog family and Lucia's native wardrobe dictionary can differ. */
    if (studio_pricilla_template() ||
        (DONOR_MODEL==UINT64_C(0x8050969beb47098f) && npc038_kits[Head]==0xa392aad2u) ||
        (DONOR_MODEL==UINT64_C(0xa91c77914ab32d95) && npc038_kits[Head]==0xedd4ee2eu)) return true;

    unsigned source_count=FIELD(uint32_t,view,0x8c), part_count=FIELD(uint32_t,view,0x98);
    uint8_t **sources=FIELD(uint8_t **,view,0x90);
    unsigned family=FIELD(uint8_t,source,0x184);
    if (!sources || !source_count || source_count>MaxSources || !part_count ||
        part_count>MaxParts || family>7) return false;
    for (unsigned i=0;i<part_count;++i) {
        RenderPart *group=FIELD(RenderPart *,view,0xa0+(i/3)*8);
        if (!group) return false;
        const RenderPart *head=&group[i%3];
        if (!head->definition || !head->kit || !head->geometry || !head->dependencies ||
            FIELD(uint32_t,head->definition,0x54)!=face_category[Head]) continue;
        if (head->source>=source_count || !sources[head->source] ||
            FIELD(uint8_t,sources[head->source],0x184)!=family) return false;
        return true;
    }
    return false;
}
#endif
static uint8_t last_detail=0xff;
static ULONGLONG next_draw, face_retry;
static unsigned face_failures;
static enum HairMode last_hair_mode;
enum { InitialSkinSettleMs=500, MaxInitialSkinPasses=3 };
typedef struct {
    ULONGLONG due;
    uint64_t texture_signature;
    unsigned passes;
    bool owner_missed, wardrobe_refreshed;
} InitialSkinRefresh;
#ifdef FACE_CORE
static void update_appearance(BOOL enabled)
#else
static void update_appearance(uint8_t *state)
#endif
{
    static bool renew_stream;
#ifdef NUANNUAN_FACE
    static uint32_t last_studio_tone;
#endif
    static bool was_companion, reported_npc_face;
    static PersonalSelection personal;
    static enum StoryWardrobe last_outfit=OutfitUnknown;
    static bool last_scripted;
    static InitialSkinRefresh initial_skin;
#ifndef PRICILLA
    reverse_tick(GetTickCount64());
#endif
    update_scene_identity();
#ifndef FACE_CORE
    BOOL enabled=state && FIELD(uint8_t,state,0x9c)==1;
#endif
    uint8_t *viewer=local_ped();
    if (!viewer) personal=(PersonalSelection){0};
    bool jason=ped_model(viewer)==JASON_MODEL;
    bool camera=cinematic_camera();
    LONG scene=(LONG)current_scene_id();
    if (!jason) InterlockedExchange64(&observed_scene_lucia,0);
    SecondarySample secondary_now=current_secondary(jason_viewer_handle(viewer),GetTickCount());
    uint8_t *ped=jason ? find_npc_lucia(viewer,secondary_now,camera || scene) : lucia_player(viewer);
#ifdef PRICILLA
    if (ped_model(ped)==DONOR_MODEL) ped=NULL;
#endif
    bool companion=jason && ped;
    uint32_t handle=ped ? FIELD(uint32_t,ped,0x9c) : 0;
    static CompanionWatch watch;
    ULONGLONG now=GetTickCount64();
    uint8_t *owner=ped ? current_owner(ped) : NULL;
    if (ped && owner && !jason) remember_npc_lucia(ped,owner+0xc8);
    uint8_t *draw=ped ? FIELD(uint8_t *,ped,0x28) : NULL;
    bool new_player=ped!=previous_ped || handle!=previous_handle || companion!=was_companion;
    unsigned refresh=companion_refresh(&watch,enabled && companion,new_player,secondary_now.revision,
                                       camera,scene,owner,draw,now);
    bool transitioned=refresh==CompanionHandoff;
    if (refresh) {
#if !defined(PRICILLA) || defined(PRICILLA_VALENTINA_BODY)
        invalidate_body(handle);
#endif
        InterlockedExchange(&needs_draw,1);
    }
#if defined(PRICILLA_VALENTINA_BODY)
    bool body_on=enabled && InterlockedCompareExchange(&valentina_body_on,0,0);
    InterlockedExchangePointer((void *volatile *)&pricilla_body_target,body_on ? ped : NULL);
    if (body_on && owner && body_actor(ped,owner+WardrobeViewOffset)) remember_body_actor(ped);
    update_body_actors(body_on);
#ifdef PRICILLA
    bool player_shape=ped && ped==viewer && ped_model(ped)==LUCIA_MODEL;
    bool muscle_on=body_on && ped && owner && (ped_model(ped)==LUCIA_MODEL ||
        (verified_scene_actor(ped,owner+WardrobeViewOffset) && npc_lucia_identity(ped,owner+WardrobeViewOffset)));
    update_lucia_muscle(ped,owner,handle,muscle_on,player_shape && !camera && !scene,now);
    poll_lucia_shape_snapshot(player_shape ? ped : NULL,owner,handle,body_on,now);
#endif
#elif defined(VALENTINA_BODY)
    {
        set_body_selection((1u<<BodyItemCount)-1,false);
        bool body_on=enabled && InterlockedCompareExchange(&valentina_body_on,0,0);
        /* Actors are otherwise only tracked from a native wardrobe build,
           which does not happen when the switch is turned on after spawning. */
        if (body_on && ped) remember_body_actor(ped);
        update_body_actors(body_on);
    }
#elif !defined(PRICILLA)
    /* Nicole test build: the body profile items are cs_mandy's, so the body
       shape stays off and Lucia keeps her own build. */
    update_body_actors(false);
#endif
#ifdef NUANNUAN_FACE
    /* The optional face donor must not gate the independent body controls. */
    enabled=enabled && DONOR_MODEL!=0;
#endif
    if (!enabled || transitioned) reported_npc_face=false;
    if (new_player || transitioned || !enabled) initial_skin=(InitialSkinRefresh){0};
    if (transitioned) {
        face_retry=0;
        face_failures=0;
        next_draw=0;
        char line[160];
        snprintf(line,sizeof(line),"[NuanNuan/secondary.target] viewer=%08x native=%08x target=%08x source=%s revision=%u scene=%08lx",
            secondary_now.viewer,secondary_now.handle,handle,handle==secondary_now.handle ? "secondary" : "scene",
            secondary_now.revision,(unsigned long)scene);
        log_line(line);
    }
    if (new_player) {
#ifdef NUANNUAN_FACE
        drop_previous_native_makeup(handle);
        last_studio_tone=0;
#endif
        InterlockedExchange(&appearance_active,0);
        InterlockedIncrement(&actor_generation);
        InterlockedExchange(&active_npc_handle,0);
        was_companion=companion;
        reported_npc_face=false;
        if (companion) {
            char line[128];
            snprintf(line,sizeof(line),"[NuanNuan/npc.lucia] Jason viewpoint, Lucia NPC handle=%08x model=%016llx",handle,(unsigned long long)ped_model(ped));
            log_line(line);
        }
        if (previous_ped) renew_stream=true;
        AcquireSRWLockExclusive(&shops_lock);
        memset(shops,0,sizeof(shops));
        ReleaseSRWLockExclusive(&shops_lock);
        hair_history=(HairHistory){0};
        previous_ped=ped;
        previous_handle=handle;
        previous_render=NULL;
        previous_source=NULL;
        previous_display=NULL;
        displayed=FALSE;
        next_draw=0;
        last_detail=0xff;
        face_retry=0;
        face_failures=0;
    }
    RetainedDisplay *available=collect_displays();
    if (renew_stream && !looks_in_use()) {
        end_stream();
#ifdef NUANNUAN_FACE
        publish_makeup_sources(NULL);
        retire_nuannuan_makeup(false,&nuannuan_makeup_engine);
#endif
        previous_source=NULL;
        renew_stream=false;
    }
#ifdef NICOLE_PROBE
    /* Diagnostic build: never install a replacement view. */
    InterlockedExchange(&active_npc_handle,0);
    InterlockedExchange(&appearance_active,0);
#else
    InterlockedExchange(&active_npc_handle,enabled && companion ? (LONG)handle : 0);
    InterlockedExchange(&appearance_active,enabled && ped);
#endif
    refresh_shops(enabled,ped);
    if ((!enabled || !ped) && !looks_in_use() && (stream.word || stream.retry)) end_stream();
#ifdef NUANNUAN_FACE
    if (!enabled || !ped) publish_makeup_sources(NULL);
    retire_nuannuan_makeup(enabled && ped,&nuannuan_makeup_engine);
#endif
#if defined(NPC038) && !defined(NUANNUAN_FACE)
    if ((!enabled || !ped) && (pricilla_tone_stream.model_word || pricilla_tone_stream.look.kit)) {
        release_pricilla_tone_look();
        pricilla_tone_stream.searched=false;
    } else if (pricilla_tone_stream.hold_until && now>=pricilla_tone_stream.hold_until) {
        release_pricilla_tone_look();
    }
#endif
#ifdef FACE_CORE
    if (!enabled && !looks_in_use()) {
        displayed=FALSE;
        step_log(Inactive,"disabled","外观替换已暂停");
#else
    if (!enabled && !displayed) {
        step_log(Inactive,"disabled","菜单开关已关闭");
#endif
        return;
    }
    if (!ped) {
        uint8_t *player=FIELD(uint8_t *,appearance_game,0xab56e38);
        uint8_t *model=player ? FIELD(uint8_t *,player,0x20) : NULL;
        if (!model) step_log(AwaitPlayer,"player.wait","等待玩家角色");
        else if (jason) step_log(AwaitPlayer,"npc.wait","等待 Lucia 身份 owner；viewer=%08x secondary=%08x world=%08lx sceneActor=%016llx camera=%u scene=%08lx",
            FIELD(uint32_t,viewer,0x9c),secondary_now.handle,(unsigned long)InterlockedCompareExchange(&observed_world_lucia,0,0),
            (unsigned long long)InterlockedCompareExchange64(&observed_scene_lucia,0,0),camera,(unsigned long)scene);
        else step_log(OtherPlayer,"player.skip","当前角色=%016llx，跳过头发与面部替换",
                      (unsigned long long)FIELD(uint64_t,model,0x60));
        return;
    }
    if (!draw || !FIELD(uint8_t *,draw,0x150)) {
        initial_skin=(InitialSkinRefresh){0};
        step_log(AwaitDraw,"player.render","已识别 Lucia，等待玩家渲染对象 handle=%08x",handle);
        return;
    }
    uint8_t *source=enabled ? get_donor(now) : NULL;
    if (enabled && !source) { previous_source=NULL; return; }
#ifdef NICOLE_PROBE
    if (source) {
        uint8_t mask=FIELD(uint8_t,source,0x39)&15;
        if (mask!=15) step_log(LoadPreset,"probe.detail","等待 " DONOR_NAME " 最高细节 mask=%02x",mask);
        if (mask==15 || now>=stream.expiry) nicole_probe_dump(source);
    }
    return;
#endif
    if (!owner) {
        step_log(AwaitComponent,"wardrobe.owner","等待 Lucia 玩家自己的衣柜组件 handle=%08x",handle);
        return;
    }
    uint8_t *view=owner+0xc8;
    if (FIELD(uint8_t,view,0x288) || !FIELD(uint32_t,view,0x98)) {
        step_log(AwaitSelection,"wardrobe.selection","等待原生换装完成 busy=%u parts=%u",
                 FIELD(uint8_t,view,0x288),FIELD(uint32_t,view,0x98));
        return;
    }
    if (!enabled) {
#ifdef FACE_CORE
        /* Keep the restore pending through a busy wardrobe or transient
           missing render. Never write a saved selection into a new owner. */
        if (!restore_core_display(ped,handle,draw,owner)) return;
        log_line("[" CORE_NAME "/restore] native wardrobe refresh submitted");
#else
        redraw(owner);
#endif
        displayed=FALSE;
        previous_render=NULL;
        previous_source=NULL;
        next_draw=0;
        return;
    }
    uint64_t current_key;
    if (!wardrobe_key(view,&current_key)) {
        step_log(ReadSelection,"wardrobe.read","Lucia 衣柜数据尚未就绪 parts=%u modifiers=%u",
                 FIELD(uint32_t,view,0x98),FIELD(uint32_t,view,0x1fc));
        return;
    }
    if (now<next_draw) return;
    next_draw=now+250;
    HairLook worn=read_hair(view);
    enum StoryWardrobe outfit=current_story_wardrobe();
    bool scripted=story_playing() || worn.state==0xc9da2588u;
    bool personal_outfit=outfit==OutfitPersonal && !scripted;
    enum HairMode mode=companion ? PlayerHair : player_hair_mode(ped,worn);
    if (outfit==OutfitStory || (companion && scripted)) mode=StoryHair;
    PersonalSelection wearing=outfit_selection(view,worn,mode);
    if (!companion && personal_outfit && wearing.count) personal=wearing;
    bool matches_personal=same_personal_outfit(personal,wearing);
    if (companion && personal_outfit && matches_personal) mode=personal.hair_mode;
    mode=valentina_hair_mode(mode);
    if (companion && (outfit!=last_outfit || scripted!=last_scripted)) {
        initial_skin=(InitialSkinRefresh){0};
        InterlockedExchange(&needs_draw,1);
    }
    last_outfit=outfit;
    last_scripted=scripted;
    unsigned level=donor_detail(source);
    DonorFace face={0};
    if (!read_donor(source,&face)) {
        step_log(ReadParts,"parts.read",
                 "route=%s kit=%08x 头部=%s 头发=%s ops=%u refs=%u defs=%u geometryBuckets=%u dependencyBuckets=%u",
                 stream_route_name(),stream.look.kit,part_status(&face,Head),part_status(&face,Hair),
                 FIELD(uint32_t,source,0x350),FIELD(uint32_t,source,0x18c),FIELD(uint32_t,source,0x274),
                 FIELD(uint32_t,source,0x1a8),FIELD(uint32_t,source,0x1b8));
#ifdef NPC038
        if (!level && (!face.seen[Head] || !face.seen[Eyes])) {
            reject_ready_npc038_look(now);
            return;
        }
#endif
        retry_stalled_look(now);
        return;
    }
#ifdef NUANNUAN_FACE
    if (!nuannuan_face_female_route(source,view)) {
        step_log(ReadParts,"parts.family","供体家族未通过 Lucia 头部来源适配校验 model=%016llx family=%u",
                 (unsigned long long)DONOR_MODEL,(unsigned)FIELD(uint8_t,source,0x184));
        if (!level) reject_ready_npc038_look(now);
        else retry_stalled_look(now);
        return;
    }
#endif
    face.red_dress_equipped=hair_history.red_dress_equipped;
    resolve_face(&face,source,view);
#ifdef PRICILLA
    if (face.waiting) {
        step_log(ReadParts,"face.wait","%s；保留原生外观。skin=%016llx rig=%08x textures=%u/%u lod=%u",
                 face.waiting,(unsigned long long)face.defined_skin,face.rig,face.texture_hits,face.texture_count,level);
        retry_stalled_look(now);
        return;
    }
#ifdef NPC038
    if (!npc038_accept_candidate(&face)) {
        step_log(ReadParts,"parts.optional",DONOR_NAME " 头眼和材质已核验，正在匹配同预设的部件 mask=%04x",
                 npc038_matched_slots(&face));
        if (!level) reject_ready_npc038_look(now);
        else retry_stalled_look(now);
        return;
    }
#if !defined(STYLIST)
    face.skin_tone=verified_npc038_tone(&face);
#endif
#ifndef NUANNUAN_FACE
    choose_pricilla_skin(now,source,&face);
#else
    choose_studio_tone(&face,now);
    merge_nuannuan_makeup(&face,now);
    publish_makeup_sources(&face);
#endif
#endif
#endif
    uint64_t face_key=mix_wardrobe(face.defined_skin,face.rig);
    face_key=mix_wardrobe(face_key,(uintptr_t)face.skin);
    face_key=mix_wardrobe(face_key,(uintptr_t)face.waiting);
    face_key=mix_wardrobe(face_key,face.texture_hits);
    face_key=mix_wardrobe(face_key,face.texture_signature);
    face_key=mix_wardrobe(face_key,stream.skin_bank);
    face_key=mix_wardrobe(face_key,hair_history.red_dress_equipped);
#ifdef NPC038
    face_key=mix_wardrobe(face_key,face.skin_tone);
    face_key=mix_wardrobe(face_key,face.skin_tone_origin);
#endif
    for (unsigned slot=0;slot<SlotCount;++slot) {
#ifdef PRICILLA
        face_key=mix_wardrobe(face_key,face.kits[slot]);
#endif
        face_key=mix_wardrobe(face_key,(uintptr_t)face.parts[slot].definition);
        face_key=mix_wardrobe(face_key,(uintptr_t)face.parts[slot].geometry);
        face_key=mix_wardrobe(face_key,(uintptr_t)face.modifiers[slot]);
    }
#ifdef NUANNUAN_FACE
    if (face.skin_tone) {
        face_key=mix_wardrobe(face_key,FIELD(uint32_t,view,0x208));
        face_key=mix_wardrobe(face_key,FIELD(uint32_t,view,0x20c));
        face_key=mix_wardrobe(face_key,FIELD(uintptr_t,view,0x210));
    }
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i)
        face_key=mix_wardrobe(face_key,(uintptr_t)face.makeup_sources[i]);
    const bool native_makeup=native_makeup_for(handle);
    face_key=mix_wardrobe(face_key,native_makeup);
    face_key=mix_wardrobe(face_key,worn.kit);
    face_key=mix_wardrobe(face_key,studio_groom_ready(&face));
#endif
    face_key=mix_wardrobe(face_key,FIELD(uint32_t,source,0x310));
    for (unsigned j=0;j<2;++j) face_key=mix_wardrobe(face_key,(uintptr_t)face.body[j].geometry);
    for (unsigned z=0;z<3;++z)
        for (unsigned ch=0;ch<5;++ch) face_key=mix_wardrobe(face_key,(uintptr_t)face.surface[z][ch]);
    for (unsigned j=0;j<2;++j) face_key=mix_wardrobe(face_key,(uintptr_t)face.face_groups[j]);
    for (unsigned j=0;j<2;++j) face_key=mix_wardrobe(face_key,(uintptr_t)face.face_extra[j]);
    for (unsigned j=0;j<4;++j) face_key=mix_wardrobe(face_key,face.maps[j]);
#ifndef PRICILLA
    if (face.waiting)
        step_log(ReadParts,"face.wait","%s；等待完整皮肤后重新提交。来源底色=%016llx rig=%08x 已驻留纹理=%u/%u 请求组=%08x lod=%u",
                 face.waiting,(unsigned long long)face.defined_skin,face.rig,face.texture_hits,face.texture_count,stream.skin_bank,level);
#endif
    uint32_t actor_rig=RIG_MASK;
    unsigned own_sources=FIELD(uint32_t,view,0x8c);
    uint8_t **own_list=FIELD(uint8_t **,view,0x90);
    if (own_list && own_sources<=MaxSources) {
        bool valid=true;
        for (unsigned j=0;j<own_sources;++j) if (!own_list[j]) valid=false;
        if (valid) read_native_rig(own_sources,own_list,&actor_rig);
    }
    face_key=mix_wardrobe(face_key,actor_rig);
    if ((actor_rig&RIG_MASK)==RIG_MASK && !face.waiting)
        step_log(ReadParts,"actor.face.wait","等待 Lucia 自己的面部动画资源 handle=%08x",handle);
    bool first_skin_draw=!initial_skin.due && !initial_skin.passes;
    if (initial_skin.due && (face.texture_signature!=initial_skin.texture_signature ||
        face_key!=last_face_key || current_key!=last_wardrobe_key || level!=last_detail)) {
        initial_skin.texture_signature=face.texture_signature;
        initial_skin.due=now+InitialSkinSettleMs;
    }
    bool settle_skin=initial_skin.due && now>=initial_skin.due;
    if (!first_skin_draw && !settle_skin && displayed && !InterlockedCompareExchange(&needs_draw,0,0) &&
        previous_display && slot_render(previous_display-retained)==previous_render &&
        previous_render==FIELD(uint8_t *,draw,0x150) && previous_source==source &&
        last_hair_mode==mode && last_wardrobe_key==current_key && last_detail==level && last_face_key==face_key && (!face_retry || now<face_retry)) return;
    if (!available) {
        step_log(RetireDraw,"render.busy","等待旧渲染对象释放");
        return;
    }
    available->copy.native_look=worn;
    available->copy.hair_mode=mode;
    available->copy.scene_actor=ped_model(ped)!=LUCIA_MODEL;
    available->copy.input_rig=RIG_MASK;
#ifdef NUANNUAN_FACE
    available->copy.native_makeup=native_makeup;
#endif
    const char *why=copy_for_drawing(&available->copy,view,source,&face,hair_history.red_dress_equipped);
    if (why) {
        step_log(MatchSelection,"wardrobe.match","%s sources=%u parts=%u modifiers=%u",why,
                 FIELD(uint32_t,view,0x8c),FIELD(uint32_t,view,0x98),FIELD(uint32_t,view,0x1fc));
        return;
    }
    available->copy.actor_generation=actor_generation;
    available->copy.ped=ped;
    available->copy.draw=draw;
    available->copy.local_handle=available->copy.player_handle=handle;
    available->copy.owner_view=view;
    available->copy.wardrobe=current_key;
    if (!displayed || face_key!=last_face_key || current_key!=last_wardrobe_key) {
        face_retry=0;
        face_failures=0;
    }
    const bool report=!displayed || settle_skin || mode!=last_hair_mode || face_key!=last_face_key || current_key!=last_wardrobe_key || level!=last_detail || face_retry;
    /* A free-outfit companion can be created with a freshly built wardrobe.
       Ask its own equipped component to refresh using the game's saved items.
       Story outfits and script-controlled hair keep the actor's supplied view. */
    bool needs_wardrobe=settle_skin && !initial_skin.wardrobe_refreshed &&
        (companion ? personal_outfit && !matches_personal && has_lucia_inventory(handle) :
                     (outfit!=OutfitStory && !scripted && !available->copy.scene_actor && (available->copy.body_mask&1u)));
    bool full_refresh=false;
    if (needs_wardrobe) {
        /* The final stage requires the equipment component of this exact ped.
           It may be absent on a cinematic copy or during a save transition. */
        uint8_t *component=TITLE(uint8_t *(*)(uint32_t),0x4e726b0)(handle);
        full_refresh=component && (FIELD(uintptr_t,component,8)&~(uintptr_t)15)==(uintptr_t)ped;
    }
    DrawScope scope={.ped=ped,.original=view,.display=available,
        .refresh_from_owner=(first_skin_draw || settle_skin) && !initial_skin.owner_missed && !initial_skin.wardrobe_refreshed};
    if (settle_skin) {
        ++initial_skin.passes;
        initial_skin.due=initial_skin.passes<MaxInitialSkinPasses ? now+(InitialSkinSettleMs<<initial_skin.passes) : 0;
    }
    InterlockedExchange(&needs_draw,0);
    draw_scope=&scope;
    if (full_refresh) {
        /* This entry owns both the normal redraw and the remaining equipped
           outfit updates. observe_build substitutes the prepared Mandy view. */
        refresh_equipped_wardrobe(owner,1);
        initial_skin.wardrobe_refreshed=true;
        /* A real outfit change is followed by the normal Mandy redraw from the
           new selection. Re-read that selection on the next settled pass. */
        initial_skin.due=now+InitialSkinSettleMs;
    } else redraw(owner);
    draw_scope=NULL;
    if (!scope.used) {
        if (scope.refresh_from_owner) initial_skin.owner_missed=true;
        InterlockedExchange(&needs_draw,1);
        step_log(SubmitDraw,"render.callback","已匹配头发与面部，重绘未进入 Lucia 的绘制回调 handle=%08x",handle);
        next_draw=now+(scope.refresh_from_owner ? 250 : 2000);
        return;
    }
#ifdef NUANNUAN_FACE
    report_bound_makeup(&available->copy);
    uint32_t submitted_studio_tone=effective_studio_tone(&available->copy);
    if (last_studio_tone!=submitted_studio_tone) refresh_studio_palette_shops(now);
    if (displayed && last_hair_mode!=mode) refresh_studio_hair_shops(now);
    last_studio_tone=submitted_studio_tone;
#endif
    if (first_skin_draw) {
        initial_skin.texture_signature=face.texture_signature;
        initial_skin.due=now+InitialSkinSettleMs;
    }
    if (companion && (first_skin_draw || settle_skin || full_refresh)) {
        char line[220];
        snprintf(line,sizeof(line),"[NuanNuan/npc.wardrobe] outfit=%s cinematicOrScriptHair=%u hairKit=%08x dye=%08x previousPlayerOutfit=%s equippedRefresh=%u",
                 outfit==OutfitStory ? "story" : outfit==OutfitPersonal ? "personal" : "unknown",
                 (unsigned)scripted,worn.kit,worn.colour,personal.count ? (matches_personal ? "match" : "different") : "unavailable",(unsigned)full_refresh);
        log_line(line);
    }
    if (companion && !reported_npc_face &&
#ifdef NPC038
        scope.details.eyes_kit==npc038_kits[Eyes] &&
#endif
        companion_face_bound(available->copy.face_replaced,scope.details.donor_mesh,scope.details.material)) {
        char line[128];
        snprintf(line,sizeof(line),"[NuanNuan/npc.applied] Lucia NPC handle=%08x " DONOR_NAME " head mesh and skin bound",handle);
        log_line(line);
        reported_npc_face=true;
    }
    if (settle_skin) {
        const RenderDetails *details=&scope.details;
        bool upper_ready=!(available->copy.body_mask&1u) ||
                         (details->upper_rows && details->upper_channels==AllUpperChannels);
        bool ready=upper_ready && !full_refresh && !needs_wardrobe;
        if (ready) initial_skin.due=0;
        char message[192];
        snprintf(message,sizeof(message),"[NuanNuan/initial.skin] pass=%u upperRequested=%u upperRows=%u upperChannels=%02x equippedWardrobeRefresh=%u next=%s",
                 initial_skin.passes,available->copy.body_mask&1u,details->upper_rows,details->upper_channels,
                 (unsigned)initial_skin.wardrobe_refreshed,full_refresh ? "bind-equipped" : ready ? "done" : initial_skin.due ? "retry" : "limit");
        log_line(message);
    }
    if (report) {
#ifdef NPC038
        char line[512],tone[208];
        describe_npc038_tone(&available->copy,scope.render,tone,sizeof(tone));
        snprintf(line,sizeof(line),"[" DONOR_NAME "/look] preset=%08x variant=%08x headKit=%08x eyesKit=%08x hairKit=%08x selectedSlots=%04x skin=%016llx wardrobe=%016llx"
#ifdef STYLIST
                 " makeupPreset=%08x/%08x/%08x"
#endif
                 "%s",
                 stream.preset_name,stream.npc038.items[stream.npc038.cursor].variant,scope.details.donor_mesh ? face.kits[Head] : 0,
                 scope.details.eyes_kit,scope.details.hair_kit,available->copy.donor_slots,
                 (unsigned long long)face.defined_skin,(unsigned long long)current_key,
#ifdef STYLIST
                 face.kits[Blush],face.kits[EyeShadow],face.kits[Lipstick],
#endif
                 tone);
        log_line(line);
#elif defined(PRICILLA)
        char line[240];
        snprintf(line,sizeof(line),"[NuanNuan/look] headKit=%08x eyesKit=%08x hairKit=%08x hair=%s skin=%016llx wardrobe=%016llx",
                 face.kits[Head],face.kits[Eyes],scope.details.hair_kit,available->copy.hair_replaced ? "Pricilla" : "Lucia",
                 (unsigned long long)face.defined_skin,(unsigned long long)current_key);
        log_line(line);
#else
        char detail[224];
        snprintf(detail,sizeof(detail),"[NuanNuan/sequin.outfit] item=6970846a equipped=%u upperGroups=%x",
                 (unsigned)hair_history.red_dress_equipped,available->copy.red_normal_groups);
        log_line(detail);
        snprintf(detail,sizeof(detail),"[NuanNuan/wardrobe.surface] hairKit=%08x renderKit=%08x hair=%s bodyMeshes=%x materialChannels=%04x overlayRemoved=%u mandyLayers=%u skin=cs_mandy upperKits=%08x/%08x wardrobeUpperMeshes=%u/%u",
                 available->copy.native_hair,scope.details.hair_kit,
                 available->copy.hair_replaced ? "Mandy" : "wardrobe",available->copy.body_meshes,
                 available->copy.skin_channels,available->copy.overlay_removed,available->copy.overlay_applied,
                 scope.details.upper_kits[0],scope.details.upper_kits[1],scope.details.wardrobe_upper_rows,scope.details.upper_rows);
        log_line(detail);
        if (scope.details.upper_rows) {
            snprintf(detail,sizeof(detail),"[NuanNuan/upper.material] wardrobeKey=%016llx sourceNormal=%016llx/%016llx wardrobeNormals=%u/%u directNormals=%u variantTextures=%u/%u renderParamCount=%u/%u",
                     (unsigned long long)current_key,(unsigned long long)scope.details.wardrobe_normals[0],
                     (unsigned long long)scope.details.wardrobe_normals[1],
                     scope.details.wardrobe_normal_rows,scope.details.upper_rows,scope.details.direct_upper_normals,
                     face.variant_hits,face.variant_count,
                     scope.details.upper_sampler_slots[0],scope.details.upper_sampler_slots[1]);
            log_line(detail);
        }
        snprintf(detail,sizeof(detail),"[NuanNuan/story.look] hair=%s kit=%08x dye=%08x state=%08x camera=%u scene=%08lx actorRig=%08x meshRig=%08x",
                 hair_modes[mode],worn.kit,worn.colour,worn.state,cinematic_camera(),(unsigned long)InterlockedCompareExchange(&story_scene,0,0),
                 available->copy.input_rig,face.rig);
        log_line(detail);
#endif
    }
    if (displayed && current_key!=last_wardrobe_key)
        log_line("[NuanNuan/wardrobe.changed] 已按 Lucia 当前的原生衣柜选择重新提交外观。");
    stream.used=true;
    displayed=TRUE;
    previous_source=source;
    previous_render=FIELD(uint8_t *,draw,0x150);
    previous_display=available;
    last_hair_mode=mode;
    last_wardrobe_key=current_key;
    last_detail=(uint8_t)level;
    last_face_key=face_key;
    if (!face.waiting) {
        const RenderDetails *details=&scope.details;
        bool pending=(companion && !companion_face_bound(available->copy.face_replaced,details->donor_mesh,details->material)) ||
#ifdef NPC038
            details->eyes_kit!=npc038_kits[Eyes] ||
#endif
            (available->copy.face_replaced && (!details->record || !details->material || !details->mesh ||
             (FIELD(uint8_t,ped,0x30)==3 && details->rig==0xffffu)));
        if (pending) {
            if (face_failures<5) ++face_failures;
            face_retry=now+(1000u<<face_failures);
        } else face_retry=0;
        if (!report && !pending) return;
        char line[400];
#ifdef PRICILLA
        snprintf(line,sizeof(line),"[" DONOR_NAME "/face.bind] row=%u mesh=%u donorMesh=%u skin=%u rig=%04x textures=%u/%u lod=%u retry=%u",
                 details->actual_head,details->mesh,details->donor_mesh,details->material,details->rig,
                 face.texture_hits,face.texture_count,level,pending);
        log_line(line);
#else
        snprintf(line,sizeof(line),"[NuanNuan/face.bind] Mandy头部记录=%u 底色匹配=%u skin=%016llx 已驻留纹理=%u/%u rig=%08x renderRig=%04x bank=%08x 请求组=%08x 脸部资源槽=%08x/%08x/%08x/%08x 头发=%u lod=%u 待重绘=%u",
                 details->record,details->material,(unsigned long long)MANDY_SKIN,face.texture_hits,face.texture_count,face.rig,details->rig,
                 FIELD(uint32_t,source,0x310),stream.skin_bank,face.maps[0],face.maps[1],face.maps[2],face.maps[3],available->copy.hair_replaced,level,pending);
        log_line(line);
        snprintf(line,sizeof(line),"[NuanNuan/look.layers] headTarget=head_fr1_cau_150_y_full headRow=%u rigRow=%u drawable=%u donorMesh=%u lodHandles=%08x/%08x/%08x skinTone=%08x bodyRequested=%x bodyBound=%x donorUpperMesh=%u remappedSamplers=%ld groomApplied=%02lx hairColourTarget=%08x makeupVisited=%lx makeupTags=%lx makeupLayers=%lx",
                 details->actual_head,details->rig_row,details->mesh,details->donor_mesh,details->mesh_handles[0],details->mesh_handles[1],details->mesh_handles[2],MANDY_TONE,
                 available->copy.body_mask,details->body_materials,available->copy.body_meshes&1u,(long)available->copy.sampler_changes,(unsigned long)available->copy.groom_mask,MANDY_HAIR_COLOUR,
                 (unsigned long)available->copy.makeup_visited,(unsigned long)available->copy.makeup_tags,(unsigned long)available->copy.makeup_layers);
        log_line(line);
#endif
    }
}


#ifndef FACE_CORE
/* The input payload can hand its timer to another thread during a load. Keep
   one owner for the poll's player slots, streaming requests and state. */
void mandy_appearance_poll(uint8_t *state)
{
    static volatile LONG polling;
    if (InterlockedCompareExchange(&polling,1,0)) return;
    update_appearance(state);
    InterlockedExchange(&polling,0);
}
#endif

typedef struct {
    uint8_t *base;
    DWORD rva;
    const uint8_t *signature;
    size_t length;
    void *handler;
    void **original;
    const char *name;
} MandyHook;

static void log_hook_error(const char *phase,const char *name,DWORD rva,MH_STATUS status)
{
    char line[256];
    snprintf(line,sizeof(line),"[NuanNuan/loader.%s] %s RVA=0x%lx status=%s (%u)",
             phase,name,(unsigned long)rva,MH_StatusToString(status),(unsigned)status);
    log_line(line);
}

static bool matches_entry(uint8_t *base,DWORD image_size,DWORD rva,
                          const uint8_t *signature,size_t length,const char *name)
{
    if (!image_readable(base,image_size,rva,length)) {
        log_hook_error("unreadable",name,rva,MH_ERROR_UNSUPPORTED_FUNCTION);
        return false;
    }
    if (!memcmp(base+rva,signature,length)) return true;
    size_t i=0;
    while (i<length && base[rva+i]==signature[i]) ++i;
    char line[224];
    snprintf(line,sizeof(line),"[NuanNuan/loader.signature] %s RVA=0x%lx offset=%u expected=%02x actual=%02x",
             name,(unsigned long)rva,(unsigned)i,(unsigned)signature[i],(unsigned)base[rva+i]);
    log_line(line);
    return false;
}

#ifdef NUANNUAN_FACE
static void set_studio_tone_layout(uint8_t *game,DWORD size)
{
    static const uint8_t model_default[]={0x56,0x57,0x48,0x83,0xec,0x28,0x48,0x89,0xd0,0x4c,0x89,0xc7};
    studio_pricilla_default_ready=studio_pricilla_template() &&
        matches_entry(game,size,0x27aa9e0,model_default,sizeof(model_default),"Pricilla model default outfit");
    static const uint8_t registry[]={0x44,0x8b,0x0d,0xd1,0x7b,0x21,0x08,0x45,0x85,0xc9,0x74,0x45,0x4c,0x8b,0x15,0xbd,0x7b,0x21,0x08};
    studio_tone_registry_ready=matches_entry(game,size,0x27be610,registry,sizeof(registry),"native skin registry");
    log_line(studio_tone_registry_ready ? "[NuanNuanFace/palette.ready] registry=1 default=player-native" :
                                         "[NuanNuanFace/palette.ready] registry=0 default=player-native");
}
#elif defined(NPC038)
static void set_pricilla_tone_layout(uint8_t *game,DWORD size)
{
    static const uint8_t registry[]={0x44,0x8b,0x0d,0xd1,0x7b,0x21,0x08,0x45,0x85,0xc9,0x74,0x45,0x4c,0x8b,0x15,0xbd,0x7b,0x21,0x08};
    static const uint8_t lookup[]={0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x28};
    static const uint8_t property_key[]={0x39,0x39,0x75,0x06,0x83,0x79,0x0c,0x00,0x75,0x0b,0x8b,0x50};
    static const uint8_t model_default[]={0x56,0x57,0x48,0x83,0xec,0x28,0x48,0x89,0xd0,0x4c,0x89,0xc7};
    pricilla_tone_registry_ready=matches_entry(game,size,0x27be610,registry,sizeof(registry),"native skin registry");
    if (matches_entry(game,size,0x874560,lookup,sizeof(lookup),"native kit property lookup") &&
        matches_entry(game,size,0x8745e1,property_key,sizeof(property_key),"native kit property key"))
        pricilla_read_kit_tone=TITLE(ReadKitTone,0x874560);
    pricilla_default_ready=matches_entry(game,size,0x27aa9e0,model_default,sizeof(model_default),"Pricilla model default outfit");
    char line[160];
    snprintf(line,sizeof(line),"[" DONOR_NAME "/pricilla.tone] registry=%u modelDefault=%u kitLookup=%u brightness=disabled",
             pricilla_tone_registry_ready,pricilla_default_ready,pricilla_read_kit_tone!=NULL);
    log_line(line);
}
#endif

#ifdef STUDIO_CORE
#include "makeup_guard.h"
#endif
static MH_STATUS register_hooks(const MandyHook *list,size_t count,uint8_t *game,
                                DWORD game_size,DWORD payload_size,bool detail)
{
    for (size_t i=0;i<count;++i) {
        const MandyHook *site=&list[i];
        DWORD size=site->base==game ? game_size : payload_size;
        MH_STATUS status=MH_ERROR_UNSUPPORTED_FUNCTION;
        if (matches_entry(site->base,size,site->rva,site->signature,site->length,site->name)) {
            status=MH_CreateHook(site->base+site->rva,site->handler,site->original);
        }
        if (status==MH_OK) continue;
        log_hook_error(detail ? "detail.skipped" : "core.failed",site->name,site->rva,status);
        if (!detail) return status;
    }
    return MH_OK;
}

#ifdef FACE_CORE
static MH_STATUS create_appearance_hooks(uint8_t *game)
#else
static MH_STATUS create_appearance_hooks(uint8_t *game, HMODULE payload)
#endif
{
#if !defined(PRICILLA) || defined(PRICILLA_VALENTINA_BODY)
    static const uint8_t body_apply_entry[]={0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0xb8,0xb8,0x58,0,0};
    static const uint8_t body_clear_entry[]={0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xec,0x88,0,0,0};
    static const uint8_t rig_group_entry[]={0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x83,0xec,0x18};
#endif
    static const uint8_t release_entry[]={
        0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x53,0x48,0x83,0xec,0x28,
        0xf0,0xff,0x09,0x75,0x6d,0x31,0xc0,0x86,0x81,0xac,0x03,0,0,0x48,0x89,0xce
    };
    static const uint8_t retire_entry[]={
        0x66,0xc7,0x86,0xa0,0x03,0,0,0,0,0xc6,0x86,0xa3,0x03,0,0,0x03,0x48,0x83,0xc4,0x28
    };
#ifndef FACE_CORE
    static const uint8_t rule_entry[]={0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x81,0xec};
    static const uint8_t timer_entry[]={0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x58};
#endif
    static const uint8_t build_entry[]={0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x28};
#ifndef FACE_CORE
    static const uint8_t player_gate[]={0x48,0x8b,0x05,0xa5,0x79,0x04,0,0x48,0x8b,0xa8,0x38,0x6e,0xb5,0x0a,0x48,0x85,0xed,0x0f,0x84,0xaf,0x02,0,0};
    static const uint8_t nearby[]={0x48,0x8b,0xbc,0x24,0xc8,0,0,0,0x4c,0x8b,0xb4,0x24,0xd0,0};
    static const uint8_t redirect_entry[]={0x56,0x53,0x45,0x31,0xc9,0x48,0x85,0xc9,0x0f,0x84};
#endif
    static const uint8_t rig_entry[]={0x85,0xc9,0x74,0x2c,0x89,0xc8};
    static const uint8_t map_entry[]={0x85,0xc9,0x74,0x31,0x89,0xc8};
    static const uint8_t bind_entry[]={0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x55,0x53};
    static const uint8_t deco_entry[]={0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53};
    static const uint8_t item_entry[]={0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x20};
    static const uint8_t tag_entry[]={0x41,0x57,0x41,0x56,0x56,0x57,0x55,0x53,0x48,0x83,0xec,0x28};
    static const uint8_t shape_entry[]={0x85,0xc9,0x74,0x27,0x89,0xc9};
#if !defined(NPC038) || defined(NUANNUAN_FACE)
    static const uint8_t colour_entry[]={0x56,0x57,0x48,0x83,0xec,0x48};
#endif
#ifdef FACE_CORE
    const DWORD payload_size=0;
    const IMAGE_NT_HEADERS64 *nt;
#else
    static const uint8_t redirect_frame[]={0x78,0x01,0,0}, swap_frame[]={0xc8,0x01,0,0}, dress_frame[]={0xb8,0,0,0};
    uint8_t *base=(uint8_t *)payload;
    const IMAGE_NT_HEADERS64 *nt=(const void *)(base+((const IMAGE_DOS_HEADER *)base)->e_lfanew);
    DWORD payload_size=nt->OptionalHeader.SizeOfImage;
#endif
    nt=(const void *)(game+((const IMAGE_DOS_HEADER *)game)->e_lfanew);
    DWORD game_size=nt->OptionalHeader.SizeOfImage;
#ifdef STUDIO_CORE
    enum GuardLayout layout=guard_layout(game,game_size,false);
    if (layout==StoryUnsupported) return MH_ERROR_UNSUPPORTED_FUNCTION;
#endif
    if (!matches_entry(game,game_size,0xb7d030,release_entry,sizeof(release_entry),"native render release"))
        return MH_ERROR_UNSUPPORTED_FUNCTION;
#ifdef FACE_CORE
    /* current_owner() uses this even when the body module is absent. */
    static const uint8_t owner_entry[]={0x89,0xc8,0x25,0,0,0x3e,0,0x3d,0,0,0x06,0,0x75,0x34};
    if (!matches_entry(game,game_size,0x50a16e0,owner_entry,sizeof(owner_entry),"wardrobe owner") ||
        !matches_entry(game,game_size,GAME_INPUT_RVA,game_input_signature,sizeof(game_input_signature),"game input"))
        return MH_ERROR_UNSUPPORTED_FUNCTION;
    face_core_owner=(void *)(game+0x50a16e0);
#else
    if (!matches_entry(base,payload_size,0x5e90,redirect_frame,sizeof(redirect_frame),"redirect frame") ||
        !matches_entry(base,payload_size,0x75b6,swap_frame,sizeof(swap_frame),"swap frame") ||
        !matches_entry(base,payload_size,0x6c64,dress_frame,sizeof(dress_frame),"dress frame") ||
        !matches_entry(base,payload_size,0x792a,nearby,sizeof(nearby),"skip player destination"))
        return MH_ERROR_UNSUPPORTED_FUNCTION;
#endif
    appearance_game=game;
#ifdef NUANNUAN_FACE
    set_studio_tone_layout(game,game_size);
#elif defined(NPC038)
    set_pricilla_tone_layout(game,game_size);
#endif
#ifdef PRICILLA
#if !defined(NPC038) || defined(NUANNUAN_FACE)
    static const uint8_t strand_colour_entry[]={0x85,0xc9,0x74,0x35,0x44,0x8b,0x05,0xdd,0xb8,0x36,0x07,0x45,0x85,0xc0};
    if (matches_entry(game,game_size,0x874610,strand_colour_entry,sizeof(strand_colour_entry),"native strand colour table"))
        native_strand_colour=TITLE(StrandColour,0x874610);
    else
        native_strand_colour=NULL;
#endif
#ifdef PRICILLA_VALENTINA_BODY
    static const uint8_t muscle_entity_entry[]={0x48,0x83,0xec,0x28,0xe8,0x17,0,0,0,0x48,0x85,0xc0,0x74,0x09,0x48,0x8b};
    static const uint8_t muscle_owner_entry[]={0x89,0xc8,0x25,0,0,0x3e,0,0x3d,0,0,0x06,0,0x75,0x34};
    static const uint8_t muscle_store_branch[]={0x80,0xb9,0xe8,0,0,0,1,0x75,0x3a,0x80,0xb9,0xe9,0,0,0,1};
    static const uint8_t muscle_frame_entry[]={0x56,0x57,0x48,0x83,0xec,0x28,0x44,0x89,0xc8,0x44,0x8b,0x4c,0x24,0x60};
    static const uint8_t muscle_frame_write[]={0x0f,0xb7,0x4c,0x8f,0x0a,0xc5,0xfa,0x11,0x04,0x8e};
    bool muscle_layout=matches_entry(game,game_size,0x4d9fa40,muscle_entity_entry,sizeof(muscle_entity_entry),"Lucia muscle entity") &&
        matches_entry(game,game_size,0x50a16e0,muscle_owner_entry,sizeof(muscle_owner_entry),"Lucia muscle owner") &&
        matches_entry(game,game_size,0x4f9532c,muscle_store_branch,sizeof(muscle_store_branch),"Lucia visual muscle store") &&
        matches_entry(game,game_size,0xf9df0,muscle_frame_entry,sizeof(muscle_frame_entry),"Lucia visual muscle frame") &&
        matches_entry(game,game_size,0xf9e31,muscle_frame_write,sizeof(muscle_frame_write),"Lucia visual muscle slot");
    native_muscle_entity=muscle_layout ? TITLE(MuscleEntity,0x4d9fa40) : NULL;
    native_muscle_owner=muscle_layout ? TITLE(MuscleEntity,0x50a16e0) : NULL;
    log_line(muscle_layout ? "[NuanNuan/body.muscle] revision=scene-shape-3 ready=1" :
                             "[NuanNuan/body.muscle] revision=scene-shape-3 ready=0");

#endif
#if defined(PRICILLA_HAIR_TINTS) && (!defined(NPC038) || defined(NUANNUAN_FACE))
    static const uint8_t card_publish[]={0x83,0xf9,0xff,0x74,0x18,0xc1,0xe1,0x09,0x41,0xb8,0,0x02,0,0};
    static const uint8_t card_caller[]={0x48,0x8d,0x94,0x24,0x80,0x07,0,0,0x89,0xc1,0x41,0x89,0x85,0x70,0x03,0,0,
                                        0xe8,0xef,0x2f,0xff,0xff};
    bool card_layout=matches_entry(game,game_size,0x27bd3eb,card_caller,sizeof(card_caller),"Pricilla final card tint caller");
    native_lod_colour=matches_entry(game,game_size,0x2bd01a0,colour_entry,sizeof(colour_entry),"Pricilla native tint")
                      ? TITLE(LodColour,0x2bd01a0) : NULL;
#endif
#endif
#ifndef FACE_CORE
    static const uint8_t entity_resolver_entry[]={0x56,0x48,0x83,0xec,0x20,0xe8,0x56,0x71,0x0e,0,
        0x48,0x85,0xc0,0x74,0x1e,0x48,0x89,0xc6,0x48,0x8b,0,0xba,0x14,0x96,0x38,0xb1};
    if (matches_entry(game,game_size,0x350170,entity_resolver_entry,sizeof(entity_resolver_entry),"script entity resolver"))
        resolve_script_entity=(ResolveEntity)(void *)(game+0x350170);
#endif
    static const uint8_t director0[]={0x48,0x8b,0x05,0x69,0xcc,0xa4,4,0xc3};
    static const uint8_t director1[]={0x48,0x8b,0x05,0x61,0xcc,0xa4,4,0xc3};
    static const uint8_t director2[]={0x48,0x8b,0x05,0xa9,0xb2,0x3c,9,0xc3};
    static const uint8_t inv[]={0x48,0x83,0xec,0x28,0xe8,0x17,0,0,0,0x48,0x85,0xc0};
    static const uint8_t finish_entry[]={0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53};
    static const uint8_t normal_set_entry[]={0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x28,0x4c,0x89,0xc3,0x4d,0x8b,0x00};
    static const uint8_t wardrobe_finish[]={0x55,0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x10,0x48,0x8d,0x6c,0x24,0x10};
    static const uint8_t equipped_refresh[]={0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x28,0x83,0xb9,0x60,0x01,0,0,0,0x74,0x68};
    static const uint8_t equipped_tail[]={0x84,0xdb,0x74,0x2c,0x48,0x89,0xf1,0xe8,0x7a,0x02,0,0,0x48,0x89,0xf1,0xe8,0xc2,0x08,0,0};
    static const uint8_t face_update[]={0xe8,0x1e,0x8b,0x62,0x01};
    if (!matches_entry(game,game_size,0x1182d30,equipped_refresh,sizeof(equipped_refresh),"equipped wardrobe refresh") ||
        !matches_entry(game,game_size,0x1182d7a,equipped_tail,sizeof(equipped_tail),"equipped wardrobe finalization") ||
        !matches_entry(game,game_size,0x1182dc0,wardrobe_finish,sizeof(wardrobe_finish),"wardrobe refresh completion") ||
        !matches_entry(game,game_size,0x1182ebd,face_update,sizeof(face_update),"wardrobe face refresh"))
        return MH_ERROR_UNSUPPORTED_FUNCTION;
    finish_wardrobe_refresh=TITLE(FinishWardrobeRefresh,0x1182dc0);
    refresh_equipped_wardrobe=TITLE(RefreshEquippedWardrobe,0x1182d30);
    camera_layout=matches_entry(game,game_size,0x4e74840,director0,sizeof(director0),"scene director 1") &&
                  matches_entry(game,game_size,0x4e74850,director1,sizeof(director1),"scene director 2") &&
                  matches_entry(game,game_size,0x4f6210,director2,sizeof(director2),"scene director 3");
    static const uint8_t scene_query[]={0x56,0x48,0x83,0xec,0x30,0x48,0x8d,0x15,0x9c,0xdd,0xeb,4};
    static const uint8_t scene_manager[]={0x48,0x8b,0x0d,0x3b,0x78,0x8a,7};
    scene_layout=matches_entry(game,game_size,0x3145270,scene_query,sizeof(scene_query),"running story scene") &&
                 matches_entry(game,game_size,0x3145286,scene_manager,sizeof(scene_manager),"story scene manager");
    inventory_layout=matches_entry(game,game_size,0x50ab0d0,inv,sizeof(inv),"player inventory");
#define SITE(image,rva,sig,handler,original) {image,rva,sig,sizeof(sig),handler,(void **)(original),#handler}
    const MandyHook core[]={
#if !defined(PRICILLA) || defined(PRICILLA_VALENTINA_BODY)
        SITE(game,0x1183650,body_apply_entry,apply_actor_body,&native_apply_body),
        SITE(game,0xfe8930,body_clear_entry,clear_actor_body,&native_clear_body),
        SITE(game,0x3e47f90,rig_group_entry,read_profile_groups,&native_rig_groups),
#endif
        SITE(game,0xb7d09f,retire_entry,mandy_render_retired,&mandy_render_retire_resume),
#ifndef FACE_CORE
        SITE(base,0x5e81,rule_entry,redirect_unless_cosmetic,&original_redirect),
        SITE(base,0x75a7,rule_entry,swap_unless_cosmetic,&original_swap),
        {base,0x7664,player_gate,sizeof(player_gate),base+0x792a,NULL,"skip player replacement"},
        SITE(base,0x37607,redirect_entry,mandy_redirect_npc_model,&mandy_redirect_original),
        SITE(base,0x6c55,rule_entry,dress_npc,&original_dress),
        SITE(base,0x997b,timer_entry,mandy_appearance_timer,&mandy_timer_original),
#endif
        SITE(game,0x27a9f90,rig_entry,choose_rig,&read_native_rig),
        SITE(game,0x27a9fd0,map_entry,choose_face_map,&read_native_map),
        SITE(game,0x27bf3c0,bind_entry,bind_part,&bind_native_materials),
        SITE(game,0x27bfb60,build_entry,observe_build,&original_build)
    };
    const MandyHook detail[]={
        SITE(game,0x7d7e20,normal_set_entry,read_upper_normal_set,&native_normal_set),
        SITE(game,0x27bedf0,finish_entry,finish_parts,&native_finish_parts),
        SITE(game,0x27bf6c0,bind_entry,compose_skin,&native_skin),
#if !defined(NPC038) && (!defined(PRICILLA) || !defined(PRICILLA_VALENTINA_BODY))
        SITE(game,0x2bd01a0,colour_entry,hair_lod_colour,&native_lod_colour),
#endif
        SITE(game,0x27bf660,item_entry,resolve_sampler,&native_sampler),
        SITE(game,0x37437d0,bind_entry,collect_decals,&native_collect_decals),
        SITE(game,0x3745230,deco_entry,apply_decor,&native_decor),
        SITE(game,0x35b5810,bind_entry,apply_surface,&native_surface),
        SITE(game,0x53ffd00,bind_entry,set_strands,&native_strands),
        SITE(game,0x8746b0,item_entry,read_strand_definition,&native_definition),
        SITE(game,0x3e46150,tag_entry,read_makeup_tags,&native_tags),
        SITE(game,0x27a9e70,shape_entry,read_shape_list,&native_shapes)
    };
#ifdef FACE_CORE
    const MandyHook input=SITE(game,GAME_INPUT_RVA,game_input_signature,face_core_input,&face_core_input_original);
#endif
#if defined(PRICILLA_HAIR_TINTS) && (!defined(NPC038) || defined(NUANNUAN_FACE))
    const MandyHook card_hook=SITE(game,0x27b03f0,card_publish,submit_pricilla_card_tints,&native_card_tints);
#endif
#undef SITE
    MH_STATUS status=register_hooks(core,ARRAYSIZE(core),game,game_size,payload_size,false);
    if (status!=MH_OK) return status;
#ifdef STUDIO_CORE
    if (guard_unavailable || layout!=StoryWithGuard ||
        MH_CreateHook(game+GuardDegrade,guard_degrade,(void **)&native_degrade)!=MH_OK) {
        native_degrade=NULL;
        log_line("[StudioCore/guard] optional degradation handler unavailable");
    }
#endif
    status=register_hooks(detail,ARRAYSIZE(detail),game,game_size,payload_size,true);
#if defined(PRICILLA_HAIR_TINTS) && (!defined(NPC038) || defined(NUANNUAN_FACE))
#ifdef NUANNUAN_FACE
    if (studio_pricilla_template()) {
#endif
    if (card_layout && native_lod_colour)
        register_hooks(&card_hook,1,game,game_size,payload_size,true);
    char line[144];
    snprintf(line,sizeof(line),"[NuanNuan/hair.colour] revision=card-and-strand-2 palette=%08x cardHook=%u strandHook=%u paletteLookup=%u",pricilla_hair_palette,
             (unsigned)(native_card_tints!=NULL), (unsigned)(native_strands!=NULL),
             (unsigned)(native_strand_colour!=NULL));
    log_line(line);
#ifdef NUANNUAN_FACE
    }
#endif
#endif
#ifdef FACE_CORE
    /* Last to enable, after every callback needed by a synchronous redraw. */
    status=register_hooks(&input,1,game,game_size,0,false);
#endif
    return status;
}
