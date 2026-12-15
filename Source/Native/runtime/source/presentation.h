/* The decoration reader accepts data-only kit records. Keep these out of
   geometry and streaming. They have the same lifetime as the native render. */
static void prepare_makeup(DisplayCopy *copy)
{
    /* The render copy holds each chosen part and its source. */
    memcpy(copy->decal_view,copy->view,ViewBytes);
}
static DisplayCopy *presentation_for(uint8_t *ped,uint8_t *draw,uint8_t *view)
{
    if (!draw || !view || !InterlockedCompareExchange(&appearance_active,0,0)) return NULL;
    if (building && (!ped || ped==building->ped) && draw==FIELD(uint8_t *,building->ped,0x28) &&
        (view==building->view || view==building->owner_view) &&
        (building->reverse_face || (building->actor_generation==actor_generation && building->local_handle==active_target_handle()))) {
        InterlockedIncrement(&CONTAINING_RECORD(building,RetainedDisplay,copy)->readers);
        return building;
    }
    return display_for_skin(FIELD(uint8_t *,draw,0x150),ped,draw,view);
}
typedef void (*ApplyDecor)(uint8_t *,uint8_t *,uint8_t);
typedef void (*ApplySurface)(uint8_t *,uint8_t *);
typedef uint8_t (*KitTags)(unsigned,uint32_t,uint32_t,uint8_t *);
typedef void (*StrandSettings)(uint8_t *,unsigned,uint8_t *,uint8_t *,uint8_t *);
#if defined(PRICILLA) && (!defined(NPC038) || defined(NUANNUAN_FACE))
typedef const uint8_t *(*StrandColour)(uint32_t);
static StrandColour native_strand_colour;
static const uint32_t pricilla_hair_kit=0x9e2dd625u;
/* Native darker ash-blonde palette and its four registered swatch references. */
static const uint32_t pricilla_hair_palette=0xc8f7c3adu;
static const uint32_t pricilla_hair_swatches[]={0x09864665u,0x61b50a1fu,0xd38f6249u,0x3a397cfdu};

static bool pricilla_hair_display(const DisplayCopy *copy,const uint8_t *render)
{
#ifdef NUANNUAN_FACE
    if (!studio_pricilla_template()) return false;
#endif
    return copy && render && render==building_render && copy->face_replaced &&
           copy->hair_replaced && !copy->reverse_face && (copy->donor_slots&(1u<<Hair)) &&
           copy->donor_face.kits[Hair]==pricilla_hair_kit;
}

