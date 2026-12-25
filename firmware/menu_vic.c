/* Koala pictures in the SD browser. The first 16 KiB of dat_buf is the
 * outbound packet; the existing aligned input area begins above it. */
#define VIC_MOVE 7
#define VIC_BITMAP (dat_buf+2)
#define VIC_MATRIX (VIC_BITMAP+8192)
#define VIC_COLOR  (VIC_MATRIX+1024)

static bool vic_load(const char *path)
{
    UINT size;
    if (!sid_read_file(path,MEDIA_INPUT,10003,&size) || size!=10003 ||
        MEDIA_INPUT[0]!=0 || MEDIA_INPUT[1]!=0x60) return false;
    dat_buf[0]=1;
    dat_buf[1]=MEDIA_INPUT[10002]&15;
    memcpy(VIC_BITMAP,MEDIA_INPUT+2,8000);
    memset(VIC_BITMAP+8000,0,192);
    memcpy(VIC_MATRIX,MEDIA_INPUT+8002,1000);
    memcpy(VIC_COLOR,MEDIA_INPUT+9002,1000);
    memset(VIC_MATRIX+1000,0,24);
    memset(VIC_COLOR+1000,0,24);
    return true;
}

static int vic_ext(const char *dot)
{
    static const char *const exts[]={".kla",".koa",".vic"};
    if (dot) for (u8 i=0;i<ARRAY_COUNT(exts);i++)
        if (media_equal(dot,exts[i])) return i;
    return -1;
}

static char gallery_path[PREF_PATH];

static bool vic_art(const FILINFO *item)
{
    const char *dot=media_dot(item->fname);
    bool folder=(item->fattrib&AM_DIR)!=0;
    if (!folder && vic_ext(dot)>=0) return vic_load(item->fname);
    char stem[256];
    size_t n=(!folder && dot)?(size_t)(dot-item->fname):strlen(item->fname);
    if (n+(folder?3:0)+4>255) return false;
    memcpy(stem,item->fname,n);
    strcpy(stem+n,folder?"dir":"");

    /* One scan per location. Keep the best successfully decoded picture.
     * Category, number, format and local/subfolder break ties in that order. */
    u32 best=~0u;
    for (u8 loc=1;loc<=2;loc++) {
        if ((loc==1 && media_search==2) || (loc==2 && media_search==1)) continue;
        DIR_t d;
        if (f_opendir(&d,loc==1?"":"KFFMedia")!=FR_OK) continue;
        FILINFO f;
        while (f_readdir(&d,&f)==FR_OK && f.fname[0]) {
            if ((f.fattrib&AM_DIR) || f.fsize!=10003) continue;
            dot=media_dot(f.fname);
            int ext=vic_ext(dot);
            MEDIA_ENTRY e;
            if (ext<0 || !media_parse_stem(f.fname,dot,stem,&e)) continue;
            u8 priority=e.category==media_category_first?0:e.category+1;
            u32 rank=(((u32)priority*100+e.num)*3+ext)*2+loc-1;
            if (rank>=best) continue;
            char path[PREF_PATH];
            strcpy(path,loc==2?"KFFMedia/":"");
            strcat(path,f.fname);
            if (vic_load(path)) {
                strcpy(gallery_path,path);
                best=rank;
                if (!best) break;
            }
        }
        f_closedir(&d);
        if (!best) break;
    }
    return best!=~0u;
}

static u8 handle_vic(u8 row)
{
    gallery_path[0]=0;
    dat_buf[0]=0;
    if (menu!=&sd_menu) return CMD_VIC_FRAME;
    FILINFO f;
    const char *name="Empty directory";
    if (media_row(row,&f)) {
        if (vic_art(&f)) return CMD_VIC_FRAME;
        name=f.fname;
    } else if (!row && !sd_state.in_root && !sd_state.page_no) name="..";
    /* Text fallback uses its own 40x25 screen, keeping browser text intact. */
    dat_buf[0]=2;
    dat_buf[1]=0;
    memset(VIC_BITMAP,32,1024);
    memset(VIC_BITMAP+1024,1,1024);
    size_t len=strlen(name);
    if (len>40) len=40;
    for (size_t i=0;i<len;i++) VIC_BITMAP[12*40+(40-len)/2+i]=media_text_code(name[i]);
    return CMD_VIC_FRAME;
}

