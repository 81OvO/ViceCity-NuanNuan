enum ShapeField {
    ShapeThigh, ShapeCalf, ShapeSize, ShapeSpacing, ShapeHeight,
    ShapeBelly, ShapeLoveHandles, ShapeButtocks, ShapeThighMuscle, ShapeCalfMuscle,
    ShapeShoulders, ShapeUpperArms, ShapeTriceps, ShapeForearms, ShapeBack, ShapeNeck,
    ShapeFieldCount
};

typedef struct {
    unsigned specified;
    int16_t weight[ShapeFieldCount];
    bool muscle_disabled;
} ShapeConfig;

static wchar_t lucia_shape_config_path[PATH_CAPACITY];
static ShapeConfig lucia_shape_requested,lucia_shape_active;

static bool parse_lucia_shape_config(const char *text,size_t length,ShapeConfig *config)
{
    if (length>=2 && text[length-2]=='\r' && text[length-1]=='\n') length-=2;
    if (length<6) return false;
    bool version_two=!memcmp(text,"PRICE2",6);
    if (!version_two && memcmp(text,"PRICE1",6)) return false;
    ShapeConfig parsed={0};
    size_t pos=6;
    if (version_two) {
        if (pos==length || text[pos]!=' ') return false;
        do { ++pos; } while (pos<length && text[pos]==' ');
        if (pos==length || (text[pos]!='0' && text[pos]!='1')) return false;
        parsed.muscle_disabled=text[pos++]=='0';
    }
    for (unsigned i=0;i<ShapeFieldCount;++i) {
        if (pos==length || text[pos]!=' ') return false;
        do { ++pos; } while (pos<length && text[pos]==' ');
        if (pos==length) return false;
        if (text[pos]=='x') { ++pos; continue; }
        bool negative=text[pos]=='-';
        if (negative || text[pos]=='+') ++pos;
        size_t first=pos;
        int value=0;
        while (pos<length && text[pos]>='0' && text[pos]<='9') {
            value=value*10+text[pos++]-'0';
            if (value>150) return false;
        }
        if (pos==first) return false;
        if (negative) value=-value;
        int minimum=i<ShapeHeight ? -100 : -50;
        int maximum=i==ShapeHeight ? 50 : 150;
        if (value<minimum || value>maximum) return false;
        parsed.specified|=1u<<i;
        parsed.weight[i]=(int16_t)value;
    }
    if (pos!=length) return false;
    *config=parsed;
    return true;
}

static bool read_lucia_shape_config(const wchar_t *path,ShapeConfig *config,bool *busy)
{
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,
                            OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if (file==INVALID_HANDLE_VALUE) {
        DWORD error=GetLastError();
        *busy=error==ERROR_SHARING_VIOLATION || error==ERROR_LOCK_VIOLATION;
        if (error!=ERROR_FILE_NOT_FOUND && error!=ERROR_PATH_NOT_FOUND) return false;
        *config=(ShapeConfig){0};
        return true;
    }
    BY_HANDLE_FILE_INFORMATION info;
    char text[256];
    DWORD read=0;
    bool ok=GetFileType(file)==FILE_TYPE_DISK && GetFileInformationByHandle(file,&info) &&
            !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) &&
            !info.nFileSizeHigh && info.nFileSizeLow<sizeof(text) &&
            read_config_bytes(file,text,sizeof(text),&read,busy) && read==info.nFileSizeLow;
    CloseHandle(file);
    return ok && parse_lucia_shape_config(text,read,config);
}

static void poll_lucia_shape_config(ULONGLONG now)
{
    if (!config_read_due(ShapeFile,lucia_shape_config_path,now)) return;
    bool busy=false;
    read_lucia_shape_config(lucia_shape_config_path,&lucia_shape_requested,&busy);
    config_read_result(ShapeFile,now,busy);
}

static bool shape_config_weights_changed(void)
{
    return lucia_shape_active.specified!=lucia_shape_requested.specified ||
           memcmp(lucia_shape_active.weight,lucia_shape_requested.weight,sizeof(lucia_shape_active.weight));
}

static bool shape_config_changed(void)
{
    return lucia_shape_active.muscle_disabled!=lucia_shape_requested.muscle_disabled ||
           shape_config_weights_changed();
}

static bool shape_field_set(unsigned field)
{
    return (lucia_shape_active.specified&(1u<<field))!=0;
}

static float shape_field_weight(unsigned field)
{
    return (float)lucia_shape_active.weight[field]/100.f;
}
