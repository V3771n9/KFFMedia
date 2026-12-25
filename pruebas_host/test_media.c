/* Host test using the real media module with a fake FatFs, not a hardware test. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "../firmware/common.h"
#include "../firmware/fatfs/ff.h"
#include "../firmware/commands.h"
#define DIR_t DIR
#include "../firmware/menu_sd.h"
static int sd_menu, other_menu;
static const int *menu=&sd_menu;
static u8 dat_buf[65536];
static u8 txt[4000], seq[]={0x93,0x1c,0x41,0x12,0xa0,0x92,0x0d,0x05,0x42};
static u8 bitmap[16005], scrn[4048], color[15845];
typedef struct {const char *name; const u8 *data; unsigned size; unsigned loc; unsigned folder;} Item;
static const u8 localtxt[]="LOCAL\nTEST";
static const u8 subtxt[]="CHILD";
static Item items[]={
 {"Game.d64",NULL,174848,1,0}, {"Game.txt",localtxt,sizeof(localtxt)-1,1,0},
 {"Game.txt",subtxt,sizeof(subtxt)-1,2,0}, {"Game_01.seq",seq,sizeof(seq),2,0},
 {"Game_02.vdc",bitmap,sizeof(bitmap),2,0}, {"Game_03.scrn",scrn,sizeof(scrn),2,0},
 {"Game.d64",NULL,174848,1,1}, {"Game.txt",txt,sizeof(txt),2,1}, {"Game.vdc",bitmap,sizeof(bitmap),2,1},
 {"Game_box.vdc",bitmap,sizeof(bitmap),2,2}, {"Game_art.vdc",bitmap,sizeof(bitmap),2,2},
 {"Game_scrs_99.vdc",bitmap,sizeof(bitmap),2,2}, {"Game_scrs_02.vdc",bitmap,sizeof(bitmap),2,2},
 {"Game_scrs_02.vdc",bitmap,sizeof(bitmap),1,2}, {"Game_lscr.vdc",bitmap,sizeof(bitmap),2,2},
 {"GameOther_scrs.vdc",bitmap,sizeof(bitmap),2,2}, {"Game_scrs_00.vdc",bitmap,sizeof(bitmap),2,2},
 {"GameScrs_02.vdc",bitmap,sizeof(bitmap),2,3}, {"GameLscr.vdc",bitmap,sizeof(bitmap),2,3},
 {"Game.txt",txt,sizeof(txt),2,3}, {"Game.d64",NULL,174848,1,3},
 {"Game_walk.txt",localtxt,sizeof(localtxt)-1,2,2}, {"Game_01.seq",seq,sizeof(seq),2,2}
};
static unsigned folder;
static const Item *opened;
FRESULT f_opendir(DIR *d,const TCHAR *path) {memset(d,0,sizeof(*d));d->obj.sclust=(!strcmp(path,"KFFMedia"))?2:1;return FR_OK;}
FRESULT f_readdir(DIR *d,FILINFO *f) {memset(f,0,sizeof(*f));while(d->dptr<ARRAY_COUNT(items)) {const Item *i=&items[d->dptr++];if(i->loc==d->obj.sclust && i->folder==folder){strcpy(f->fname,i->name);f->fsize=i->size;break;}}return FR_OK;}
FRESULT f_closedir(DIR *d) {(void)d;return FR_OK;}
FRESULT f_open(FIL *f,const TCHAR *path,BYTE mode) {(void)mode; unsigned loc=1;if(!strncmp(path,"KFFMedia/",9)){path+=9;loc=2;} for(unsigned n=0;n<ARRAY_COUNT(items);++n)if(items[n].loc==loc && items[n].folder==folder && !strcasecmp(path,items[n].name)){opened=&items[n];f->obj.objsize=opened->size;return FR_OK;}return FR_NO_FILE;}
FRESULT f_read(FIL *f,void *buf,UINT size,UINT *got) {(void)f;assert(size<=opened->size);memcpy(buf,opened->data,size);*got=size;return FR_OK;}
FRESULT f_close(FIL *f) {(void)f;return FR_OK;}
FRESULT f_stat(const TCHAR *path,FILINFO *info) {
    FIL f;FRESULT r=f_open(&f,path,FA_READ);
    if(r==FR_OK) {memset(info,0,sizeof(*info));info->fsize=f_size(&f);f_close(&f);}return r;
}
static bool dir_read(DIR *d,FILINFO *f) {return f_readdir(d,f)==FR_OK;}
#define sprint sprintf
#include "../firmware/menu_media.c"
int main(void) {
 memcpy(bitmap,"KVD1",4);bitmap[4]=0xf0;bitmap[5]=0xa5;
 memset(scrn,0,4048);scrn[0]=0x41;scrn[2048]=0x85;
 for(unsigned n=0;n<sizeof(txt);n++)txt[n]=n%20==19?'\n':'A';
 sd_state.in_root=true;f_opendir(&sd_state.start_page,"");
 assert(handle_media(0,0)==MEDIA_CMD && media_count==4 && dat_buf[0]==1);
 assert(media_order[0].loc==1 && MEDIA_CHARS[160]==0x4c);
 handle_media(0,1);assert(dat_buf[0]==1 && MEDIA_CHARS[0]==1 && MEDIA_ATTRS[0]==8 && MEDIA_ATTRS[1]==(8|64));
 handle_media(0,1);assert(dat_buf[0]==2 && dat_buf[3]==0xa5 && dat_buf[2]==0xf0);
 handle_media(0,1);assert(dat_buf[0]==1 && MEDIA_CHARS[0]==0x41 && MEDIA_ATTRS[0]==0x85);
 handle_media(0,2);assert(dat_buf[0]==2);
 media_image_first=1;handle_media(0,0);assert(media_order[0].num==1 && media_order[0].type==MEDIA_SEQ && dat_buf[0]==1 && MEDIA_CHARS[0]==1);
 media_image_first=0;media_search=2;handle_media(0,0);assert(MEDIA_CHARS[160]==0x43);
 folder=1;sd_state.in_root=false;sd_state.page_no=0;f_opendir(&sd_state.start_page,"");media_search=0;
 handle_media(1,0);assert(media_count==2 && media_order[0].loc==2 && media_next>0);
 u32 next=media_next;handle_media(1,1);assert(media_offset==next);handle_media(1,2);assert(media_offset==0);
 while(media_next>media_offset) handle_media(1,1);
 u32 last=media_offset;assert(last>0);
 handle_media(1,1);assert(media_index==1 && dat_buf[0]==2);
 handle_media(1,1);assert(media_index==0 && media_offset==0);
 handle_media(1,2);assert(media_index==1 && dat_buf[0]==2);
 handle_media(1,2);assert(media_index==0 && media_offset==last);
 menu=&other_menu;handle_media(0,0);assert(dat_buf[0]==0);media_enabled=0;handle_media(0,0);assert(dat_buf[0]==3);
 /* Exercise all KVD2 modes with exact byte counts and rejection of malformed files. */
 menu=&sd_menu;media_enabled=1;folder=0;sd_state.in_root=true;media_search=0;
 const unsigned sizes[]={9000,10000,12000,15840};
 memcpy(color,"KVD2",4);
 for(unsigned mode=4;mode<=7;mode++) {
   unsigned n=sizes[mode-4]; color[4]=mode;
   memset(color+5,0xa5,n); color[5+n-1]=0x9c;
   items[4].data=color;items[4].size=n+5;
   handle_media(0,0); handle_media(0,1); handle_media(0,1);
   assert(dat_buf[0]==mode && dat_buf[2]==0xf0 && dat_buf[3]==0xa5 && dat_buf[2+n]==0x9c);
   items[4].size=n+4; handle_media(0,0); handle_media(0,1); handle_media(0,1);assert(dat_buf[0]==1);
 }
 folder=2;strcpy(media_name,"Game.d64");media_category_first=4;media_image_first=0;media_find();
 assert(media_count==7 && media_order[0].type==MEDIA_TEXT && media_order[0].category==7);
 assert(media_order[1].category==4 && media_order[1].num==2 && media_order[1].loc==1);
 assert(media_order[2].category==4 && media_order[2].num==99);
 char path[270];assert(media_path(path,media_order[2]) && !strcmp(path,"KFFMedia/Game_scrs_99.vdc"));
 media_image_first=2;media_find();assert(media_order[0].type==MEDIA_SEQ);
 media_image_first=3;media_find();assert(media_order[0].category==4 && media_order[0].type==MEDIA_BITMAP);
 media_search=2;media_find();assert(media_order[0].loc==2);
 media_category_first=0;media_find();assert(media_order[0].category==1);
 folder=3;media_search=0;media_image_first=0;media_category_first=0;sd_state.in_root=true;f_opendir(&sd_state.start_page,"");
 handle_media(0,0);assert(media_count==3 && dat_buf[0]==1);
 while(media_next>media_offset) handle_media(0,1);
 handle_media(0,1);assert(dat_buf[0]==2 && media_index==1);
 handle_media(0,1);assert(dat_buf[0]==2 && media_index==2);
 handle_media(0,1);assert(dat_buf[0]==1 && media_offset==0);
 handle_media(0,2);assert(dat_buf[0]==2 && media_index==2);
 puts("OK: categories, numbered media to 99, local precedence, exact stem, format/content priority");
 puts("OK: KVD2 four modes and malformed lengths");
 puts("OK: lookup, local priority, nested paths, text paging, PETSCII attributes, bitmap, screen, priority and disabled mode");
 return 0;
}
