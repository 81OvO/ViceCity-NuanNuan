/* Kerosene src/bodyshape.cpp, kind=1. Legs share the existing slider channels. */
static const uint32_t lucia_fitness_ids[FitnessFatPairs*2+1]={
    0xfbc18785,0x47164eb7, /* chest */
    0xefc858c0,0x74a5940e, /* belly */
    0xb0c81e7f,0x9ffec641, /* love handles */
    0x0978bf99,0x596b89f1, /* hips */
    0xb65f7951,0x1d70bfc2, /* buttocks */
    0x6d8264ca,0xfb039566, /* shoulders */
    0xc8a41369,0x5a7029e5, /* upper arms */
    0x7e5f130b,0x49c5ac98, /* forearms */
    0x722b3991,0xe79422cf, /* back */
    0x334633c1,0xefc4dbff, /* neck */
    0x12b6dd5f,           /* existing breast-height baseline */
};
enum { FitnessFatControls=FitnessFatPairs*2, FitnessControlCount=FitnessFatControls+1,
       FitnessHeightSlot=FitnessFatControls, FitnessSettleMs=500 };

typedef struct {
    MuscleFrame native;
    uint16_t slots[FitnessControlCount];
    unsigned present,owned;
    float restore[FitnessFatControls];
    FitnessReference pending;
    ULONGLONG stable_since[FitnessReferenceCount],next_reference_io;
    uint8_t observations[FitnessReferenceCount];
    bool reference_error;
} FitnessEdit;

typedef struct {
    MuscleEdit muscle;
    FitnessEdit fitness;
    ShapeConfig config;
    unsigned muscles,breast,legs,found,fixed;
    bool disabled,reported,reported_fitness;
} ShapeActor;
/* Owned by the title timer. Slot zero is always the current target, so the
   UI can never read a secondary actor's edits. */
static ShapeActor shape_actors[DisplaySlots+1];
#define lucia_muscle_edit (shape_actors[0].muscle)
#define lucia_fitness_edit (shape_actors[0].fitness)

static float fitness_fat_target(unsigned i)
{
    return lucia_fitness_reference.value[i/2][i%2];
}

static bool bind_fitness_layout(FitnessEdit *edit,const MuscleFrame *frame)
{
    bool ready=visual_descriptors_ready(frame);
    if (ready) {
        FitnessEdit previous=*edit;
        edit->native=*frame;
        edit->pending.groups=0;
        edit->owned=0;
        edit->present=find_visual_slots(visual_descriptors,frame->count,lucia_fitness_ids,FitnessControlCount,edit->slots);
        if (same_muscle_actor(&previous.native,frame) && previous.native.store==frame->store) {
            for (unsigned i=0;i<FitnessFatControls;++i) {
                unsigned bit=1u<<i;
                float current;
                /* A matching slot and value can carry the plugin's write. */
                if ((edit->present&previous.owned&bit) && edit->slots[i]==previous.slots[i] &&
                    read_visual_value(frame,edit->slots[i],&current) && current==fitness_fat_target(i))
                    edit->owned|=bit;
            }
        }
    }
    return ready;
}

static bool read_fitness_group(const FitnessEdit *edit,unsigned group,float value[2])
{
    bool height=group==FitnessHeightReference;
    unsigned i=group*2,mask=height ? 1u<<FitnessHeightSlot : 3u<<i;
    if ((edit->present&mask)!=mask) return false;
    value[1]=0.f;
    for (unsigned side=0;side<(height ? 1u : 2u);++side)
        if (!read_visual_value(&edit->native,edit->slots[i+side],&value[side]) ||
            value[side]<(height ? 0.f : -0.5f) || value[side]>1.5f) return false;
    if (height) {
        const MuscleEdit *shape=&lucia_muscle_edit;
        if ((shape->owned&(1u<<BreastHeightLess)) && same_muscle_layout(&shape->native,&edit->native) &&
            value[0]==shape->applied[BreastHeightLess]) value[0]=shape->restore[BreastHeightLess];
    }
    return true;
}

static void poll_fitness_reference(FitnessEdit *edit,bool sample_allowed,ULONGLONG now)
{
    if (!sample_allowed) edit->pending.groups=0;
    if (now<edit->next_reference_io) return;
    if (!lucia_fitness_reference.magic && !read_fitness_reference(&lucia_fitness_reference)) {
        if (!edit->reference_error) log_line("[Pricilla/body.fitness] reference=unreadable");
        edit->reference_error=true;
        edit->next_reference_io=now+1000;
        return;
    }
    if (!sample_allowed) return;
    FitnessReference stable={.magic=FitnessReferenceMagic};
    for (unsigned i=0;i<FitnessReferenceCount;++i) {
        unsigned bit=1u<<i;
        float value[2];
        if ((lucia_fitness_reference.groups&bit) || !read_fitness_group(edit,i,value)) {
            edit->pending.groups&=~bit;
            continue;
        }
        if (!(edit->pending.groups&bit) || value[0]!=edit->pending.value[i][0] || value[1]!=edit->pending.value[i][1]) {
            edit->pending.groups|=bit;
            memcpy(edit->pending.value[i],value,sizeof(value));
            edit->stable_since[i]=now;
            edit->observations[i]=1;
        } else {
            if (edit->observations[i]<3) ++edit->observations[i];
            if (edit->observations[i]>=3 && now-edit->stable_since[i]>=FitnessSettleMs) {
                stable.groups|=bit;
                memcpy(stable.value[i],value,sizeof(value));
            }
        }
    }
    if (!stable.groups) return;

    /* A wardrobe or actor transition invalidates observation of this frame. */
    MuscleFrame after;
    if (current_muscle_frame(edit->native.ped,edit->native.owner,edit->native.handle,&after)!=MuscleFrameReady ||
        !same_muscle_layout(&after,&edit->native) || after.frame!=edit->native.frame) {
        edit->pending.groups=0;
        return;
    }
    if (save_fitness_reference(&stable)) {
        edit->reference_error=false;
    } else {
        if (!edit->reference_error) log_line("[Pricilla/body.fitness] reference=save-failed");
        edit->reference_error=true;
        edit->next_reference_io=now+1000;
    }
}

