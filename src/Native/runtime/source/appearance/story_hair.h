/* Hair is presentation-only. Inspect the native inventory on the title timer;
   render workers never walk inventories or write a player selection. */
#ifdef PRICILLA
static const char *const hair_modes[]={"Pricilla-default","player","shop-preview","story"};
#else
static const char *const hair_modes[]={"Mandy-default","player","shop-preview","story"};
#endif
static const uint32_t stock_kit=0xc3705dc9u,stock_dye=0xafa8b4c2u;
static volatile LONG scene_rig=0x0fffffff;
static bool camera_layout,inventory_layout,scene_layout;
static volatile LONG story_scene;
static uint32_t current_scene_id(void)
{
    return (uint32_t)InterlockedCompareExchange(&story_scene,0,0);
}
static bool cinematic_camera(void)
{
    if (!camera_layout) return false;
    static const unsigned directors[]={0x98c14b0,0x98c14b8,0x98c14c0};
    for (unsigned i=0;i<ARRAYSIZE(directors);++i) {
        uint8_t *d=FIELD(uint8_t *,appearance_game,directors[i]);
        if (d && !FIELD(uint8_t,d,606) && FIELD(uint32_t,d,600)<3) return true;
    }
    return false;
}
static bool story_playing(void)
{
    return cinematic_camera() || InterlockedCompareExchange(&story_scene,0,0)!=0;
}
static void update_scene_identity(void)
{
    static ULONGLONG next;
    ULONGLONG now=GetTickCount64();
    if (now<next) return;
    next=now+75;
    uint32_t id=0;
    if (scene_layout && FIELD(void *,appearance_game,0xa9ecac8))
        id=TITLE(uint32_t (*)(void),0x3145270)();
    InterlockedExchange(&story_scene,(LONG)id);
    if (!story_playing()) return;
    uint32_t rig=RIG_MASK;
    TITLE(void (*)(uint32_t *,uint32_t),0x2bc4950)(&rig,0xb80d84d4u);
    InterlockedExchange(&scene_rig,(LONG)(rig & RIG_MASK));
}
static bool scene_head(uint8_t *view)
{
    if (!view || FIELD(uint8_t,view,0x288)) return false;
    unsigned n=FIELD(uint32_t,view,0x8c);
    uint8_t **sources=FIELD(uint8_t **,view,0x90);
    uint32_t expected=(uint32_t)InterlockedCompareExchange(&scene_rig,0,0);
    if (!n || n>MaxSources || !sources || expected==RIG_MASK) return false;
    for (unsigned i=0;i<n;++i)
        if (sources[i] && (FIELD(uint32_t,sources[i],0x78)&RIG_MASK)==expected) return true;
    return false;
}
static uint8_t *current_owner(uint8_t *ped);
static bool verified_scene_actor(uint8_t *ped,uint8_t *view)
{
    if (!story_playing()) return false;
    uint64_t model=ped_model(ped);
#ifdef PRICILLA
    if (model==DONOR_MODEL) return false;
#endif
    return model && model!=JASON_MODEL && scene_head(view);
}
static bool is_scene_lucia_player(uint8_t *ped)
{
    if (!story_playing()) return false;
#ifdef PRICILLA
    if (ped_model(ped)==DONOR_MODEL) return false;
#endif
    uint8_t *owner=current_owner(ped);
    return owner && scene_head(owner+0xc8);
}
static HairLook read_hair_with_colour(uint8_t *view,bool *explicit_colour)
{
    if (explicit_colour) *explicit_colour=false;
    HairLook look={0};
    unsigned parts=FIELD(uint32_t,view,0x98), mods=FIELD(uint32_t,view,0x1fc);
    if (parts>MaxParts || mods>MaxModifiers) return look;
    bool visible_cut=false;
    for (unsigned i=0;i<parts;++i) {
        RenderPart *group=FIELD(RenderPart *,view,0xa0+(i/3)*8);
        if (!group) return (HairLook){0};
        RenderPart *p=&group[i%3];
        if (!p->kit) continue;
        int slot=worn_slot(p);
        if (slot==Hair && p->geometry && p->dependencies && FIELD(uint32_t,p->dependencies,8)) {
            look.kit=FIELD(uint32_t,p->kit,0);
            look.state=p->definition ? FIELD(uint32_t,p->definition,0x3c) : 0;
            visible_cut=true;
        }
        if (slot==HairColour) look.colour=FIELD(uint32_t,p->kit,0);
    }
    uint8_t **mod=FIELD(uint8_t **,view,0x200);
    for (unsigned i=0;mod && i<mods;++i)
        if (mod[i] && catalog_slot(FIELD(uint32_t,mod[i],0))==HairColour) look.colour=FIELD(uint32_t,mod[i],0);
    if (!visible_cut) return (HairLook){0};
    if (explicit_colour) *explicit_colour=look.colour!=0;
    if (!look.colour) look.colour=stock_dye;
    return look;
}
static HairLook read_hair(uint8_t *view)
{
    return read_hair_with_colour(view,NULL);
}
static bool same_hair(HairLook a,HairLook b)
{
    return a.kit==b.kit && a.colour==b.colour;
}
static bool selected_hair(HairLook look)
{
    return look.kit && (look.kit!=stock_kit || look.colour!=stock_dye);
}
static bool forced_hair(HairLook base,HairLook worn)
{
    if (!base.kit) base=(HairLook){stock_kit,stock_dye,0x44e21c90u};
    return !same_hair(base,worn) || base.state!=worn.state;
}
typedef struct {
    uint8_t *ped,*inventory;
    uint32_t handle,owned;
    HairLook normal,stable;
    ULONGLONG changed,read_at;
    bool player_choice,stable_player_choice,scene,red_dress_equipped;
} HairHistory;
static HairHistory hair_history;

