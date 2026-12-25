/* KFF2 C128 Enhanced: VICE-only mock transport, NOT STM32 firmware.
 * Uses the existing KFF command IDs and fixed-width directory records.
 * No writes to cartridge I/O, no disk or firmware update operations.
 */
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <peekpoke.h>
#include "dir.h"
#include "kff_data.h"
#include "disk.h"

uint8_t vice_mock_data;
uint16_t vice_mock_read_ptr;
static uint8_t folder, page, record, header, warning, message_part;
static uint8_t selected;
static const char * const root0[] = {
    "games/                           <dir>",
#ifdef KFF_MEDIA_POC4
    "KFFMedia/                        <dir>",
#endif
    "1942.prg                          41k",
    "arkanoid.d64                     171k",
    "bubble bobble.d64                171k",
    "commando.prg                      35k",
    "defender of the crown.d64        171k",
    "elite.d64                        171k",
    "ghosts n goblins.prg              42k",
    "giana sisters.d64                171k",
    "impossible mission.prg            33k",
    "international karate.prg         30k",
    "jumpman.prg                       27k",
    "last ninja.d64                   171k",
    "last ninja 2.d64                 171k",
    "lode runner.prg                   24k",
    "maniac mansion.d64               171k",
    "outrun.d64                       171k",
    "pacman.prg                        12k",
    "paradroid.prg                     42k",
    "petscii robots.d71               342k",
    "pitstop 2.prg                     30k",
    "r-type.d64                       171k"
#ifndef KFF_MEDIA_POC4
    ,"space taxi.prg                    25k"
#endif
};
static const char * const root1[] = {
#ifdef KFF_MEDIA_POC4
    "space taxi.prg                    25k",
#endif
    "summer games.d64                 171k",
    "turrican.d64                     171k",
    "winter games.d64                 171k",
    "wonder boy.prg                    31k",
    "zak mckracken.d81                800k"
};
static const char * const games[] = {
    "../                              <dir>",
#ifdef KFF_MEDIA_POC4
    "KFFMedia/                        <dir>",
#endif
    "petscii robots md128.crt         512k",
    "marquee test.prg                   4k",
    "test image.d64                   171k"
};
#ifdef KFF_MEDIA_POC4
static const char * const root_media[] = {
    "../                              <dir>",
    "arkanoid.txt                      1k",
    "arkanoid_01.txt                   1k",
    "last ninja.txt                    2k"
};
static const char * const games_media[] = {
    "../                              <dir>",
    "petscii robots md128.txt          1k"
};
#endif
static const char message[] = "VICE MOCK: action simulated.\r\nNo file or cartridge was changed.";

uint8_t is_c128(void) { return (uint8_t)(PEEK(0xd030) + 1); }
uint8_t vice_mock_command(void) { return CMD_MENU; }
void __fastcall__ kff_send_size_data(void *data, uint8_t size) {
    /* Search text accepted, filtering intentionally not implemented. */
    (void)data; (void)size;
}
void kff_wait_for_sync(void) {}
void wait_for_reset(void) { exit(0); }
void disk_mount_and_load(void) { /* Unreachable in this mock. */ }

static uint8_t start_dir(uint8_t full) {
    record = 0;
    header = full;
    return full ? CMD_READ_DIR : CMD_READ_DIR_PAGE;
}
static uint8_t warn(void) {
    warning = 1;
    message_part = 0;
    return CMD_WARNING;
}
uint8_t __fastcall__ kff_send_reply(uint8_t reply) {
    return kff_send_reply_progress(reply);
}
uint8_t kff_send_reply_progress(uint8_t reply) {
    if (warning) {
        warning = 0;
        return CMD_MENU;
    }
    switch (reply) {
        case REPLY_DIR:
            page = 0; selected = 0; return start_dir(1);
        case REPLY_DIR_ROOT:
            folder = page = selected = 0; return start_dir(1);
        case REPLY_DIR_UP:
#ifdef KFF_MEDIA_POC4
            folder = (folder==3) ? 1 : 0;
            page = selected = 0; return start_dir(1);
#else
            folder = page = selected = 0; return start_dir(1);
#endif
        case REPLY_DIR_NEXT_PAGE:
            if (!folder && !page) { page = 1; selected = 0; }
            else { selected = 0; }
            return start_dir(0);
        case REPLY_DIR_PREV_PAGE:
            if (!folder && page) { page = 0; selected = 22; }
            else { selected = 0; }
            return start_dir(0);
        case REPLY_SELECT:
            selected = vice_mock_data & 0x3f;
            if (!(vice_mock_data & SELECT_FLAG_OPTIONS) && !page) {
#ifdef KFF_MEDIA_POC4
                if (selected==0 && folder<=3) {
                    if (folder==0) folder=1;
                    else if (folder==3) folder=1;
                    else folder=0;
                    page=selected=0; return start_dir(1);
                }
                if (selected==1 && folder<=1) {
                    folder+=2; page=selected=0; return start_dir(1);
                }
#else
                if (!selected) { folder ^= 1; page=selected=0; return start_dir(1); }
#endif
            }
            return warn();
        case REPLY_BASIC:
        case REPLY_BASIC_C128:
        case REPLY_KILL:
        case REPLY_RESET:
            exit(0);
            break;
        case REPLY_UTILITIES:
        case REPLY_SETTINGS:
            return warn();
        default:
            return CMD_NONE;
    }
    return CMD_NONE;
}
void __fastcall__ kff_receive_data(void *data, uint16_t size) {
    uint8_t *dst = (uint8_t *)data;
    const char *s = 0;
    const char * const *items;
    uint8_t count, i;
    uint16_t len;
    if (warning) {
        memset(dst, 0, size);
        if (!message_part && size == 2) {
            len = sizeof(message)-1;
            dst[0] = (uint8_t)len;
            dst[1] = (uint8_t)(len >> 8);
            message_part = 1;
        } else {
            len = sizeof(message)-1;
            if (len > size) len = size;
            memcpy(dst, message, len);
        }
        return;
    }
    memset(dst, ' ', size);
    if (size != ELEMENT_LENGTH) { memset(dst, 0, size); return; }
    if (header) {
        header = 0;
        dst[0] = SEARCH_SUPPORTED;
#ifdef KFF_MEDIA_POC4
        if(folder==2) s="/KFFMedia (vice mock)";
        else if(folder==3) s="/games/KFFMedia (vice mock)";
        else
#endif
        s = folder ? "/games (vice mock)" : "/ (vice mock sd)";
    } else {
#ifdef KFF_MEDIA_POC4
        if (folder==2) { items=root_media; count=sizeof(root_media)/sizeof(root_media[0]); }
        else if (folder==3) { items=games_media; count=sizeof(games_media)/sizeof(games_media[0]); }
        else
#endif
        if (folder) { items = games; count = sizeof(games)/sizeof(games[0]); }
        else if (page) { items = root1; count = sizeof(root1)/sizeof(root1[0]); }
        else { items = root0; count = sizeof(root0)/sizeof(root0[0]); }
        if (record >= count) { dst[0] = 0; return; }
        dst[0] = (record == selected) ? SELECTED_ELEMENT : NORMAL_ELEMENT;
        s = items[record++];
    }
    for (i=1; i<size && *s; ++i) dst[i] = *s++;
}
