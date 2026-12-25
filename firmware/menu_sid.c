/* POC8B + soporte dual: previews SID8B (8-12s con CRC) y PSIDs nativos relocalizados a $4000/$4003. */
#include "sid8b_player.h"
#include "sid8b_legacy.h"
#define SID_CMD CMD_SID_FRAME
#define SID_AUTO 3
#define SID_PREV 4
#define SID_NEXT 5
#define SID_EXPIRED 6
#define SID_LIVE 0x80
#define SID_DISABLED 254
#define SID_KEEP 255
#define SID_MENU_FILE "/KFFMedia/Menu_preview.sid"
static char sid_last[PREF_PATH], sid_cursor[PREF_PATH], sid_game[256];
static u32 sid_directory;
static u8 selected_sound_state;
static bool sid_game_type(u8 type)
{
    return type==FILE_PRG || type==FILE_P00 || type==FILE_CRT || type==FILE_ROM ||
           type==FILE_D64 || type==FILE_T64;
}

static bool sid_read_file(const char *path,u8 *buffer,UINT limit,UINT *size)
{
    FIL f;UINT got=0;
    if(f_open(&f,path,FA_READ)!=FR_OK) return false;
    bool ok=f_size(&f)>0 && f_size(&f)<=limit;
    if(ok) {
        *size=(UINT)f_size(&f);
        ok=f_read(&f,buffer,*size,&got)==FR_OK && got==*size;
    }
    return f_close(&f)==FR_OK && ok;
}

static u32 sid_crc(const u8 *p,UINT n)
{
    u32 v=~0u;
    while(n--) {
        v^=*p++;
        for(u8 i=0;i<8;++i) v=(v>>1)^((0u-(v&1))&0xedb88320u);
    }
    return ~v;
}

static bool sid_known_player(const u8 *p)
{
    return !memcmp(p,sid_player,256) || !memcmp(p,sid_poc8b,256) || !memcmp(p,sid_poc8c,256);
}

static bool sid_player_available(void)
{
    UINT size=0;
    return sid_read_file("/KFFSYS/SID8B.BIN",MEDIA_INPUT,256,&size) &&
           size==256 && sid_known_player(MEDIA_INPUT);
}

/* Only the parameter fields of the known reloc_kffmedia.py wrapper vary. */
static bool sid_native_valid(const u8 *s,const u8 *p,UINT size)
{
    if(size<=256 || size>16384) return false;
    unsigned count=(s[14]<<8)|s[15], first=(s[16]<<8)|s[17];
    if(!first || first>count || count>256 || p[66]!=first-1 ||
       s[18] || s[19] || s[20] || s[21] || (s[119]&3) || s[122] || s[123]) return false;
    unsigned init=p[72]|(p[73]<<8), play=p[82]|(p[83]<<8);
    if(init<0x4100 || init>=0x4000+size || play<0x4100 || play>=0x4000+size) return false;
    return !memcmp(p,native_wrapper,66) &&
           !memcmp(p+67,native_wrapper+67,5) &&
           !memcmp(p+74,native_wrapper+74,8) &&
           !memcmp(p+84,native_wrapper+84,256-84);
}

/* Transfer exactly 1..64 pages to $4000..$7fff.
 * Acepta tanto previews de 8s (SID8B + CRC) como PSIDs nativos relocalizados
 * a $4000/$4003 generados por herramientas/reloc_kffmedia.py. */
static u16 sid_frames;
static bool sid_packet(const char *path,bool keep)
{
    UINT n;
    sid_frames=0;
    if (!sid_read_file(path,MEDIA_INPUT,124+16384+4,&n) || n<124+256) return false;
    const u8 *s=MEDIA_INPUT, *body=s+124;

    /* 1) Intentar formato original SID8B (previews de 8-12s con CRC) */
    static const u8 header8b[]={ 'P','S','I','D',0,2,0,124,0x40,0,0x40,0,0x40,3,0,1,0,1,0,0,0,0 };
    static const u8 flags8b[]={0,4,0,0,0,0};
    if (n>=124+256+2+25+4 &&
        !memcmp(s,header8b,sizeof(header8b)) &&
        !memcmp(s+118,flags8b,6) &&
        sid_known_player(body)) {
        const u8 *frames=body+258;
        UINT bytes=n-124-258-4, end=0x4102+bytes;
        if (bytes%25==0 && end<=0x8000 && body[256]==(u8)end && body[257]==(u8)(end>>8)) {
            const u8 *tail=frames+bytes;
            u32 crc=(u32)tail[0]|(u32)tail[1]<<8|(u32)tail[2]<<16|(u32)tail[3]<<24;
            if (sid_crc(frames,bytes)==crc) {
                if (keep) {dat_buf[0]=SID_KEEP;return true;}
                sid_frames=(u16)(bytes/25);
                UINT payload=258+bytes,pages=(payload+255)/256;
                dat_buf[0]=(u8)pages;
                memcpy(dat_buf+1,sid_player,256);
                memcpy(dat_buf+257,body+256,bytes+2);
                memset(dat_buf+1+payload,0,pages*256-payload);
                return true;
            }
        }
        return false;
    }

    /* 2) Intentar PSID nativo relocalizado a $4000/$4003 (reloc_kffmedia.py) */
    static const u8 header_nat[]={ 'P','S','I','D',0,2,0,124,0x40,0,0x40,0,0x40,3 };
    if (!memcmp(s,header_nat,sizeof(header_nat))) {
        UINT payload=n-124;
        if (sid_native_valid(s,body,payload)) {
            if (keep) {dat_buf[0]=SID_KEEP;return true;}
            UINT pages=(payload+255)/256;
            dat_buf[0]=(u8)pages;
            memcpy(dat_buf+1,body,payload);
            memset(dat_buf+1+payload,0,pages*256-payload);
            return true;
        }
    }

    return false;
}

