/* Appearance DOF identifiers and component layout researched by
   ACDevkit and the Kerosene contributors, Modmee, KLVS and Z-ROX.
   See LUCIA-MUSCLE-NOTICES.md for attribution and the MIT notice. */
#include <math.h>
#include "lucia_shape_config.h"
#include "lucia_fitness_reference.h"

enum {
    LuciaMuscles=14, BreastSizeLess=LuciaMuscles, BreastHeightLess,
    ThighFatMore, CalfFatMore, ThighFatLess, CalfFatLess, LegControlEnd,
    BreastSpacingLess=LegControlEnd, BreastSpacingMore, BreastSizeMore, LuciaVisualControls,
    LuciaBreastControls=4,
    LuciaLegControls=LegControlEnd-ThighFatMore,
    LuciaMuscleMask=(1u<<LuciaMuscles)-1,
    LuciaUnverifiedMuscles=(1u<<0)|(1u<<3)|(1u<<9), /* chest, hips and biceps */
    LuciaBreastMask=(1u<<BreastSizeLess)|(1u<<BreastHeightLess)|(1u<<BreastSpacingMore)|(1u<<BreastSizeMore),
    LuciaLegMask=(1u<<ThighFatMore)|(1u<<CalfFatMore)|(1u<<ThighFatLess)|(1u<<CalfFatLess),
    MuscleDofLimit=50000
};
static const uint32_t lucia_visual_ids[LuciaVisualControls]={
    0xf8ca1901, /* chest */
    0x860a629a, /* belly */
    0x3f088cd7, /* love handles */
    0xfc1aaed3, /* hips */
    0x2267feeb, /* buttocks */
    0x9e37dc2e, /* thighs */
    0x798aa11f, /* calves */
    0xab82da7b, /* shoulders */
    0x37657a6b, /* upper arms */
    0xc0fd5915, /* biceps */
    0xa981e727, /* triceps */
    0x33c4e1ea, /* forearms */
    0x083e8443, /* back */
    0x97d111cf, /* neck */
    [BreastSizeLess]=0x48f90678,
    [BreastHeightLess]=0x12b6dd5f,
    [ThighFatMore]=0x525a6395,
    [CalfFatMore]=0x4c92b04a,
    [ThighFatLess]=0x7636ca63,
    [CalfFatLess]=0xb3925c52,
    [BreastSpacingLess]=0x36c800c8,
    [BreastSpacingMore]=0xb3e7142f,
    [BreastSizeMore]=0x377b0101,
};
/* Fixed visual weights from the verified Lucia appearance snapshot. */
static const float lucia_muscle_target[LuciaMuscles]={
    [1]=0.f,          /* belly */
    [2]=-0.25f,       /* love handles */
    [4]=0.050000012f, /* buttocks */
    [5]=0.f,          /* thighs */
    [6]=0.f,          /* calves */
    [7]=0.f,          /* shoulders */
    [8]=-0.15f,       /* upper arms */
    [10]=-0.5f,       /* triceps */
    [11]=-0.5f,       /* forearms */
    [12]=0.f,         /* back */
    [13]=-0.19999999f, /* neck */
};
static const float lucia_shape_reduction[LuciaVisualControls]={
    [BreastSizeLess]=0.15f,
    [BreastHeightLess]=0.20f,
};
static const unsigned lucia_shape_neutral_partner[LuciaVisualControls]={
    [ThighFatLess]=ThighFatMore,
    [CalfFatLess]=CalfFatMore,
    [BreastSpacingMore]=BreastSpacingLess,
    [BreastSizeMore]=BreastSizeLess,
};
static const unsigned lucia_muscle_shape_field[LuciaMuscles]={
    [1]=ShapeBelly, [2]=ShapeLoveHandles, [4]=ShapeButtocks,
    [5]=ShapeThighMuscle, [6]=ShapeCalfMuscle, [7]=ShapeShoulders,
    [8]=ShapeUpperArms, [10]=ShapeTriceps, [11]=ShapeForearms,
    [12]=ShapeBack, [13]=ShapeNeck,
};
typedef struct { unsigned more,less; } ShapePair;
static const ShapePair lucia_shape_pairs[]={
    [ShapeThigh]={ThighFatMore,ThighFatLess},
    [ShapeCalf]={CalfFatMore,CalfFatLess},
    [ShapeSize]={BreastSizeMore,BreastSizeLess},
    [ShapeSpacing]={BreastSpacingMore,BreastSpacingLess},
};
static const uint32_t muscle_dof_type=0x2deefadd;
typedef uint8_t *(*MuscleEntity)(uint32_t);
static MuscleEntity native_muscle_entity,native_muscle_owner;

