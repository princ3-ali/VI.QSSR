/* The four words belong only to Display. No weather option slots, title IDs
 * in Leonida's own rows or Leonida config writes are needed. */
static uint32_t row_value[QS_COUNT];
static int64_t save_at,say_at;     /* say_at: for payload.log, once the choice has settled */
static void menu_begin(void) {
    row_value[0]=settings.enabled;
    row_value[1]=INPUT_FIRST+input_index(settings.input);
    row_value[2]=output_choice(settings.output);
    row_value[3]=settings.sharpness;
    row_value[4]=settings.textures;
    save_at=say_at=0;
}
static void restore_row(int i) {
    if (!g_own_gone && !qs_put(g_base+QS_AREA+4*i,&row_value[i],4))
        lg("Display row %d could not be restored",i);
}
static void qs_restore_choice(int index) {
    settings.input=qs_lines[index];
    row_value[1]=INPUT_FIRST+index;
    restore_row(1);
    save_at=now_ms();
}
static int change(int i,uint32_t v,int64_t now) {
    switch (i) {
    case 0:
        if (v>1 || qs_request((int)v,now)) return 0;
        settings.enabled=(int)v;
        break;
    case 1:
        if (v<INPUT_FIRST || v>=OUTPUT_FIRST) return 0;
        if (qs_stage_input((int)(v-INPUT_FIRST),now)) return 0;
        settings.input=qs_lines[v-INPUT_FIRST];
        break;
    case 2:
        if (v<OUTPUT_FIRST || v>=OUTPUT_END) return 0;
        settings.output=output_lines[v-OUTPUT_FIRST];
        break;
    case 3:
        if (v>100 || qs_set_sharpness((int)v)) return 0;
        settings.sharpness=(int)v;
        break;
    case 4:
        if (v>1 || qs_set_textures((int)v)) return 0;
        settings.textures=(int)v;
        break;
    default: return 0;
    }
    row_value[i]=v;
    save_at=now+350;
    say_at=now+2000;
    return 1;
}
static void log_settings(void) {
    lg("Settings: QSSR %s, Input %dp, Output %dp, Sharpness %d, Sharp Textures %s, Settings Page %s",settings.enabled ? "On" : "Off",
       settings.input,settings.output,settings.sharpness,settings.textures ? "On" : "Off",
       settings.page ? "On" : "Off");
}
static void flush_settings(void) {
    if (save_at && !save_settings()) notify("Could not save settings.txt.");
    save_at=0;
}
static void controls_tick(int64_t now) {
    uint32_t live[QS_COUNT];
    if (qs_read(g_base+QS_AREA,live,sizeof live)) return;
    for (int i=0;i<QS_COUNT && !g_own_gone;i++) {
        if (live[i]!=row_value[i] && !change(i,live[i],now)) restore_row(i);
    }
    int mode=g_own_gone ? -1 : qs_mode();
    if (mode>=0 && (unsigned)mode!=row_value[0]) {
        row_value[0]=mode;
        restore_row(0);
    }
    if (save_at && now>=save_at) flush_settings();
    if (say_at && now>=say_at) {
        say_at=0;
        log_settings();
    }
}
