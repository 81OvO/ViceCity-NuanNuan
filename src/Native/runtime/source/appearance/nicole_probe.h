/* Nicole diagnostic build: dump the streamed cs_nicole outfit records that the
   replacement needs, and never change what the game draws. */
#ifdef NICOLE_PROBE

static void probe_hex(char *out,size_t cap,const uint8_t *data,size_t n)
{
    static const char digits[]="0123456789abcdef";
    size_t k=0;
    for (size_t i=0;i<n && k+3<cap;++i) {
        out[k++]=digits[data[i]>>4];
        out[k++]=digits[data[i]&15];
        if ((i&3)==3 && i+1<n) out[k++]=' ';
    }
    out[k]=0;
}

static void probe_line(const char *format,...)
{
    char message[1400];
    va_list args;
    va_start(args,format);
    vsnprintf(message,sizeof(message),format,args);
    va_end(args);
    log_line(message);
}

static void probe_catalog(void)
{
    typedef uint8_t *(*Catalog)(uint64_t);
    uint8_t *catalog=TITLE(Catalog,0xfb4c70)(DONOR_MODEL);
    if (!catalog) { probe_line("[Nicole/catalog] 目录不存在"); return; }
    uint32_t count=FIELD(uint32_t,catalog,4);
    uint8_t *rows=FIELD(uint8_t *,catalog,8);
    probe_line("[Nicole/catalog] rows=%u",count);
    if (!rows || count>4096) return;
    for (unsigned i=0;i<count;++i) {
        uint8_t *row=rows+(size_t)i*32;
        char hex[96], vars[400];
        probe_hex(hex,sizeof(hex),row,32);
        unsigned n=FIELD(uint32_t,row,12), k=0;
        uint32_t *variants=FIELD(uint32_t *,row,16);
        vars[0]=0;
        if (variants && n<=4096)
            for (unsigned j=0;j<n && j<40 && k+10<sizeof(vars);++j)
                k+=(unsigned)snprintf(vars+k,sizeof(vars)-k,"%08x ",variants[j]);
        probe_line("[Nicole/catalog.row] #%u preset=%08x variant=%08x variants(%u)=%s raw=%s",
                   i,FIELD(uint32_t,row,0),FIELD(uint32_t,row,4),n,vars,hex);
    }
}

static void probe_material(void *catalog,const char *what,unsigned index,uint64_t key)
{
    typedef uint8_t *(*Material)(void *,uint64_t,unsigned);
    for (unsigned ch=0;ch<4;++ch) {
        uint8_t *m=TITLE(Material,0x257ff60)(catalog,key,ch);
        if (!m) continue;
        unsigned n=FIELD(uint16_t,m,0x18);
        uint8_t *layers=FIELD(uint8_t *,m,0x10);
        char keys[600];
        unsigned k=0;
        keys[0]=0;
        if (layers && n<=256)
            for (unsigned i=0;i<n && i<24 && k+20<sizeof(keys);++i)
                k+=(unsigned)snprintf(keys+k,sizeof(keys)-k,"%016llx ",
                                      (unsigned long long)FIELD(uint64_t,layers,16*i+8));
        probe_line("[Nicole/material] %s#%u key=%016llx ch=%u self=%016llx layers(%u)=%s",
                   what,index,(unsigned long long)key,ch,(unsigned long long)FIELD(uint64_t,m,0),n,keys);
    }
}

static void probe_rig_names(void)
{
    typedef void (*Resolve)(uint32_t *,uint32_t);
    static const struct { uint32_t hash; const char *name; } names[]={
        {0x66306975,"head_fr1_cau_150_y_full(Mandy)"},
        {0x5c609b63,"cs_nicole_head_fr1_asi_000_m_full"},
        {0xe64d38b8,"cs_nicole_head_fr1_asi_000_m_full_lod"},
        {0x25b1ab3f,"cs_nicole_head_fr1_asi_000_m_full_lod2"},
        {0x37ff4fda,"cs_nicole_head_fr1_asi_000_m_full_lod3"},
        {0x8f63a6d3,"head_fr1_asi_000_m_full"},
        {0x793ac41c,"head_fr1_asi_000_m_full_lod"},
        {0x33dedd88,"head_fr1_asi_000_m_full_lod2"},
        {0xc627021a,"head_fr1_asi_000_m_full_lod3"},
        {0x9d2a8e38,"head_fr1_base_000_m_full"},
        {0x45817e90,"head_fr1_base_000_m_full_lod"},
        {0xe333351c,"head_fr1_base_000_m_full_lod2"},
        {0xbfe0ee7c,"head_fr1_base_000_m_full_lod3"},
        {0x2e57186b,"cs_valentina_head_fr1_cau_000_m_full"},
        {0x13a154d0,"cs_valentina_head_fr1_cau_000_m_full_lod"},
        {0x4b8a3950,"cs_valentina_head_fr1_cau_000_m_full_lod2"},
        {0x1a8fd744,"cs_valentina_head_fr1_cau_000_m_full_lod3"},
        {0xc400d9f9,"head_fr1_cau_000_m_full"},
        {0x6eeec851,"head_fr1_cau_000_m_full_lod"},
        {0xff8f86a9,"head_fr1_cau_000_m_full_lod2"},
        {0x3162ea4f,"head_fr1_cau_000_m_full_lod3"},
    };
    for (unsigned i=0;i<ARRAYSIZE(names);++i) {
        uint32_t rig=RIG_MASK,map=MAP_MASK;
        TITLE(Resolve,0x2bc4950)(&rig,names[i].hash);
        TITLE(Resolve,0x2bc4bf0)(&map,names[i].hash);
        probe_line("[Nicole/rig.name] %08x %s rig=%08x(%s) map=%08x(%s)",names[i].hash,names[i].name,
                   rig,(rig&RIG_MASK)==RIG_MASK ? "无" : "有",map,(map&MAP_MASK)==MAP_MASK ? "无" : "有");
    }
}

