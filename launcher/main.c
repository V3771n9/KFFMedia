/*
 * Copyright (c) 2019-2026 Kim Jørgensen
 *
 * This software is provided 'as-is', without any express or implied
 * warranty.  In no event will the authors be held liable for any damages
 * arising from the use of this software.
 *
 * Permission is granted to anyone to use this software for any purpose,
 * including commercial applications, and to alter it and redistribute it
 * freely, subject to the following restrictions:
 *
 * 1. The origin of this software must not be misrepresented; you must not
 *    claim that you wrote the original software. If you use this software
 *    in a product, an acknowledgment in the product documentation would be
 *    appreciated but is not required.
 * 2. Altered source versions must be plainly marked as such, and must not be
 *    misrepresented as being the original software.
 * 3. This notice may not be removed or altered from any source distribution.
 *
 ******************************************************************************
 * Derived from Draco Browser V1.0C 8 Bit (27.12.2009)
 * Created 2009 by Sascha Bader
 *
 * The code can be used freely as long as you retain
 * a notice describing original source and author.
 *
 * THE PROGRAMS ARE DISTRIBUTED IN THE HOPE THAT THEY WILL BE USEFUL,
 * BUT WITHOUT ANY WARRANTY. USE THEM AT YOUR OWN RISK!
 *
 * Newer versions might be available here: http://www.sascha-bader.de/html/code.html
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include <ctype.h>
#include <conio.h>
#include <cbm.h>
#include <errno.h>
#include <joystick.h>
#include "screen.h"
#include "dir.h"
#include "base.h"
#include "kff_data.h"
#ifndef KFF_VICE
#include "ef3usb_loader.h"
#endif
#include "disk.h"
#include "launcher_asm.h"

/* Experimental VDC Marquee POC3, based on MD128 2.08. */
void vdc_init(void);
void __fastcall__ vdc_selection(uint8_t row);
void vdc_poll(void);
#ifndef KFF_VICE
#define MEDIA_CMD CMD_MEDIA_FRAME
#define MEDIA_REPLY 0x9a
#define SID_CMD CMD_SID_FRAME
extern uint8_t sid_state;
void sid_receive(void);
void sid_stop(void);
uint8_t sid_keys(void);
void media_mark(void);
uint8_t __fastcall__ media_request(uint8_t row);
void media_draw(void);
extern uint8_t vic_visible;
void vic_draw(void);
void vic_hide(void);
void vic_toggle(void);
void gallery_close(void);
uint8_t gallery_keys(void);
#endif
#ifdef KFF_MEDIA_POC4
#include "vice_media.h"
#endif

/* declarations */
#ifndef KFF_VICE
static void mainLoopEF3(void);
#endif
static void mainLoopKFF(void);
static uint8_t textReaderLoop(void);
static uint8_t menuLoop(void);

static void updateScreen(void);
static void help(void);
static bool isSearchChar(uint8_t c);
static uint8_t search(uint8_t c);
static void showDir(void);
static void updateDir(uint8_t last_selected);
static void printDirPage(void);
static void printElement(uint8_t pos);

static const char *kff_receive_text(uint16_t size);
static const char *kff_read_text(void);
static uint8_t kff_sync(void);
static void showFrame(const char *title);
static void showKFFMessage(uint8_t color);
static void showKFFCancel(void);
static void showMessage(const char *text, uint8_t color);

/* definitions */
#define EF3_USB_CMD_LEN 12

static bool isC128 = false;

static char linebuffer[SCREENW+1];
static char inputBuffer[SEARCH_LENGTH+1];
static char searchBuffer[SEARCH_LENGTH+1];
static uint8_t searchLen = 0;
static uint8_t *bigBuffer = NULL;
static uint16_t *pageBuffer = NULL;
static Directory *dir = NULL;