static bool pricilla_palette_registered(void)
{
    const uint8_t *palette=native_strand_colour ? native_strand_colour(pricilla_hair_palette) : NULL;
    /* The lookup returns the record after its bucket key. The packed card
       colour at +0x14 is a cache that the native colour resolver fills. */
    if (palette && FIELD(uint32_t,palette,0)==pricilla_hair_palette &&
        !memcmp(palette+sizeof(uint32_t),pricilla_hair_swatches,sizeof(pricilla_hair_swatches))) return true;
    static volatile LONG reported;
    if (!InterlockedExchange(&reported,1)) {
        char line[112];
        snprintf(line,sizeof(line),"[NuanNuan/hair.colour] palette=%08x status=unregistered-or-definition-mismatch",pricilla_hair_palette);
        log_line(line);
    }
    return false;
}
#endif
typedef uint8_t *(*KitDefinition)(uint8_t *,uint32_t);
typedef uint8_t *(*ShapeList)(unsigned,uint8_t **);
static ApplyDecor native_decor;
static ApplySurface native_surface;
static StrandSettings native_strands;
static KitTags native_tags;
typedef void (*CollectDecals)(uint8_t *,void *,uint8_t *,void *);
static CollectDecals native_collect_decals;
static const uint32_t makeup_decal[]={0x0da2f3a7,0x3dc3a07f,0xd3c4a91d};
static KitDefinition native_definition;
static ShapeList native_shapes;
static _Thread_local DisplayCopy *decorating;
static _Thread_local RenderPart *strand_part;
static void apply_decor(uint8_t *ped,uint8_t *view,uint8_t flags)
{
    if (!story_ready()) { native_decor(ped,view,flags); return; }
    /* A mission may hand off an already-built ped. Its native decoration
       pass can precede another wardrobe build. Keep the same handle checks. */
    if (!building && !draw_scope && ped && view && !InterlockedCompareExchange(&active_npc_handle,0,0)) {
        uint8_t *viewer=local_ped();
        if (ped!=viewer && ped_model(viewer)==JASON_MODEL) remember_npc_lucia(ped,view);
    }
    DisplayCopy *copy=presentation_for(ped,ped ? FIELD(uint8_t *,ped,0x28) : NULL,view);
    DisplayCopy *outer=decorating;
    decorating=copy && copy->face_replaced ? copy : NULL;
    native_decor(ped,decorating ? copy->decal_view : view,flags);
    decorating=outer;
    finish_reading_display(copy);
}
static void apply_surface(uint8_t *draw,uint8_t *view)
{
    if (!story_ready()) { native_surface(draw,view); return; }
    DisplayCopy *copy=presentation_for(NULL,draw,view);
    native_surface(draw,copy ? copy->view : view);
    finish_reading_display(copy);
}
static uint8_t read_makeup_tags(unsigned family,uint32_t kit,uint32_t tag,uint8_t *out)
{
    DisplayCopy *copy=decorating;
    if (!copy || copy->reverse_face || tag!=0xd9f1087b) return native_tags(family,kit,tag,out);
#if defined(PRICILLA)
    int slot=display_donor_slot(copy,kit);
    if (slot<Blush || slot>Lipstick) return native_tags(family,kit,tag,out);
    unsigned n=FIELD(uint32_t,copy->view,0x8c);
#ifdef NUANNUAN_FACE
    if (copy->native_makeup || !(copy->donor_slots&(1u<<slot))) return native_tags(family,kit,tag,out);
    unsigned source=copy->makeup_source[slot-Blush];
#else
    unsigned source=native_display_source_count(copy);
#endif
    if (source>=n || n>ARRAYSIZE(copy->sources) || !copy->sources[source]) return native_tags(family,kit,tag,out);
    return native_tags(FIELD(uint8_t,copy->sources[source],0x184),kit,tag,out);
#else
    int slot=donor_slot(kit,0);
    if (slot<Blush || slot>Lipstick) return native_tags(family,kit,tag,out);
    unsigned i=(unsigned)slot-Blush, n=FIELD(uint32_t,copy->view,0x8c);
    InterlockedOr(&copy->makeup_visited,1u<<i);
    uint8_t found=native_tags(FIELD(uint8_t,copy->sources[n-1],0x184),kit,tag,out);
    unsigned count=FIELD(uint32_t,out,4);
    uint32_t *data=FIELD(uint32_t *,out,8);
    static uint32_t logged[3];
    uint32_t first=(found && data && count) ? data[0] : 0;
    if (logged[i]!=(kit^first^count)) {
        logged[i]=kit^first^count;
        char line[200];
        snprintf(line,sizeof(line),"[NuanNuan/makeup.decal] slot=%u kit=%08x found=%u count=%u first=%08x 强制曼迪贴花=%ld",
                 i,kit,found,count,first,valentina_mandy_decal);
        log_line(line);
    }
    if (found && data && count<=FIELD(uint32_t,out,0))
        for (unsigned j=0;j<count;++j)
            if (data[j]==makeup_decal[i]) { InterlockedOr(&copy->makeup_tags,1u<<i); return found; }
    /* cs_mandy's decals do not fit Valentina's makeup items (eye seam). */
    if (!InterlockedCompareExchange(&valentina_mandy_decal,0,0)) {
        if (found && count) InterlockedOr(&copy->makeup_tags,1u<<i);
        return found;
    }
    if (!data || !FIELD(uint32_t,out,0)) return found;
    data[0]=makeup_decal[i];
    FIELD(uint32_t,out,4)=1;
    InterlockedOr(&copy->makeup_tags,1u<<i);
    return 1;
#endif
}
static void collect_decals(uint8_t *tags,void *weights,uint8_t *result,void *bank)
{
    DisplayCopy *copy=decorating;
    unsigned mask=0, before=0;
    if (copy && tags && result) {
        uint32_t n=FIELD(uint32_t,tags,4), *keys=FIELD(uint32_t *,tags,8);
        if (keys && n==1) {
            for (unsigned k=0;k<ARRAYSIZE(makeup_decal);++k)
                if (keys[0]==makeup_decal[k]) mask=1u<<k;
        }
        before=FIELD(uint32_t,result,4);
    }
    native_collect_decals(tags,weights,result,bank);
    if (mask && FIELD(uint32_t,result,4)>before) InterlockedOr(&copy->makeup_layers,mask);
}
static bool from_donor_head(const RenderPart *head,uint32_t handle)
{
    if ((handle&MAP_MASK)==MAP_MASK || !head->dependencies) return false;
    unsigned n=FIELD(uint32_t,head->dependencies,8);
    uint8_t *rows=FIELD(uint8_t *,head->dependencies,0);
    for (unsigned i=0;rows && n<=4096 && i<n;++i)
        if (FIELD(uint16_t,rows,i*8+4)<=1 && FIELD(uint32_t,rows,i*8)==handle) return true;
    return false;
}
static uint8_t *read_strand_definition(uint8_t *owner,uint32_t kit)
{
    if (strand_part && FIELD(uint32_t,strand_part->definition,0x50)==kit) return strand_part->definition;
    return native_definition(owner,kit);
}
typedef void (*LodColour)(uint32_t *,uint32_t);
#if !defined(NPC038) || defined(NUANNUAN_FACE)
static LodColour native_lod_colour;
#ifdef PRICILLA_HAIR_TINTS
enum { CardColourRows=64, CardTintTableBytes=0x200 };
typedef void (*CardTints)(uint32_t,const void *);
static CardTints native_card_tints;