typedef struct { uint32_t key,type; uint16_t flags,slot; } MuscleDof;
_Static_assert(sizeof(MuscleDof)==12,"appearance DOF layout");

typedef struct {
    uint8_t *ped,*owner,*store,*definition,*frame;
    const MuscleDof *dofs;
    uint32_t handle,count;
    uint64_t model,layout_key;
} MuscleFrame;

typedef struct {
    MuscleFrame native;
    uint16_t slots[LuciaVisualControls];
    float baseline[LuciaVisualControls],restore[LuciaVisualControls],applied[LuciaVisualControls];
    unsigned present,captured,owned;
    bool fixed_height;
} MuscleEdit;
typedef enum { MuscleActorMissing, MuscleFrameWaiting, MuscleFrameReady } MuscleRead;

static bool muscle_peek(const void *address,void *value,size_t size)
{
    SIZE_T got=0;
    return address && ReadProcessMemory(GetCurrentProcess(),address,value,size,&got) && got==size;
}

static uint8_t *muscle_component(uint8_t *object,uint8_t type)
{
    uint8_t slots[6],*component=NULL;
    if (!object || !muscle_peek(object+0x18+(unsigned)type*6,slots,sizeof(slots))) return NULL;
    for (unsigned i=0;i<ARRAYSIZE(slots);++i) {
        if (slots[i]==0x1e) continue;
        if (slots[i]>0x1e || !muscle_peek(object+0xa0+(size_t)slots[i]*8,&component,sizeof(component)))
            return NULL;
        return component;
    }
    return NULL;
}

static uint8_t *muscle_store(uint32_t handle)
{
    uint8_t types[3];
    if (!native_muscle_entity || !muscle_peek(appearance_game+0xabc3b18,&types[0],1) ||
        !muscle_peek(appearance_game+0x99a9fe8,&types[1],1) || !muscle_peek(appearance_game+0xa95df30,&types[2],1)) return NULL;
    uint8_t *entity=native_muscle_entity(handle);
    uint8_t *outer=muscle_component(entity,types[0]),*object=NULL,*holder=NULL,*store=NULL;
    if (!outer || !muscle_peek(outer+8,&object,sizeof(object))) return NULL;
    uint8_t *component=muscle_component(object,types[1]),slot=0xff;
    if (!component || !muscle_peek(component+0x18,&holder,sizeof(holder)) || !holder ||
        !muscle_peek(holder+0xc0+types[2],&slot,1) || slot==0xff ||
        !muscle_peek(holder+0x10+(size_t)slot*8,&store,sizeof(store))) return NULL;
    return store;
}

/* A cutscene can rebuild the descriptor list in place. Read it once per
   title update, with reusable scratch memory, and detect slot/identity edits. */
static MuscleDof visual_descriptors[MuscleDofLimit];
static const MuscleDof *visual_source;
static uint64_t visual_key;
static bool visual_layout_key(const MuscleFrame *frame,uint64_t *key)
{
    visual_source=NULL;
    if (!muscle_peek(frame->dofs,visual_descriptors,frame->count*sizeof(MuscleDof))) return false;
    uint64_t hash=UINT64_C(14695981039346656037);
    for (unsigned i=0;i<frame->count;++i) {
        MuscleDof d=visual_descriptors[i];
        hash=(hash^d.key)*UINT64_C(1099511628211);
        hash=(hash^d.type)*UINT64_C(1099511628211);
        hash=(hash^d.slot)*UINT64_C(1099511628211);
    }
    visual_source=frame->dofs;
    *key=visual_key=hash;
    return true;
}
static bool visual_descriptors_ready(const MuscleFrame *frame)
{
    if (visual_source==frame->dofs && visual_key==frame->layout_key) return true;
    uint64_t key;
    return visual_layout_key(frame,&key) && key==frame->layout_key;
}
static MuscleRead current_muscle_frame(uint8_t *ped,uint8_t *owner,uint32_t handle,MuscleFrame *out)
{
    uintptr_t owner_ped=0;
    uint32_t live_handle=0;
    uint8_t *model=NULL,*draw=NULL,*render=NULL;
    uint64_t model_id=0;
    uint8_t loading=0;
    if (!ped || !owner || (handle&0x3e0000u)!=0x60000u ||
        !muscle_peek(owner+8,&owner_ped,sizeof(owner_ped)) || (owner_ped&~(uintptr_t)15)!=(uintptr_t)ped ||
        !muscle_peek(ped+0x9c,&live_handle,sizeof(live_handle)) || live_handle!=handle ||
        !muscle_peek(ped+0x20,&model,sizeof(model)) || !model ||
        !muscle_peek(model+0x60,&model_id,sizeof(model_id)) || !model_id || model_id==JASON_MODEL ||
        model_id==DONOR_MODEL || !native_muscle_owner || native_muscle_owner(handle)!=owner)
        return MuscleActorMissing;
    if (!muscle_peek(owner+WardrobeViewOffset+0x288,&loading,sizeof(loading)) || loading ||
        !muscle_peek(ped+0x28,&draw,sizeof(draw)) || !draw ||
        !muscle_peek(draw+0x150,&render,sizeof(render)) || !render) return MuscleFrameWaiting;
    if (model_id!=LUCIA_MODEL && (!scene_head(owner+WardrobeViewOffset) ||
        !npc_lucia_identity(ped,owner+WardrobeViewOffset))) return MuscleActorMissing;
    MuscleFrame current={.ped=ped,.owner=owner,.handle=handle,.model=model_id,.store=muscle_store(handle)};
    if (!current.store) return MuscleFrameWaiting;

    /* The immediate branch of the title's visual setter uses only the
       published frame and its descriptor array. Wait out transitions. */
    uint16_t ready=0;
    if (!muscle_peek(current.store+0xe8,&ready,sizeof(ready)) || ready!=0x0101 ||
        !muscle_peek(current.store+0x68,&current.frame,sizeof(current.frame)) || !current.frame ||
        !muscle_peek(current.store+0x70,&current.definition,sizeof(current.definition)) || !current.definition ||
        !muscle_peek(current.definition,&current.dofs,sizeof(current.dofs)) || !current.dofs ||
        !muscle_peek(current.definition+0x30,&current.count,sizeof(current.count)) ||
        !current.count || current.count>MuscleDofLimit ||
        !visual_layout_key(&current,&current.layout_key)) return MuscleFrameWaiting;
    *out=current;
    return MuscleFrameReady;
}