#ifdef KFF_MEDIA_POC4
#define KUNG_FU_FLASH_VER "KFF2 VICE POC4A"
#elif defined(KFF_VICE)
#define KUNG_FU_FLASH_VER "KFF2 VICE MOCK " KFF_VER
#else
#define KUNG_FU_FLASH_VER "Kung Fu Flash v" KFF_VER
#endif

// Place program name in the start of the output file
// so it can be read by the firmware
#pragma rodata-name (push, "LOWCODE")
const char programNameVer[FW_NAME_SIZE] = KUNG_FU_FLASH_VER;
#pragma rodata-name (pop)

static const char programBar[] = {"          " KUNG_FU_FLASH_VER "           "};
#ifdef KFF_MEDIA_POC4
static const char menuBar[] = " KFF2 POC4A VICE   F5/F2: MEDIA         ";
#else
#ifdef KFF_VICE
static const char menuBar[] =    {"          " KUNG_FU_FLASH_VER "  <F1> Help"};
#else
static const char menuBar[] = " KFF2 MD128 9C  <F2> Art <F1> Help     ";
#endif
#endif

int main(void)
{
    uint8_t i, tmp, tst;
    initScreen(COLOR_BLACK, COLOR_BLACK, TEXTC);

    dir = (Directory *)malloc(sizeof(Directory));
    bigBuffer = (uint8_t *)dir;
    pageBuffer = (uint16_t *)dir;

    if (dir == NULL)
    {
        showMessage("Failed to allocate memory.", ERRORC);
        while (true);
    }

    if (joy_install(&joy_static_stddrv) != JOY_ERR_OK)
    {
        showMessage("Joystick driver failed.", ERRORC);
        while (true);
    }

    isC128 = is_c128() != 0;

#ifdef KFF_VICE
    /* PRG startup is provided by cc65, not by the cartridge startup. */
    cbm_k_bsout(0x0e); /* Match the cartridge lower/upper character set. */
    mainLoopKFF();
#else
    if (USB_STATUS == KFF_ID_VALUE) // KFF mode
    {
        mainLoopKFF();
    }
    else    // EF3 mode
    {
        // We can also end up here if there is a hardware problem
        // Test EF3 RAM to make sure we are indeed in EF3 mode
        tst = tmp = EF_RAM_TEST;
        for (i=0; i<=8; i++)
        {
            if (EF_RAM_TEST != tst)
            {
                showMessage("Cart communication failed.", ERRORC);
                cprintf("Check hardware");
                while (true);
            }
            EF_RAM_TEST = tst = 1<<i;
        }
        EF_RAM_TEST = tmp;

        mainLoopEF3();
    }

#endif
    free(dir);
    return 0;
}

#ifndef KFF_VICE
static void mainLoopEF3(void)
{
    uint8_t i;
    const char *cmd;

    // Get command from Kung Fu Flash cartridge using the EF3 USB protocol
    for (i=0; i<EF3_USB_CMD_LEN; i++)
    {
        cmd = ef3usb_check_cmd();
    }

    while (true)
    {
        if (cmd == NULL)
        {
            showMessage("Communicating with USB...", WARNC);
        }
        else if (strcmp(cmd, "prg") == 0)   // Load PRG
        {
            ef3usb_send_str("load");
            ef3usb_load_and_run();
        }
        else
        {
            showMessage("Unsupported command.", ERRORC);
            cprintf("Command: %s", cmd);
            ef3usb_send_str("etyp");
        }

        while (!(cmd = ef3usb_check_cmd()));
    }
}

#endif

