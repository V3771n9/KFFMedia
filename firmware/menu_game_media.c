/* Included after the KFF options primitives. Keep a snapshot taken when the
 * user opened the file menu; opening another options page reuses its rows. */
static char game_name[256], game_visual[PREF_PATH], game_music[PREF_PATH];
static u8 game_row,game_type;
enum { PIN_BOTH, PIN_VISUAL, PIN_MUSIC, RESET_VISUAL, RESET_MUSIC, MUTE_GAME, SKIP_TRACK };

static void game_snapshot(const char *name,u8 type,u8 row)
{
    strcpy(game_name,name);game_row=row;game_type=type;
    game_visual[0]=game_music[0]=0;
    u32 dir=sd_state.start_page.obj.sclust;
    if(media_enabled && visual_ok && !media_direct && media_count &&
       visual_dir==dir && media_equal(name,media_name))
        media_path(game_visual,media_order[media_index]);
    if(selected_sound_state==1 && sid_directory==dir && media_equal(sid_game,name))
        strcpy(game_music,sid_last);
}

static u8 game_media_page(const char *status);
static u8 game_action(OPTIONS_STATE *s, OPTIONS_ELEMENT *e,u8 flags)
{
    MEDIA_PREFS p;
    if(!pref_read(game_name,&p)) return game_media_page("Cannot read game settings");
    switch(e->flags) {
        case PIN_BOTH:
            strcpy(p.visual,game_visual);
            /* fall through */
        case PIN_MUSIC: strcpy(p.music,game_music);p.skip[0]=0;break;
        case PIN_VISUAL: strcpy(p.visual,game_visual);break;
        case RESET_VISUAL: p.visual[0]=0;break;
        case RESET_MUSIC: p.music[0]=p.skip[0]=0;break;
        case MUTE_GAME: strcpy(p.music,"off");break;
        case SKIP_TRACK:
            strcpy(p.skip,game_music);
            if(media_equal(p.music,game_music)) p.music[0]=0;
            break;
        default: return game_media_page("Unknown option");
    }
    return game_media_page(pref_commit(game_name,&p)?"Saved to this game's KFFMedia":"Save failed - check SD card");
}

static u8 game_back(OPTIONS_STATE *s,OPTIONS_ELEMENT *e,u8 flags)
{
    /* Rebuild the original file options, preserving the captured preview. */
    return handle_file_options(game_name,game_type,game_row);
}
static void game_add(OPTIONS_STATE *o,const char *label,u8 op)
{
    options_add_text_element(o,game_action,label)->flags=op;
}
static void game_show_path(OPTIONS_STATE *o,const char *label,const char *path)
{
    if(!path[0]) return;
    size_t len=strlen(path),room=ELEMENT_LENGTH-3-strlen(label);
    const char *tail=len>room?path+len-room+3:path;
    sprint(scratch_buf,"%s%s%s",label,len>room?"...":"",tail);
    options_add_text(o,scratch_buf);
}
static u8 game_media_page(const char *status)
{
    OPTIONS_STATE *o=options_init("Game media");
    options_add_text(o,game_name);
    if(status) options_add_text(o,status);
    game_show_path(o,"Visual: ",game_visual);
    game_show_path(o,"Music: ",game_music);
    if(game_visual[0] && game_music[0]) game_add(o,"Use current art and music",PIN_BOTH);
    if(game_visual[0]) game_add(o,"Use current visual",PIN_VISUAL);
    if(game_music[0]) {
        game_add(o,"Use current music",PIN_MUSIC);
        game_add(o,"Skip current track for this game",SKIP_TRACK);
    }
    game_add(o,"Use default visual",RESET_VISUAL);
    game_add(o,"Use default music",RESET_MUSIC);
    game_add(o,"Mute this game",MUTE_GAME);
    options_add_text_element(o,game_back,"Back to file options");
    return handle_options();
}
static u8 game_media_enter(OPTIONS_STATE *s,OPTIONS_ELEMENT *e,u8 flags)
{
    return game_media_page(NULL);
}
