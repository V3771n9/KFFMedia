/* POC8B. Included by menu_media.c. All paths refer to the current SD directory
 * except /KFFSYS/MEDIA.CFG. Only explicit UI actions write to the card. */
#define PREF_PATH 270
typedef struct {
    char visual[PREF_PATH], music[PREF_PATH], skip[PREF_PATH];
    u8 format, category, audio, enabled, delay_index, search, juke_duration;
} MEDIA_PREFS;
static const u8 delay_values[]={0,15,30,60,120};
static u8 juke_duration; /* Auto, 60, 120, 180, 300, Manual */
static u8 music_mode; /* 0 silent, 1 per game, 2 menu */
static char prefs_io[1024] __attribute__((aligned(4)));
static const char prefs_magic[]="KFFMEDIA8B\n";

static bool pref_path(char *out, const char *game)
{
    if (!game) {strcpy(out,"/KFFSYS/MEDIA.CFG"); return true;}
    const char *dot=media_dot(game);
    if (!dot || dot==game || dot-game>251) return false;
    strcpy(out,"KFFMedia/");
    size_t n=dot-game;
    memcpy(out+9,game,n);
    strcpy(out+9+n,".cfg");
    return true;
}

static bool pref_absent(FRESULT r) { return r==FR_NO_FILE || r==FR_NO_PATH; }

static bool pref_digit(const char *v,u8 max,u8 *out)
{
    if (v[0]<'0' || v[0]>'0'+max || v[1]) return false;
    *out=(u8)(v[0]-'0');
    return true;
}

/* The parser rejects unknown versions/keys instead of overwriting another
 * application's file. Values from disk are matched to discovered media. */
static bool pref_parse(MEDIA_PREFS *p, UINT len)
{
    UINT used=0;
    for(UINT i=0;i<len;++i) {
        if (prefs_io[i]=='\r' && i+1<len && prefs_io[i+1]=='\n') continue;
        prefs_io[used++]=prefs_io[i];
    }
    len=used;
    if (len<sizeof(prefs_magic)-1 || memcmp(prefs_io,prefs_magic,sizeof(prefs_magic)-1)) return false;
    char *line=prefs_io+sizeof(prefs_magic)-1, *end=prefs_io+len;
    while (line<end) {
        char *value=line,*next=line;
        while (next<end && *next!='\n' && *next) ++next;
        if (next==end || !*next) return false;
        *next=0;
        while (*value && *value!='=') ++value;
        if (!*value) return false;
        *value++=0;
        if (strlen(value)>=PREF_PATH) return false;
        if (!strcmp(line,"visual")) strcpy(p->visual,value);
        else if (!strcmp(line,"music")) strcpy(p->music,value);
        else if (!strcmp(line,"skip")) strcpy(p->skip,value);
        else if (!strcmp(line,"format")) {if(!pref_digit(value,3,&p->format)) return false;}
        else if (!strcmp(line,"category")) {if(!pref_digit(value,7,&p->category)) return false;}
        else if (!strcmp(line,"audio")) {if(!pref_digit(value,2,&p->audio)) return false;}
        else if (!strcmp(line,"enabled")) {if(!pref_digit(value,1,&p->enabled)) return false;}
        else if (!strcmp(line,"delay")) {if(!pref_digit(value,4,&p->delay_index)) return false;}
        else if (!strcmp(line,"jukebox")) {if(!pref_digit(value,5,&p->juke_duration)) return false;}
        else if (!strcmp(line,"search")) {if(!pref_digit(value,2,&p->search)) return false;}
        else return false;
        line=next+1;
    }
    return true;
}