static uint32_t read_wardrobe_items(uint8_t *inventory,bool *red_dress_equipped)
{
    uint32_t salon_item=0;
    *red_dress_equipped=false;
    uint8_t *container=FIELD(uint8_t *,inventory,0x10);
    if (!container) return 0;
    unsigned n=FIELD(uint32_t,container,0x60);
    uint8_t *groups=FIELD(uint8_t *,container,0x68);
    if (!groups || n>4096) return 0;
    for (unsigned i=0;i<n;++i) {
        uint8_t *group=groups+(size_t)i*400;
        for (unsigned j=0;j<16;++j) {
            if (group[j]>=128) continue;
            uint8_t *item=FIELD(uint8_t *,group,32+j*24);
            uint8_t *def=item ? FIELD(uint8_t *,item,0x38) : NULL;
            if (!def) continue;
            uint32_t hash=FIELD(uint32_t,def,8);
            /* The wardrobe's worn flag is item+0x44 bit 0. Ownership alone
               includes unworn colours and other outfits in the same save. */
            if (hash==RED_SEQUIN_DRESS && (FIELD(uint8_t,item,0x44)&1)) {
                uint8_t *parent=FIELD(uint8_t *,item,0x30);
                uint8_t *parent_def=parent ? FIELD(uint8_t *,parent,0x38) : NULL;
                if (parent_def && FIELD(uint32_t,parent_def,8)==0x350bcc77u) *red_dress_equipped=true;
            }
            if (salon_item) continue;
            int slot=catalog_slot(hash);
#ifdef PRICILLA
            if ((slot==Hair && hash!=stock_kit) || (slot==HairColour && hash!=stock_dye)) salon_item=hash;
#else
            if ((slot==Hair && hash!=stock_kit && hash!=mandy_kit[Hair]) ||
                (slot==HairColour && hash!=stock_dye && hash!=mandy_kit[HairColour])) salon_item=hash;
#endif
        }
    }
    return salon_item;
}
static enum HairMode worn_hair_mode(HairHistory *history, HairLook worn, bool camera, ULONGLONG now)
{
    if (camera && !history->scene && history->stable.kit && now-history->changed<1500) {
        history->normal=history->stable;
        history->player_choice=history->stable_player_choice;
    }

    /* Story wardrobe script 17ca1d94 temporarily changes the item's state. */
    bool scripted=worn.kit && worn.state==0xc9da2588u;
    history->scene=camera || scripted;
    if (scripted || (camera && worn.kit && forced_hair(history->normal,worn))) return StoryHair;

