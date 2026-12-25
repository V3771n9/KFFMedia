/*
 * Copyright (c) 2019-2024 Kim Jørgensen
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
 */

static u8 settings_flags;

static u8 settings_refresh(OPTIONS_ELEMENT *element, const char *text)
{
    options_element_text(element, text);
    return menu->dir(menu->state);  // Refresh settings
}

static const char * setting_print(const char *setting, const char *value)
{
    sprint(scratch_buf, "%24s: %s", setting, value);
    return scratch_buf;
}

static const char * settings_basic_text(void)
{
    return setting_print("Persist BASIC selection",
        settings_flags & CFG_FLAG_NO_PERSIST ? "no" : "yes");
}

static u8 settings_basic_change(OPTIONS_STATE *state, OPTIONS_ELEMENT *element, u8 flags)
{
    if (settings_flags & CFG_FLAG_NO_PERSIST)
    {
        settings_flags &= ~CFG_FLAG_NO_PERSIST;
    }
    else
    {
        settings_flags |= CFG_FLAG_NO_PERSIST;
    }

    return settings_refresh(element, settings_basic_text());
}

static const char * settings_expansion_text(void)
{
    return setting_print("RAM expansion (REU)",
        settings_flags & CFG_FLAG_REU_DISABLED ? "no" : "yes");
}

static u8 settings_expansion_change(OPTIONS_STATE *state, OPTIONS_ELEMENT *element, u8 flags)
{
    if (settings_flags & CFG_FLAG_REU_DISABLED)
    {
        settings_flags &= ~CFG_FLAG_REU_DISABLED;
    }
    else
    {
        settings_flags |= CFG_FLAG_REU_DISABLED;
    }

    return settings_refresh(element, settings_expansion_text());
}

static const char * settings_autostart_text(void)
{
    return setting_print("Autostart disk image",
        settings_flags & CFG_FLAG_AUTOSTART_D64 ? "yes" : "no");
}

static u8 settings_autostart_change(OPTIONS_STATE *state, OPTIONS_ELEMENT *element, u8 flags)
{
    if (settings_flags & CFG_FLAG_AUTOSTART_D64)
    {
        settings_flags &= ~CFG_FLAG_AUTOSTART_D64;
    }
    else
    {
        settings_flags |= CFG_FLAG_AUTOSTART_D64;
    }

    return settings_refresh(element, settings_autostart_text());
}

static const char * settings_device_text(void)
{
    sprint(scratch_buf+ELEMENT_LENGTH, "%u", get_device_number(settings_flags));
    return setting_print("Disk device number", scratch_buf+ELEMENT_LENGTH);
}

static u8 settings_device_change(OPTIONS_STATE *state, OPTIONS_ELEMENT *element, u8 flags)
{
    u8 device = get_device_number(settings_flags) + 1;
    set_device_number(&settings_flags, device);

    return settings_refresh(element, settings_device_text());
}

static u8 settings_save(OPTIONS_STATE *state, OPTIONS_ELEMENT *element, u8 flags)
{
    cfg_file.flags = settings_flags;

    sd_send_prg_message("Saving settings.");
    save_cfg();
    restart_to_menu();

    return CMD_NONE;
}

/* Session-only settings for this experimental POC. Keep original cfg ABI. */
static u8 settings_build(void);
static u8 media_settings_menu(void);
static u8 media_settings_page(u8 focus);
static const char *media_save_result;
static u8 media_toggle(OPTIONS_STATE *s, OPTIONS_ELEMENT *e, u8 flags)
{ media_save_result=NULL;media_enabled ^= 1; return media_settings_page(options_state.selected_element); }
static u8 media_delay_change(OPTIONS_STATE *s, OPTIONS_ELEMENT *e, u8 flags)
{ media_save_result=NULL;media_delay = media_delay==0?15:media_delay==15?30:media_delay==30?60:media_delay==60?120:0; return media_settings_page(options_state.selected_element); }
static u8 media_search_change(OPTIONS_STATE *s, OPTIONS_ELEMENT *e, u8 flags)
{ media_save_result=NULL;if(++media_search==3)media_search=0; return media_settings_page(options_state.selected_element); }
static u8 media_priority_change(OPTIONS_STATE *s, OPTIONS_ELEMENT *e, u8 flags)
{ media_save_result=NULL;media_image_first=(media_image_first+1)%4; return media_settings_page(options_state.selected_element); }
static u8 media_category_change(OPTIONS_STATE *s, OPTIONS_ELEMENT *e, u8 flags)
{ media_save_result=NULL;media_category_first=(media_category_first+1)%MEDIA_CATEGORIES; return media_settings_page(options_state.selected_element); }
static u8 media_music_change(OPTIONS_STATE *s, OPTIONS_ELEMENT *e, u8 flags)
{ music_mode=(music_mode+1)%3;media_save_result=NULL;return media_settings_page(options_state.selected_element); }

