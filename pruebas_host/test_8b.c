/* Run the firmware preview and settings logic on its original FatFs library.
 * The only simulated storage is a 16 MiB FAT16 block device in memory. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/common.h"
#include "../firmware/fatfs/ff.h"
#include "../firmware/fatfs/diskio.h"
#include "../firmware/commands.h"
#include "../firmware/file_types.h"
#define DIR_t DIR
#include "../firmware/menu_sd.h"
#define sprint sprintf
#include "../firmware/menu.h"
#include "../firmware/menu_options.h"
static const MENU sd_menu={0};
static char scratch_buf[16*1024] __attribute__((aligned(8)));
#define wrn(...) ((void)0)
static const char *to_petscii_pad(char *out,const char *in,u8 n) {
    while(n--) *out++=*in?*in++:' ';return in;
}
static void c64_send_data(const void *p,size_t n){}
static void send_page_end(void){}
static u8 handle_page_end(void){return CMD_READ_DIR_PAGE;}
#include "../firmware/menu_options.c"

static u8 dat_buf[65536];
static bool dir_read(DIR *d,FILINFO *f){return f_readdir(d,f)==FR_OK;}
static u8 get_file_type(FILINFO *f){return (f->fattrib&AM_DIR)?FILE_DIR:FILE_PRG;}
#include "../firmware/menu_media.c"
#include "../firmware/menu_sid.c"

static bool pref_commit(const char *name,const MEDIA_PREFS *p) {return pref_write(name,p);}
static u8 handle_file_options(const char *s,u8 type,u8 row){return CMD_READ_DIR;}
#include "../firmware/menu_game_media.c"
static u8 get_device_number(u8 f){return 8;}
static void set_device_number(u8 *f,u8 n){}
static void sd_send_prg_message(const char *s){}
static void save_cfg(void){}
static void restart_to_menu(void){}
#include "../firmware/menu_settings.c"

static u8 click(const char *text) {
    for(u8 i=0;i<options_state.no_of_elements;++i)
        if(!memcmp(elements[i].text+1,text,strlen(text))) return options_select(&options_state,0,i);
    assert(!"option missing");return 0;
}
#define SECTORS 32768
static u8 disk[SECTORS][512];
static bool readonly;
DSTATUS disk_status(BYTE i){return readonly?STA_PROTECT:0;}
DSTATUS disk_initialize(BYTE i){return disk_status(i);}
DRESULT disk_ioctl(BYTE i,BYTE cmd,void *p){return cmd==CTRL_SYNC?RES_OK:RES_PARERR;}
DRESULT disk_read(BYTE i,BYTE *b,LBA_t s,UINT n){
    if(s>=SECTORS || n>SECTORS-s) return RES_PARERR;memcpy(b,disk[s],n*512);return RES_OK;
}
DRESULT disk_write(BYTE i,const BYTE *b,LBA_t s,UINT n){
    if(readonly) return RES_WRPRT;
    if(s>=SECTORS || n>SECTORS-s) return RES_PARERR;memcpy(disk[s],b,n*512);return RES_OK;
}
static void format(void){
    u8 *b=disk[0];memcpy(b,"\xeb\x3c\x90MSDOS5.0",11);
    b[12]=2;b[13]=1;b[14]=1;b[16]=2;b[18]=2;b[20]=0x80;b[21]=0xf8;b[22]=128;
    memcpy(b+54,"FAT16   ",8);b[510]=0x55;b[511]=0xaa;
    memcpy(disk[1],"\xf8\xff\xff\xff",4);memcpy(disk[129],disk[1],512);
}
static void put(const char *path,const u8 *buf,UINT n){
    FIL f;UINT wrote;assert(f_open(&f,path,FA_WRITE|FA_CREATE_ALWAYS)==FR_OK);
    assert(f_write(&f,buf,n,&wrote)==FR_OK && wrote==n);assert(f_close(&f)==FR_OK);
}
static void import(const char *to,const char *from){
    static u8 tmp[20000];FILE *fp=fopen(from,"rb");assert(fp);
    unsigned n=fread(tmp,1,sizeof(tmp),fp);assert(feof(fp) && !ferror(fp));fclose(fp);put(to,tmp,n);
}
static FATFS fs;
static void mount(void){assert(f_mount(&fs,"",1)==FR_OK);}
static void page(void){assert(f_opendir(&sd_state.start_page,"")==FR_OK);sd_state.in_root=false;}
static u8 find_row(const char *name){
    FILINFO f;
    for(u8 i=1;i<MAX_ELEMENTS_PAGE;++i) if(media_row(i,&f) && media_equal(f.fname,name)) return i;
    assert(!"row missing");return 0;
}
static void audio(u8 row,u8 action){assert(handle_sid(row,action)==SID_CMD);}

int main(void){
    menu=&sd_menu;format();mount();pref_boot();assert(!music_mode);
    assert(f_mkdir("KFFSYS")==FR_OK && f_mkdir("KFFMedia")==FR_OK && f_mkdir("Juegos")==FR_OK);
    import("KFFSYS/SID8B.BIN","sd/KFFSYS/SID8B.BIN");
    const char *global="pruebas_host/fixtures/silence.sid";
    const char *demo="pruebas_host/fixtures/silence.sid";
    const char *demo2="pruebas_host/fixtures/silence.sid";
    import(SID_MENU_FILE,global);
    assert(f_chdir("Juegos")==FR_OK);
    put("Game.prg",(const u8*)"prg",3);put("Other.prg",(const u8*)"prg",3);
    assert(f_mkdir("KFFMedia")==FR_OK);
    put("KFFMedia/Game.txt",(const u8*)"TXT",3);put("KFFMedia/Game_walk.txt",(const u8*)"WALK",4);
    import("KFFMedia/Game_preview.sid",demo);import("KFFMedia/Game_preview_02.sid",demo2);
    page();u8 game=find_row("Game.prg"),other=find_row("Other.prg");
    audio(game,SID_AUTO);assert(dat_buf[0]==SID_DISABLED);
    MEDIA_PREFS p={0};p.enabled=1;p.delay_index=3;p.audio=1;p.format=1;p.category=4;
    assert(pref_write(NULL,&p));pref_boot();assert(music_mode==1 && media_category_first==4 && media_enabled && media_delay==60);
    audio(game,SID_AUTO);assert(dat_buf[0]>1 && dat_buf[0]<65 && !memcmp(dat_buf+1,sid_player,256));
    audio(game,SID_NEXT|SID_LIVE);assert(media_equal(sid_last,"KFFMedia/Game_preview_02.sid"));
    memset(&p,0,sizeof(p));strcpy(p.music,sid_last);strcpy(p.visual,"KFFMedia/Game_walk.txt");
    assert(pref_write("Game.prg",&p));audio(game,SID_AUTO|SID_LIVE);assert(dat_buf[0]==SID_KEEP);
    put("Game_walk.txt",(const u8*)"LOCAL WALK",10);
    handle_media(game,0);assert(visual_ok && media_order[media_index].category==7 && media_order[media_index].loc==2);
    assert(f_mount(NULL,"",0)==FR_OK);mount();pref_boot();assert(music_mode==1);
    assert(f_chdir("/Juegos")==FR_OK);page();
    audio(game,SID_AUTO);assert(dat_buf[0]>1 && media_equal(sid_last,p.music));
    assert(f_rename(p.music,"KFFMedia/removed.sid")==FR_OK);
    import("Game_preview_02.sid",demo2);
    audio(game,SID_AUTO|SID_LIVE);assert(!dat_buf[0] && !sid_last[0]);
    assert(f_rename("KFFMedia/removed.sid",p.music)==FR_OK);
    assert(f_rename("/KFFSYS/SID8B.BIN","/KFFSYS/OFF.BIN")==FR_OK);
    audio(game,SID_AUTO);assert(dat_buf[0]==SID_DISABLED && !sid_last[0]);
    put("/KFFSYS/SID8B.BIN",(const u8*)"broken",6);audio(game,SID_AUTO);assert(dat_buf[0]==SID_DISABLED);
    assert(f_unlink("/KFFSYS/SID8B.BIN")==FR_OK && f_rename("/KFFSYS/OFF.BIN","/KFFSYS/SID8B.BIN")==FR_OK);
    put(p.music,(const u8*)"PSID",4);audio(game,SID_AUTO);assert(!dat_buf[0]);
    import(p.music,demo2);FIL bad;UINT wr;
    assert(f_open(&bad,p.music,FA_WRITE)==FR_OK && f_lseek(&bad,600)==FR_OK);
    u8 corrupt=0xff;assert(f_write(&bad,&corrupt,1,&wr)==FR_OK && f_close(&bad)==FR_OK);
    audio(game,SID_AUTO);assert(!dat_buf[0]);import(p.music,demo2);
    strcpy(p.music,"off");assert(pref_write("Game.prg",&p));music_mode=2;
    audio(game,SID_AUTO);assert(!dat_buf[0]);audio(other,SID_AUTO);assert(media_equal(sid_last,SID_MENU_FILE));
    assert(f_unlink(SID_MENU_FILE)==FR_OK);audio(other,SID_AUTO|SID_LIVE);assert(!dat_buf[0]);
    import(SID_MENU_FILE,global);p.music[0]=0;strcpy(p.skip,"KFFMedia/Game_preview.sid");
    assert(pref_write("Game.prg",&p));music_mode=1;
    audio(game,SID_AUTO);assert(media_equal(sid_last,"Game_preview_02.sid"));
    memset(&p,0,sizeof(p));assert(pref_write("Game.prg",&p));
    handle_media(game,0);assert(media_order[media_index].category==0);
    audio(game,SID_AUTO);assert(media_equal(sid_last,"KFFMedia/Game_preview.sid"));
    assert(f_rename("KFFMedia/Game.cfg","KFFMedia/Game.k8o")==FR_OK);
    assert(pref_read("Game.prg",&p) && pref_write("Game.prg",&p));
    readonly=true;assert(!pref_write("Game.prg",&p));readonly=false;
    put("KFFMedia/Game.cfg",(const u8*)"foreign",7);
    assert(!pref_read("Game.prg",&p) && !pref_write("Game.prg",&p));
    audio(game,SID_AUTO);assert(!dat_buf[0]);
    assert(f_chdir("/")==FR_OK && f_mkdir("Otros")==FR_OK && f_chdir("Otros")==FR_OK);
    put("Game.prg",(const u8*)"prg",3);assert(pref_read("Game.prg",&p) && !p.visual[0] && !p.music[0]);
    assert(f_chdir("/Juegos")==FR_OK);page();
    assert(f_unlink("KFFMedia/Game.cfg")==FR_OK);
    media_enabled=1;media_image_first=0;media_category_first=0;media_search=0;music_mode=1;
    handle_media(game,0);handle_media(game,1);audio(game,SID_AUTO);audio(game,SID_NEXT|SID_LIVE);
    selected_sound_state=1;game_snapshot("Game.prg",FILE_PRG,game);
    assert(game_music[0] && game_visual[0]);
    game_media_enter(NULL,NULL,0);click("Use current art and music");assert(pref_read("Game.prg",&p));
    assert(media_equal(p.visual,game_visual) && media_equal(p.music,game_music));
    click("Skip current track");assert(pref_read("Game.prg",&p) && !p.music[0] && media_equal(p.skip,game_music));
    click("Mute this game");assert(pref_read("Game.prg",&p) && media_equal(p.music,"off"));
    click("Use default visual");click("Use default music");
    assert(pref_read("Game.prg",&p) && !p.music[0] && !p.skip[0] && !p.visual[0]);
    game_snapshot("Other.prg",FILE_PRG,other);assert(!game_visual[0] && !game_music[0]);
    media_settings_menu();music_mode=0;media_music_change(NULL,NULL,0);media_music_change(NULL,NULL,0);
    media_category_change(NULL,NULL,0);click("Save media settings for startup");
    music_mode=0;media_category_first=0;pref_boot();assert(music_mode==2 && media_category_first==1);
    put("/KFFSYS/MEDIA.CFG",(const u8*)"invalid",7);
    pref_boot();assert(music_mode==0 && media_enabled && media_delay==30);
    puts("OK original options callbacks: pin both, remove current, mute, restore defaults, F5 save/reload");
    puts("OK FatFs FAT16: fresh boot, saved F5 / remount, folder scopes, visual pin/reset, both tracks, exact pin");
    puts("OK: missing/invalid player, removed pin with duplicate present, truncated/corrupt SID, mute, menu theme missing");
    puts("OK: exclusion, interrupted rename recovery, write-protected SD, foreign cfg preserved");
}