static void mainLoopKFF(void)
{
    const char *text;
    uint8_t cmd, reply, cxy[3];
    uint16_t cmd_wait = 0;

    // Get command from Kung Fu Flash cartridge using the KFF protocol
    while (!(cmd = KFF_GET_COMMAND()) || cmd >= REPLY_OK)
    {
        if (++cmd_wait > 10000)
        {
            cmd_wait = 0;
            showMessage("Waiting for cart command.", ERRORC);
            cprintf("Command: %x", cmd);
        }
    }

    while (true)
    {
        reply = REPLY_OK;
        switch (cmd)
        {
            case CMD_NONE:
                break;

            case CMD_MESSAGE:
                showKFFMessage(TEXTC);
                break;

            case CMD_WARNING:
                showKFFMessage(WARNC);
                waitKey();
                reply = kff_sync();
                break;

            case CMD_FLASH_MESSAGE:
                showKFFMessage(TEXTC);
                textcolor(ERRORC);
                cprintf("PLEASE DO NOT POWER OFF OR RESET");
                reply = kff_sync();
                break;

            case CMD_CANCEL_MESSAGE:
                showKFFCancel();
                reply = kff_sync();
                break;

            case CMD_TEXT:
            case CMD_TEXT_WAIT:
                kff_receive_data(&cxy, sizeof(cxy));
                text = kff_read_text();
                textcolor(cxy[0]);
                cputsxy(cxy[1], cxy[2], text);
                if (cmd == CMD_TEXT_WAIT)
                {
                    reply = kff_sync();
                }
                break;

            case CMD_TEXT_READER:
                textReaderLoop();
                wait_for_reset();
                break;

            case CMD_MENU:
                cmd = menuLoop();
                continue;

            case CMD_WAIT_SYNC:
                clrscr();
                reply = kff_sync();
                break;

            case CMD_MOUNT_DISK:
                disk_mount_and_load();
                break;

            case CMD_WAIT_RESET:
                wait_for_reset();
                break;

            default:
                showMessage("Cart communication failed.", ERRORC);
                cprintf("Unexpected command: %x", cmd);
                break;
        }

        cmd = kff_send_reply(reply);
    }
}

static const char *kff_receive_text(uint16_t size)
{
    kff_receive_data(bigBuffer, size);
    bigBuffer[size] = 0;

    return bigBuffer;
}

static const char *kff_read_text(void)
{
    uint16_t size;
    kff_receive_data(&size, 2);

    return kff_receive_text(size);
}

static void showKFFMessage(uint8_t color)
{
    const char *text = kff_read_text();
    showMessage(text, color);
}

static void showKFFCancel(void)
{
    const char *text = kff_receive_text(DIR_NAME_LENGTH);
    sprintf(linebuffer, "%-39s ", text);
    showFrame(linebuffer);

    textcolor(TEXTC);
    text = kff_read_text();
    cputsxy(0, 3, text);

    textcolor(ERRORC);
    cputsxy(0, 5, "PLEASE DO NOT POWER OFF OR RESET");

    revers(1);
    textcolor(COLOR_PURPLE);
    cputsxy(0, 11, "PRESS A KEY TO CANCEL");
    revers(0);
}

static uint8_t kff_sync(void)
{
    kff_wait_for_sync();

    if (kbhit() || joyhit())
    {
        return REPLY_CANCEL;
    }

    return REPLY_OK;
}

static void showTextPage(uint16_t page)
{
    uint8_t i, chr, last_c = 0;

    clrscr();
    revers(1);
    textcolor(BACKC);
    gotoxy(0, 0);
    KFF_READ_PTR = 0;
    for (i=0; i<DIR_NAME_LENGTH; i++)
    {
        cputc(KFF_DATA);
    }
    cputc(' ');
    cputsxy(0, BOTTOM, programBar);
    revers(0);
    textcolor(TEXTC);
    gotoxy(0, 1);

    KFF_READ_PTR = pageBuffer[page];
    while (true)
    {
        chr = KFF_DATA;
        if (!chr || wherey() >= 24)
        {
            (KFF_READ_PTR)--;
            break;
        }

        if (chr == 0x0a && last_c != 0x0d)  // Handle line endings
        {
            cputs("\r\n");
        }
        else if (chr == 0x09)   // Handle tab
        {
            if ((wherex() % 2) == 0)
            {
                cputs("  ");
            }
            else
            {
                cputc(' ');
            }
        }
        else
        {
            cputc(chr);
        }

        last_c = chr;
    }

    pageBuffer[page + 1] = KFF_READ_PTR;
}