static FRESULT pref_read_one(const char *path,MEDIA_PREFS *p)
{
    FIL f; UINT got=0;
    memset(p,0,sizeof(*p));p->enabled=1;p->delay_index=2;
    FRESULT r=f_open(&f,path,FA_READ);
    if (r!=FR_OK) return r;
    UINT n=f_size(&f)<sizeof(prefs_io)?(UINT)f_size(&f):0;
    bool ok=n && f_read(&f,prefs_io,n,&got)==FR_OK && got==n;
    if (f_close(&f)!=FR_OK || !ok || !pref_parse(p,n)) return FR_INVALID_OBJECT;
    return FR_OK;
}

static void pref_ext(char *path,const char *ext) {strcpy(path+strlen(path)-3,ext);}

static bool pref_read(const char *game, MEDIA_PREFS *p)
{
    char path[PREF_PATH];
    memset(p,0,sizeof(*p));p->enabled=1;p->delay_index=2;
    if (!pref_path(path,game)) return false;
    FRESULT r=pref_read_one(path,p);
    if (!pref_absent(r)) return r==FR_OK;
    pref_ext(path,"k8o"); /* last committed copy during an interrupted rename */
    r=pref_read_one(path,p);
    return r==FR_OK || pref_absent(r);
}

/* Temp and backup names are reserved for this writer. Validate ownership
 * before replacing anything. A partial temp can be removed manually on PC. */
static bool pref_write(const char *game,const MEDIA_PREFS *p)
{
    char path[PREF_PATH],temp[PREF_PATH],backup[PREF_PATH];
    MEDIA_PREFS old;
    if (!pref_path(path,game)) return false;
    FRESULT r=f_mkdir(game?"KFFMedia":"/KFFSYS");
    if (r!=FR_OK && r!=FR_EXIST) return false;
    strcpy(temp,path);pref_ext(temp,"k8n");
    strcpy(backup,path);pref_ext(backup,"k8o");
    FRESULT primary=pref_read_one(path,&old), previous=pref_read_one(backup,&old);
    if ((primary!=FR_OK && !pref_absent(primary)) || (previous!=FR_OK && !pref_absent(previous))) return false;
    if (previous==FR_OK) {
        if (primary==FR_OK) {if(f_unlink(backup)!=FR_OK) return false;}
        else {if(f_rename(backup,path)!=FR_OK) return false;primary=FR_OK;}
    }
    r=pref_read_one(temp,&old);
    if (r==FR_OK) {if(f_unlink(temp)!=FR_OK) return false;}
    else if (!pref_absent(r)) return false;
    sprint(prefs_io,"%svisual=%s\nmusic=%s\nskip=%s\nformat=%u\ncategory=%u\naudio=%u\nenabled=%u\ndelay=%u\nsearch=%u\n",
           prefs_magic,p->visual,p->music,p->skip,p->format,p->category,p->audio,
           p->enabled,p->delay_index,p->search);
    if (!game) sprint(prefs_io+strlen(prefs_io),"jukebox=%u\n",p->juke_duration);
    UINT n=strlen(prefs_io),wrote=0; FIL f;
    if (f_open(&f,temp,FA_CREATE_NEW|FA_WRITE)!=FR_OK) return false;
    bool ok=f_write(&f,prefs_io,n,&wrote)==FR_OK && wrote==n;
    if (f_close(&f)!=FR_OK || !ok) {f_unlink(temp);return false;}
    if (primary==FR_OK && f_rename(path,backup)!=FR_OK) return false;
    if (f_rename(temp,path)!=FR_OK) {
        if (primary==FR_OK) f_rename(backup,path);
        return false;
    }
    if (primary==FR_OK) f_unlink(backup);
    return true;
}

static void pref_boot(void)
{
    MEDIA_PREFS p;
    juke_duration=0;music_mode=0;media_enabled=1;media_delay=30;media_search=0;
    media_image_first=media_category_first=0;
    if (pref_read(NULL,&p)) {
        media_enabled=p.enabled;media_delay=delay_values[p.delay_index];media_search=p.search;
        media_image_first=p.format; media_category_first=p.category; music_mode=p.audio;juke_duration=p.juke_duration;
    }
}
