/* KFFMedia POC8B - experimental addition to MD128 fork.
 * Visual previews use read-only SD access.
 * Included by menu.c after menu_sd.c. Data reply lives in the existing KFF buffer.
 */
#define MEDIA_CMD CMD_MEDIA_FRAME
#define MEDIA_REPLY 0x9a
#define MEDIA_LIMIT 64
#define MEDIA_CATEGORIES 8
#define MEDIA_TEXT 0
#define MEDIA_SEQ 1
#define MEDIA_SCREEN 2
#define MEDIA_BITMAP 3
#define MEDIA_TYPES 4
#define MEDIA_INPUT (dat_buf + 16384)
#define MEDIA_MAX_INPUT 32768u
#define MEDIA_CHARS (dat_buf + 3)
#define MEDIA_ATTRS (dat_buf + 2003)
static u8 media_enabled = 1, media_delay = 30, media_search = 0, media_image_first = 0;
static const char * const media_extensions[] = {"txt", "seq", "scrn", "vdc"};
static char media_base[256];
static char media_name[256];
/* Category is independent of file encoding. Entries sorted by preferences. */
static const char * const media_suffixes[]={"", "_art", "_box", "_lscr", "_scrs", "_map", "_logo", "_walk"};
static const char * const media_category_labels[]={"any", "art", "box art", "loading screen", "screenshot", "map", "logo", "walkthrough"};
static u8 media_category_first=0;
typedef struct {u8 category, num, type, loc, compact;} MEDIA_ENTRY;
static MEDIA_ENTRY media_order[MEDIA_LIMIT];
static u8 media_count, media_index;
static u32 media_offset, media_next;
static bool media_direct;
static char media_direct_path[266];

static char media_lower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static bool media_equal(const char *a, const char *b)
{
    while (*a && *b && media_lower(*a) == media_lower(*b)) { ++a; ++b; }
    return *a == 0 && *b == 0;
}
static int media_ext(const char *s)
{
    for (u8 i=0; i<MEDIA_TYPES; ++i) if (media_equal(s, media_extensions[i])) return i;
    return -1;
}
static const char *media_dot(const char *s)
{
    const char *dot = NULL;
    for (; *s; ++s) if (*s == '.') dot = s;
    return dot;
}
#include "media_prefs.c"
static bool visual_ok;
static u32 visual_dir;

static u8 media_ascii(u8 c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A' + 1; /* alternate font: lower case codes 1..26 */
    if (c >= 'a' && c <= 'z') return c - 'a' + 1;
    if (c >= 32 && c <= 63) return c;
    if (c >= 64 && c <= 95) return c - 64;
    return 32;
}
static u8 media_text_code(u8 c)
{
    if (c >= 'A' && c <= 'Z') return c; /* alternate ROM upper case */
    return media_ascii(c);
}
static void media_frame(void)
{
    memset(MEDIA_CHARS, 32, 2000);
    memset(MEDIA_ATTRS, 0x8f, 2000); /* alternate (lower/upper), white */
    dat_buf[0]=1; dat_buf[2]=0xf0;
}
static void media_line(u8 row, const char *s)
{
    for (u8 col=0; col<80 && s[col]; ++col) MEDIA_CHARS[(u16)row*80+col]=media_text_code(s[col]);
}
static void media_fallback(const char *msg)
{
    visual_ok=false;
    media_frame();
    media_line(0,"KFFMedia POC8B - C128");
    media_line(2,media_name);
    media_line(5,msg);
    media_line(24,"Upper UP/DOWN: visual pages   LEFT/RIGHT: music");
}
/* Text/PETSCII/bitmap priority, then content category, then index and format.
 * Retain old text-first and graphics-first ordering for uncategorized files. */
