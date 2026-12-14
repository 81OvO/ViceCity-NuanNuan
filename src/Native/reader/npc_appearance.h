#ifndef VODKA_NPC_APPEARANCE_H
#define VODKA_NPC_APPEARANCE_H

#include <shvi/shvi.h>

static inline uint64_t npc_find_native(const shvi_api* api, uint64_t id,
                                       const char* name, const char* anonymous_name)
{
    if (!api || !SHVI_API_HAS(api, native_exists) || !api->native_exists ||
        !api->native_init || !api->native_push64 || !api->native_call)
        return 0;
    if (api->native_exists(id)) return id;
    const uint64_t named = shvi_engine_hash(name);
    if (api->native_exists(named)) return named;
    const uint64_t alias = shvi_engine_hash(anonymous_name);
    return api->native_exists(alias) ? alias : 0;
}

/* Script fiber only, using its already validated live ped reference. */
static inline int npc_get_equipped_outfit(const shvi_api* api, shvi_entity_ref ped,
                                          uint32_t* out)
{
    *out = 0;
    const uint64_t hash = npc_find_native(api, UINT64_C(0xC876053467457493),
                                         "_GET_EQUIPPED_OUTFIT_FOR_PED", "_0xC876053467457493");
    if (!hash) return 0;
    api->native_init(hash);
    api->native_push64(ped.lo);
    api->native_push64(ped.hi);
    const uint64_t* result = api->native_call();
    if (!result) return 0;
    *out = (uint32_t)result[0];
    return 1;
}

#endif
