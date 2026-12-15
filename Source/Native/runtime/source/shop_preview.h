/* Snapshot the wardrobe the shop is drawing, including uncommitted changes.
   A secondary ped must share the active character's head and a wardrobe
   source or equipped pieces. Never spawn one or write an outfit back. */
typedef struct {
    uint32_t handle;
    uint8_t *ped,*view,*draw;
    ULONGLONG touched;
    bool applied;
#ifdef NUANNUAN_FACE
    ULONGLONG palette_retry_until, hair_retry_until;
#endif
} ShopWardrobe;
static ShopWardrobe shops[8];
static SRWLOCK shops_lock=SRWLOCK_INIT;
static _Thread_local bool retrying_shop;
#ifdef NUANNUAN_FACE
static void refresh_studio_palette_shops(ULONGLONG now)
{
    AcquireSRWLockExclusive(&shops_lock);
    for (unsigned i=0;i<ARRAYSIZE(shops);++i)
        if (shops[i].ped && shops[i].applied) shops[i].palette_retry_until=now+30000;
    ReleaseSRWLockExclusive(&shops_lock);
}
static void refresh_studio_hair_shops(ULONGLONG now)
{
    // Home only queues already verified previews. Reuse the existing title
    // refresh pass; a successful rebuild clears the request immediately.
    AcquireSRWLockExclusive(&shops_lock);
    for (unsigned i=0;i<ARRAYSIZE(shops);++i)
        if (shops[i].ped && shops[i].applied) shops[i].hair_retry_until=now+3000;
    ReleaseSRWLockExclusive(&shops_lock);
}
static enum HairMode studio_shop_hair(const DisplayCopy *anchor,HairLook look,bool preview,
                                      bool camera,bool actor,bool explicit_colour)
{
    // A shop clone inherits the player's pre-existing salon hair. Neither
    // ownership nor an earlier preview in the same render proves a new choice.
    // read_hair substitutes stock dye if an outfit omits the dye row.
    bool candidate=preview && !actor && !camera && anchor && look.kit && anchor->native_look.kit &&
        look.state!=0xc9da2588u && anchor->native_look.state!=0xc9da2588u;
    if (candidate && (look.kit!=anchor->native_look.kit ||
        (explicit_colour && look.colour && look.colour!=anchor->native_look.colour)))
        return valentina_hair_mode(PreviewHair);
    return valentina_hair_mode(MandyDefault);
}
static void inherit_studio_tone(DonorFace *face,const DisplayCopy *anchor)
{
    face->skin_tone=effective_studio_tone(anchor);
    face->skin_tone_origin=face->skin_tone ? anchor->donor_face.skin_tone_origin : Npc038OriginalTone;
}
#endif
static void remember_shop(uint8_t *ped,uint8_t *view,bool applied)
{
    uint32_t handle=FIELD(uint32_t,ped,0x9c);
    if ((handle&0x3e0000u)!=0x60000u) return;
#ifdef STUDIO_CORE
    uint8_t *owner=face_core_owner(handle);
#else
    uint8_t *owner=TITLE(uint8_t *(*)(uint32_t),0x50a16e0)(handle);
#endif
    if (!owner || owner+0xc8!=view || (FIELD(uintptr_t,owner,8)&~(uintptr_t)15)!=(uintptr_t)ped) return;
    AcquireSRWLockExclusive(&shops_lock);
    unsigned slot=0;
    for (unsigned i=0;i<ARRAYSIZE(shops);++i) {
        if (shops[i].ped==ped && shops[i].handle==handle) { slot=i; break; }
        if (!shops[i].ped || shops[i].touched<shops[slot].touched) slot=i;
    }
    ShopWardrobe saved={.handle=handle,.ped=ped,.view=view,.draw=FIELD(uint8_t *,ped,0x28),
                        .touched=GetTickCount64(),.applied=applied};
#ifdef NUANNUAN_FACE
    if (!applied && shops[slot].ped==ped && shops[slot].handle==handle &&
        (saved.touched<shops[slot].palette_retry_until || saved.touched<shops[slot].hair_retry_until)) {
        saved.palette_retry_until=shops[slot].palette_retry_until;
        saved.hair_retry_until=shops[slot].hair_retry_until;
        saved.applied=shops[slot].applied;
    }
#endif
    shops[slot]=saved;
    ReleaseSRWLockExclusive(&shops_lock);
#ifdef PRICILLA_VALENTINA_BODY
    if (applied && ped_model(ped)==LUCIA_MODEL && InterlockedCompareExchange(&body_enabled,0,0))
        remember_body_actor(ped);
#endif
}
static bool preview_of(const DisplayCopy *anchor,uint8_t *view)
{
    if (view==anchor->owner_view) return true;
    unsigned sources=FIELD(uint32_t,view,0x8c),parts=FIELD(uint32_t,view,0x98);
    uint8_t **items=FIELD(uint8_t **,view,0x90);
    if (!sources || sources>MaxSources || !items || !parts || parts>MaxParts) return false;
    unsigned originals=native_display_source_count(anchor);
    bool shared=false,head=false;
    unsigned clothing=0;
    for (unsigned i=0;i<sources && !shared;++i)
        for (unsigned j=0;j<originals;++j) if (items[i]==anchor->sources[j]) { shared=true; break; }
    for (unsigned i=0;i<parts;++i) {
        RenderPart *group=FIELD(RenderPart *,view,0xa0+(i/3)*8);
        if (!group) return false;
        RenderPart *part=&group[i%3];
        if (!part->kit) continue;
        uint32_t kit=FIELD(uint32_t,part->kit,0);
        if (kit==anchor->native_head) head=true;
        if (has_layer(anchor->garments,anchor->garment_count,kit)) ++clothing;
    }
    /* Changing the entire outfit can replace every garment in a shop view.
       The same underlying character wardrobe and native head still identify it. */
    return head && ((originals && items[0] && items[0]==anchor->sources[0]) ||
                    (shared && clothing) || clothing>=3);
}
static bool same_selection(DisplayCopy *copy,uint8_t *ped,uint8_t *view,uint64_t key)
{
    uint32_t n=FIELD(uint32_t,view,0x8c);
    return (!ped || (copy->ped==ped && copy->player_handle==FIELD(uint32_t,ped,0x9c))) &&
        copy->owner_view==view && key==copy->wardrobe && n<=MaxSources &&
        n==native_display_source_count(copy) && FIELD(uint32_t,view,0x234)==n &&
        FIELD(void *,view,0x90) && FIELD(void *,view,0x238) &&
        !memcmp(copy->sources,FIELD(void *,view,0x90),n*sizeof(void *)) &&
        !memcmp(copy->detail,FIELD(void *,view,0x238),n);
}
#ifdef PRICILLA_VALENTINA_BODY
/* Title timer only. A retained shop render, current player render and their
   live wardrobes must all agree. A shared model alone is never sufficient. */
