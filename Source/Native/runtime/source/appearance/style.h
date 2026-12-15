/* These FR1 skin kits identify a body region. Different clothing cuts can
   use the same state and skin textures while selecting different drawables. */
static int body_slot(uint32_t kit)
{
    switch (kit) {
    case 0x492eee75: case 0x6675a3a8: case 0xc4a50ff5: return 1;
    case 0x06bed6f8: case 0x07d27af3: return 2;
    default: return 0;
    }
}
static int body_skin_id(uint64_t key)
{
    switch (key) {
    case UINT64_C(0x61210a63220f6879):
    case UINT64_C(0xcb95198f8a74cb70):
    case MANDY_UPPER: return 1;
    case UINT64_C(0xf108653387cdfddd):
    case UINT64_C(0x684784bdaaf9dd3c):
    case MANDY_LOWER: return 2;
    default: return 0;
    }
}
enum { UpperSkinZone=1, SkinNormalChannel=1, WardrobeNormalOffset=0x18 };
#if !defined(PRICILLA) || defined(NPC038)
/* A nonzero result is the bucket/entry index plus one. */
static unsigned insert_tag(TagBucket *table,unsigned n,uint32_t key,uint32_t value,unsigned *entries)
{
    for (unsigned probe=0;probe<n;++probe) {
        unsigned index=((key>>7)+probe)&(n-1);
        TagBucket *b=&table[index];
        for (unsigned j=0;j<16;++j) {
            if (b->ctrl[j]==0x80) {
                b->ctrl[j]=key&127;
                b->entry[j].key=key;
                b->entry[j].value=value;
                ++*entries;
                return index*16+j+1;
            }
            if (b->ctrl[j]==(key&127) && b->entry[j].key==key) {
                b->entry[j].value=value;
                return index*16+j+1;
            }
        }
    }
    return 0;
}
#endif
#ifdef NPC038
#ifdef NUANNUAN_FACE
#include "studio_skin_palette.h"
#else
#include "pricilla_skin.h"
#endif

typedef struct { uint32_t rgb[3],tone; } Npc038RenderSkin;
_Static_assert(sizeof(Npc038RenderSkin)==16,"native skin colour fields");

static bool read_npc038_render_skin(const uint8_t *render,Npc038RenderSkin *skin)
{
    uintptr_t address=(uintptr_t)render;
    return address && address<=UINTPTR_MAX-Npc038RenderColours-sizeof(*skin) &&
           read_npc038_memory((const void *)(address+Npc038RenderColours),skin,sizeof(*skin));
}

static const char *copy_npc038_tone(DisplayCopy *copy)
{
#ifdef NUANNUAN_FACE
    if (!copy->donor_face.skin_tone) return "player-native";
#endif
    if (!copy->face_replaced || !copy->donor_face.skin_tone) return "unverified-donor";
    unsigned buckets=FIELD(uint32_t,copy->view,0x208), entries=FIELD(uint32_t,copy->view,0x20c);
    const TagBucket *native=FIELD(TagBucket *,copy->view,0x210);
    if (!buckets && !entries) return "no-native-tags";
    if (!native || native==copy->tags || !buckets || buckets>4096 ||
        (buckets&(buckets-1)) || entries>buckets*16) return "invalid-native-tags";

    size_t bytes=(size_t)buckets*sizeof(*native);
    if (buckets>copy->tag_capacity) {
        TagBucket *data=_aligned_malloc(bytes,16);
        if (!data) return "allocation-failed";
        _aligned_free(copy->tags);
        copy->tags=data;
        copy->tag_capacity=buckets;
    }
    if (!read_npc038_memory(native,copy->tags,bytes)) return "unreadable-native-tags";
    unsigned tone_slot=buckets*16, count=0;
    for (unsigned i=0;i<buckets;++i) {
        const TagBucket *bucket=&copy->tags[i];
        for (unsigned j=0;j<16;++j) {
            if (bucket->ctrl[j]>=128) continue;
            ++count;
            if (bucket->entry[j].key!=Npc038ToneTag) continue;
            if (tone_slot!=buckets*16 || bucket->ctrl[j]!=(Npc038ToneTag&127))
                return "invalid-tone-tag";
            tone_slot=i*16+j;
        }
    }
    if (count!=entries) return "invalid-native-tags";

    copy->original_tone_found=tone_slot!=buckets*16;
    if (copy->original_tone_found) {
        TagBucket *bucket=&copy->tags[tone_slot/16];
        copy->original_tone=bucket->entry[tone_slot%16].value;
        bucket->entry[tone_slot%16].value=copy->donor_face.skin_tone;
    } else {
        /* The recipient may leave this property implicit. Preserve every
           occupied tag and all bucket positions when adding the donor value. */
        unsigned inserted=insert_tag(copy->tags,buckets,Npc038ToneTag,copy->donor_face.skin_tone,&entries);
        if (!inserted) return "native-tags-full";
        tone_slot=inserted-1;
    }
    copy->tone_slot=tone_slot;
    FIELD(uint32_t,copy->view,0x20c)=entries;
    FIELD(TagBucket *,copy->view,0x210)=copy->tags;
    return NULL;
}