static uint8_t textReaderLoop(void)
{
    uint8_t c;
    uint16_t size, page = 0;

    KFF_READ_PTR = DIR_NAME_LENGTH;
    kff_receive_data(&size, 2);
    size += DIR_NAME_LENGTH+1;
    pageBuffer[0] = KFF_READ_PTR;
    showTextPage(0);

    waitRelease();
    while (true)
    {
#ifndef KFF_VICE
        if (pageBuffer != (uint16_t *)dir) {
            c = gallery_keys();
            if (c >= 9) return c;
            if (c || sid_keys()) continue;
        }
#endif
        c = kbhit() ? cgetc() : getJoy();
        switch (c)
        {
            case CH_ENTER:
            case CH_SHIFT_ENTER:
            case CH_DEL:
            case CH_STOP:
                return 0;

            case CH_HOME:
            case CH_FIRE_LEFT:
            case CH_FIRE_UP:
                page = 0;
                showTextPage(page);
                break;

            case CH_CURS_DOWN:
            case CH_CURS_RIGHT:
                if (KFF_READ_PTR < size && page+2 < (sizeof(Directory)/2))
                {
                    showTextPage(++page);
                }
                break;

            case CH_CURS_LEFT:
            case CH_CURS_UP:
                if (page)
                {
                    showTextPage(--page);
                }
                break;

            default:
                break;
        }
    }
}

static void updateScreen(void)
{
    clrscr();
    revers(0);
    textcolor(BACKC);
    drawFrame();
    revers(1);
    cputsxy(0, BOTTOM, menuBar);
    revers(0);

    showDir();
}