static void probe_source(uint8_t *source)
{
    uint32_t ops=FIELD(uint32_t,source,0x350);
    uint32_t refs=FIELD(uint32_t,source,0x18c);
    uint32_t definitions=FIELD(uint32_t,source,0x274);
    uint8_t *kits=FIELD(uint8_t *,source,0x190), *defs=FIELD(uint8_t *,source,0x278);
    unsigned m=FIELD(uint32_t,source,0x284);
    uint8_t *mods=FIELD(uint8_t *,source,0x288);
    probe_line("[Nicole/source] model=%016llx preset=%08x variant=%08x route=%s kit=%08x family=%08x detail=%02x "
               "detailMask=%02x ops=%u refs=%u defs=%u modifiers=%u rig=%08x maps=%08x/%08x/%08x/%08x bank=%08x",
               (unsigned long long)DONOR_MODEL,stream.preset_name,donor_variant,routes[stream.route],
               stream.look.kit,stream.look.family,stream.look.detail,FIELD(uint8_t,source,0x39),
               ops,refs,definitions,m,FIELD(uint32_t,source,0x78),FIELD(uint32_t,source,0x7c),
               FIELD(uint32_t,source,0x80),FIELD(uint32_t,source,0x84),FIELD(uint32_t,source,0x88),
               FIELD(uint32_t,source,0x310));
    if (mods && m<=512) {
        for (unsigned i=0;i<m;++i) {
            char hex[200];
            probe_hex(hex,sizeof(hex),mods+(size_t)i*80,80);
            probe_line("[Nicole/modifier] #%u kit=%08x raw=%s",i,FIELD(uint32_t,mods+(size_t)i*80,0),hex);
        }
    }
    if (!kits || !defs || ops>256) return;
    void *catalog=FIELD(void *,appearance_game,0x9dc62c8);
    for (uint32_t i=0;i<ops;++i) {
        PartOperation *block=FIELD(PartOperation *,source,0x358+(i/16)*8);
        if (!block) { probe_line("[Nicole/op] #%u 缺少操作块",i); return; }
        PartOperation op=block[i%16];
        if (op.kind!=4 || op.index>=refs || op.index>=definitions) {
            probe_line("[Nicole/op] #%u kind=%u layer=%u flags=%02x index=%u key=%08x",
                       i,op.kind,op.layer,op.flags,op.index,op.key);
            continue;
        }
        uint8_t *def=defs+(size_t)op.index*128, *kit=kits+(size_t)op.index*24;
        uint8_t *g=stream_value(source,0x1a8,0x68,op.key);
        uint8_t *dep=stream_value(source,0x1b8,0x48,op.key);
        char khex[64], dhex[300];
        probe_hex(khex,sizeof(khex),kit,24);
        probe_hex(dhex,sizeof(dhex),def,128);
        probe_line("[Nicole/part] #%u flags=%02x index=%u key=%08x kit=%08x defKit=%08x category=%08x state=%08x "
                   "skin=%016llx drawable=%u geometry=%u deps=%u depCount=%u kitRaw=%s defRaw=%s",
                   i,op.flags,op.index,op.key,FIELD(uint32_t,kit,0),FIELD(uint32_t,def,0x50),
                   FIELD(uint32_t,def,0x54),FIELD(uint32_t,def,0x3c),(unsigned long long)FIELD(uint64_t,def,0x18),
                   FIELD(void *,def,0x10)!=NULL,g && FIELD(void *,g,0),dep && FIELD(void *,dep,0),
                   dep ? FIELD(unsigned,dep,8) : 0u,khex,dhex);
        if (!catalog) continue;
        for (unsigned off=0;off<128;off+=8) {
            uint64_t key=FIELD(uint64_t,def,off);
            /* Pointers and small integers are not asset keys. */
            if (off==0x10 || key>>48==0) continue;
            probe_material(catalog,"def",i,key);
        }
    }
}

static void nicole_probe_dump(uint8_t *source)
{
    static uint8_t *dumped[6];
    static uint8_t masks[6];
    static unsigned count;
    static bool names_done;
    uint8_t mask=FIELD(uint8_t,source,0x39);
    for (unsigned i=0;i<count;++i) if (dumped[i]==source && masks[i]==mask) return;
    if (count>=ARRAYSIZE(dumped)) return;
    dumped[count]=source;
    masks[count++]=mask;
    probe_line("[Nicole/dump.begin] #%u source=%p",count,(void *)source);
    probe_catalog();
    if (!names_done) { probe_rig_names(); names_done=true; }
    probe_source(source);
    probe_line("[Nicole/dump.end] #%u",count);
}

#endif
