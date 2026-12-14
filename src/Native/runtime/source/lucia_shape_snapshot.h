enum {
    ShapeSnapshotMagic=0x32524350, ShapeSnapshotWords=32,
    ShapeSnapshotState=1, ShapeSnapshotPid=2, ShapeSnapshotResult=3,
    ShapeSnapshotFixed=4, ShapeSnapshotFirst=5, ShapeSnapshotHeightRaw=21,
    ShapeSnapshotHandle=22,
    ShapeSnapshotReady=0, ShapeSnapshotBodyOff=1, ShapeSnapshotActorWaiting=2,
    ShapeSnapshotConfigWaiting=3
};
_Static_assert(sizeof(LONG)*ShapeSnapshotWords==128, "shape request mapping size");
_Static_assert(ShapeSnapshotFirst+ShapeFieldCount==ShapeSnapshotHeightRaw, "shape field positions");

static void clear_shape_snapshot(LONG snapshot[ShapeSnapshotWords],LONG status)
{
    snapshot[ShapeSnapshotResult]=status;
    snapshot[ShapeSnapshotFixed]=!lucia_shape_active.muscle_disabled;
    for (unsigned i=ShapeSnapshotFirst;i<=ShapeSnapshotHeightRaw;++i) snapshot[i]=INT32_MIN;
    snapshot[ShapeSnapshotHandle]=0;
}

static void capture_shape_snapshot(uint8_t *ped,uint8_t *owner,uint32_t handle,bool enabled,
                                   LONG snapshot[ShapeSnapshotWords])
{
    clear_shape_snapshot(snapshot,enabled ? ShapeSnapshotActorWaiting : ShapeSnapshotBodyOff);
    if (!enabled) return;
    MuscleFrame frame;
    if (current_muscle_frame(ped,owner,handle,&frame)!=MuscleFrameReady) return;
    bool tracked=same_muscle_layout(&lucia_muscle_edit.native,&frame);
    if (shape_config_changed() || (lucia_shape_active.muscle_disabled &&
        (lucia_fitness_edit.owned || (tracked && ((lucia_muscle_edit.owned&LuciaMuscleMask) ||
         lucia_muscle_edit.fixed_height))))) {
        snapshot[ShapeSnapshotResult]=ShapeSnapshotConfigWaiting;
        return;
    }

    MuscleEdit observed={0};
    if (tracked) {
        observed=lucia_muscle_edit;
        observed.native.frame=frame.frame;
    } else if (!bind_muscle_layout(&observed,&frame)) return;

    for (unsigned field=0;field<ARRAYSIZE(lucia_shape_pairs);++field) {
        const ShapePair *pair=&lucia_shape_pairs[field];
        float more,less;
        if (!read_shape_weight(&observed,pair->more,&more) ||
            !read_shape_weight(&observed,pair->less,&less) || (more!=0.f && less!=0.f) || less>1.f) continue;
        snapshot[ShapeSnapshotFirst+field]=lroundf((more-less)*100.f);
    }

    float height;
    unsigned height_flag=1u<<BreastHeightLess;
    if (read_shape_weight(&observed,BreastHeightLess,&height)) {
        snapshot[ShapeSnapshotHeightRaw]=lroundf(height*100.f);
        if (tracked && observed.fixed_height &&
            height==lucia_visual_target(BreastHeightLess,lucia_fitness_reference.value[FitnessHeightReference][0])) {
            float change=lucia_fitness_reference.value[FitnessHeightReference][0]-height;
            if (change>=-0.5f && change<=0.5f) snapshot[ShapeSnapshotFirst+ShapeHeight]=lroundf(change*100.f);
        } else if (tracked && (observed.owned&height_flag) &&
            height==lucia_visual_target(BreastHeightLess,observed.baseline[BreastHeightLess])) {
            float change=observed.restore[BreastHeightLess]-height;
            if (change>=-0.5f && change<=0.5f) snapshot[ShapeSnapshotFirst+ShapeHeight]=lroundf(change*100.f);
        } else if (tracked && !(observed.owned&height_flag) &&
            (((observed.captured&height_flag) && height==observed.baseline[BreastHeightLess]) ||
             (shape_field_set(ShapeHeight) && !lucia_shape_active.weight[ShapeHeight]))) {
            snapshot[ShapeSnapshotFirst+ShapeHeight]=0;
        }
    }

    for (unsigned i=0;i<LuciaMuscles;++i) {
        float value;
        if ((observed.present&(1u<<i)) && read_muscle_value(&observed,i,&value) && value>=-0.5f && value<=1.5f)
            snapshot[ShapeSnapshotFirst+lucia_muscle_shape_field[i]]=lroundf(value*100.f);
    }

    MuscleFrame after;
    if (current_muscle_frame(ped,owner,handle,&after)!=MuscleFrameReady ||
        !same_muscle_layout(&frame,&after) || frame.frame!=after.frame) {
        clear_shape_snapshot(snapshot,ShapeSnapshotActorWaiting);
        return;
    }
    snapshot[ShapeSnapshotResult]=ShapeSnapshotReady;
    snapshot[ShapeSnapshotHandle]=(LONG)frame.handle;
}

static bool shape_snapshot_is_requested(volatile LONG *mapped,DWORD pid)
{
    return InterlockedCompareExchange(mapped+ShapeSnapshotState,1,1)==1 &&
           mapped[0]==ShapeSnapshotMagic && (DWORD)mapped[ShapeSnapshotPid]==pid;
}

static void poll_lucia_shape_snapshot(uint8_t *ped,uint8_t *owner,uint32_t handle,bool enabled,ULONGLONG now)
{
    static ULONGLONG next;
    if (now<next) return;
    next=now+500;
    DWORD pid=GetCurrentProcessId();
    wchar_t name[64];
    if (swprintf(name,ARRAYSIZE(name),L"Local\\PricillaShapeV2_%lu",(unsigned long)pid)<0) return;
    HANDLE mapping=OpenFileMappingW(FILE_MAP_READ|FILE_MAP_WRITE,FALSE,name);
    if (!mapping) return;
    volatile LONG *mapped=MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,0,0,ShapeSnapshotWords*sizeof(LONG));
    if (mapped) {
        if (shape_snapshot_is_requested(mapped,pid)) {
            LONG snapshot[ShapeSnapshotWords];
            capture_shape_snapshot(ped,owner,handle,enabled,snapshot);
            if (shape_snapshot_is_requested(mapped,pid)) {
                for (unsigned i=ShapeSnapshotResult;i<=ShapeSnapshotHandle;++i) mapped[i]=snapshot[i];
                InterlockedExchange(mapped+ShapeSnapshotState,2);
            }
        }
        UnmapViewOfFile((const void *)mapped);
    }
    CloseHandle(mapping);
}