/* Each slot records which directories have this exact suffix. */
static u8 sid_slots[101];
static int sid_suffix(const char *name,const char *stem)
{
    while (*stem && *name && media_lower(*stem)==media_lower(*name)) {++name;++stem;}
    if (*stem) return -1;
    if (media_equal(name,".sid")) return 100;
    const char *prefix="_preview";
    while (*prefix && *name && *prefix==media_lower(*name)) {++name;++prefix;}
    if (*prefix) return -1;
    if (media_equal(name,".sid")) return 0;
    if (name[0]!='_' || name[1]<'0' || name[1]>'9' || name[2]<'0' || name[2]>'9' ||
        !media_equal(name+3,".sid")) return -1;
    int i=10*(name[1]-'0')+name[2]-'0';
    return i?i:-1;
}

static void sid_scan(const char *stem,u8 loc)
{
    DIR_t d;FILINFO f;
    if(f_opendir(&d,loc==1?"":"KFFMedia")!=FR_OK) return;
    while(f_readdir(&d,&f)==FR_OK && f.fname[0]) {
        int i=sid_suffix(f.fname,stem);
        if(i>=0 && !(f.fattrib&AM_DIR)) sid_slots[i]|=loc;
    }
    f_closedir(&d);
}

static void sid_path(char *out,const char *stem,u8 i,u8 loc)
{
    strcpy(out,loc==2?"KFFMedia/":"");char *p=out+strlen(out);
    strcpy(p,stem);p+=strlen(p);
    if (i<100) {
        strcpy(p,"_preview");p+=8;
        if(i) {*p++='_'; *p++='0'+i/10; *p++='0'+i%10;}
    }
    strcpy(p,".sid");
}

/* POC9B: directory order is the manual jukebox order. Store only one name. */
#define JUKE_DIR "/KFFMedia/Menu_preview/"
static char juke_name[PREF_PATH];
static bool jukebox(u8 action, const char *skip, char *out)
{
    char candidate[PREF_PATH], wrap[PREF_PATH]="";
    DIR_t d; FILINFO f;
    bool previous=action==SID_PREV, passed=false;
    if(action==SID_AUTO && juke_name[0] && !media_equal(skip,juke_name) &&
       sid_packet(juke_name,true)) {
        strcpy(out,juke_name);return true;
    }
    out[0]=0;
    if(f_opendir(&d,"/KFFMedia/Menu_preview")==FR_OK) {
        while(f_readdir(&d,&f)==FR_OK && f.fname[0]) {
            const char *dot=media_dot(f.fname);
            if((f.fattrib&AM_DIR) || !dot || !media_equal(dot,".sid") ||
               strlen(f.fname)+sizeof(JUKE_DIR)>sizeof(candidate)) continue;
            strcpy(candidate,JUKE_DIR);strcat(candidate,f.fname);
            bool current=media_equal(candidate,juke_name);
            if(current && previous && out[0]) break;
            if(current) passed=true;
            if(media_equal(candidate,skip) || !sid_packet(candidate,true)) continue;
            if(previous) {
                strcpy(wrap,candidate);
                if(!passed) strcpy(out,candidate);
            } else {
                if(!wrap[0]) strcpy(wrap,candidate);
                if(action==SID_AUTO || !juke_name[0] || (passed && !current)) {
                    strcpy(out,candidate);break;
                }
            }
        }
        f_closedir(&d);
    }
    if(!out[0]) strcpy(out,wrap);
    strcpy(juke_name,out);
    if(!out[0] && !media_equal(skip,SID_MENU_FILE)) strcpy(out,SID_MENU_FILE);
    return out[0]!=0;
}

