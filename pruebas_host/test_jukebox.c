#define main previous_suite
#include "test_8b.c"
#undef main
static char ascii_to_petscii(char c) {return c;}
#include "../firmware/menu_vic.c"
int main(void) {
    menu=&sd_menu;format();mount();
    assert(f_mkdir("KFFSYS")==FR_OK && f_mkdir("KFFMedia")==FR_OK);
    assert(f_mkdir("/KFFMedia/Menu_preview")==FR_OK);
    import("KFFSYS/SID8B.BIN","sd/KFFSYS/SID8B.BIN");
    const char *sample="pruebas_host/fixtures/silence.sid";
    put("Game.prg",(const u8*)"g",1);
    put(JUKE_DIR "bad.sid",(const u8*)"bad",3);
    import(JUKE_DIR "Tema A.sid",sample);import(JUKE_DIR "Tema B.SID",sample);
    music_mode=2;page();sd_state.in_root=true;u8 game=find_row("Game.prg");
    audio(game,SID_AUTO);assert(media_equal(sid_last,JUKE_DIR "Tema A.sid"));
    unsigned end=1+256*dat_buf[0];
    assert((dat_buf[end]|dat_buf[end+1]<<8)>0);
    audio(game,SID_EXPIRED|SID_LIVE);assert(media_equal(sid_last,JUKE_DIR "Tema B.SID"));
    audio(game,SID_AUTO|SID_LIVE);assert(dat_buf[0]==SID_KEEP);
    audio(game,SID_NEXT|SID_LIVE);assert(media_equal(sid_last,JUKE_DIR "Tema A.sid"));
    audio(game,SID_PREV|SID_LIVE);assert(media_equal(sid_last,JUKE_DIR "Tema B.SID"));
    assert(f_chdir("/KFFMedia")==FR_OK);
    page();audio(0xff,SID_AUTO|SID_LIVE);assert(dat_buf[0]==SID_KEEP);
    audio(0xff,SID_EXPIRED|SID_LIVE);assert(media_equal(sid_last,JUKE_DIR "Tema A.sid"));
    juke_duration=5;audio(0xff,SID_NEXT|SID_LIVE);end=1+256*dat_buf[0];assert(!dat_buf[end] && !dat_buf[end+1]);
    juke_duration=0;sid_frames=0;put(JUKE_DIR "Tema A.sid.len",(const u8*)"95\n",3);assert(juke_ticks(JUKE_DIR "Tema A.sid")==4750);
    assert(juke_ticks(JUKE_DIR "Tema B.SID")==9000);
    juke_duration=1;assert(juke_ticks(JUKE_DIR "Tema A.sid")==3000);
    MEDIA_PREFS defaults={0};defaults.enabled=1;defaults.juke_duration=4;assert(pref_write(NULL,&defaults));pref_boot();assert(juke_duration==4);music_mode=2;
    import("Solo.sid",sample);put("Arte.seq",(const u8*)"AB",2);
    static u8 vdc[16005]="KVD1";put("Mapa.vdc",vdc,sizeof(vdc));
    static u8 koala[10003]={0,0x60};put("Foto.kla",koala,sizeof(koala));put("Otra.vic",koala,sizeof(koala));
    page();audio(find_row("Solo.sid"),SID_AUTO);assert(media_equal(sid_last,"Solo.sid") && dat_buf[0]>0 && dat_buf[0]<=64);
    handle_media(find_row("Arte.seq"),0);assert(media_direct && visual_ok && dat_buf[0]==1);
    handle_media(find_row("Mapa.vdc"),0);assert(media_direct && visual_ok && dat_buf[0]==2);
    handle_vic(find_row("Foto.kla"));assert(dat_buf[0]==1);
    handle_vic(find_row("Otra.vic"));assert(dat_buf[0]==1);
    puts("OK jukebox, wrap, keep, incompatible entry, direct SID/VDC/SEQ/KLA/VIC");
}