static u8 media_juke_change(OPTIONS_STATE *s, OPTIONS_ELEMENT *e, u8 flags)
{ juke_duration=(juke_duration+1)%6;media_save_result=NULL;return media_settings_page(options_state.selected_element); }

static u8 media_save_defaults(OPTIONS_STATE *s, OPTIONS_ELEMENT *e, u8 flags)
{
    MEDIA_PREFS p={0};
    p.enabled=media_enabled;p.search=media_search;
    for(u8 i=0;i<ARRAY_COUNT(delay_values);++i) if(delay_values[i]==media_delay) p.delay_index=i;
    p.format=media_image_first;p.category=media_category_first;p.audio=music_mode;p.juke_duration=juke_duration;
    media_save_result=pref_commit(NULL,&p)?"Startup preferences saved":"Save failed - check SD";
    return media_settings_page(options_state.selected_element);
}
static u8 media_back(OPTIONS_STATE *s, OPTIONS_ELEMENT *e, u8 flags)
{ return settings_build(); }
static u8 media_enter(OPTIONS_STATE *s, OPTIONS_ELEMENT *e, u8 flags)
{ media_save_result=NULL;return media_settings_menu(); }
static u8 media_settings_menu(void)
{
    return media_settings_page(MAX_ELEMENTS_PAGE);
}
static u8 media_settings_page(u8 focus)
{
    OPTIONS_STATE *o=options_init("VDC & Media Settings");
    options_add_text(o,media_save_result?media_save_result:"Choose defaults, then Save for startup");
    options_add_text_element(o,media_toggle,setting_print("VDC Media",media_enabled?"on":"off"));
    const char *delay=media_delay==0?"0 ms":media_delay==15?"250 ms":media_delay==30?"500 ms":media_delay==60?"1000 ms":"2000 ms";
    options_add_text_element(o,media_delay_change,setting_print("Preview delay",delay));
    options_add_text_element(o,media_search_change,setting_print("Search",media_search==0?"both":media_search==1?"local":"KFFMedia"));
    static const char * const priorities[]={"text first", "image first", "PETSCII first", "bitmap first"};
    options_add_text_element(o,media_priority_change,setting_print("Visual priority",priorities[media_image_first]));
    /* Shorter label/value to fit original 38-column options. */
    sprint(scratch_buf,"Image type: %s",media_category_labels[media_category_first]);
    options_add_text_element(o,media_category_change,scratch_buf);
    static const char * const modes[]={"silent","per game","menu theme"};
    options_add_text_element(o,media_music_change,setting_print("Music",modes[music_mode]));
    static const char * const durations[]={"Auto","60 s","120 s","180 s","300 s","Manual"};
    options_add_text_element(o,media_juke_change,setting_print("Jukebox duration",durations[juke_duration]));
    options_add_text_element(o,media_save_defaults,"Save media settings for startup");
    options_add_text_element(o,media_back,"Back to Settings");
    if (focus < o->no_of_elements && elements[focus].callback) o->selected_element=focus;
    return handle_options();
}
static u8 settings_build(void)
{
    OPTIONS_STATE *options = options_init("Settings");
    options_add_text_element(options, settings_basic_change, settings_basic_text());
    options_add_text_element(options, settings_expansion_change, settings_expansion_text());
    options_add_text_element(options, settings_autostart_change, settings_autostart_text());
    options_add_text_element(options, settings_device_change, settings_device_text());
    options_add_text_element(options, media_enter, "VDC & Media Settings");
    options_add_text_element(options, settings_save, "Save");
    options_add_dir(options, "Cancel");
    return handle_options();
}
static u8 handle_settings(void)
{
    settings_flags = cfg_file.flags;
    return settings_build();
}