static bool sid_choose(const char *game,const MEDIA_PREFS *p,u8 action,bool same,char *out)
{
    bool manual=action==SID_PREV || action==SID_NEXT;
    if (!music_mode || media_equal(p->music,"off")) return false;
    if(!strncmp(p->music,JUKE_DIR,sizeof(JUKE_DIR)-1) &&
       !strchr(p->music+sizeof(JUKE_DIR)-1,'/') &&
       !strchr(p->music+sizeof(JUKE_DIR)-1,92)) {
        if(!manual) {
            if(media_equal(p->skip,p->music)) return false;
            strcpy(out,p->music);return true;
        }
        return jukebox(action,p->skip,out);
    }
    if ((!p->music[0] && music_mode==2) ||
        (media_equal(p->music,SID_MENU_FILE))) {
        if(media_equal(p->skip,SID_MENU_FILE)) return false;
        return jukebox(action,p->skip,out);
    }
    if(!game[0]) return false;
    char stem[256], path[PREF_PATH];const char *dot=media_dot(game);
    if(!dot || dot==game || dot-game>251) return false;
    size_t n=dot-game;memcpy(stem,game,n);stem[n]=0;
    memset(sid_slots,0,sizeof(sid_slots));
    if(media_search!=2) sid_scan(stem,1);
    if(media_search!=1) sid_scan(stem,2);
    int current=-1,first=-1,last=-1,before=-1,after=-1;
    for(int i=0;i<=100;++i) {
        u8 mask=sid_slots[i];if(!mask)continue;
        if(!manual && p->music[0]) {
            for(u8 loc=1;loc<=2;loc*=2) if(mask&loc) {
                sid_path(path,stem,i,loc);
                if(media_equal(path,p->music) && !media_equal(path,p->skip)) {strcpy(out,path);return true;}
            }
            continue;
        }
        u8 loc=(mask&1)?1:2;sid_path(path,stem,i,loc);
        if(media_equal(path,p->skip)) continue;
        if(first<0) first=i;
        if(same && media_equal(path,sid_cursor)) {current=i;before=last;}
        else if(current>=0 && after<0) after=i;
        last=i;
    }
    if(first<0 || (!manual && p->music[0])) return false;
    int choice=first;
    if(action==SID_PREV) choice=before>=0?before:last;
    if(action==SID_NEXT) choice=after>=0?after:first;
    sid_path(out,stem,choice,(sid_slots[choice]&1)?1:2);
    return true;
}

static u16 juke_ticks(const char *path)
{
    static const u16 limits[]={180,60,120,180,300,0};
    if(juke_duration==5) return 0;
    u16 seconds=limits[juke_duration];
    if(juke_duration==0 && !sid_frames) {
        char name[PREF_PATH+5];u8 buf[8];UINT n=0;
        strcpy(name,path);strcat(name,".len");
        if(sid_read_file(name,buf,sizeof(buf),&n)) {
            unsigned value=0,i=0;
            while(i<n && buf[i]>='0' && buf[i]<='9' && value<=1200)
                value=value*10+buf[i++]-'0';
            while(i<n && (buf[i]=='\r' || buf[i]=='\n')) ++i;
            if(i==n && value>0 && value<=1200) seconds=value;
        }
    }
    u16 ticks=seconds*50;
    return sid_frames && sid_frames<ticks ? sid_frames : ticks;
}

static u8 handle_sid(u8 row,u8 request)
{
    u8 action=request&0x7f;
    dat_buf[0]=0;
    if(menu!=&sd_menu) {dat_buf[0]=SID_KEEP;return SID_CMD;}
    if (!music_mode || !sid_player_available()) {
        dat_buf[0]=SID_DISABLED;
        sid_last[0]=sid_cursor[0]=sid_game[0]=0;
        return SID_CMD;
    }
    FILINFO f;const char *game="";
    bool direct=false;
    if (media_row(row,&f) && !(f.fattrib&AM_DIR)) {
        const char *ext=media_dot(f.fname);
        direct=ext && media_equal(ext,".sid");
        if(direct || sid_game_type(get_file_type(&f))) game=f.fname;
    }
    MEDIA_PREFS p={0};char path[PREF_PATH];
    bool same=sd_state.start_page.obj.sclust==sid_directory && media_equal(game,sid_game);
    bool expired=action==SID_EXPIRED;
    if(expired) action=SID_AUTO;
    bool valid=direct;
    if(direct) strcpy(path,game);
    else valid=(!*game || pref_read(game,&p)) && sid_choose(game,&p,action,same,path);
    if(expired && valid && (!strncmp(path,JUKE_DIR,sizeof(JUKE_DIR)-1) || media_equal(path,SID_MENU_FILE)))
        valid=jukebox(SID_NEXT,p.skip,path);
    bool keep=valid && !expired && (request&SID_LIVE) && media_equal(sid_last,path) &&
              (same || path[0]=='/');
    if(valid) strcpy(sid_cursor,path);
    else sid_cursor[0]=0;
    if(valid && sid_packet(path,keep)) {
        strcpy(sid_last,path);
        if(dat_buf[0]!=SID_KEEP) {
            u16 ticks=(!strncmp(path,JUKE_DIR,sizeof(JUKE_DIR)-1) || media_equal(path,SID_MENU_FILE)) ? juke_ticks(path) : 0;
            UINT end=1+(UINT)dat_buf[0]*256;
            dat_buf[end]=(u8)ticks;dat_buf[end+1]=(u8)(ticks>>8);
        }
    }
    else {sid_last[0]=0;dat_buf[0]=0;}
    strcpy(sid_game,game);
    sid_directory=sd_state.start_page.obj.sclust;
    return SID_CMD;
}