static bool same_muscle_actor(const MuscleFrame *a,const MuscleFrame *b)
{
    return a->ped==b->ped && a->owner==b->owner && a->handle==b->handle && a->model==b->model;
}

static bool same_muscle_layout(const MuscleFrame *a,const MuscleFrame *b)
{
    return same_muscle_actor(a,b) && a->store==b->store && a->definition==b->definition &&
           a->dofs==b->dofs && a->count==b->count && a->layout_key==b->layout_key;
}

/* Reject aliasing even against an unlisted appearance control. */
static unsigned find_visual_slots(const MuscleDof *dofs,unsigned count,const uint32_t *keys,
                                  unsigned controls,uint16_t *slots)
{
    unsigned found=0,duplicate=0;
    for (unsigned i=0;i<count;++i) {
        if (dofs[i].type!=muscle_dof_type) continue;
        for (unsigned k=0;k<controls;++k) {
            if (dofs[i].key!=keys[k]) continue;
            unsigned flag=1u<<k;
            if ((found&flag) || dofs[i].slot>=count) duplicate|=flag;
            slots[k]=dofs[i].slot;
            found|=flag;
            break;
        }
    }
    for (unsigned k=0;k<controls;++k) {
        unsigned flag=1u<<k;
        if (!(found&flag)) continue;
        for (unsigned i=0;i<count;++i)
            if (dofs[i].slot==slots[k] && (dofs[i].key!=keys[k] || dofs[i].type!=muscle_dof_type))
                duplicate|=flag;
    }
    return found&~duplicate;
}

static unsigned find_lucia_visual_slots(const MuscleDof *dofs,unsigned count,uint16_t slots[LuciaVisualControls])
{
    return find_visual_slots(dofs,count,lucia_visual_ids,LuciaVisualControls,slots)&~LuciaUnverifiedMuscles;
}

static float lucia_visual_target(unsigned i,float baseline)
{
    if (i<LuciaMuscles) {
        unsigned field=lucia_muscle_shape_field[i];
        return shape_field_set(field) ? shape_field_weight(field) : lucia_muscle_target[i];
    }
    for (unsigned field=0;field<ARRAYSIZE(lucia_shape_pairs);++field) {
        const ShapePair *pair=&lucia_shape_pairs[field];
        if (!shape_field_set(field)) continue;
        if (i==pair->more) return fmaxf(0.f,shape_field_weight(field));
        if (i==pair->less) return fmaxf(0.f,-shape_field_weight(field));
    }
    if (i==BreastHeightLess && shape_field_set(ShapeHeight))
        return fminf(1.5f,fmaxf(0.f,baseline-shape_field_weight(ShapeHeight)));
    if (i==ThighFatMore || i==CalfFatMore) return 0.f;
    if (i>=ThighFatLess && i<LegControlEnd) return 0.25f;
    if (i==BreastSpacingMore) return 0.10f;
    if (i==BreastSizeMore) return 0.10f;
    /* These local shape channels have a neutral magnitude of zero. */
    return fmaxf(0.f,baseline-lucia_shape_reduction[i]);
}

