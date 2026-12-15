/* The engine combines skin presets with separate opacity arrays. The stock
   Lucia outfit contributes seven layers even after changing the base maps. */
typedef struct { uint32_t capacity,count; const uint32_t *data; } LayerValues;
typedef void *(*ComposeSkin)(const LayerValues *,const LayerValues *,const LayerValues *,
                             const LayerValues *,void *,uint64_t,void *);
static ComposeSkin native_skin;
static const uint32_t mandy_layers[]={
    0x98e8cd3b,0x187e3975,0x3f4a10c6,0xe56372e8,0xb36c4263,0xf2b00c3c,0x08d0f54b,0x954d48de,0xb726a702
};
static const uint32_t mandy_opacity[]={35,16,40,40,40,70,12,12,12};
static bool has_layer(const uint32_t *keys,unsigned count,uint32_t key)
{
    for (unsigned i=0;i<count;++i) if (keys[i]==key) return true;
    return false;
}
static void capture_values(CapturedValues *out,const LayerValues *in)
{
    out->present=in!=NULL;
    out->count=0;
    if (!in || !in->data || in->count>in->capacity) return;
    out->count=in->count<NicoleLayerMax ? in->count : NicoleLayerMax;
    memcpy(out->data,in->data,out->count*sizeof(*out->data));
}
static void note_skin_model(uint64_t model)
{
    bool added=false;
    AcquireSRWLockExclusive(&nicole_capture.lock);
    unsigned i=0;
    while (i<nicole_capture.model_count && nicole_capture.models[i]!=model) ++i;
    if (i==nicole_capture.model_count && i<ARRAYSIZE(nicole_capture.models)) {
        nicole_capture.models[nicole_capture.model_count++]=model;
        added=true;
    }
    ReleaseSRWLockExclusive(&nicole_capture.lock);
    if (added) {
        char line[96];
        snprintf(line,sizeof(line),"[NuanNuan/skin.model] 皮肤合成见到模型 %016llx",(unsigned long long)model);
        log_line(line);
    }
}
static void capture_nicole_skin(const LayerValues *sets,const LayerValues *strengths,
                                const LayerValues *native,const LayerValues *opacity)
{
    CapturedValues fresh[4];
    capture_values(&fresh[0],sets);
    capture_values(&fresh[1],strengths);
    capture_values(&fresh[2],native);
    capture_values(&fresh[3],opacity);
    AcquireSRWLockExclusive(&nicole_capture.lock);
    bool changed=!nicole_capture.skin || memcmp(fresh,nicole_capture.values,sizeof(fresh));
    if (changed) memcpy(nicole_capture.values,fresh,sizeof(fresh));
    nicole_capture.skin=true;
    ReleaseSRWLockExclusive(&nicole_capture.lock);
    if (!changed) return;
    InterlockedExchange(&needs_draw,1);
    char a[700],b[700],c[700],d[700],line[2900];
    nicole_format(a,sizeof(a),&fresh[0]);
    nicole_format(b,sizeof(b),&fresh[1]);
    nicole_format(c,sizeof(c),&fresh[2]);
    nicole_format(d,sizeof(d),&fresh[3]);
    snprintf(line,sizeof(line),"[NuanNuan/skin.native] sets%s strengths%s layers%s opacity%s",a,b,c,d);
    log_line(line);
}
static void *compose_skin(const LayerValues *sets,const LayerValues *strengths,const LayerValues *native,
                          const LayerValues *opacity,void *banks,uint64_t model,void *result)
{
#if defined(PRICILLA)
    /* No recorded overlay belongs to this donor. Preserve the native inputs. */
    return native_skin(sets,strengths,native,opacity,banks,model,result);
#endif
    DisplayCopy *copy=building;
    if (!copy || !copy->face_replaced || banks!=copy->view+0x240) {
        note_skin_model(model);
        if (model==DONOR_MODEL) capture_nicole_skin(sets,strengths,native,opacity);
        return native_skin(sets,strengths,native,opacity,banks,model,result);
    }
    if (copy->reverse_face)
        return native_skin(sets,strengths,native,opacity,&copy->face_bank_list,LUCIA_MODEL,result);
    copy->overlay_removed=native ? native->count : 0;
    if (InterlockedCompareExchange(&valentina_mandy_overlays,0,0)) {
        /* The original mod's nine cs_mandy skin detail layers (Ctrl+F7). */
        LayerValues layers={ARRAYSIZE(mandy_layers),ARRAYSIZE(mandy_layers),mandy_layers};
        LayerValues levels={ARRAYSIZE(mandy_opacity),ARRAYSIZE(mandy_opacity),mandy_opacity};
        copy->overlay_applied=ARRAYSIZE(mandy_layers);
        return native_skin(NULL,NULL,&layers,&levels,&copy->face_bank_list,MANDY_MODEL,result);
    }
    CapturedValues values[4];
    AcquireSRWLockShared(&nicole_capture.lock);
    bool captured=nicole_capture.skin;
    if (captured) memcpy(values,nicole_capture.values,sizeof(values));
    ReleaseSRWLockShared(&nicole_capture.lock);
    if (captured) {
        /* Replay cs_nicole's own inputs against the donor's texture banks. */
        LayerValues in[4];
        for (unsigned i=0;i<4;++i) in[i]=(LayerValues){values[i].count,values[i].count,values[i].data};
        copy->overlay_applied=values[2].count;
        return native_skin(values[0].present ? &in[0] : NULL,values[1].present ? &in[1] : NULL,
                           values[2].present ? &in[2] : NULL,values[3].present ? &in[3] : NULL,
                           &copy->face_bank_list,DONOR_MODEL,result);
    }
    /* Until a real donor ped is drawn, use cs_valentina's recorded overlays. */
    static const uint32_t none[1];
    LayerValues empty={0,0,none};
    LayerValues layers={ARRAYSIZE(valentina_layers),ARRAYSIZE(valentina_layers),valentina_layers};
    LayerValues levels={ARRAYSIZE(valentina_opacity),ARRAYSIZE(valentina_opacity),valentina_opacity};
    copy->overlay_applied=ARRAYSIZE(valentina_layers);
    return native_skin(&empty,&empty,&layers,&levels,&copy->face_bank_list,DONOR_MODEL,result);
}