static uint8_t menuLoop(void)
{
    uint8_t c, last_selected = 0;
    uint8_t data, cmd, reply;

    if (isC128)
        vdc_init();
    memset(dir, 0, sizeof(Directory));
    updateScreen();

    cmd = CMD_NONE;
    kff_send_size_data(searchBuffer, searchLen);
    reply = REPLY_DIR;

    while (true)
    {
        if (cmd != CMD_NONE || reply != REPLY_OK)
        {
#ifndef KFF_VICE
            if (reply == MEDIA_REPLY || cmd == MEDIA_CMD || cmd == SID_CMD || cmd == CMD_VIC_FRAME)
                cmd = kff_send_reply(reply);
            else
#endif
                cmd = kff_send_reply_progress(reply);
        }

        reply = REPLY_OK;
        switch (cmd)
        {
            case CMD_NONE:
                break;

#ifndef KFF_VICE
            case CMD_MEDIA_SAVE_WAIT: /* Wait entirely in RAM while FatFs writes settings. */
                sid_stop();
                kff_wait_for_sync();
                continue;
            case CMD_GALLERY_TEXT:
            case CMD_GALLERY_PICTURE:
                if (cmd==CMD_GALLERY_TEXT) {
                    gallery_close();
                    /* The regular reader borrows dir for its page offsets.
                     * In a preview the hidden VIC bitmap is free instead. */
                    pageBuffer=(uint16_t *)0x2000;
                    c=textReaderLoop();
                    pageBuffer=(uint16_t *)dir;
                } else {
                    vic_draw();
                    do {
                        c=gallery_keys();
                        if (!c && sid_keys()) continue;
                        if (!c && kbhit()) { cgetc(); break; }
                        if (!c && getJoy()) break;
                    } while (c<9);
                }
                gallery_close();
                if (c>=9) goto gallery_request;
                waitRelease();
                updateScreen();
                continue;
            case CMD_VIC_FRAME:
                vic_draw();
                continue;
            case SID_CMD:
                sid_receive();
                continue;
            case MEDIA_CMD:
                media_draw();
                continue;
#endif
            case CMD_READ_DIR:
                readDir(dir);
                showDir();
                waitRelease();
                continue;

            case CMD_READ_DIR_PAGE:
                if (!readDirPage(dir))
                {
                    dir->selected = last_selected;
                }

                if (dir->selected >= dir->no_of_elements)
                {
                    dir->selected =
                        dir->no_of_elements ? dir->no_of_elements-1 : 0;
                }

                if (dir->selected < dir->text_elements)
                {
                    dir->selected = dir->text_elements;
                }

                showDir();
                continue;

            default:
#ifndef KFF_VICE
                vic_hide();
                sid_stop();
#endif
                return cmd;
        }

#if defined(KFF_VICE) && !defined(KFF_MEDIA_POC4)
        if (isC128)
            vdc_poll();
#endif
#ifndef KFF_VICE
        c=gallery_keys();
        if (c>=9 && dir->no_of_elements && *dir->name!=' ') {
            if (!vic_visible) c+=2; /* Begin at first/last entry. */
gallery_request:
            KFF_SEND_BYTE(dir->selected);
            KFF_SEND_BYTE(c);
            reply=MEDIA_REPLY;
            continue;
        }
        if (c || sid_keys()) c=CH_NONE;
        else
#endif
        c = kbhit() ? cgetc() : getJoy();
#ifndef KFF_VICE
        if (vic_visible && c!=CH_NONE && c!=CH_CURS_DOWN && c!=CH_CURS_UP &&
            c!=CH_CURS_LEFT && c!=CH_CURS_RIGHT) {
            vic_hide();
            updateScreen();
        }
        if (c==CH_F6 || c==CH_F7 || c==CH_F8 || c==CH_STOP || c==CH_F3 || c==CH_FIRE_DOWN)
            sid_stop();
#endif
        switch (c)
        {
            case CH_NONE:
#ifdef KFF_MEDIA_POC4
                if (isC128) media_tick();
#elif !defined(KFF_VICE)
                if (media_request(dir->no_of_elements ? dir->selected : 0xff))
                    reply = MEDIA_REPLY;
#endif
                break;

#ifndef KFF_VICE
            case CH_F2:
                if (*dir->name!=' ') vic_toggle();
                break;
#endif
            // --- start / enter directory
            case CH_ENTER:
            case CH_SHIFT_ENTER:
                if (dir->no_of_elements)
                {
                    data = dir->selected;
                    if (isC128)
                    {
                        data |= SELECT_FLAG_C128;
                    }
                    if (c == CH_SHIFT_ENTER)
                    {
                        data |= SELECT_FLAG_OPTIONS;
                    }

                    KFF_SEND_BYTE(data);
#ifndef KFF_VICE
                    KFF_SEND_BYTE(sid_state);
                    /* SD directory rows end in ASCII 'r' ("  dir"); file sizes do not. */
                    if (c!=CH_SHIFT_ENTER && dir->elements[dir->selected][ELEMENT_LENGTH-1]!=0x72) sid_stop();
#endif
                    reply = REPLY_SELECT;
                }
                break;

            // --- leave directory
            case CH_DEL:
            case CH_FIRE_LEFT:
                if (searchBuffer[0] && *dir->name != ' ')
                {
                    reply = search(c);
                }
                else
                {
                    reply = REPLY_DIR_UP;
                }
                break;

            // --- root directory
            case CH_HOME:
                if (searchBuffer[0] && *dir->name != ' ')
                {
                    reply = search(c);
                }
                else
                {
                    reply = REPLY_DIR_ROOT;
                }
                break;

            case CH_CURS_DOWN:
                if (dir->no_of_elements)
                {
                    last_selected = dir->selected;
                    if ((dir->selected+1) < dir->no_of_elements)
                    {
                        dir->selected++;
                        updateDir(last_selected);
                    }
                    else if (dir->no_of_elements == MAX_ELEMENTS_PAGE)
                    {
                        dir->selected = 0;
                        reply = REPLY_DIR_NEXT_PAGE;
                    }
                }
                break;

            case CH_CURS_UP:
                if (dir->no_of_elements)
                {
                    last_selected = dir->selected;
                    if (dir->selected > dir->text_elements)
                    {
                        dir->selected--;
                        updateDir(last_selected);
                    }
                    else
                    {
                        dir->selected = MAX_ELEMENTS_PAGE-1;
                        reply = REPLY_DIR_PREV_PAGE;
                    }
                }
                break;

            case CH_CURS_RIGHT:
                if (dir->no_of_elements)
                {
                    if (dir->no_of_elements < MAX_ELEMENTS_PAGE)
                    {
                        last_selected = dir->selected;
                        dir->selected = dir->no_of_elements-1;
                        updateDir(last_selected);
                    }
                    else
                    {
                        last_selected = dir->no_of_elements-1;
                        reply = REPLY_DIR_NEXT_PAGE;
                    }
                }
                break;

            case CH_CURS_LEFT:
                if (dir->no_of_elements)
                {
                    last_selected = 0;
                    reply = REPLY_DIR_PREV_PAGE;
                }
                break;

            // --- search
            case CH_INS:
            case CH_FIRE_UP:
                if (*dir->name != ' ')
                {
                    reply = search(c);
                }
                break;

            // --- clear search
            case CH_CLR:
                if (searchBuffer[0] && *dir->name != ' ')
                {
                    reply = search(c);
                }
                break;

            case CH_F1:
                help();
                break;

            case CH_F3:
                reply = REPLY_UTILITIES;
                break;

            case CH_FIRE_DOWN:
                if (searchBuffer[0] && *dir->name != ' ')
                {
                    reply = search(c);
                }
                else
                {
                    reply = REPLY_UTILITIES;
                }
                break;

#ifdef KFF_MEDIA_POC4
            case 0x89: /* C64 F2 (Shift+F1), alternate settings key */
            case CH_F5:
                media_settings();
                updateScreen();
                waitRelease();
                break;
#else
            case CH_F5:
                reply = REPLY_SETTINGS;
                break;
#endif

            case CH_FIRE_RIGHT:
#ifdef KFF_MEDIA_POC4
                media_settings();
                updateScreen();
                waitRelease();
#else
                if (searchBuffer[0] && *dir->name != ' ')
                {
                    reply = search(c);
                }
                else
                {
                    reply = REPLY_SETTINGS;
                }
#endif
                break;

            case CH_F6:
                reply = REPLY_BASIC_C128;
                break;

            case CH_F7:
                reply = REPLY_BASIC;
                break;

            case CH_F8:
                reply = REPLY_KILL;
                break;

            case CH_STOP:
                reply = REPLY_RESET;
                break;

            default:
                if (isSearchChar(c) && *dir->name != ' ')
                {
                    reply = search(c);
                }
                break;
        }
    }
}