static bool read_visual_value(const MuscleFrame *frame,unsigned slot,float *value)
{
    const uint8_t *address=frame->frame+(size_t)slot*sizeof(float);
    return muscle_peek(address,value,sizeof(*value)) && isfinite(*value);
}

static bool read_muscle_value(const MuscleEdit *edit,unsigned i,float *value)
{
    return read_visual_value(&edit->native,edit->slots[i],value);
}

/* A moved zero alone may simply be native neutral. Carry it only when the
   explicitly configured nonzero opposite side is also our exact edit. */
static bool carried_pair_zero(const MuscleEdit *edit,const MuscleEdit *previous,unsigned i)
{
    for (unsigned field=0;field<ARRAYSIZE(lucia_shape_pairs);++field) {
        const ShapePair *pair=&lucia_shape_pairs[field];
        if (!shape_field_set(field) || (i!=pair->more && i!=pair->less)) continue;
        unsigned other=i==pair->more ? pair->less : pair->more;
        float value;
        /* Never restore two nonzero opposing sides into a moved pair. */
        return (edit->present&previous->owned&(1u<<other)) && previous->restore[other]==0.f &&
               previous->applied[other]!=0.f &&
               read_muscle_value(edit,other,&value) && value==previous->applied[other];
    }
    return false;
}

static bool bind_muscle_layout(MuscleEdit *edit,const MuscleFrame *frame)
{
    bool ready=visual_descriptors_ready(frame);
    if (ready) {
        MuscleEdit previous=*edit;
        *edit=(MuscleEdit){.native=*frame};
        edit->present=find_lucia_visual_slots(visual_descriptors,frame->count,edit->slots);
        if (same_muscle_actor(&previous.native,frame)) {
            /* A rebuilt layout can carry the controls forward. Keep the
               old baseline for matching values so they are never reduced
               a second time. Keep the original group transfer for muscles.
               The local shape channels can be refreshed independently. */
            bool same_store=previous.native.store==frame->store;
            unsigned retained=0;
            for (unsigned i=0;i<LuciaVisualControls;++i) {
                unsigned flag=1u<<i;
                float value;
                float target=(previous.owned&flag) ? previous.applied[i] : lucia_visual_target(i,previous.baseline[i]);
                if (!(edit->present&previous.captured&flag) || !read_muscle_value(edit,i,&value) ||
                    value!=target) continue;
                bool same_slot=previous.slots[i]==edit->slots[i];
                bool leg=i>=ThighFatMore && i<LegControlEnd;
                bool pair_zero=same_store && !same_slot && value==0.f && carried_pair_zero(edit,&previous,i);
                /* Zero in a different slot or store can be native neutral.
                   Wait for a positive baseline before adjusting that slot. */
                if (leg && value==0.f && !(same_store && same_slot) && !pair_zero) continue;
                edit->baseline[i]=previous.baseline[i];
                edit->restore[i]=previous.restore[i];
                edit->applied[i]=previous.applied[i];
                edit->captured|=flag;
                /* An exact nonzero match may be a carried edit even
                   when the wardrobe gives its control a different slot. */
                bool carried_edit=(i<LuciaMuscles || leg || i==BreastSpacingMore || i==BreastSizeMore ||
                    (i==BreastSpacingLess && shape_field_set(ShapeSpacing)) ||
                    (i==BreastSizeLess && shape_field_set(ShapeSize))) && value!=0.f;
                if (same_store && (carried_edit || same_slot || pair_zero || (i==BreastHeightLess && value!=0.f))) {
                    edit->owned|=previous.owned&flag;
                    if (i==BreastHeightLess) edit->fixed_height=previous.fixed_height;
                }
                retained|=previous.owned&flag;
            }
            unsigned surviving_muscles=previous.owned&edit->present&LuciaMuscleMask;
            if (same_store && (retained&LuciaMuscleMask)==surviving_muscles)
                edit->owned|=surviving_muscles;
        }
    }
    return ready;
}

