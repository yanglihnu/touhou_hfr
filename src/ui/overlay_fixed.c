/* Settings and status for a fixed-60 engine; menu contents and input handling are shared. */
static int pending_rate, menu_key_code=VK_F11;
static int ui_language=0, ui_auto_zh=0;   /* 0=auto, 1=en, 2=zh-cn */

static char ui_ascii_lower(char c) { return (c>='A' && c<='Z') ? (char)(c-'A'+'a') : c; }
static int ui_str_starts_ci(const char* s, const char* pre) {
    while (*pre) { if (!*s || ui_ascii_lower(*s)!=ui_ascii_lower(*pre)) return 0; ++s; ++pre; }
    return 1;
}
static int ui_str_eq_ci(const char* a, const char* b) {
    while (*a && *b) { if (ui_ascii_lower(*a)!=ui_ascii_lower(*b)) return 0; ++a; ++b; }
    return *a==0 && *b==0;
}
static int ui_str_contains_ci(const char* hay, const char* needle) {
    if (!hay || !needle || !*needle) return 0;
    for (const char* p=hay; *p; ++p) if (ui_str_starts_ci(p, needle)) return 1;
    return 0;
}
static int ui_is_th_c_exe(const char* path) {
    if (!path) return 0;
    const char* bn=path;
    for (const char* p=path; *p; ++p) if (*p=='\\' || *p=='/') bn=p+1;
    if (strlen(bn)!=9) return 0;
    return ui_ascii_lower(bn[0])=='t' && ui_ascii_lower(bn[1])=='h' &&
           bn[2]>='0' && bn[2]<='9' && bn[3]>='0' && bn[3]<='9' &&
           ui_ascii_lower(bn[4])=='c' && bn[5]=='.' &&
           ui_ascii_lower(bn[6])=='e' && ui_ascii_lower(bn[7])=='x' && ui_ascii_lower(bn[8])=='e';
}
static int ui_parse_language(const char* raw) {
    char buf[32];
    if (!raw) return 0;
    size_t n=0;
    while (*raw==' ' || *raw=='\t') ++raw;
    while (*raw && *raw!=';' && *raw!='#' && n+1<sizeof buf) buf[n++]=*raw++;
    while (n>0 && (buf[n-1]==' ' || buf[n-1]=='\t' || buf[n-1]=='\r' || buf[n-1]=='\n')) --n;
    buf[n]=0;
    if (!buf[0] || ui_str_eq_ci(buf, "auto") || !strcmp(buf, "0")) return 0;
    if (ui_str_eq_ci(buf, "en") || ui_str_eq_ci(buf, "english") || ui_str_starts_ci(buf, "en-") || ui_str_starts_ci(buf, "en_") || !strcmp(buf, "1")) return 1;
    if (ui_str_starts_ci(buf, "zh") || ui_str_starts_ci(buf, "cn") || ui_str_eq_ci(buf, "chs") || ui_str_eq_ci(buf, "chinese") || !strcmp(buf, "2")) return 2;
    return 0;
}
static const char* ui_language_ini_name(int lang) {
    return lang==1 ? "en" : (lang==2 ? "zh-cn" : "auto");
}
static int ui_detect_auto_zh(void) {
    char env[64];
    DWORD n=GetEnvironmentVariableA("TOUHOU_HFR_LANG", env, (DWORD)sizeof env);
    if (n>0 && n<sizeof env) {
        const char* p=env;
        while (*p==' ' || *p=='\t') ++p;
        if (ui_str_starts_ci(p, "zh") || ui_str_starts_ci(p, "cn")) return 1;
        if (ui_str_starts_ci(p, "en")) return 0;
    }
    const char* cmd=GetCommandLineA();
    if (cmd && (ui_str_contains_ci(cmd, "--hfr-zh-hans") || ui_str_contains_ci(cmd, "zh-hans") ||
                ui_str_contains_ci(cmd, "zh_hans") || ui_str_contains_ci(cmd, "zh-cn") || ui_str_contains_ci(cmd, "zh_cn")))
        return 1;
    char exe[MAX_PATH];
    DWORD en=GetModuleFileNameA(NULL, exe, (DWORD)sizeof exe);
    if (en>0 && en<sizeof exe) {
        if (ui_is_th_c_exe(exe)) return 1;
        const char* bn=exe;
        for (const char* p=exe; *p; ++p) if (*p=='\\' || *p=='/') bn=p+1;
        if (ui_str_contains_ci(bn, "zh-hans") || ui_str_contains_ci(bn, "zh_hans")) return 1;
    }
    return 0;
}
static int ui_effective_zh(void) {
    return ui_language==2 || (ui_language==0 && ui_auto_zh);
}
int hfr_ui_get(int id) {
    switch (id) {
    case UI_FIXED_LOGIC: return 1;
    case UI_SOFTWARE_CURSOR: return 1;
    case UI_FPS: return fps;
    case UI_VSYNC: return vsync;
    case UI_ENEMY_INTERP: return interpolate;
    case UI_SUBTICK_INPUT: return subtick;
    case UI_SUBSTEP: return substep;
    case UI_SUBTICK_AVAILABLE: return player_factor!=NULL;
    case UI_SUBSTEP_AVAILABLE: return proj_dt!=NULL;
    case UI_DIM_AVAILABLE: return (game->dim_rule_count!=0 || game->dim_pool_count!=0) && game->vm_colour!=0;
    case UI_DIM_CLASSES: {
        int mask=0;
        for (size_t i=0;i<game->dim_rule_count;++i) {
            int c=game->dim_rules[i].category;
            if (c>=0 && c<DIM_COUNT) mask|=1<<c;
        }
        for (size_t i=0;i<game->dim_pool_count;++i) {
            int c=game->dim_pools[i].category;
            if (c>=0 && c<DIM_COUNT) mask|=1<<c;
        }
        return mask;
    }
    case UI_DIM_BACKGROUND: case UI_DIM_ITEMS: case UI_DIM_EFFECTS:
    case UI_DIM_SPECIAL: case UI_DIM_PLAYER_SHOTS:
        return dim_percent[id-UI_DIM_BACKGROUND];
    case UI_DEBUG: return debug;
    case UI_GAME_SPEED: return speed_pct;
    case UI_SPEED_KEY_SLOWER: return speed_keys[0];
    case UI_SPEED_KEY_FASTER: return speed_keys[1];
    case UI_SPEED_KEY_RESET: return speed_keys[2];
    case UI_SPEED_KEYS: return speed_keys_on;
    case UI_LANGUAGE: return ui_language;
    case UI_EFFECTIVE_ZH: return ui_effective_zh();
    default: return 0;
    }
}
void hfr_ui_set(int id,int value) {
    switch (id) {
    case UI_FPS: fps=value<=0?0:(value<60?60:(value>1000?1000:value));pending_rate=1;break;
    case UI_VSYNC: vsync=!!value;break;
    case UI_ENEMY_INTERP: interpolate=!!value;memset(history,0,sizeof history);break;
    case UI_SUBTICK_INPUT:
        subtick=!!value;subtick_player.armed=0;subtick_player.moved_to=0;
        memset(history,0,sizeof history);break;
    /* Forget where the projectile motion had got to, so the frame the switch is thrown in
       keeps the whole-frame step the native pass already gave it and the slices start
       clean at the next frame. */
    case UI_SUBSTEP:
        substep=!!value;proj_slice.armed=0;proj_slice.moved_to=0;
        memset(history,0,sizeof history);break;
    case UI_DIM_BACKGROUND: case UI_DIM_ITEMS: case UI_DIM_EFFECTS:
    case UI_DIM_SPECIAL: case UI_DIM_PLAYER_SHOTS:
        dim_percent[id-UI_DIM_BACKGROUND]=value<0?0:(value>100?100:value);break;
    case UI_DEBUG: debug=!!value;break;
    case UI_SPEED_KEYS: speed_keys_on=!!value;break;
    case UI_LANGUAGE: ui_language=value<0?0:(value>2?2:value);break;
    case UI_GAME_SPEED: {
        value=value<10?10:(value>1600?1600:value);
        if (value!=speed_pct) {
            int old_pct=speed_pct;
            speed_pct=value;
            if (logic_clock.next && frequency>0.0) {
                double t=now();
                double old_step=frequency/(60.0*old_pct/100.0);
                double new_step=frequency/(60.0*speed_pct/100.0);
                double rem=(logic_clock.next-t)/old_step;
                if (rem<0.0) rem=0.0; else if (rem>1.0) rem=1.0;
                logic_clock.next=t+rem*new_step;
            }
            LOG("game speed: %d%%",speed_pct);
        }
        break;
    }
    }
}
static void save_int(const char* section,const char* key,int value) {
    char text[32];snprintf(text,sizeof text,"%d",value);
    if (!WritePrivateProfileStringA(section,key,text,ini)) LOG("Could not save %s.%s (error %lu)",section,key,GetLastError());
}
void hfr_ui_save(void) {
    save_int("hfr","fps",fps);save_int("hfr","debug",debug);
    save_int("fixed60","vsync",vsync);save_int("fixed60","interpolate",interpolate);
    save_int("fixed60","subtick",subtick);save_int("fixed60","substep",substep);
    for (int i=0;i<DIM_COUNT;++i) {char key[32];snprintf(key,sizeof key,"dim_%s",DIM_NAMES[i]);
                                  save_int("video",key,dim_percent[i]);}
    save_int("video","speed_keys",speed_keys_on);
    if (!WritePrivateProfileStringA("video","language",ui_language_ini_name(ui_language),ini))
        LOG("Could not save video.language (error %lu)",GetLastError());
}
void hfr_ui_status(char* out,int n) {
    if (ui_effective_zh())
        snprintf(out,n,"%s | 目标 %d FPS | 60 Hz 逻辑%s",game->name,rate,guard_failed?" | 绘制守卫失败":"");
    else
        snprintf(out,n,"%s | %d FPS target | 60 Hz gameplay%s",game->name,rate,guard_failed?" | DRAW GUARD FAILED":"");
}
void hfr_ui_rate_info(char* out,int n) {
    if (ui_effective_zh()) {
        if (measured_present<=0) {snprintf(out,n,"测量中...");return;}
        snprintf(out,n,"呈现 %.0f/秒，模拟 %.0f/秒",measured_present,measured_update);
        return;
    }
    if (measured_present<=0) {snprintf(out,n,"measuring...");return;}
    snprintf(out,n,"presenting %.0f/s, simulating %.0f/s",measured_present,measured_update);
}
void hfr_ui_scale_info(char* out,int n) {
    if (ui_effective_zh())
        snprintf(out,n,"D3D11 | 游戏原生缩放 | %s",subtick_active()?"子帧自机移动":"位置插值");
    else
        snprintf(out,n,"D3D11 | native game scaling | %s",subtick_active()?"sub-tick player movement":"position interpolation");
}
int hfr_ui_menu_key(void) {return menu_key_code;}
int hfr_ui_simulation_locked(void) {return 0;} /* Presentation never reconfigures native simulation. */
int hfr_ui_simulation_patched(void) {return 1;}
int hfr_ui_filter_count(void) {return 0;}
const char* hfr_ui_filter_name(int i) {(void)i;return ui_effective_zh()?"不可用":"Unavailable";}
int hfr_ui_filter_is_fixed_scale(int i) {(void)i;return 0;}
int hfr_ui_post_count(void) {return 0;}
const char* hfr_ui_post_name(int i) {(void)i;return ui_effective_zh()?"不可用":"Unavailable";}
const char* hfr_ui_dim_special_name(void) {return NULL;}
int hfr_ui_toggle_count(void) {return 0;}
const char* hfr_ui_toggle_label(int i) {(void)i;return "";}
const char* hfr_ui_toggle_tip(int i) {(void)i;return "";}
int hfr_ui_toggle_get(int i) {(void)i;return 0;}
void hfr_ui_toggle_set(int i,int v) {(void)i;(void)v;}
int hfr_ui_system_count(void) {return 0;}
const char* hfr_ui_system_name(int i) {(void)i;return "";}
int hfr_ui_system_get(int i) {(void)i;return 0;}
void hfr_ui_system_set(int i,int v) {(void)i;(void)v;}
const char* hfr_ui_present_path(void) {return "DxLib / D3D11";}
void hfr_ui_report(const char* fmt,...) {
    if (!logfile) return;
    va_list ap;va_start(ap,fmt);vfprintf(logfile,fmt,ap);va_end(ap);fputc('\n',logfile);fflush(logfile);
}
