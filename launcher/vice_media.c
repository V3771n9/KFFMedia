/* KFFMedia POC4: VICE-only experimental code. No SD access or SID playback. */
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <conio.h>
#include "vice_media.h"

extern uint8_t media_keys(void);
extern uint8_t media_ready(void);
extern void __fastcall__ media_row_write(const uint8_t *row);
uint16_t media_address;

#define WIDTH 72
#define LINES 19
#define MAX_DOCS 8
#define BOTH 0
#define LOCAL 1
#define SUBDIR 2
/* Simulated directory entries. folder=0 root, folder=1 /games. */
typedef struct { uint8_t folder, location, number; const char *base; const char *text; } Asset;
static const Asset assets[] = {
 {0, LOCAL, 0, "arkanoid", "ARKANOID - LOCAL TXT\n\nSample control card. Move the paddle left/right, press fire to launch the ball.\n\nThis text is a local companion file. It takes precedence over the same file in KFFMedia.\n\nPress upper DOWN for the next page or document."},
 {0, SUBDIR, 0, "arkanoid", "ARKANOID - KFFMedia TXT\n\nDuplicate of arkanoid.txt in the KFFMedia folder. This version is visible in KFFMedia-only search mode."},
 {0, SUBDIR, 1, "arkanoid", "ARKANOID - SECOND DOCUMENT\n\nThis is the numbered companion arkanoid_01.txt in KFFMedia.\n\nVisual navigation is independent from the VIC menu.\n\nAudio navigation is reserved for the upper LEFT and RIGHT keys."},
 {0, SUBDIR, 0, "last ninja", "LAST NINJA - DEMO WALKTHROUGH\n\nThis sample is made for testing pagination, not a real walkthrough.\n\n01 - Start the adventure.\n02 - Explore the path.\n03 - Look for a passage.\n04 - Check the inventory.\n05 - Return to the entrance.\n06 - Explore another path.\n07 - Look for a clue.\n08 - Continue the adventure.\n09 - Check the next screen.\n10 - Look around the area.\n11 - Return to the last checkpoint.\n12 - Explore the next room.\n13 - Continue past the obstacle.\n14 - Check available items.\n15 - Explore the final path.\n16 - End of this sample walkthrough.\n\nYou can go back with the upper UP key. Long lines are wrapped at word boundaries whenever possible. This example is long enough to cross the page width and shows that the viewer can display a text document on multiple pages without changing the selected game."},
 {0, LOCAL, 2, "last ninja", "LAST NINJA - LOCAL NOTES\n\nNumbered file last ninja_02.txt, with a missing 01 file. The search tolerates gaps."},
 {1, SUBDIR, 0, "petscii robots md128", "PETSCII ROBOTS MD128\n\nDemo file inside games/KFFMedia. The real MD128 cartridge is not launched by this simulator."},
 {1, LOCAL, 0, "marquee test", "MARQUEE TEST\n\nLocal TXT in games. Use HOME or DEL to return to the root and choose a different title."}
};
static const Asset *docs[MAX_DOCS];
static uint8_t doc_count, doc, folder, pending, page_no, selection_valid, direct_media, direct_number;
static uint8_t delay_choice=0, search_mode=BOTH;
static const uint8_t delay_units[]={0,5,10,20}; /* tenths of a second */
static const char * const delay_labels[]={"0 ms","500 ms","1000 ms","2000 ms"};
static const char * const search_labels[]={"BOTH","LOCAL","KFFMedia"};
static clock_t due_start;
static uint16_t offset, next_offset;
static char selected[39], basename[39], status[80];
static uint8_t rowbuf[80];