static bool write_visual_value(const MuscleFrame *frame,unsigned slot,float current,float target)
{
    uint8_t *const address=frame->frame+(size_t)slot*sizeof(float);
    uint8_t *live_frame=NULL,*live_definition=NULL;
    uint16_t ready=0;
    float observed=0;
    MEMORY_BASIC_INFORMATION region;
    if ((uintptr_t)address % sizeof(float) ||
        native_muscle_owner(frame->handle)!=frame->owner ||
        (FIELD(uintptr_t,frame->owner,8)&~(uintptr_t)15)!=(uintptr_t)frame->ped ||
        FIELD(uint32_t,frame->ped,0x9c)!=frame->handle || ped_model(frame->ped)!=frame->model ||
        muscle_store(frame->handle)!=frame->store ||
        !muscle_peek(frame->store+0xe8,&ready,sizeof(ready)) || ready!=0x0101 ||
        !muscle_peek(frame->store+0x68,&live_frame,sizeof(live_frame)) || live_frame!=frame->frame ||
        !muscle_peek(frame->store+0x70,&live_definition,sizeof(live_definition)) || live_definition!=frame->definition ||
        FIELD(const MuscleDof *,live_definition,0)!=frame->dofs || FIELD(uint32_t,live_definition,0x30)!=frame->count ||
        !muscle_peek(address,&observed,sizeof(observed)) || observed!=current ||
        !VirtualQuery(address,&region,sizeof(region)) || region.State!=MEM_COMMIT ||
        region.Protect!=PAGE_READWRITE || region.RegionSize<sizeof(float) ||
        (uintptr_t)address-(uintptr_t)region.BaseAddress>region.RegionSize-sizeof(float))
        return false;
    SIZE_T written=0;
    return WriteProcessMemory(GetCurrentProcess(),address,&target,sizeof(target),&written) && written==sizeof(target);
}

static bool write_muscle_value(const MuscleEdit *edit,unsigned i,float current,float target)
{
    return write_visual_value(&edit->native,edit->slots[i],current,target);
}

static bool release_lucia_visual_value(MuscleEdit *edit,unsigned i,float current)
{
    unsigned flag=1u<<i;
    if (!(edit->owned&flag)) return false;
    /* If the title already supplied a fresh value, it owns it. */
    if (current==edit->applied[i] &&
        !write_muscle_value(edit,i,current,edit->restore[i])) return false;
    edit->owned&=~flag;
    return true;
}

static bool shape_partner_is_zero(const MuscleEdit *edit,unsigned i,unsigned applied)
{
    unsigned partner=lucia_shape_neutral_partner[i];
    unsigned ready=i==BreastSpacingMore ? edit->present : applied;
    float value;
    return (ready&(1u<<partner)) && read_muscle_value(edit,partner,&value) && value==0.f;
}

static bool read_shape_weight(const MuscleEdit *edit,unsigned i,float *value)
{
    return (edit->present&(1u<<i)) && read_muscle_value(edit,i,value) && *value>=0.f && *value<=1.5f;
}

static bool apply_shape_pair_weight(MuscleEdit *edit,unsigned i,float current,float target)
{
    unsigned flag=1u<<i;
    if (current!=target) {
        edit->owned&=~flag;
        if (!write_muscle_value(edit,i,current,target)) return false;
        edit->restore[i]=current;
        edit->applied[i]=target;
        edit->owned|=flag;
    }
    edit->captured|=flag;
    return true;
}

static unsigned apply_shape_pair(MuscleEdit *edit,const ShapePair *pair,float signed_weight,bool selected)
{
    unsigned active=signed_weight<0.f ? pair->less : pair->more;
    unsigned other=signed_weight<0.f ? pair->more : pair->less;
    unsigned active_bit=1u<<active,other_bit=1u<<other;
    float current_active,current_other;
    if (!selected) {
        unsigned restored=0;
        /* Release the active side before restoring the native opposite side. */
        if (edit->owned&active_bit) {
            if (!read_muscle_value(edit,active,&current_active) ||
                !release_lucia_visual_value(edit,active,current_active)) return 0;
            restored|=active_bit;
        }
        if ((edit->owned&other_bit) && read_muscle_value(edit,other,&current_other) &&
            release_lucia_visual_value(edit,other,current_other)) restored|=other_bit;
        return restored;
    }
    if (!read_shape_weight(edit,active,&current_active) || !read_shape_weight(edit,other,&current_other)) return 0;
    bool neutralized=current_other!=0.f;
    if (!apply_shape_pair_weight(edit,other,current_other,0.f)) return 0;
    if (read_shape_weight(edit,other,&current_other) && current_other==0.f &&
        read_shape_weight(edit,active,&current_active) &&
        apply_shape_pair_weight(edit,active,current_active,fabsf(signed_weight))) return active_bit|other_bit;
    /* If the target write failed, undo our new neutralization only when
       both sides are still zero. Otherwise leave it safe for a retry. */
    if (neutralized && read_shape_weight(edit,active,&current_active) && current_active==0.f &&
        read_shape_weight(edit,other,&current_other) && current_other==0.f)
        release_lucia_visual_value(edit,other,current_other);
    return 0;
}

