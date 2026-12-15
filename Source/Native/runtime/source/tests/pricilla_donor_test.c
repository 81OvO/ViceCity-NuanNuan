#undef NDEBUG
#include <assert.h>
#include "../runtime.c"

enum { FixtureParts=10, GeometryStride=0x68, DependencyStride=0x48 };
static _Alignas(8) uint8_t fixture_source[0x400];
static _Alignas(8) uint8_t fixture_kits[FixtureParts][24], fixture_definitions[FixtureParts][128];
static _Alignas(8) uint8_t fixture_geometry[16+16*GeometryStride], fixture_dependencies[16+16*DependencyStride];
static _Alignas(8) uint8_t fixture_modifiers[80];
static PartOperation fixture_operations[16];

static void fixture_part(unsigned index,int category,uint32_t kit,uint32_t key)
{
    fixture_operations[index]=(PartOperation){.kind=4,.index=(uint8_t)index,.key=key};
    FIELD(uint32_t,fixture_kits[index],0)=FIELD(uint32_t,fixture_definitions[index],0x50)=kit;
    FIELD(uint32_t,fixture_definitions[index],0x54)=category>=0 ? face_category[category] : 0;
    uint8_t *geometry=fixture_geometry+16+index*GeometryStride;
    uint8_t *dependencies=fixture_dependencies+16+index*DependencyStride;
    fixture_geometry[index]=fixture_dependencies[index]=(uint8_t)(key&127);
    FIELD(uint32_t,geometry,0)=FIELD(uint32_t,dependencies,0)=key;
    FIELD(void *,geometry,8)=fixture_kits[index];
    FIELD(void *,dependencies,8)=fixture_definitions[index];
    FIELD(unsigned,dependencies,16)=1;
}

int main(void)
{
    memset(fixture_geometry,0x80,16);
    memset(fixture_dependencies,0x80,16);
    FIELD(uint32_t,fixture_source,0x350)=FixtureParts;
    FIELD(PartOperation *,fixture_source,0x358)=fixture_operations;
    FIELD(uint32_t,fixture_source,0x18c)=FixtureParts;
    FIELD(uint32_t,fixture_source,0x274)=FixtureParts;
    FIELD(uint8_t *,fixture_source,0x190)=fixture_kits[0];
    FIELD(uint8_t *,fixture_source,0x278)=fixture_definitions[0];
    FIELD(uint32_t,fixture_source,0x1a8)=1;
    FIELD(uint8_t *,fixture_source,0x1b0)=fixture_geometry;
    FIELD(uint32_t,fixture_source,0x1b8)=1;
    FIELD(uint8_t *,fixture_source,0x1c0)=fixture_dependencies;
    FIELD(uint32_t,fixture_source,0x284)=1;
    FIELD(uint8_t *,fixture_source,0x288)=fixture_modifiers;

    fixture_part(0,Head,0x10000100u,0x11);
    fixture_part(1,-1,0x10000101u,PRICILLA_EYES);
    fixture_part(2,Brows,0x10000102u,0x12);
    fixture_part(3,Lashes,0x10000103u,0x13);
    fixture_part(4,Head,0x10000104u,PRICILLA_HEAD);
    fixture_part(5,Head,0x10000105u,0x15);
    fixture_part(6,Hair,0x10000106u,0x16);
    fixture_part(7,Blush,0x10000107u,0x17);
    fixture_part(8,SkinTone,0x10000108u,0x18);
    fixture_operations[9]=(PartOperation){.kind=3,.index=0,.key=0x10000107u};
    FIELD(uint32_t,fixture_modifiers,0)=0x10000107u;

    DonorFace face={0};
    assert(read_donor(fixture_source,&face));
    assert(face.parts[Head].definition==fixture_definitions[4]);
    assert(face.kits[Head]==0x10000104u && face.kits[Eyes]==0x10000101u);
    assert(face.kits[Brows]==0x10000102u && face.kits[Lashes]==0x10000103u && face.kits[Hair]==0x10000106u);
    assert(face.kits[Blush]==0x10000107u && face.modifiers[Blush]==fixture_modifiers);
    assert(!face.parts[SkinTone].definition && !face.body[0].definition && !face.body[1].definition);
    assert(!face.face_groups[0] && !face.face_groups[1]);

    fixture_operations[4].flags=fixture_operations[5].flags=fixture_operations[6].flags=1;
    face=(DonorFace){0};
    assert(read_donor(fixture_source,&face));
    assert(face.kits[Head]==0x10000100u && !face.kits[Hair] && !face.parts[Hair].definition);
    FIELD(uint8_t,fixture_source,0x39)=1;
    resolve_face(&face,fixture_source,NULL);
    assert(face.waiting && !face.skin && !face.texture_count);

    fixture_operations[0].flags=1;
    face=(DonorFace){0};
    assert(!read_donor(fixture_source,&face) && !face.parts[Head].definition);
    fixture_operations[0].flags=0;
    fixture_operations[1].index=FixtureParts;
    face=(DonorFace){0};
    assert(!read_donor(fixture_source,&face) && !face.parts[Eyes].definition);
    fixture_operations[1].index=1;

    FIELD(uint32_t,fixture_source,0x1a8)=65537;
    face=(DonorFace){0};
    assert(!read_donor(fixture_source,&face) && face.seen[Head] && !face.geometry[Head]);
    FIELD(uint32_t,fixture_source,0x1a8)=1;
    FIELD(uint32_t,fixture_source,0x284)=513;
    FIELD(uint8_t *,fixture_source,0x288)=(void *)(uintptr_t)1;
    face=(DonorFace){0};
    assert(read_donor(fixture_source,&face) && !face.modifiers[Blush]);
    FIELD(uint32_t,fixture_source,0x350)=257;
    FIELD(PartOperation *,fixture_source,0x358)=(void *)(uintptr_t)1;
    face=(DonorFace){0};
    assert(!read_donor(fixture_source,&face));
    puts("Pricilla donor fixtures passed: category and named parts, eye/head readiness, optional hair, low LOD and record bounds.");
    return 0;
}