static bool apply_fitness_value(FitnessEdit *edit,unsigned i,float current)
{
    unsigned bit=1u<<i;
    float target=fitness_fat_target(i);
    if (current==target) return true;
    edit->owned&=~bit;
    if (!write_visual_value(&edit->native,edit->slots[i],current,target)) return false;
    edit->restore[i]=current;
    edit->owned|=bit;
    return true;
}

static bool apply_fitness_group(FitnessEdit *edit,unsigned group,const float value[2])
{
    unsigned first=value[1]>fitness_fat_target(2*group+1) ? 1 : 0;
    unsigned i=2*group+first,other=2*group+1-first;
    if (!apply_fitness_value(edit,i,value[first])) return false;
    if (apply_fitness_value(edit,other,value[1-first])) return true;
    /* A failed second write leaves the first side as the title supplied it
       when the same writable frame is still published. */
    float target=fitness_fat_target(i);
    if (value[first]!=target && write_visual_value(&edit->native,edit->slots[i],target,value[first]))
        edit->owned&=~(1u<<i);
    return false;
}

static void release_fitness_values(FitnessEdit *edit)
{
    for (unsigned i=0;i<FitnessFatControls;++i) {
        unsigned bit=1u<<i;
        float current;
        if (!(edit->owned&bit) || !read_visual_value(&edit->native,edit->slots[i],&current)) continue;
        if (current!=fitness_fat_target(i) || write_visual_value(&edit->native,edit->slots[i],current,edit->restore[i]))
            edit->owned&=~bit;
    }
}

static void update_lucia_fitness(ShapeActor *actor,const MuscleFrame *current,MuscleRead status,bool fixed,bool sample_allowed,ULONGLONG now)
{
    FitnessEdit *edit=&actor->fitness;
    if (!lucia_fitness_reference_path[0]) return;
    if (edit->native.ped && (!fixed || !same_muscle_actor(&edit->native,current))) {
        if (edit->owned && native_muscle_owner(edit->native.handle)==edit->native.owner) {
            MuscleFrame old;
            MuscleRead old_status=current_muscle_frame(edit->native.ped,edit->native.owner,edit->native.handle,&old);
            if (old_status==MuscleFrameWaiting) return;
            if (old_status==MuscleFrameReady && same_muscle_actor(&old,&edit->native) && old.store==edit->native.store) {
                if (!same_muscle_layout(&edit->native,&old) && !bind_fitness_layout(edit,&old)) return;
                edit->native.frame=old.frame;
                release_fitness_values(edit);
                if (edit->owned) return;
            }
        }
        edit->native=(MuscleFrame){0};
        edit->pending.groups=edit->owned=0;
        actor->reported_fitness=false;
    }
    if (!fixed || status!=MuscleFrameReady) {
        edit->pending.groups=0;
        return;
    }

    bool layout_changed=!same_muscle_layout(&edit->native,current);
    if (layout_changed && !bind_fitness_layout(edit,current)) return;
    edit->native.frame=current->frame;
    if (actor==shape_actors) poll_fitness_reference(edit,sample_allowed,now);
    else edit->pending.groups=0;
    unsigned found=0,applied=0;
    for (unsigned i=0;i<FitnessFatPairs;++i) {
        float value[2];
        if ((edit->present&(3u<<(2*i)))!=(3u<<(2*i))) continue;
        ++found;
        if (!(lucia_fitness_reference.groups&(1u<<i)) || !read_fitness_group(edit,i,value)) continue;
        if (apply_fitness_group(edit,i,value)) ++applied;
    }
    if (!actor->reported_fitness || found!=actor->found || applied!=actor->fixed) {
        char line[144];
        snprintf(line,sizeof(line),"[Pricilla/body.fitness] handle=%08x fatPairsFound=%u/%u fatPairsFixed=%u/%u",
                 current->handle,found,(unsigned)FitnessFatPairs,applied,(unsigned)FitnessFatPairs);
        log_line(line);
        actor->found=found;
        actor->fixed=applied;
        actor->reported_fitness=true;
    }
}