static bool isSearchChar(uint8_t c)
{
    return (c >= 0x20 && c <= 0x5f) || (c >= 0xc1 && c <= 0xda);
}

static uint8_t search(uint8_t c)
{
    uint8_t cursor_pos, cursor_delay;
    bool changed = false;
    uint8_t i, last_selected = dir->selected;

    dir->selected++;
    printElement(last_selected);
    dir->selected = last_selected;

    textcolor(TEXTC);
    revers(1);
    memcpy(inputBuffer, searchBuffer, searchLen);

    for (i=searchLen; i<SEARCH_LENGTH; i++)
    {
        inputBuffer[i] = ' ';
    }
    inputBuffer[SEARCH_LENGTH] = 0;

    cursor_pos = searchLen < SEARCH_LENGTH ? searchLen : SEARCH_LENGTH;

    while (c != CH_ENTER)
    {
        if (c == CH_HOME)
        {
            cursor_pos = 0;
        }
        else if (c == CH_DEL || c == CH_FIRE_LEFT)
        {
            if (cursor_pos)
            {
                cursor_pos--;
            }
            else
            {
                break;
            }

            for (i=cursor_pos; i<SEARCH_LENGTH-1; i++)
            {
                inputBuffer[i] = inputBuffer[i+1];
            }
            inputBuffer[SEARCH_LENGTH-1] = ' ';
        }
        else if (c == CH_CURS_LEFT)
        {
            if (cursor_pos)
            {
                cursor_pos--;
            }
        }
        else if (c == CH_CLR || c == CH_FIRE_DOWN)
        {
            memset(inputBuffer, ' ', SEARCH_LENGTH);
            break;
        }
        else if (cursor_pos < SEARCH_LENGTH)
        {
            if (c == CH_INS || c == CH_FIRE_UP)
            {
                for (i=SEARCH_LENGTH-1; i>cursor_pos; i--)
                {
                    inputBuffer[i] = inputBuffer[i-1];
                }
                inputBuffer[cursor_pos] = ' ';
            }
            else if (c == CH_CURS_RIGHT)
            {
                cursor_pos++;
            }
            else if (c == CH_CURS_UP)
            {
                c = inputBuffer[cursor_pos] + 1;
                if (c < 0x2a)   // '*'
                {
                    c = 'a';
                }
                else if (c < 0x30)  // '0'
                {
                    c = '0';
                }
                else if (c > 0x39 && c < 0x41)  // '9' - 'a'
                {
                    c = ' ';
                }
                else if (c > 0x5a)  // 'z'
                {
                    c = '*';
                }

                inputBuffer[cursor_pos] = c;
            }
            else if (c == CH_CURS_DOWN)
            {
                c = inputBuffer[cursor_pos] - 1;
                if (c < 0x20)   // ' '
                {
                    c = '9';
                }
                else if (c < 0x2a)  // '*'
                {
                    c = 'z';
                }
                else if (c < 0x30)   // '0'
                {
                    c = '*';
                }
                else if (c > 0x39 && c < 0x41)  // '9' - 'a'
                {
                    c = ' ';
                }
                else if (c > 0x5a)  // 'z'
                {
                    c = ' ';
                }

                inputBuffer[cursor_pos] = c;
            }
            else if (isSearchChar(c))
            {
                inputBuffer[cursor_pos++] = c;
            }
        }

        sprintf(linebuffer, " Search: %s ", inputBuffer);
        cputsxy(0, 0, linebuffer);

        cursor_delay = 0;
        while (true)
        {
            if (cursor_delay == 0)
            {
                SCREEN_RAM[9 + cursor_pos] ^= 0x80;
                cursor_delay = 120;
            }
            cursor_delay--;

            if (kbhit())
            {
                c = cgetc();
                if (c != CH_CURS_UP && c != CH_CURS_DOWN)
                {
                    break;
                }
            }

            c = getJoy();
            if (c)
            {
                if (c == CH_FIRE_RIGHT)
                {
                    c = ' ';
                }
                break;
            }
        }
        revers(1);
    }

    for (i=SEARCH_LENGTH; i>0; i--) // remove trailing space
    {
        if (inputBuffer[i-1] == ' ')
        {
            inputBuffer[i-1] = 0;
        }
        else
        {
            break;
        }
    }
    searchLen = i;

    for (i=0; i<=searchLen; i++)
    {
        if (searchBuffer[i] != inputBuffer[i])
        {
            changed = true;
            searchBuffer[i] = inputBuffer[i];
        }
    }

    if (!changed)
    {
        showDir();
        waitRelease();
        return REPLY_OK;
    }

    kff_send_size_data(searchBuffer, searchLen);
    return REPLY_DIR;
}