/* POC9C: scan only the selected title's siblings and its local media folder.
 * Work with private FAT directory handles so the browser position survives. */
static u8 gallery_step(u8 row,u8 move)
{
    FILINFO game;
    if (menu!=&sd_menu || !media_row(row,&game) || (game.fattrib&AM_DIR)) return CMD_NONE;
    const char *dot=media_dot(game.fname);
    if (!dot) return CMD_NONE;
    game.fname[dot-game.fname]=0;
    char first_bad[PREF_PATH]="";
    bool forward=(move&1)!=0;
    if (move>=11) gallery_path[0]=0;
    for (;;) {
        char next[PREF_PATH]="", wrap[PREF_PATH]="", path[PREF_PATH];
        for (u8 loc=1;loc<=2;loc++) {
            if ((loc==1 && media_search==2) || (loc==2 && media_search==1)) continue;
            DIR_t d;
            if (f_opendir(&d,loc==1?"":"KFFMedia")!=FR_OK) continue;
            FILINFO f;
            while (f_readdir(&d,&f)==FR_OK && f.fname[0]) {
                dot=media_dot(f.fname);
                if ((f.fattrib&AM_DIR) || !dot) continue;
                if (!media_equal(dot,".txt") && (vic_ext(dot)<0 || f.fsize!=10003)) continue;
                MEDIA_ENTRY e;
                if (!media_parse_stem(f.fname,dot,game.fname,&e)) {
                    /* Buscador also produces GameScrs_02 and GameLscr. */
                    size_t n=strlen(game.fname);
                    if ((size_t)(dot-f.fname)<=n || strlen(f.fname)+1>=sizeof(f.fname)) continue;
                    char normalized[258];
                    memcpy(normalized,f.fname,n);
                    normalized[n]='_';
                    strcpy(normalized+n+1,f.fname+n);
                    if (!media_parse_stem(normalized,media_dot(normalized),game.fname,&e)) continue;
                }
                strcpy(path,loc==2?"KFFMedia/":"");
                strcat(path,f.fname);
                int delta=strcmp(path,gallery_path);
                if (!wrap[0] || (forward?strcmp(path,wrap)<0:strcmp(path,wrap)>0)) strcpy(wrap,path);
                if ((forward?delta>0:delta<0) &&
                    (!next[0] || (forward?strcmp(path,next)<0:strcmp(path,next)>0))) strcpy(next,path);
            }
            f_closedir(&d);
        }
        const char *chosen=next[0]?next:wrap;
        if (!*chosen || !strcmp(first_bad,chosen)) return CMD_NONE;
        strcpy(gallery_path,chosen);
        if (!media_equal(media_dot(chosen),".txt")) {
            if (vic_load(chosen)) return CMD_GALLERY_PICTURE;
            if (!first_bad[0]) strcpy(first_bad,chosen);
            continue;
        }
        FIL file;
        UINT got=0;
        if (f_open(&file,chosen,FA_READ)!=FR_OK) return CMD_NONE;
        u8 *text=dat_buf+DIR_NAME_LENGTH+2;
        FRESULT read_result=f_read(&file,text,sizeof(dat_buf)-DIR_NAME_LENGTH-4,&got);
        if (f_close(&file)!=FR_OK || read_result!=FR_OK) return CMD_NONE;
        text[got]=0;
        for (UINT i=0;i<got;i++) text[i]=ascii_to_petscii(text[i]);
        to_petscii_pad((char *)dat_buf,chosen,DIR_NAME_LENGTH);
        u16 len=got+1;
        memcpy(dat_buf+DIR_NAME_LENGTH,&len,2);
        return CMD_GALLERY_TEXT;
    }
}