#ifdef NUANNUAN_FACE
static uint32_t effective_studio_tone(const DisplayCopy *copy)
{
    return copy && copy->face_replaced && !copy->tone_fallback ? copy->donor_face.skin_tone : 0;
}
#endif

static void describe_npc038_tone(const DisplayCopy *copy,const uint8_t *render,char *text,size_t capacity)
{
    if (copy->tone_fallback) {
        snprintf(text,capacity," tone=preserved toneStatus=%s",copy->tone_fallback);
        return;
    }
    unsigned i=copy->tone_slot/16, j=copy->tone_slot%16;
    const TagBucket *tags=FIELD(TagBucket *,copy->view,0x210);
    if (!tags || tags!=copy->tags || i>=FIELD(uint32_t,copy->view,0x208) ||
        i>=copy->tag_capacity || tags[i].ctrl[j]!=(Npc038ToneTag&127) || tags[i].entry[j].key!=Npc038ToneTag) {
        snprintf(text,capacity," tone=unavailable toneStatus=view-readback-failed");
        return;
    }
    char original[9]="missing";
    if (copy->original_tone_found) snprintf(original,sizeof(original),"%08x",copy->original_tone);
    Npc038RenderSkin skin;
    const uint32_t submitted=tags[i].entry[j].value;
    if (read_npc038_render_skin(render,&skin)) {
        snprintf(text,capacity," toneTag=%08x toneOriginal=%s toneView=%08x toneRender=%08x skinRGB=%08x/%08x/%08x toneStatus=%s toneSource=%s",
                 Npc038ToneTag,original,submitted,skin.tone,skin.rgb[0],skin.rgb[1],
                 skin.rgb[2],skin.tone==copy->donor_face.skin_tone && submitted==skin.tone
                     ? "verified-native-view" : "render-unconfirmed",npc038_tone_origin(copy->donor_face.skin_tone_origin));
    } else {
        snprintf(text,capacity," toneTag=%08x toneOriginal=%s toneView=%08x toneStatus=render-unreadable",
                 Npc038ToneTag,original,submitted);
    }
}
#endif
#ifndef PRICILLA
static unsigned append_wardrobe_normal_textures(uint8_t *view,uint64_t *keys,unsigned count,unsigned capacity)
{
    unsigned parts=FIELD(uint32_t,view,0x98);
    if (parts>MaxParts) return count;
    for (unsigned i=0;i<parts;++i) {
        RenderPart *group=FIELD(RenderPart *,view,0xa0+(i/3)*8);
        if (!group) continue;
        const RenderPart *part=&group[i%3];
        const uint8_t *deps=part->dependencies;
        if (!part->kit || !part->definition || !part->geometry || !deps ||
            FIELD(void *,part->geometry,WardrobeNormalOffset)) continue;
        if (body_slot(FIELD(uint32_t,part->kit,0))!=UpperSkinZone &&
            body_skin_id(FIELD(uint64_t,part->definition,0x18))!=UpperSkinZone) continue;
        /* The wardrobe compiler emits a texture key and a role for each of
           the four normal variants (0x91..0x94) into these parallel arrays. */
        unsigned n=FIELD(uint32_t,deps,0x28);
        const uint64_t *textures=FIELD(uint64_t *,deps,0x10);
        const uint16_t *roles=FIELD(uint16_t *,deps,0x20);
        if (n>4096 || !textures || !roles) continue;
        for (unsigned j=0;j<n && count<capacity;++j) {
            if (roles[j]<0x91 || roles[j]>0x94 || !textures[j]) continue;
            unsigned k=0;
            while (k<count && keys[k]!=textures[j]) ++k;
            if (k==count) keys[count++]=textures[j];
        }
    }
    return count;
}
#endif
#ifdef PRICILLA
static unsigned apply_donor_face_surface(uint8_t *geometry,const DonorFace *face)
{
    unsigned channels=0;
    for (unsigned ch=0;ch<5;++ch) {
        uint8_t *material=ch ? face->surface[0][ch] : face->skin;
        if (!material) continue;
        FIELD(uint8_t *,geometry,0x10+8*ch)=material;
        channels|=1u<<ch;
    }
    return channels;
}
#else
static unsigned apply_reference_surface(uint8_t *geometry,uint8_t *definition,
                                    const DonorFace *face,unsigned zone)
{
    const RenderPart *donor=zone ? &face->body[zone-1] : &face->parts[Head];
    unsigned applied=0;
    for (unsigned ch=0;ch<5;++ch) {
        /* A state-dependent normal has no direct descriptor. The compiler
           puts four alternatives in the outfit source and clears the slot.
           Preserve both that choice and the asset ID that produced it. */
        if (zone==UpperSkinZone && ch==SkinNormalChannel) continue;
        /* Channels 3 and 4 of the head are still cs_mandy's assets;
           valentina_own_aux keeps the donor head's own pointers instead. */
        if (zone==0 && ch>=3 && InterlockedCompareExchange(&valentina_own_aux,0,0)) continue;
        if (ch<3) FIELD(uint64_t,definition,0x18+8*ch)=mandy_surfaces[zone][ch];
        FIELD(uint8_t *,geometry,0x10+8*ch)=face->surface[zone][ch];
        applied|=1u<<(zone*5+ch);
    }
    memcpy(definition+0x58,donor->definition+0x58,11);
    /* The two 64-bit fields at 0x38 and 0x40 come from kit/state lookups.
       Keep the upper wardrobe item's entries alongside its normal selection. */
    if (zone!=UpperSkinZone) memcpy(geometry+0x38,donor->geometry+0x38,0x10);
    memcpy(geometry+0x48,donor->geometry+0x48,0x10);
    return applied;
}
static void dress_body(DisplayCopy *copy, RenderPart *part, unsigned index, const DonorFace *face)
{
    if (!part->kit || !part->definition || !part->geometry || !FIELD(void *,part->geometry,0)) return;
    int slot=body_slot(FIELD(uint32_t,part->kit,0));
    if (!slot) slot=body_skin_id(FIELD(uint64_t,part->definition,0x18));
    if (!slot) {
        uint64_t drawable=FIELD(uint64_t,part->definition,0x10);
        for (unsigned i=0;drawable && i<2;++i)
            if (drawable==FIELD(uint64_t,face->body[i].definition,0x10)) slot=(int)i+1;
    }
    if (!slot) return;
    uint8_t *geometry=copy->body[index].geometry, *definition=copy->body[index].definition;
    copy->body[index].skin=(SkinBinding){FIELD(uint8_t *,part->geometry,0x10),NULL,slot==1 ? face->upper : face->lower,part->geometry,geometry};
    const RenderPart *donor=&face->body[slot-1];
    /* Keep each upper kit's drawable, source and clipping dependencies.
       The wardrobe can supply two upper kits with the same state. */
    if (slot==2 && body_slot(FIELD(uint32_t,part->kit,0))==slot && donor->definition &&
        FIELD(uint32_t,donor->definition,0x3c)==FIELD(uint32_t,part->definition,0x3c)) {
        *part=*donor;
        part->source=(uint8_t)(FIELD(uint32_t,copy->view,0x8c)-1);
        copy->body_meshes|=1u<<(slot-1);
    }
    memcpy(geometry,part->geometry,sizeof(copy->body[index].geometry));
    memcpy(definition,part->definition,sizeof(copy->body[index].definition));
    copy->skin_channels |= apply_reference_surface(geometry,definition,face,slot);
    part->definition=definition;
    part->geometry=geometry;
    copy->body[index].kit=FIELD(uint32_t,part->kit,0);
    copy->body_mask |= 1u<<(slot-1);
}
static bool set_skin_tone(DisplayCopy *copy,uint8_t *original)
{
    unsigned n=FIELD(uint32_t,original,0x208), count=0;
    TagBucket *src=FIELD(TagBucket *,original,0x210);
    if ((n && !src) || n>4096 || (n&(n-1))) return false;
    unsigned size=n ? 2*n : 1;
    if (size>copy->tag_capacity) {
        TagBucket *new_data=_aligned_malloc((size_t)size*sizeof(*src),16);
        if (!new_data) return false;
        _aligned_free(copy->tags);
        copy->tags=new_data;
        copy->tag_capacity=size;
    }
    for (unsigned i=0;i<size;++i) memset(copy->tags[i].ctrl,0x80,16);
    for (unsigned i=0;i<n;++i)
        for (unsigned j=0;j<16;++j)
            if (src[i].ctrl[j]<128 && !insert_tag(copy->tags,size,src[i].entry[j].key,src[i].entry[j].value,&count))
                return false;
    AcquireSRWLockShared(&nicole_capture.lock);
    uint32_t tone=nicole_capture.tone ? nicole_capture.tone_value : VALENTINA_TONE;
    ReleaseSRWLockShared(&nicole_capture.lock);
    if (!insert_tag(copy->tags,size,0x0d6de047,tone,&count)) return false;
    bool face_tags=InterlockedCompareExchange(&valentina_face_tags,0,0)!=0;
    if (face_tags)
        for (unsigned i=0;i<ARRAYSIZE(valentina_tags);++i)
            if (!insert_tag(copy->tags,size,valentina_tags[i].key,valentina_tags[i].value,&count)) return false;
    static int logged=-1;
    if (logged!=(int)face_tags) {
        logged=(int)face_tags;
        char line[160];
        snprintf(line,sizeof(line),"[NuanNuan/tags] 肤色=%08x 面部标签=%s(%u 项) 标签总数=%u",
                 tone,face_tags ? "瓦伦蒂娜" : "露西亚",face_tags ? (unsigned)ARRAYSIZE(valentina_tags) : 0u,count);
        log_line(line);
    }
    if (!insert_tag(copy->tags,size,0xc2cfc00a,0xbe32b83au,&count)) return false;
    FIELD(uint32_t,copy->view,0x208)=size;
    FIELD(uint32_t,copy->view,0x20c)=count;
    FIELD(TagBucket *,copy->view,0x210)=copy->tags;
    return true;
}
#endif