static bool body_preview_matches(uint8_t *ped,uint8_t *view,uint8_t *target)
{
    if (!target || ped==target || ped_model(ped)!=LUCIA_MODEL || ped_model(target)!=LUCIA_MODEL ||
        FIELD(uint8_t,view,0x288)) return false;
    uint8_t *draw=FIELD(uint8_t *,ped,0x28),*anchor_draw=FIELD(uint8_t *,target,0x28);
    uint8_t *render=draw ? FIELD(uint8_t *,draw,0x150) : NULL;
    uint8_t *primary=anchor_draw ? FIELD(uint8_t *,anchor_draw,0x150) : NULL;
    uint32_t handle=FIELD(uint32_t,target,0x9c);
    if (!render || !primary || primary==render || !native_muscle_owner) return false;
    uint8_t *owner=native_muscle_owner(handle);
    if (!owner || (FIELD(uintptr_t,owner,8)&~(uintptr_t)15)!=(uintptr_t)target) return false;
    bool matched=false,preview=false;
    AcquireSRWLockShared(&displays_lock);
    for (unsigned i=PlayerSlots;i<DisplaySlots;++i) {
        DisplayCopy *copy=&retained[i].copy;
        if (slot_render(i)==render && copy->actor_generation==actor_generation && copy->ped==ped &&
            copy->draw==draw && copy->player_handle==FIELD(uint32_t,ped,0x9c) && copy->local_handle==handle &&
            copy->owner_view==view && copy->face_replaced && !copy->scene_actor) { preview=true; break; }
    }
    for (unsigned i=0;preview && i<PlayerSlots;++i) {
        DisplayCopy *a=&retained[i].copy;
        if (slot_render(i)==primary && a->actor_generation==actor_generation && a->ped==target &&
            a->draw==anchor_draw && a->local_handle==handle && a->player_handle==handle &&
            a->owner_view==owner+WardrobeViewOffset && a->face_replaced && preview_of(a,view)) {
            matched=true;
            break;
        }
    }
    ReleaseSRWLockShared(&displays_lock);
    return matched;
}
static bool selected_body_actor(uint8_t *ped,uint8_t *view)
{
    return body_actor(ped,view) || body_preview_matches(ped,view,
        InterlockedCompareExchangePointer((void *volatile *)&pricilla_body_target,NULL,NULL));
}
static void track_body_previews(void)
{
    if (!native_muscle_owner) return;
    ShopWardrobe pending[ARRAYSIZE(shops)];
    AcquireSRWLockShared(&shops_lock);
    memcpy(pending,shops,sizeof(pending));
    ReleaseSRWLockShared(&shops_lock);
    uint8_t *target=InterlockedCompareExchangePointer((void *volatile *)&pricilla_body_target,NULL,NULL);
    if (!target) return;
    for (unsigned i=0;i<ARRAYSIZE(pending);++i) {
        ShopWardrobe *s=&pending[i];
        if (!s->applied || !s->ped || s->ped==target) continue;
        uint8_t *owner=native_muscle_owner(s->handle);
        if (owner && owner+WardrobeViewOffset==s->view &&
            (FIELD(uintptr_t,owner,8)&~(uintptr_t)15)==(uintptr_t)s->ped &&
            FIELD(uint32_t,s->ped,0x9c)==s->handle && FIELD(uint8_t *,s->ped,0x28)==s->draw &&
            body_preview_matches(s->ped,s->view,target)) remember_body_actor(s->ped);
    }
}
#endif
static bool build_wardrobe_view(uint8_t *render,uint8_t *ped,uint8_t *view,uint8_t *player,uint32_t target_handle,bool actor,unsigned flags,uint8_t queued)
{
#ifdef PRICILLA
    if (ped_model(ped)==DONOR_MODEL || (!npc_lucia_identity(ped,view) && !verified_scene_actor(ped,view)))
        return false;
#endif
    if (FIELD(uint8_t,view,0x288)) {
        /* The engine can rebuild an existing render mid-selection. Use only
           the look owned by that same render, never a different actor's view. */
        DisplayCopy *current=display_for_skin(render,ped,FIELD(uint8_t *,ped,0x28),view);
#ifdef NUANNUAN_FACE
        if (current) {
            AcquireSRWLockShared(&displays_lock);
            bool up_to_date=(current->native_makeup || saved_makeup_current(&current->donor_face)) &&
                current->hair_mode==valentina_hair_mode(current->hair_mode) &&
                (current->hair_mode!=PreviewHair || (!actor && !story_playing())) &&
                (!current->hair_replaced || studio_groom_ready(&current->donor_face));
            ReleaseSRWLockShared(&displays_lock);
            if (!up_to_date) {
                finish_reading_display(current);
                current=NULL;
            }
        }
#endif
        if (current) {
            build_snapshot(render,ped,current,flags,queued);
            finish_reading_display(current);
        }
        if (ped==player) InterlockedExchange(&needs_draw,1);
        else if (!retrying_shop) remember_shop(ped,view,false);
        return current!=NULL;
    }
    uint64_t key;
    if (!wardrobe_key(view,&key)) return false;
#ifdef NUANNUAN_FACE
    bool explicit_colour=false;
    HairLook look=read_hair_with_colour(view,&explicit_colour);
#else
    HairLook look=read_hair(view);
#endif
    bool camera=story_playing();
    AcquireSRWLockExclusive(&displays_lock);
    RetainedDisplay *free_slot=NULL;
    DisplayCopy *anchor=NULL,*latest=NULL;
    uint8_t *draw=player ? FIELD(uint8_t *,player,0x28) : NULL;
    uint8_t *current=draw ? FIELD(uint8_t *,draw,0x150) : NULL;
    bool anchor_is_current=false;
#ifdef NUANNUAN_FACE
    const DisplayCopy *hair_anchor=NULL;
#else
    bool saw_other_hair=false;
#endif
    for (unsigned i=0;i<ARRAYSIZE(retained);++i) {
        uint8_t *owned=slot_render(i);
        if (owned==RETIRED_RENDER) continue;
        DisplayCopy *copy=&retained[i].copy;
        if (!owned) {
            if (i>=PlayerSlots && !free_slot) free_slot=&retained[i];
            continue;
        }
        if (copy->actor_generation!=actor_generation) continue;
        if (owned==render && copy->local_handle==target_handle && copy->ped==ped &&
            copy->owner_view==view && (!latest || copy->published>latest->published)) latest=copy;
        bool is_current=owned==current;
        if ((!player || copy->ped==player) && copy->local_handle==target_handle && copy->player_handle==target_handle && copy->face_replaced &&
            (!anchor || (is_current && !anchor_is_current) ||
             (is_current==anchor_is_current && copy->published>anchor->published))) {
            anchor=copy;
            anchor_is_current=is_current;
#ifdef NUANNUAN_FACE
            // Player slots precede all secondary slots. Preserve this native
            // baseline even when the current render itself is a preview.
            if (i<PlayerSlots) hair_anchor=copy;
#endif
        }
#ifndef NUANNUAN_FACE
        if (!camera && i>=PlayerSlots && copy->ped==ped && copy->player_handle==FIELD(uint32_t,ped,0x9c) &&
            copy->owner_view==view && copy->hair_mode==PreviewHair) saw_other_hair=true;
#endif
    }
    bool preview=anchor && (ped!=player || anchor->owner_view!=view);
#ifdef NUANNUAN_FACE
    const bool native_makeup=native_makeup_for(target_handle);
    HairLook equipped=hair_anchor ? hair_anchor->native_look : (HairLook){0};
    bool hair_preview=hair_anchor && (ped!=player || hair_anchor->owner_view!=view);
    enum HairMode mode=studio_shop_hair(hair_anchor,look,hair_preview,camera,actor,explicit_colour);
#else
    enum HairMode mode=anchor ? anchor->hair_mode : MandyDefault;
    if (look.state==0xc9da2588u || (camera && anchor && forced_hair(anchor->native_look,look))) mode=StoryHair;
    if (mode!=StoryHair && !camera && preview && look.kit &&
        (saw_other_hair || !same_hair(anchor->native_look,look) ||
         (mode==MandyDefault && selected_hair(look)))) mode=PreviewHair;
    mode=valentina_hair_mode(mode);
#endif
    if (latest && latest->face_replaced && latest->hair_mode==mode &&
#ifdef NUANNUAN_FACE
        same_hair(latest->native_look,look) && latest->native_look.state==look.state &&
        (!latest->hair_replaced || studio_groom_ready(&latest->donor_face)) &&
        latest->hair_replaced==(mode==MandyDefault && look.kit &&
            studio_groom_ready(anchor ? &anchor->donor_face : &latest->donor_face)) &&
        latest->native_makeup==native_makeup && (native_makeup || saved_makeup_current(&latest->donor_face)) &&
#endif
#ifdef NUANNUAN_FACE
        (!anchor || latest->donor_face.skin_tone==effective_studio_tone(anchor)) &&
#elif defined(NPC038)
        (!anchor || (latest->donor_face.skin_tone==anchor->donor_face.skin_tone &&
                     latest->donor_face.skin_tone_origin==anchor->donor_face.skin_tone_origin)) &&
#endif
        same_selection(latest,ped,view,key)) {
        InterlockedIncrement(&CONTAINING_RECORD(latest,RetainedDisplay,copy)->readers);
        ReleaseSRWLockExclusive(&displays_lock);
        build_snapshot(render,ped,latest,flags,queued);
#ifdef NUANNUAN_FACE
        if (ped!=player && retrying_shop) remember_shop(ped,view,true);
#endif
        finish_reading_display(latest);
        return true;
    }
    if (!anchor || !free_slot || (ped!=player && !actor && !preview_of(anchor,view))) {
        bool wait=(!anchor || !free_slot) && ped!=player && !retrying_shop;
        ReleaseSRWLockExclusive(&displays_lock);
        if (wait) remember_shop(ped,view,false);
        return false;
    }
    DisplayCopy *copy=&free_slot->copy;
    copy->native_look=look;
    copy->hair_mode=mode;
    copy->input_rig=RIG_MASK;
    copy->scene_actor=actor || anchor->scene_actor;
    unsigned donor_index=native_display_source_count(anchor);
    bool same_player_outfit=ped==player && anchor->owner_view==view && anchor->wardrobe==key;
    const DonorFace *face=&anchor->donor_face;
#ifdef NUANNUAN_FACE
    DonorFace refreshed=*face;
    inherit_studio_tone(&refreshed,anchor);
    copy->native_makeup=native_makeup;
    if (!native_makeup) refresh_preview_makeup(&refreshed);
    face=&refreshed;
#endif
    if (copy_for_drawing(copy,view,anchor->sources[donor_index],face,
                         same_player_outfit && anchor->red_normal_groups)) {
        ReleaseSRWLockExclusive(&displays_lock);
        if (ped!=player && !retrying_shop) remember_shop(ped,view,false);
        return false;
    }
    /* A cutscene may get a separate wardrobe with none of the player's
       texture banks. Keep the banks which actually satisfied residency. */
    if (ped!=player || view!=anchor->owner_view) {
        unsigned n=FIELD(uint32_t,copy->view,0x244);
        unsigned k=copy->face_bank_list.count;
        unsigned m=FIELD(uint32_t,anchor->view,0x244);
        for (unsigned i=0;i<m && i<MaxViewBanks;++i) {
            n=add_bank(copy->banks,n,anchor->banks[i]);
            k=add_bank(copy->face_banks,k,anchor->banks[i]);
        }
        copy->face_bank_list.count=copy->face_bank_list.capacity=k;
        FIELD(uint32_t,copy->view,0x240)=FIELD(uint32_t,copy->view,0x244)=n;
    }
    copy->ped=ped;
    copy->actor_generation=anchor->actor_generation;
    copy->draw=FIELD(uint8_t *,ped,0x28);
    copy->local_handle=target_handle;
    copy->player_handle=FIELD(uint32_t,ped,0x9c);
    copy->owner_view=view;
    copy->wardrobe=key;
    hold_banks(copy);
    InterlockedIncrement(&free_slot->readers);
    publish_display(free_slot,render);
    ReleaseSRWLockExclusive(&displays_lock);
    build_snapshot(render,ped,copy,flags,queued);
    if (ped!=player) remember_shop(ped,view,true);
    if (preview) {
#ifdef NPC038
        char tone[208];
        describe_npc038_tone(copy,render,tone,sizeof(tone));
#else
        const char *tone="";
#endif
        char message[544];
        snprintf(message,sizeof(message),"[NuanNuan/shop.preview] path=%s handle=%08x hairKit=%08x renderKit=%08x hair=%s face=%u layers=%u skin=" DONOR_NAME " channels=%04x%s",
                 actor ? "cutscene-Lucia" : ped!=player ? "wardrobe-copy" : "player-view",copy->player_handle,copy->native_hair,
                 bound_hair_kit(render,copy),hair_modes[mode],copy->face_replaced,copy->overlay_applied,copy->skin_channels,tone);
#ifdef NUANNUAN_FACE
        size_t n=strlen(message);
        snprintf(message+n,sizeof(message)-n," equipped=%08x/%08x dye=%08x explicit=%u state=%08x camera=%u replaced=%u",
                 equipped.kit,equipped.colour,look.colour,explicit_colour,look.state,camera,copy->hair_replaced);
#endif
        log_line(message);
    } else InterlockedExchange(&needs_draw,1);
    finish_reading_display(copy);
    return true;
}