static void submit_pricilla_card_tints(uint32_t index,const void *table)
{
    DisplayCopy *copy=building;
    uint8_t *render=building_render;
    if (!pricilla_hair_display(copy,render)) {
        native_card_tints(index,table);
        return;
    }
    InterlockedOr(&copy->hair_colour_stages,CardTintSeen);
    if (!table || index==UINT32_MAX || FIELD(uint32_t,render,0x370)!=index) {
        static volatile LONG reported;
        if (!InterlockedExchange(&reported,1))
            log_line("[NuanNuan/hair.colour] stage=card status=table-unavailable-or-mismatch");
        native_card_tints(index,table);
        return;
    }
    unsigned count=FIELD(uint32_t,render,0x1c), hair=MaxParts;
    const uint8_t *rows=FIELD(uint8_t *,render,0x20);
    for (unsigned i=0;rows && count<=MaxParts && i<count;++i) {
        const uint8_t *row=rows+(size_t)i*0x110;
        if (FIELD(uint32_t,row,0x10)!=pricilla_hair_kit || FIELD(uint32_t,row,0x1c)!=face_category[Hair]) continue;
        if (hair!=MaxParts) { hair=MaxParts; break; }
        hair=i;
    }
    if (hair>=CardColourRows) {
        static volatile LONG reported;
        if (!InterlockedExchange(&reported,1))
            log_line("[NuanNuan/hair.colour] stage=card status=hair-row-unavailable-or-ambiguous");
        native_card_tints(index,table);
        return;
    }
    if (!pricilla_palette_registered()) {
        native_card_tints(index,table);
        return;
    }
    uint32_t tint=0;
    native_lod_colour(&tint,pricilla_hair_palette);
    if (!tint) {
        static volatile LONG reported;
        if (!InterlockedExchange(&reported,1))
            log_line("[NuanNuan/hair.colour] stage=card status=native-colour-unresolved");
        native_card_tints(index,table);
        return;
    }
    /* The title writes each colour with MOVBE after masking the high byte.
       Its synchronous submit copies all 0x200 bytes, including the material
       indices after the first 64 colours. */
    _Alignas(32) uint32_t adjusted[CardTintTableBytes/sizeof(uint32_t)];
    memcpy(adjusted,table,sizeof(adjusted));
    adjusted[hair]=__builtin_bswap32(tint&0x00ffffffu);
    native_card_tints(index,adjusted);
    InterlockedOr(&copy->hair_colour_stages,CardTintApplied);
    static volatile LONG reported;
    if (!InterlockedExchange(&reported,1)) {
        char line[144];
        snprintf(line,sizeof(line),"[NuanNuan/hair.colour] stage=card hairKit=%08x palette=%08x packed=%08x status=applied",
                 pricilla_hair_kit,pricilla_hair_palette,tint);
        log_line(line);
    }
}
#else
static void hair_lod_colour(uint32_t *out,uint32_t colour)
{
#if !defined(PRICILLA)
    if (building && building->hair_replaced && !building->reverse_face) colour=MANDY_HAIR_COLOUR;
#endif
    native_lod_colour(out,colour);
}
#endif
#endif
static void set_strands(uint8_t *render,unsigned idx,uint8_t *ped,uint8_t *view,uint8_t *settings)
{
#if defined(NPC038)
    DisplayCopy *copy=building;
    RenderPart *outer=strand_part;
    if (copy && render && render==building_render && ped==copy->ped && view==copy->view) {
        unsigned count=FIELD(uint32_t,render,0x1c);
        const uint8_t *rows=FIELD(uint8_t *,render,0x20);
        if (rows && idx<count && count<=MaxParts) {
            int slot=npc038_kit_slot(FIELD(uint32_t,rows,(size_t)idx*0x110+0x10));
#ifdef NUANNUAN_FACE
            if (slot<0 && studio_pricilla_template())
                slot=display_donor_slot(copy,FIELD(uint32_t,rows,(size_t)idx*0x110+0x10));
#endif
            if (slot>=Brows && slot<=Hair && (copy->donor_slots&(1u<<slot)))
                strand_part=&copy->donor_face.parts[slot];
        }
    }
    native_strands(render,idx,ped,view,settings);
    strand_part=outer;
#endif
#if defined(PRICILLA) && (!defined(NPC038) || defined(NUANNUAN_FACE))
#ifndef NPC038
    native_strands(render,idx,ped,view,settings);
    DisplayCopy *copy=building;
#endif
    if (!pricilla_hair_display(copy,render) || !ped || ped!=copy->ped || view!=copy->view || !settings) return;
    unsigned count=FIELD(uint32_t,render,0x1c);
    uint8_t *rows=FIELD(uint8_t *,render,0x20);
    if (!rows || idx>=count || count>MaxParts) return;
    uint8_t *row=rows+(size_t)idx*0x110;
    if (FIELD(uint32_t,row,0x10)!=pricilla_hair_kit || FIELD(uint32_t,row,0x1c)!=face_category[Hair]) return;
#ifdef PRICILLA_HAIR_TINTS
    InterlockedOr(&copy->hair_colour_stages,StrandTintSeen);
#endif

    /* The strands record takes a registered palette key. */
    if (!pricilla_palette_registered()) return;
    FIELD(uint32_t,settings,0)=pricilla_hair_palette;
    InterlockedOr(&copy->groom_mask,1u<<Hair);
#ifdef PRICILLA_HAIR_TINTS
    InterlockedOr(&copy->hair_colour_stages,StrandTintApplied);
#endif
    static volatile LONG reported;
    if (!InterlockedExchange(&reported,1)) {
        char line[128];
        snprintf(line,sizeof(line),"[NuanNuan/hair.colour] stage=strand hairKit=%08x palette=%08x status=applied",
                 pricilla_hair_kit,pricilla_hair_palette);
        log_line(line);
    }
#elif !defined(NPC038)
    DisplayCopy *copy=building;
    if (!copy || copy->reverse_face || render!=building_render || view!=copy->view || ped!=copy->ped ||
        idx>=FIELD(uint32_t,render,0x1c) || !FIELD(void *,render,0x20)) {
        native_strands(render,idx,ped,view,settings);
        return;
    }
    uint32_t kit=FIELD(uint32_t,FIELD(uint8_t *,render,0x20),(size_t)idx*0x110+0x10);
    if (!copy->hair_replaced && kit==copy->native_hair) {
        /* The synchronous tint lookup reads the source count and dictionary
           from this view. Exclude Mandy's appended hair palette. */
        _Alignas(32) uint8_t native_view[ViewBytes];
        memcpy(native_view,view,ViewBytes);
        unsigned n=FIELD(uint32_t,view,0x8c)-1;
        FIELD(uint32_t,native_view,0x88)=FIELD(uint32_t,native_view,0x8c)=n;
        FIELD(uint32_t,native_view,0x230)=FIELD(uint32_t,native_view,0x234)=n;
        native_strands(render,idx,ped,native_view,settings);
        return;
    }
    int slot=donor_slot(kit,0);
    if ((slot==Hair && !copy->hair_replaced) || (slot!=Hair && slot!=Brows && slot!=Lashes)) { native_strands(render,idx,ped,view,settings); return; }
    RenderPart *outer=strand_part;
    strand_part=TITLE(RenderPart *(*)(uint8_t *,uint32_t),0x27a9f10)(view,kit);
    native_strands(render,idx,ped,view,settings);
    strand_part=outer;
    uint32_t colour=slot==Hair ? MANDY_HAIR_COLOUR : slot==Brows ? 0x3f54fb32u : 0xce50636eu;
    if (TITLE(void *(*)(uint32_t),0x874610)(colour)) {
        FIELD(uint32_t,settings,0)=colour;
        InterlockedOr(&copy->groom_mask,1u<<slot);
    }
    if (slot==Hair && TITLE(void *(*)(uint32_t),0x53e4c0)(MANDY_HAIR_STYLE))
        FIELD(uint32_t,settings,4)=MANDY_HAIR_STYLE;
#endif
}
static uint8_t *read_shape_list(unsigned count,uint8_t **sources)
{
    if (count>1 && uses_mandy_face(sources)) return native_shapes(native_display_source_count(building),sources);
    return native_shapes(count,sources);
}
