#undef NDEBUG
#include <assert.h>
#include "../runtime.c"
static uint8_t view[ViewBytes],source[0x400],native_source[0x400];
static uint8_t kits[6][24],defs[6][128],geometry[6][0x60],mods[3][80];
static uint8_t donor_kits[3][24],donor_defs[3][128],donor_geometry[3][0x60],donor_body_def[2][128],donor_body_geometry[2][0x60];
static DisplayCopy copy;
static RenderPart parts[2][3];
int main(void)
{
    uint8_t *sources[]={native_source},detail[]={0},*modifiers[]={mods[0],mods[1],mods[2]};
    uint32_t banks[]={1};
    FIELD(uint32_t,view,0x8c)=FIELD(uint32_t,view,0x234)=1;
    FIELD(uint8_t **,view,0x90)=sources;
    FIELD(uint8_t *,view,0x238)=detail;
    FIELD(uint32_t,view,0x98)=6;
    FIELD(uint32_t,view,0x1fc)=3;
    FIELD(uint8_t **,view,0x200)=modifiers;
    FIELD(uint32_t,view,0x244)=1;
    FIELD(uint32_t *,view,0x248)=banks;
    FIELD(uint32_t,source,0x310)=2;
    FIELD(uint8_t,source,0x39)=15;
    FIELD(void *,view,0x210)=mods;
    uint32_t ids[]={0xcc0ba891,0x999e33c4,0x806b7d17,0x2d338191,0x12345678,0x444fd895};
    int slots[]={Head,Hair,-1,-1,-1,Blush};
    for (unsigned i=0;i<6;++i) {
        FIELD(uint32_t,kits[i],0)=FIELD(uint32_t,defs[i],0x50)=ids[i];
        FIELD(uint32_t,defs[i],0x54)=slots[i]>=0 ? face_category[slots[i]] : 0;
        FIELD(void *,geometry[i],0)=(void *)(uintptr_t)(100+i);
        FIELD(void *,geometry[i],0x10)=(void *)(uintptr_t)(200+i);
        parts[i/3][i%3]=(RenderPart){.kit=kits[i],.definition=defs[i],.geometry=geometry[i]};
    }
    FIELD(uint64_t,defs[2],0x18)=MANDY_UPPER;
    FIELD(uint64_t,defs[3],0x18)=MANDY_LOWER;
    FIELD(RenderPart *,view,0xa0)=parts[0];
    FIELD(RenderPart *,view,0xa8)=parts[1];
    FIELD(uint32_t,mods[0],0)=0xf170c7b7;
    FIELD(uint32_t,mods[1],0)=0xc8a2d546;
    FIELD(uint32_t,mods[2],0)=0x282a80fc;
    DonorFace face={0};
    unsigned donor_slots[]={Head,Hair,Eyes};
    uint32_t donor_ids[]={0x144e6ee3,0xc3705dc9,0x9b098d4e};
    for (unsigned i=0;i<3;++i) {
        FIELD(uint32_t,donor_kits[i],0)=donor_ids[i];
        face.parts[donor_slots[i]]=(RenderPart){.kit=donor_kits[i],.definition=donor_defs[i],.geometry=donor_geometry[i]};
    }
    uint8_t face_mods[2][80]={0};
    face.face_groups[0]=face_mods[0]; face.face_groups[1]=face_mods[1];
    for (unsigned i=0;i<2;++i) {
        face.body[i]=(RenderPart){.definition=donor_body_def[i],.geometry=donor_body_geometry[i]};
        FIELD(uint64_t,donor_body_def[i],0x18)=1234+i;
        FIELD(void *,donor_body_geometry[i],0x10)=(void *)(uintptr_t)(999+i);
    }
    assert(reverse_copy(&copy,view,source,&face));
    assert(copy.reverse_face && copy.face_replaced && copy.hair_replaced);
    assert(copy.body_mask==3 && copy.body_meshes==0);
    assert(FIELD(uint32_t,copy.groups[0][0].kit,0)==0x144e6ee3);
    assert(FIELD(uint32_t,copy.groups[0][1].kit,0)==0xc3705dc9);
    for (unsigned i=2;i<=3;++i) {
        RenderPart *out=&copy.groups[i/3][i%3];
        assert(out->kit==kits[i]);
        assert(FIELD(void *,out->geometry,0)==FIELD(void *,geometry[i],0));
        assert(FIELD(uint64_t,out->definition,0x18)==1234+i-2);
        assert(FIELD(void *,out->geometry,0x10)==(void *)(uintptr_t)(999+i-2));
    }
    assert(copy.groups[1][1].kit==kits[4] && copy.groups[1][1].geometry==geometry[4]);
    assert(FIELD(void *,copy.view,0x210)==mods);
    assert(FIELD(uint32_t,copy.view,0x1fc)==4);
    assert(copy.modifiers[0]==mods[1] && copy.modifiers[1]==mods[2]);
    assert(copy.modifiers[2]==face_mods[0] && copy.modifiers[3]==face_mods[1]);
    assert(FIELD(uint32_t,copy.view,0x98)==6);
    assert(copy.groups[1][2].kit==donor_kits[2]);
    assert(FIELD(uint64_t,defs[2],0x18)==MANDY_UPPER);
    assert(FIELD(uint32_t,parts[0][0].kit,0)==0xcc0ba891);
    FIELD(uint32_t,view,0x8c)=MaxSources+1;
    assert(!reverse_copy(&copy,view,source,&face));
    for (int mode=MandyDefault;mode<=StoryHair;++mode) {
        valentina_hair_on=1;
        assert(valentina_hair_mode((enum HairMode)mode)==MandyDefault);
        valentina_hair_on=0;
        assert(valentina_hair_mode((enum HairMode)mode)==(mode==MandyDefault ? PlayerHair : (enum HairMode)mode));
    }
    puts("Reverse Valentina and Home hair fixtures passed: Lucia head/hair, Valentina clothing/body/profile, body skin only, original unchanged, free-roam/preview/story switch.");
    return 0;
}