static void showDir(void)
{
    if (*dir->name == CLEAR_SEARCH)
    {
        searchLen = 0;
        searchBuffer[0] = 0;
    }

#ifndef KFF_VICE
    if (vic_visible && *dir->name!=' ') {
        media_mark();
        return;
    }
    if (vic_visible) vic_hide();
#endif
    if (searchBuffer[0] && *dir->name != ' ')
    {
        sprintf(linebuffer, " Search: %-30s ", searchBuffer);
    }
    else
    {
        sprintf(linebuffer, " %-38s ", dir->name+1);
    }

    textcolor(BACKC);
    revers(1);
    cputsxy(0, 0, linebuffer);

    revers(0);
    printDirPage();
#ifndef KFF_VICE
    media_mark();
#else
    if (isC128) {
#ifdef KFF_MEDIA_POC4
        media_select(dir);

#else
        vdc_selection(dir->no_of_elements ? dir->selected + 1 : 0);
#endif
    }
#endif
}

static void help(void)
{
    static const char rows[] =
        "CRSR/joy: select\0"
        "RETURN/fire: run/open\0"
        "SHIFT+RETURN/hold fire: options\0"
        "HOME: root folder\0"
        "DEL/fire left: parent\0"
        "A-Z/fire up: search\0"
        "F1: help\0"
        "F2: VIC art / browser\0"
        "F3/fire down: tools\0"
        "F5/fire right: setup\0"
        "F6: C128 mode\0"
        "F7: BASIC (cart active)\0"
        "F8: kill cart\0"
        "RUN/STOP: reset\0"
        "CTRL+CRSR right/down: media +/-\0"
        "Joystick: port 2\0";
    const char *line = rows;
    uint8_t row = 4;
    clrscr();
    revers(0);
    textcolor(TEXTC);
    cputsxy(0,0,programBar);
    cputsxy(1,2,"codeberg.org/KimJorgensen/KungFuFlash2");
    while (*line) {
        cputsxy(0,row++,line);
        line += strlen(line)+1;
    }

    textcolor(COLOR_RED);
    cputsxy(0, 21, "NO WARRANTY.");
    textcolor(COLOR_LIGHTRED);
    cputsxy(0, 22, "USE AT YOUR OWN RISK!");

    gotoxy(0, 24);
    waitKey();
    updateScreen();
    waitRelease();
}