static unsigned apply_lucia_visual_frame(MuscleEdit *edit,bool selected)
{
    unsigned result=0,paired=0;
    bool fixed=!lucia_shape_active.muscle_disabled;
    for (unsigned field=0;field<ARRAYSIZE(lucia_shape_pairs);++field) {
        if (!shape_field_set(field)) continue;
        const ShapePair *pair=&lucia_shape_pairs[field];
        paired|=(1u<<pair->more)|(1u<<pair->less);
        result|=apply_shape_pair(edit,pair,shape_field_weight(field),selected);
    }
    for (unsigned i=0;i<LuciaVisualControls;++i) {
        unsigned flag=1u<<i;
        if ((paired&flag) || i==BreastSpacingLess || !(edit->present&flag) || (!selected && !(edit->owned&flag))) continue;
        float current;
        if (!read_muscle_value(edit,i,&current)) continue;
        if (!selected) {
            if (release_lucia_visual_value(edit,i,current)) result|=flag;
            continue;
        }
        bool leg=(LuciaLegMask&flag)!=0;
        if ((i<LuciaMuscles || leg) && !fixed) {
            release_lucia_visual_value(edit,i,current);
            continue;
        }
        bool raise_shape=(i>=ThighFatLess && i<LegControlEnd) || i==BreastSpacingMore || i==BreastSizeMore;
        if (raise_shape && !shape_partner_is_zero(edit,i,result)) {
            release_lucia_visual_value(edit,i,current);
            continue;
        }
        bool local_shape=i>=LuciaMuscles;
        bool exact_height=i==BreastHeightLess && shape_field_set(ShapeHeight);
        bool locked_height=i==BreastHeightLess && fixed &&
                           (lucia_fitness_reference.groups&(1u<<FitnessHeightReference));
        if (i==BreastHeightLess && edit->fixed_height && !locked_height) {
            if ((edit->owned&flag) && (!release_lucia_visual_value(edit,i,current) ||
                !read_muscle_value(edit,i,&current))) continue;
            edit->fixed_height=false;
            edit->captured&=~flag;
        }
        /* A distinct native muscle value supersedes our old write even if
           this published frame is temporarily read-only. */
        if (!local_shape && current!=lucia_visual_target(i,0.f)) edit->owned&=~flag;
        if (current<(local_shape ? 0.f : -0.5f) || current>1.5f) continue;
        if (leg || locked_height) {
            float baseline=locked_height ? lucia_fitness_reference.value[FitnessHeightReference][0] : 0.f;
            float target=lucia_visual_target(i,baseline);
            if (locked_height) edit->fixed_height=true;
            if (current==target || apply_shape_pair_weight(edit,i,current,target)) result|=flag;
            continue;
        }
        if (exact_height && !lucia_shape_active.weight[ShapeHeight]) { result|=flag; continue; }
        if (exact_height && current!=lucia_visual_target(i,edit->baseline[i])) {
            edit->captured&=~flag;
            edit->owned&=~flag;
        }
        if (!(edit->captured&flag)) {
            if (local_shape) edit->baseline[i]=current;
            edit->captured|=flag;
        }
        float target=lucia_visual_target(i,edit->baseline[i]);
        if (current==target) {
            result|=flag;
            continue;
        }
        if (local_shape && !exact_height && (raise_shape ? current>target : current<target)) {
            /* The intended adjustment is already met by the native value. */
            edit->owned&=~flag;
            result|=flag;
            continue;
        }
        if (!write_muscle_value(edit,i,current,target)) continue;
        /* A fresh native value becomes the one to restore on release. */
        edit->restore[i]=current;
        edit->applied[i]=target;
        edit->owned|=flag;
        result|=flag;
    }
    return result;
}

static unsigned breast_shape_count(unsigned applied)
{
    if (applied&(1u<<BreastSpacingLess)) applied|=1u<<BreastSpacingMore;
    return __builtin_popcount(applied&LuciaBreastMask);
}

static void log_muscle_result(uint32_t handle,const char *status,unsigned count)
{
    char line[144];
    snprintf(line,sizeof(line),"[NuanNuan/body.muscle] handle=%08x status=%s visualControls=%u/%u",
             handle,status,count,(unsigned)LuciaMuscles);
    log_line(line);
}

static void log_local_shape_result(uint32_t handle,const char *area,const char *status,unsigned count,unsigned total)
{
    char line[144];
    snprintf(line,sizeof(line),"[NuanNuan/body.%s] handle=%08x status=%s visualControls=%u/%u",
             area,handle,status,count,total);
    log_line(line);
}

#include "lucia_fitness.h"

/* All shape writes and releases run here on the existing title timer.
   A loading/retiring actor holds only its own restoration record. */
static const MuscleFrame *shape_identity(const ShapeActor *actor)
{
    return actor->muscle.native.ped ? &actor->muscle.native : &actor->fitness.native;
}
typedef struct {
    unsigned count;
    struct { uint8_t *store,*frame; ShapeActor *holder; } used[DisplaySlots+1];
} ShapePass;