static u32 media_rank(MEDIA_ENTRY e)
{
    u8 group;
    switch(media_image_first) {
        case 1: group=e.type==MEDIA_TEXT?1:0;break;
        case 2: group=(e.type==MEDIA_SEQ || e.type==MEDIA_SCREEN)?0:e.type==MEDIA_TEXT?1:2;break;
        case 3: group=e.type==MEDIA_BITMAP?0:e.type==MEDIA_TEXT?1:2;break;
        default: group=e.type==MEDIA_TEXT?0:1;break;
    }
    u8 category=e.category;
    /* Category preference applies to visual files, not TXT instructions. */
    if(e.type!=MEDIA_TEXT && media_category_first)
        category=e.category==media_category_first?0:e.category<media_category_first?e.category+1:e.category;
    return (((u32)group*MEDIA_CATEGORIES+category)*100+e.num)*MEDIA_TYPES+e.type;
}
static bool media_parse_stem_ex(const char *name,const char *dot,const char *base,MEDIA_ENTRY *e,bool allow_compact)
{
    size_t base_len=strlen(base), len=(size_t)(dot-name);
    if(len<base_len) return false;
    for(size_t i=0;i<base_len;++i) if(media_lower(name[i])!=media_lower(base[i])) return false;
    const char *tail=name+base_len;
    e->num=0;e->category=0;e->compact=0;
    for(u8 c=1;c<MEDIA_CATEGORIES;++c) {
        const char *suffix=media_suffixes[c];
        bool compact=allow_compact && tail<dot && *tail!='_';
        if(compact) ++suffix;
        size_t n=strlen(suffix),i=0;
        if((size_t)(dot-tail)<n) continue;
        while(i<n && media_lower(tail[i])==suffix[i]) ++i;
        if(i==n) {e->category=c;e->compact=compact;tail+=n;break;}
    }
    if(tail==dot) return true;
    if(dot-tail!=3 || tail[0]!='_' || tail[1]<'0' || tail[1]>'9' || tail[2]<'0' || tail[2]>'9') return false;
    e->num=(tail[1]-'0')*10+tail[2]-'0';
    return e->num!=0;
}
static bool media_parse_stem(const char *name,const char *dot,const char *base,MEDIA_ENTRY *e)
{
    return media_parse_stem_ex(name,dot,base,e,false);
}
static bool media_parse(const char *name, MEDIA_ENTRY *e)
{
    const char *dot=media_dot(name);
    if(!dot) return false;
    int type=media_ext(dot+1);
    if(type<0) return false;
    e->type=(u8)type;
    return media_parse_stem_ex(name,dot,media_base,e,true);
}
static void media_insert(MEDIA_ENTRY e)
{
    u32 rank=media_rank(e);u8 i=0;
    while(i<media_count && media_rank(media_order[i])<rank) ++i;
    if(i<media_count && media_rank(media_order[i])==rank) {
        if(e.loc<media_order[i].loc || (e.loc==media_order[i].loc && e.compact<media_order[i].compact)) media_order[i]=e; /* local wins */
        return;
    }
    if(i==MEDIA_LIMIT) return;
    if(media_count<MEDIA_LIMIT) ++media_count;
    for(u8 j=media_count-1;j>i;--j) media_order[j]=media_order[j-1];
    media_order[i]=e;
}
static void media_scan(u8 loc)
{
    DIR_t d; FILINFO f;
    if (f_opendir(&d, loc==1 ? "" : "KFFMedia") != FR_OK) return;
    while (f_readdir(&d,&f)==FR_OK && f.fname[0]) {
        MEDIA_ENTRY e;
        if(f.fattrib&AM_DIR || !media_parse(f.fname,&e)) continue;
        e.loc=loc;media_insert(e);
    }
    f_closedir(&d);
}
static void media_find(void)
{
    media_count=media_index=0;media_offset=media_next=0;media_direct=false;
    const char *dot=media_dot(media_name);
    if(!dot || dot==media_name) return;
    int type=media_ext(dot+1);
    if(type>=0) {
        media_direct=true;strcpy(media_direct_path,media_name);
        media_order[0]=(MEDIA_ENTRY){0,0,(u8)type,1,0};media_count=1;return;
    }
    size_t n=(size_t)(dot-media_name);
    if(n>250) return;
    memcpy(media_base,media_name,n);media_base[n]=0;
    if(media_search!=2) media_scan(1);
    if(media_search!=1) media_scan(2);
}
static bool media_path(char *path, MEDIA_ENTRY e)
{
    if(media_direct) {strcpy(path,media_direct_path);return true;}
    if(!e.loc) return false;
    const char *suffix=media_suffixes[e.category],*ext=media_extensions[e.type];
    if(e.compact && e.category) ++suffix;
    size_t name_len=strlen(media_base)+strlen(suffix)+(e.num?3:0)+1+strlen(ext);
    if(name_len>255) return false;
    path[0]=0;if(e.loc==2) strcpy(path,"KFFMedia/");
    char *p=path+strlen(path);
    strcpy(p,media_base);p+=strlen(p);strcpy(p,suffix);p+=strlen(p);
    if(e.num) {*p++='_';*p++='0'+e.num/10;*p++='0'+e.num%10;}
    *p++='.';strcpy(p,ext);return true;
}
/* TXT pages: 22 rows x 80, CRLF/LF/CR and word wrapping. */
static u32 media_text_page(const u8 *src,u32 len,u32 pos,bool draw)
{
    for(u8 row=2;row<24 && pos<len;++row) {
        u32 start=pos; u8 n=0, space=0;
        while(pos<len && src[pos]!=13 && src[pos]!=10 && n<80) {
            if(src[pos]==' ') space=n;
            ++n; ++pos;
        }
        if(n==80 && pos<len && src[pos]!=13 && src[pos]!=10 && src[pos]!=' ' && space) {
            n=space; pos=start+n;
        }
        if(draw) for(u8 c=0;c<n;++c) MEDIA_CHARS[(u16)row*80+c]=media_text_code(src[start+c]);
        if(n==80 || pos<start+80) {
            if(pos<len && src[pos]==' ') while(pos<len && src[pos]==' ') ++pos;
        }
        if(pos<len && (src[pos]==10 || src[pos]==13)) {
            u8 e=src[pos++]; if(pos<len && (src[pos]==10 || src[pos]==13) && src[pos]!=e) ++pos;
        }
    }
    return pos;
}
/* Ordinary PETSCII SEQ, not the extended Petmate 9 ESC protocol. */
static u8 media_petscii_code(u8 c)
{
    if(c<0x40) return c;
    if(c<0x60) return c-0x40;
    if(c<0x80) return c-0x20;
    if(c<0xc0) return c-0x40;
    if(c<0xff) return c-0x80;
    return 0x5e;
}
static void media_seq(const u8 *src,u32 len)
{
    static const u8 cc[]={0x90,0x05,0x1c,0x9f,0x9c,0x1e,0x1f,0x9e,0x81,0x95,0x96,0x97,0x98,0x99,0x9a,0x9b};
    static const u8 rgb[]={0,15,8,7,10,4,2,13,12,12,9,1,14,5,3,14};
    u8 color=15, font=0, rev=0, x=0, y=0;
    media_frame(); memset(MEDIA_ATTRS,15,2000);
    for(u32 i=0;i<len;++i) {
        u8 c=src[i], k=0;
        for(;k<16;++k) if(c==cc[k]) {color=rgb[k];break;}
        if(k<16) continue;
        if(c==0x1b) { media_fallback("Extended ESC SEQ not supported; use SCRN."); return; }
        if(c==0x0e) {font=0x80;continue;}
        if(c==0x8e) {font=0;continue;}
        if(c==0x12) {rev=0x40;continue;}
        if(c==0x92) {rev=0;continue;}
        if(c==0x93) {memset(MEDIA_CHARS,32,2000); memset(MEDIA_ATTRS,color|font,2000);x=y=0;continue;}
        if(c==0x13) {x=y=0;continue;}
        if(c==13 || c==10 || c==0x8d) {
            if(c==13 && i+1<len && src[i+1]==10) ++i;
            x=0; if(y<25) ++y; continue;
        }
        if(c==0x11) {if(y<25)++y;continue;}
        if(c==0x91) {if(y)--y;continue;}
        if(c==0x1d) {if(++x==80){x=0;if(y<25)++y;}continue;}
        if(c==0x9d) {if(x)--x;else if(y){--y;x=79;}continue;}
        if(c<0x20 || (c>=0x80 && c<0xa0) || y>=25) continue;
        u16 p=(u16)y*80+x;
        MEDIA_CHARS[p]=media_petscii_code(c); MEDIA_ATTRS[p]=color|font|rev;
        if(++x==80){x=0;++y;}
    }
}
static void media_render(u8 move)
{
    visual_ok=true;
    if(!media_count) {media_fallback("No companion media found.");return;}
    bool last_page=false;
    if(move==1) {
        if(media_next>media_offset) media_offset=media_next;
        else {media_index=(media_index+1)%media_count;media_offset=media_next=0;}
    } else if(move==2 && !media_offset) {
        media_index=media_index?media_index-1:media_count-1;
        media_offset=media_next=0;
        last_page=true;
    }
    char path[270]; MEDIA_ENTRY entry=media_order[media_index];u8 type=entry.type;
    FIL file; UINT got=0; FRESULT res;
    if(!media_path(path,entry) || f_open(&file,path,FA_READ)!=FR_OK) {media_next=media_offset=0;media_fallback("Cannot open companion.");return;}
    u32 len=f_size(&file);
    if(type==MEDIA_BITMAP) {
        /* KVD1 + foreground/background byte + 16000 scanline bytes. */
        /* Read from the aligned buffer at offset zero (SD sector transfers). */
        /* KVD2: magic + mode (4..7) + packed bitmap + RGBI attributes.
         * Validate length and mode before sending a fixed-length reply. */
        static const u16 color_sizes[]={9000,10000,12000,15840};
        if(len>=5 && len<=16005 && f_read(&file,MEDIA_INPUT,len,&got)==FR_OK && got==len) {
            u8 mode=MEDIA_INPUT[4];
            if(len==16005 && !memcmp(MEDIA_INPUT,"KVD1",4)) {
                dat_buf[0]=2;dat_buf[2]=mode;
                memcpy(dat_buf+3,MEDIA_INPUT+5,16000);
            } else if(!memcmp(MEDIA_INPUT,"KVD2",4) && mode>=4 && mode<=7 && len==5u+color_sizes[mode-4]) {
                dat_buf[0]=mode;dat_buf[2]=0xf0;
                memcpy(dat_buf+3,MEDIA_INPUT+5,len-5);
            } else media_fallback("Invalid KVD1/KVD2 bitmap.");
        } else media_fallback("Invalid VDC bitmap size or read error.");
        f_close(&file); media_next=media_offset=0;return;
    }
    u32 readlen=len>MEDIA_MAX_INPUT ? MEDIA_MAX_INPUT : len;
    res=f_read(&file,MEDIA_INPUT,readlen,&got); f_close(&file);
    if(res!=FR_OK || got!=readlen) {media_next=media_offset=0;media_fallback("Read error.");return;}
    if(type==MEDIA_SCREEN) {
        /* VDCSE raw 80x25 screen: 2000 chars, 48 padding, 2000 attrs. */
        u8 skip=got==4050?2:0;
        if(got==4048 || got==4050) {media_frame();memcpy(MEDIA_CHARS,MEDIA_INPUT+skip,2000);memcpy(MEDIA_ATTRS,MEDIA_INPUT+skip+2048,2000);}
        else media_fallback("Invalid SCRN (requires 80x25 standard charset).");
        media_next=media_offset=0;return;
    }
    if(type==MEDIA_SEQ) {media_seq(MEDIA_INPUT,got);media_next=media_offset=0;return;}
    if(media_offset>got) media_offset=0;
    if(last_page) {
        u32 p=0;
        while(p<got) {
            u32 next=media_text_page(MEDIA_INPUT,got,p,false);
            media_offset=p;
            if(next<=p || next>=got) break;
            p=next;
        }
    } else if(move==2 && media_offset) {
        u32 p=0,prev=0;
        while(p<media_offset) {prev=p;p=media_text_page(MEDIA_INPUT,got,p,false);if(p<=prev)break;}
        media_offset=prev;
    }
    media_frame();media_line(0,media_name);media_line(1,path);
    u32 next=media_text_page(MEDIA_INPUT,got,media_offset,true);
    media_next=next<got?next:media_offset;
    media_line(24,len>got?"TXT limited to 32 KiB   UP/DOWN: visual":"UP/DOWN: page or companion   LEFT/RIGHT: music");
}
static bool media_row(u8 row,FILINFO *f)
{
    if (row>=MAX_ELEMENTS_PAGE) return false;
    if (!sd_state.in_root && !sd_state.page_no) {
        if (!row) return false;
        --row;
    }
    DIR_t d=sd_state.start_page;
    for (u8 i=0;i<=row;++i)
        if (!dir_read(&d,f) || !f->fname[0]) return false;
    return true;
}