    if (!camera && worn.kit) {
        /* The equipped wardrobe is authoritative, including already owned
           styles, free changes and results restored from a save. */
        if (forced_hair(history->normal,worn) || !history->normal.kit) {
            history->stable=history->normal;
            history->stable_player_choice=history->player_choice;
            history->normal=worn;
            history->changed=now;
        }
        if (selected_hair(worn)) history->player_choice=true;
    }
    return history->owned || history->player_choice ? PlayerHair : MandyDefault;
}

static enum HairMode player_hair_mode(uint8_t *ped,HairLook worn)
{
    uint32_t handle=FIELD(uint32_t,ped,0x9c);
    uint8_t *inv=inventory_layout ? TITLE(uint8_t *(*)(uint32_t),0x50ab0d0)(handle) : NULL;
    ULONGLONG now=GetTickCount64();
    HairHistory *h=&hair_history;
    if (h->ped!=ped || h->handle!=handle || (inv && h->inventory && h->inventory!=inv))
        *h=(HairHistory){.ped=ped,.handle=handle};
    if (inv && (inv!=h->inventory || now>=h->read_at)) {
        h->inventory=inv;
        h->owned=read_wardrobe_items(inv,&h->red_dress_equipped);
        h->read_at=now+250;
    }
    if (!inv) h->red_dress_equipped=false;
    return worn_hair_mode(h,worn,story_playing(),now);
}

/* Save identifiers only. An NPC may have a different source order and kit
   pointers from the player, including after a load into a different save. */
typedef struct {
    uint64_t garments;
    unsigned count;
    HairLook hair;
    enum HairMode hair_mode;
} PersonalSelection;

static PersonalSelection outfit_selection(uint8_t *view,HairLook hair,enum HairMode mode)
{
    PersonalSelection result={.hair=hair,.hair_mode=mode};
    unsigned n=FIELD(uint32_t,view,0x98);
    for (unsigned i=0;i<n && n<=MaxParts;++i) {
        RenderPart *group=FIELD(RenderPart *,view,0xa0+(i/3)*8);
        if (!group) return (PersonalSelection){0};
        RenderPart *p=&group[i%3];
        if (!p->kit || !p->definition || !p->geometry || worn_slot(p)>=0) continue;
        uint32_t kit=FIELD(uint32_t,p->kit,0);
        if (body_slot(kit) || body_skin_id(FIELD(uint64_t,p->definition,0x18))) continue;
        uint64_t key=mix_wardrobe(kit,FIELD(uint64_t,p->definition,0x10));
        key=mix_wardrobe(key,FIELD(uint32_t,p->definition,0x3c));
        key=mix_wardrobe(key,FIELD(uint64_t,p->definition,0x50));
        key=mix_wardrobe(key,FIELD(uint32_t,p->definition,0x5c));
        result.garments+=key; /* Selection order may change between owners. */
        ++result.count;
    }
    return result;
}

static bool same_personal_outfit(PersonalSelection a,PersonalSelection b)
{
    return a.count && a.count==b.count && a.garments==b.garments && same_hair(a.hair,b.hair);
}

static bool has_lucia_inventory(uint32_t handle)
{
    if (!inventory_layout) return false;
    uint8_t *inv=TITLE(uint8_t *(*)(uint32_t),0x50ab0d0)(handle);
    uint8_t *container=inv ? FIELD(uint8_t *,inv,0x10) : NULL;
    unsigned n=container ? FIELD(uint32_t,container,0x60) : 0;
    uint8_t *groups=container ? FIELD(uint8_t *,container,0x68) : NULL;
    for (unsigned i=0;groups && n<=4096 && i<n;++i) {
        uint8_t *group=groups+(size_t)i*400;
        for (unsigned j=0;j<16;++j) {
            if (group[j]>=128) continue;
            uint8_t *item=FIELD(uint8_t *,group,32+j*24);
            uint8_t *def=item ? FIELD(uint8_t *,item,0x38) : NULL;
            if (!def || FIELD(uint32_t,def,8)!=0xf31883a7u) continue;
            uint8_t *parent=FIELD(uint8_t *,item,0x30);
            uint8_t *wardrobe=parent ? FIELD(uint8_t *,parent,0x38) : NULL;
            if (wardrobe && FIELD(uint32_t,wardrobe,8)==0x350bcc77u) return true;
        }
    }
    return false;
}