/* Some previews borrow the player's storage, even across a viewpoint
   switch. Don't adopt another actor's restore values or sample its frame. */
static bool borrowed_shape(ShapePass *pass,ShapeActor *actor,const MuscleFrame *current,bool selected)
{
    for (unsigned i=0;i<pass->count;++i)
        if (current->store==pass->used[i].store || current->frame==pass->used[i].frame)
            return !selected || actor!=pass->used[i].holder;
    if (!selected) return false;
    pass->used[pass->count].holder=actor;
    pass->used[pass->count].store=current->store;
    pass->used[pass->count++].frame=current->frame;
    if (shape_identity(actor)->store==current->store && (actor->muscle.owned || actor->fitness.owned)) return false;
    for (unsigned i=0;i<ARRAYSIZE(shape_actors);++i) {
        ShapeActor *other=&shape_actors[i];
        if (other==actor || !(other->muscle.owned || other->fitness.owned)) continue;
        const MuscleFrame *old=shape_identity(other);
        if (old->store!=current->store && old->frame!=current->frame) continue;
        if (native_muscle_owner(old->handle)!=old->owner ||
            (FIELD(uintptr_t,old->owner,8)&~(uintptr_t)15)!=(uintptr_t)old->ped ||
            FIELD(uint32_t,old->ped,0x9c)!=old->handle || ped_model(old->ped)!=old->model) continue;
        uint8_t *store=muscle_store(old->handle),*frame=NULL;
        if (store && (store==current->store || (muscle_peek(store+0x68,&frame,sizeof(frame)) &&
            frame==current->frame))) {
            pass->used[pass->count-1].holder=other;
            return true;
        }
    }
    return false;
}
static void update_shape_actor(ShapePass *pass,ShapeActor *actor,MuscleFrame current,bool selected,bool sample_allowed,ULONGLONG now)
{
    MuscleEdit *edit=&actor->muscle;
    uint32_t handle=current.handle;
    lucia_shape_active=actor->config;
    bool settings_changed=shape_config_weights_changed();
    if (!sample_allowed || !selected) actor->fitness.pending.groups=0;
    MuscleRead status=current_muscle_frame(current.ped,current.owner,handle,&current);
    if (status==MuscleActorMissing || (status==MuscleFrameReady &&
        shape_identity(actor)->ped && !same_muscle_actor(shape_identity(actor),&current))) {
        *actor=(ShapeActor){0};
        return;
    }
    if (status!=MuscleFrameReady) {
        actor->fitness.pending.groups=0;
        if (selected && actor->muscles!=LuciaMuscles+2)
            log_muscle_result(handle,"waiting-for-native-frame",0);
        actor->muscles=LuciaMuscles+2;
        return;
    }
    if (borrowed_shape(pass,actor,&current,selected)) {
        actor->fitness.pending.groups=0;
        return;
    }
    if (edit->native.ped && (!selected || settings_changed)) {
        if (edit->owned && current.store==edit->native.store) {
            if (!same_muscle_layout(&edit->native,&current) && !bind_muscle_layout(edit,&current)) return;
            edit->native.frame=current.frame;
            unsigned restored=apply_lucia_visual_frame(edit,false);
            if (restored&LuciaMuscleMask)
                log_muscle_result(handle,"released",__builtin_popcount(restored&LuciaMuscleMask));
            unsigned breast=breast_shape_count(restored);
            if (breast) log_local_shape_result(handle,"breast","released",breast,LuciaBreastControls);
            if (restored&LuciaLegMask)
                log_local_shape_result(handle,"legs","released",__builtin_popcount(restored&LuciaLegMask),LuciaLegControls);
            if (edit->owned) return;
        }
        *edit=(MuscleEdit){0};
        actor->reported=false;
    }
    actor->config=lucia_shape_active=lucia_shape_requested;
    bool changed=selected && !same_muscle_layout(&edit->native,&current);
    if (changed && !bind_muscle_layout(edit,&current)) return;
    if (selected) edit->native.frame=current.frame;
    if (changed && actor!=shape_actors) {
        /* A copied appearance may already contain the exact relative edit.
           Reuse only its computational baseline, never its restoration right. */
        const MuscleEdit *main=&lucia_muscle_edit;
        for (unsigned i=BreastSizeLess;i<=BreastHeightLess;++i) {
            unsigned bit=1u<<i;
            float value;
            if ((edit->present&main->owned&bit) && !(edit->captured&bit) &&
                read_muscle_value(edit,i,&value) && value==main->applied[i]) {
                edit->baseline[i]=main->baseline[i];
                edit->captured|=bit;
            }
        }
    }
    update_lucia_fitness(actor,&current,status,selected && !lucia_shape_active.muscle_disabled,
                         sample_allowed && current.model==LUCIA_MODEL,now);
    if (!selected) return;
    unsigned applied=apply_lucia_visual_frame(edit,true);
    unsigned muscles=__builtin_popcount(applied&LuciaMuscleMask);
    unsigned breast=breast_shape_count(applied);
    unsigned legs=__builtin_popcount(applied&LuciaLegMask);
    if (!actor->reported || muscles!=actor->muscles || actor->disabled!=lucia_shape_active.muscle_disabled)
        log_muscle_result(handle,lucia_shape_active.muscle_disabled ? "disabled" : "locked",muscles);
    if (!actor->reported || breast!=actor->breast) log_local_shape_result(handle,"breast","selected",breast,LuciaBreastControls);
    if (!actor->reported || legs!=actor->legs) log_local_shape_result(handle,"legs","selected",legs,LuciaLegControls);
    actor->muscles=muscles;
    actor->disabled=lucia_shape_active.muscle_disabled;
    actor->breast=breast;
    actor->legs=legs;
    actor->reported=true;
}