static void updateDir(uint8_t last_selected)
{
#ifndef KFF_VICE
    if (vic_visible) {
        media_mark();
        return;
    }
#endif
    printElement(last_selected);
    printElement(dir->selected);
#ifndef KFF_VICE
    media_mark();
#else
    if (isC128) {
#ifdef KFF_MEDIA_POC4
        media_select(dir);

#else
        vdc_selection(dir->selected + 1);
#endif
    }
#endif
}

static void printDirPage(void)
{
    uint8_t element_no = 0;

    for (;element_no < dir->no_of_elements; element_no++)
    {
        printElement(element_no);
    }

    // clear empty lines
    for (;element_no < DIRH; element_no++)
    {
        cputsxy(1, 1+element_no, "                                      ");
    }
}

static void printElement(uint8_t element_no)
{
    char *element;

    element = dir->elements[element_no];
    if (*element++ == TEXT_ELEMENT)
    {
        textcolor(WARNC);
    }
    else
    {
        textcolor(TEXTC);
    }

    if (element_no == dir->selected)
    {
        revers(1);
    }
    else
    {
        revers(0);
    }

    cputsxy(1, 1+element_no, element);
    revers(0);
}

static void showFrame(const char *title)
{
    clrscr();

    revers(1);
    textcolor(BACKC);
    cputsxy(0, 0, title);
    cputsxy(0, BOTTOM, programBar);
    revers(0);
}

static void showMessage(const char *text, uint8_t color)
{
    showFrame("                                        ");

    textcolor(color);
    cputsxy(0, 3, text);

    cputs("\r\n\r\n\r\n");
}
