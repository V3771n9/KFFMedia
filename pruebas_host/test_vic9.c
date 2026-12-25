/* Actual options callbacks and FatFs over the in-memory FAT16 fixture. */
#define main previous_poc_test
#include "test_8b.c"
#undef main
static char ascii_to_petscii(char c)
{
    if (c >= 'A' && c <= 'Z')
    {
        c += 0x20;
    }
    else if (c >= 'a' && c <= 'z')
    {
        c -= 0x20;
    }
    else if (c == '_')
    {
        c = 0xa4;
    }

    return c;
}
#include "../firmware/menu_vic.c"

int main(void)
{
    menu=&sd_menu;
    format();mount();pref_boot();
    assert(f_mkdir("KFFSYS")==FR_OK);
    media_settings_menu();
    for(u8 i=1;i<=7;i++){
        assert(options_select(&options_state,0,i)==CMD_READ_DIR);
        assert(options_state.selected_element==i && (u8)elements[i].text[0]==SELECTED_ELEMENT);
    }
    menu=&sd_menu;
    assert(f_mkdir("Juegos")==FR_OK && f_mkdir("KFFMedia")==FR_OK);
    static u8 pic[10003]={0,0x60};
    pic[2]=0xaa;pic[8001]=0x33;pic[8002]=0xb6;pic[9002]=9;pic[10002]=12;
    put("KFFMedia/Juegosdir.kla",pic,sizeof(pic));
    media_search=0;page();sd_state.in_root=true;
    u8 row=find_row("Juegos");assert(handle_vic(row)==CMD_VIC_FRAME && dat_buf[0]==1);
    assert(dat_buf[1]==12 && VIC_BITMAP[0]==0xaa && VIC_BITMAP[7999]==0x33);
    assert(VIC_MATRIX[0]==0xb6 && VIC_COLOR[0]==9);
    assert(f_chdir("Juegos")==FR_OK && f_mkdir("KFFMedia")==FR_OK);
    put("Game.crt",(const u8*)"cart",4);page();row=find_row("Game.crt");
    handle_vic(row);assert(dat_buf[0]==2);
    put("KFFMedia/game_scrs_02.KLA",pic,sizeof(pic));
    pic[10002]=6;put("Game.kla",pic,sizeof(pic));
    media_category_first=4;handle_vic(row);assert(dat_buf[0]==1 && dat_buf[1]==12);
    media_search=1;handle_vic(row);assert(dat_buf[1]==6);
    media_search=2;handle_vic(row);assert(dat_buf[1]==12);
    pic[1]=0x40;put("KFFMedia/game_scrs_02.KLA",pic,sizeof(pic));handle_vic(row);
    assert(dat_buf[0]==2);
    media_search=0;handle_vic(row);assert(dat_buf[0]==1 && dat_buf[1]==6);
    assert(handle_vic(0)==CMD_VIC_FRAME && dat_buf[0]==2);
    put("KFFMedia/Gamescrs_03.kla",pic,0); /* malformed, skipped by size */
    pic[1]=0x60;
    put("KFFMedia/Gamescrs_02.kla",pic,sizeof(pic));
    put("Game.txt",(const u8*)"Test",4);
    put("Game2.txt",(const u8*)"Other",5);
    /* Cycle with no change of directory or selected browser item. */
    assert(gallery_step(row,11)==CMD_GALLERY_PICTURE);
    assert(gallery_step(row,9)==CMD_GALLERY_TEXT);
    assert(!strcmp((const char *)(dat_buf+DIR_NAME_LENGTH+2),"tEST"));
    assert(gallery_step(row,10)==CMD_GALLERY_PICTURE);
    assert(gallery_step(row,12)==CMD_GALLERY_PICTURE);
    assert(!strcmp(gallery_path,"KFFMedia/Gamescrs_02.kla"));
    assert(gallery_step(row,9)==CMD_GALLERY_PICTURE && !strcmp(gallery_path,"Game.kla"));
    assert(find_row("Game.crt")==row);
    menu=&options_menu;handle_vic(row);assert(dat_buf[0]==0);
    puts("OK: F5 focus after changing each setting and saving, folder cover, missing art, Koala fields, search, category, invalid file, options");
}