static unsigned shape_slot(const MuscleFrame *key,unsigned first)
{
    unsigned free_slot=ARRAYSIZE(shape_actors);
    for (unsigned i=first;i<ARRAYSIZE(shape_actors);++i) {
        const MuscleFrame *old=shape_identity(&shape_actors[i]);
        if (same_muscle_actor(old,key)) return i;
        if (!old->ped && free_slot==ARRAYSIZE(shape_actors)) free_slot=i;
    }
    return free_slot;
}
static void update_lucia_muscle(uint8_t *ped,uint8_t *owner,uint32_t handle,bool selected,bool sample_allowed,ULONGLONG now)
{
    static ULONGLONG next;
    static bool prior_selected;
    static uint32_t prior_handle;
    if (!native_muscle_entity || !native_muscle_owner) return;
    poll_lucia_shape_config(now);
    if (selected==prior_selected && handle==prior_handle && now<next) return;
    prior_selected=selected;
    prior_handle=handle;
    next=now+250;
    ShapePass pass={0};
    bool visited[ARRAYSIZE(shape_actors)]={0};
    if (selected && ped && owner && native_muscle_owner(handle)==owner &&
        (FIELD(uintptr_t,owner,8)&~(uintptr_t)15)==(uintptr_t)ped) {
        MuscleFrame primary={.ped=ped,.owner=owner,.handle=handle,.model=ped_model(ped)};
        unsigned slot=shape_slot(&primary,0);
        if (slot==ARRAYSIZE(shape_actors)) goto release;
        if (slot) {
            ShapeActor saved=shape_actors[0];
            shape_actors[0]=shape_actors[slot];
            shape_actors[slot]=saved;
        }
        visited[0]=true;
        update_shape_actor(&pass,shape_actors,primary,true,sample_allowed,now);
        BodyActor list[DisplaySlots];
        AcquireSRWLockShared(&body_actors_lock);
        memcpy(list,body_actors,sizeof(list));
        ReleaseSRWLockShared(&body_actors_lock);
        for (unsigned i=0;i<ARRAYSIZE(list);++i) {
            BodyActor *a=&list[i];
            if (!a->ped || a->ped==ped || a->handle==handle) continue;
            uint8_t *other=native_muscle_owner(a->handle);
            if (!other || (FIELD(uintptr_t,other,8)&~(uintptr_t)15)!=(uintptr_t)a->ped ||
                FIELD(uint32_t,a->ped,0x9c)!=a->handle || ped_model(a->ped)!=a->model ||
                !selected_body_actor(a->ped,other+WardrobeViewOffset)) continue;
            MuscleFrame key={.ped=a->ped,.owner=other,.handle=a->handle,.model=a->model};
            slot=shape_slot(&key,1);
            if (!slot || slot==ARRAYSIZE(shape_actors)) continue;
            visited[slot]=true;
            update_shape_actor(&pass,&shape_actors[slot],key,true,false,now);
        }
    }
release:
    for (unsigned i=0;i<ARRAYSIZE(shape_actors);++i) {
        if (visited[i]) continue;
        ShapeActor *actor=&shape_actors[i];
        MuscleFrame key=*shape_identity(actor);
        if (!key.ped) continue;
        if (native_muscle_owner(key.handle)!=key.owner) *actor=(ShapeActor){0};
        else update_shape_actor(&pass,actor,key,false,false,now);
    }
    lucia_shape_active=shape_identity(shape_actors)->ped ? shape_actors[0].config : lucia_shape_requested;
}