static void media_apply_pin(void)
{
    MEDIA_PREFS p; char path[270];
    if (media_direct || !media_count || !pref_read(media_name,&p) || !p.visual[0]) return;
    for (u8 i=0;i<media_count;++i) {
        MEDIA_ENTRY e=media_order[i];
        if (media_path(path,e) && media_equal(path,p.visual)) {media_index=i;return;}
        /* A new local duplicate must not displace a saved KFFMedia visual. */
        if (e.loc==1 && media_search!=1) {
            FILINFO info;e.loc=2;
            if (media_path(path,e) && media_equal(path,p.visual) && f_stat(path,&info)==FR_OK &&
                !(info.fattrib&AM_DIR)) {media_order[i]=e;media_index=i;return;}
        }
    }
}
static u8 handle_media(u8 row,u8 move)
{
    dat_buf[0]=0;dat_buf[1]=media_delay;dat_buf[2]=0xf0;
    if(!media_enabled) {dat_buf[0]=3;return MEDIA_CMD;}
    if(menu!=&sd_menu) return MEDIA_CMD; /* options and disk-image internals are untouched */
    if(move==0) {
        media_count=media_index=0;media_offset=media_next=0;media_name[0]=0;
        visual_dir=sd_state.start_page.obj.sclust;
        FILINFO f;
        if(!media_row(row,&f)) {media_fallback("Select a game or media file.");return MEDIA_CMD;}
        strcpy(media_name,f.fname);
        if(f.fattrib&AM_DIR) {media_fallback("Directory");return MEDIA_CMD;}
        media_find();
        media_apply_pin();
    }
    media_render(move);
    return MEDIA_CMD;
}
