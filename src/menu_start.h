#pragma once
/* Wait for the menu to settle. When Leonida owns the block, only attach
 * to a verified complete menu. Never start its block loader a second time. */
static int open_display(int peer,int *tries) {
    static const uint64_t signature=OWN_MAGIC;
    if (peer<0) return -1;
    if (peer) {
        if (!qs_matches(g_base+OWN_MARK,&signature,sizeof signature)) return 0;
        if (menu_kind()!=WITH_LE) return 0;
    }
    /* The Settings registry can be present before its lists are populated.
     * Wait outside the game pause and do not spend any allocation retries. */
    struct option_binding options;
    if (!find_options(&options)) return 0;
    enum menu_kind kind=WITH_LE;
    if (!peer) {
        if (le_running()!=0) return -1;
        kind=menu_kind();
        if (kind!=ALONE && kind!=BEHIND_FGNG) return -1;
        if (kind==BEHIND_FGNG && !qs_block_proven() && !ol_move()) return -1;
        int result=own_ensure(g_pid,g_base);
        if (result!=1) return result==OWN_LATER && ++*tries<OWN_TRIES ? 0 : -1;
    }
    if (game_stop()) return -1;
    int ok=publish_menu(kind,&options);
    game_cont();
    if (!ok) return -1;
    menu_begin();
    lg("Display > Upscaling ready (%s)",peer ? "shared with Leonida" : kind==BEHIND_FGNG ? "behind FGNG" : "standalone");
    return 1;
}