/* CC65 literals are PETSCII. VDC uses the same lower/upper font as the VIC. */
static uint8_t screen_code(uint8_t ch) {
    if (ch>=0xc0 && ch<=0xdf) return ch-0x80;
    if (ch>=0x40 && ch<=0x5f) return ch-0x40;
    if (ch>=0x20 && ch<=0x3f) return ch;
    if (ch>=0x60 && ch<=0x7f) return ch-0x20;
    return 0x20;
}
static void line(uint8_t row, const char *s, uint8_t n) {
    uint8_t i;
    memset(rowbuf,0x20,sizeof(rowbuf));
    if(n>WIDTH) n=WIDTH;
    for(i=0;i<n;++i) rowbuf[4+i]=screen_code((uint8_t)s[i]);
    media_address=(uint16_t)row*80;
    media_row_write(rowbuf);
}
static void textline(uint8_t row,const char *s) { line(row,s,(uint8_t)strlen(s)); }
static uint8_t eol(char c) { return c=='\n' || c=='\r' || c==10 || c==13; }
/* Returns next offset. Walk 19 lines without drawing for backward paging. */
static uint16_t page_text(const char *text,uint16_t pos,uint8_t draw) {
    uint8_t row,n,i,cut;
    const char *s;
    for(row=0;row<LINES;++row) {
        s=text+pos;
        n=0;
        while(n<WIDTH && s[n] && !eol(s[n])) ++n;
        cut=n;
        if(n==WIDTH && s[n] && !eol(s[n]) && s[n]!=' ') {
            for(i=n;i>0;--i) if(s[i-1]==' ') { cut=i-1; break; }
            if(!cut) cut=n;
        }
        if(draw) line(4+row,s,cut);
        pos+=cut;
        if(eol(text[pos])) {
            i=(uint8_t)text[pos++];
            if(eol(text[pos]) && (uint8_t)text[pos]!=i) ++pos;
        } else if(n==WIDTH) {
            while(text[pos]==' ') ++pos;
            if(eol(text[pos])) {
                i=(uint8_t)text[pos++];
                if(eol(text[pos]) && (uint8_t)text[pos]!=i) ++pos;
            }
        }
    }
    return pos;
}
static void lookup(void) {
    uint8_t n,i,loc;
    doc_count=0; doc=0; offset=0; page_no=1;
    if(!selection_valid || !basename[0]) return;
    if(direct_media) {
        for(i=0;i<sizeof(assets)/sizeof(assets[0]);++i) {
            if(assets[i].folder==folder && assets[i].location==SUBDIR && assets[i].number==direct_number && !strcmp(assets[i].base,basename)) {
                docs[doc_count++]=&assets[i]; break;
            }
        }
        return;
    }
    for(n=0;n<MAX_DOCS;++n) {
        /* Same basename and number: local wins when BOTH. */
        for(loc=LOCAL;loc<=SUBDIR;++loc) {
            if(search_mode!=BOTH && search_mode!=loc) continue;
            for(i=0;i<sizeof(assets)/sizeof(assets[0]);++i) {
                if(assets[i].folder==folder && assets[i].location==loc && assets[i].number==n && !strcmp(assets[i].base,basename)) break;
            }
            if(i<sizeof(assets)/sizeof(assets[0])) { docs[doc_count++]=&assets[i]; break; }
        }
    }
}
static void render(void) {
    uint8_t r; const Asset *a;
    textline(0,"KFF2 C128 - KFFMedia POC4A (VICE MOCK)");
    textline(1,selected);
    if(doc_count) {
        a=docs[doc];
        strcpy(status,a->location==SUBDIR?"KFFMedia/":"LOCAL: ");
        strcat(status,a->base);
        if(a->number) { strcat(status,"_0"); r=(uint8_t)strlen(status); status[r]='0'+a->number; status[r+1]=0; }
        strcat(status,".txt");
        textline(2,status);
        next_offset=page_text(a->text,offset,1);
        strcpy(status,"Document 0/0   Page 00");
        status[9]='1'+doc; status[11]='0'+doc_count;
        status[20]='0'+page_no/10; status[21]='0'+page_no%10;
        textline(23,status);
    } else {
        textline(2,"No companion TXT found.");
        for(r=4;r<=23;++r) line(r,"",0);
        next_offset=0;
    }
    line(3,"",0);
    textline(24,"UP/DOWN: visual pages  LEFT/RIGHT: SID reserved  F5/F2: settings");
}
void media_select(const Directory *d) {
    const char *s;
    uint8_t i,end,dot=0xff;
    selected[0]=0; basename[0]=0; selection_valid=0;
    folder=(!strncmp(d->name+1,"/games",6));
    direct_media = (!strncmp(d->name+1,"/KFFMedia",9) || !strncmp(d->name+1,"/games/KFFMedia",15));
    direct_number=0;
    if(d->no_of_elements && d->selected<d->no_of_elements) {
        s=d->elements[d->selected]+1;
        memcpy(selected,s,38); selected[38]=0;
        /* Mock records are filename, space padding, size. No truncated names. */
        end=0;
        for(i=0;i<38;++i) {
            if(s[i]=='.') dot=i;
            if(s[i]==' ' && i+1<38 && s[i+1]==' ') { end=i; break; }
        }
        if(dot!=0xff && dot>0 && dot<end && end-dot==4 && s[end-1]!='/') {
            memcpy(basename,s,dot); basename[dot]=0; selection_valid=1;
            if(direct_media) {
                if(strncmp(s+dot+1,"txt",3) != 0) selection_valid=0;
                if(dot>=3 && basename[dot-3]=='_' && basename[dot-2]=='0' && basename[dot-1]>='1' && basename[dot-1]<='7') {
                    direct_number=basename[dot-1]-'0'; basename[dot-3]=0;
                }
            }
        }
    }
    pending=1; due_start=clock();
    /* Immediate mode must not depend on clock() or the idle loop. */
    if (!delay_choice && media_ready()) {
        lookup(); pending=0; render();
    }
}
void media_tick(void) {
    uint8_t key; uint16_t pos,prev;
    if(!media_ready()) return;
    key=media_keys();
    if(pending) {
        if((key & 0x18) || (clock_t)(clock()-due_start) >= (clock_t)delay_units[delay_choice]*CLOCKS_PER_SEC/10) {
            lookup(); pending=0; render();
        }
        return;
    }
    if(!doc_count) return;
    if(key&0x10) {
        if(docs[doc]->text[next_offset]) { offset=next_offset; ++page_no; }
        else if(doc+1<doc_count) { ++doc; offset=0; page_no=1; }
        else return;
        render();
    } else if(key&0x08) {
        if(offset) {
            pos=prev=0;
            while(pos<offset) { prev=pos; pos=page_text(docs[doc]->text,pos,0); if(pos==prev) break; }
            offset=prev; if(page_no>1) --page_no;
        } else if(doc) {
            --doc; offset=0; page_no=1;
            pos=page_text(docs[doc]->text,offset,0);
            while(docs[doc]->text[pos] && pos>offset) { offset=pos; ++page_no; pos=page_text(docs[doc]->text,offset,0); }
        } else return;
        render();
    }
}
void media_settings(void) {
    uint8_t key;
    do {
        clrscr();
        cputsxy(1,1,"VDC MEDIA SETTINGS - POC4A");
        cputsxy(1,4,"D  Preview delay:"); cputsxy(20,4,delay_labels[delay_choice]);
        cputsxy(1,6,"S  Media search:"); cputsxy(20,6,search_labels[search_mode]);
        cputsxy(1,9,"Visual priority: TXT (only)");
        cputsxy(1,11,"SID music: not implemented");
        cputsxy(1,15,"RETURN: Back to menu");
        cputsxy(1,17,media_ready()?"VDC: READY":"VDC: NOT READY");
        key=cgetc();
        if(key=='d'||key=='D') delay_choice=(delay_choice+1)&3;
        if(key=='s'||key=='S') { if(++search_mode>SUBDIR) search_mode=BOTH; }
    } while(key!=13);
}
