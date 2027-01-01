/* ------------------------------------------------------------------ init */
/* Windows only strips ";" comments at the start of a line, so a value written as
   "filter=mmpx   ; a comment" arrives with the comment attached. Integer keys survive it;
   string keys have to be trimmed. */
static void ini_trim(char* s) {
    char* cut = s;
    for (char* p = s; *p; ++p) if (*p == ';' || *p == '#') { cut = p; break; } else cut = p + 1;
    while (cut > s && (cut[-1] == ' ' || cut[-1] == '\t')) --cut;
    *cut = 0;
    char* start = s;
    while (*start == ' ' || *start == '\t') ++start;
    if (start != s) memmove(s, start, strlen(start) + 1);
}
static int exe_sibling_path(char* out, size_t cap, const char* file) {
    DWORD n = GetModuleFileNameA(NULL, out, (DWORD)cap);
    if (!n || n >= cap) { out[0] = 0; return 0; }
    char* p = strrchr(out, '\\');
    if (!p) { out[0] = 0; return 0; }
    size_t dir_len = (size_t)(p - out) + 1;
    int w = snprintf(out + dir_len, cap - dir_len, "%s", file);
    if (w < 0 || (size_t)w >= cap - dir_len) { out[0] = 0; return 0; }
    return 1;
}
static int entry_ascii_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static int entry_contains_token_ci(const char* hay, const char* tok) {
    if (!hay || !tok || !*tok) return 0;
    size_t tlen = strlen(tok);
    for (const char* p = hay; *p; ++p) {
        if (ui_str_starts_ci(p, tok)) {
            int left_ok = (p == hay) || !entry_ascii_alpha(p[-1]);
            int right_ok = !p[tlen] || !entry_ascii_alpha(p[tlen]);
            if (left_ok && right_ok) return 1;
        }
    }
    return 0;
}
static const char* entry_cmd_args(const char* cmd) {
    if (!cmd) return "";
    const char* p = cmd;
    while (*p == ' ' || *p == '\t') ++p;
    if (*p == '"') {
        ++p;
        while (*p && *p != '"') ++p;
        if (*p == '"') ++p;
    } else {
        while (*p && *p != ' ' && *p != '\t') ++p;
    }
    while (*p == ' ' || *p == '\t') ++p;
    return p;
}
static wchar_t entry_wlower(wchar_t c) { return (c >= L'A' && c <= L'Z') ? (wchar_t)(c - L'A' + L'a') : c; }
static int entry_wstarts_ci(const wchar_t* s, const wchar_t* pre) {
    while (*pre) { if (!*s || entry_wlower(*s) != entry_wlower(*pre)) return 0; ++s; ++pre; }
    return 1;
}
static int entry_weq_ci(const wchar_t* a, const wchar_t* b) {
    while (*a && *b) { if (entry_wlower(*a) != entry_wlower(*b)) return 0; ++a; ++b; }
    return *a == 0 && *b == 0;
}
static int entry_wcontains_ci(const wchar_t* hay, const wchar_t* needle) {
    if (!hay || !needle || !*needle) return 0;
    for (const wchar_t* p = hay; *p; ++p) if (entry_wstarts_ci(p, needle)) return 1;
    return 0;
}
static int entry_is_cn_exe_basename_w(const wchar_t* path) {
    if (!path) return 0;
    const wchar_t* bn = path;
    for (const wchar_t* p = path; *p; ++p) if (*p == L'\\' || *p == L'/') bn = p + 1;
    if (!bn[0] || entry_wstarts_ci(bn, L"touhou_hfr")) return 0;
    if (entry_wlower(bn[0]) == L't' && entry_wlower(bn[1]) == L'h' &&
        bn[2] >= L'0' && bn[2] <= L'9' && bn[3] >= L'0' && bn[3] <= L'9') {
        const wchar_t* suf = bn + 4;
        static const wchar_t* const th_cn_suffixes[] = {
            L"c.exe", L"cn.exe", L"_cn.exe", L"-cn.exe",
            L"chs.exe", L"_chs.exe", L"-chs.exe",
            L"cht.exe", L"_cht.exe", L"-cht.exe",
            L"zh.exe", L"_zh.exe", L"-zh.exe",
        };
        for (size_t i = 0; i < sizeof th_cn_suffixes / sizeof *th_cn_suffixes; ++i)
            if (entry_weq_ci(suf, th_cn_suffixes[i])) return 1;
    }
    static const wchar_t* const markers[] = {
        L"_chs", L"-chs", L"_cht", L"-cht", L"_cn", L"-cn", L"_zh", L"-zh",
        L"zh-hans", L"zh_hans", L"zh-hant", L"zh_hant", L"zh-cn", L"zh_cn", L"zh-tw", L"zh_tw", L"lang_zh",
        L"\u4e2d\u6587", L"\u6c49\u5316", L"\u7b80\u4f53", L"\u7e41\u4f53",
    };
    for (size_t i = 0; i < sizeof markers / sizeof *markers; ++i)
        if (entry_wcontains_ci(bn, markers[i])) return 1;
    return 0;
}
static int entry_detect_auto_zh(const char* cmd, const wchar_t* exe_w, int thcrap_loaded) {
    /* 1. Explicit launcher signal (TOUHOU_HFR_LANG) always wins under language=auto. */
    char env[64];
    DWORD en = GetEnvironmentVariableA("TOUHOU_HFR_LANG", env, (DWORD)sizeof env);
    if (en > 0 && en < sizeof env) {
        const char* p = env;
        while (*p == ' ' || *p == '\t') ++p;
        if (ui_str_starts_ci(p, "zh") || ui_str_starts_ci(p, "cn")) return 1;
        if (ui_str_starts_ci(p, "en")) return 0;
    }
    /* 2. Direct-launch fallback: command-line markers, standalone Chinese EXE names, or thcrap Chinese shortcut. */
    if (cmd) {
        static const char* const cmd_markers[] = {
            "--hfr-zh-hans", "zh-hans", "zh_hans", "zh-hant", "zh_hant",
            "zh-cn", "zh_cn", "zh-tw", "zh_tw", "lang_zh",
        };
        for (size_t i = 0; i < sizeof cmd_markers / sizeof *cmd_markers; ++i)
            if (ui_str_contains_ci(cmd, cmd_markers[i])) return 1;
        if (thcrap_loaded) {
            const char* args = entry_cmd_args(cmd);
            static const char* const toks[] = { "zh", "cn", "chs", "cht" };
            for (size_t i = 0; i < sizeof toks / sizeof *toks; ++i)
                if (entry_contains_token_ci(args, toks[i])) return 1;
        }
    }
    if (exe_w && entry_is_cn_exe_basename_w(exe_w)) return 1;
    if (thcrap_loaded && exe_w) {
        char exe_a[MAX_PATH];
        int n = WideCharToMultiByte(CP_UTF8, 0, exe_w, -1, exe_a, (int)sizeof exe_a, NULL, NULL);
        if (n > 0) {
            const char* bn = exe_a;
            for (const char* p = exe_a; *p; ++p) if (*p == '\\' || *p == '/') bn = p + 1;
            static const char* const toks[] = { "zh", "cn", "chs", "cht" };
            for (size_t i = 0; i < sizeof toks / sizeof *toks; ++i)
                if (entry_contains_token_ci(bn, toks[i])) return 1;
        }
    }
    return 0;
}
static int entry_detect_auto_zh_live(void) {
    wchar_t exe_w[MAX_PATH];
    DWORD wn = GetModuleFileNameW(NULL, exe_w, (DWORD)MAX_PATH);
    int thcrap = GetModuleHandleA("thcrap.dll") != NULL || GetModuleHandleA("thcrap_d.dll") != NULL;
    if (entry_detect_auto_zh(GetCommandLineA(), (wn > 0 && wn < MAX_PATH) ? exe_w : NULL, thcrap)) return 1;
    /* Preserve compatibility with overlay.c's baseline detector when TOUHOU_HFR_LANG is unset. */
    char env[64];
    DWORD en = GetEnvironmentVariableA("TOUHOU_HFR_LANG", env, (DWORD)sizeof env);
    if (en > 0 && en < sizeof env) {
        const char* p = env;
        while (*p == ' ' || *p == '\t') ++p;
        if (ui_str_starts_ci(p, "en")) return 0;
    }
    return ui_detect_auto_zh();
}

static void read_config(void) {
    char ini[MAX_PATH];
    if (!exe_sibling_path(ini, sizeof ini, "touhou_hfr.ini")) snprintf(ini, sizeof ini, "touhou_hfr.ini");
    if (GetFileAttributesA(ini)==INVALID_FILE_ATTRIBUTES && g_game && g_game->identity->legacy_ini) {
        if (!exe_sibling_path(ini, sizeof ini, g_game->identity->legacy_ini))
            snprintf(ini, sizeof ini, "%s", g_game->identity->legacy_ini);
    }
    snprintf(g_ini_path, sizeof g_ini_path, "%s", ini);
    cfg.fps = GetPrivateProfileIntA("hfr", "fps", 0, ini);
    cfg.vsync = GetPrivateProfileIntA("hfr", "vsync", 1, ini);
    cfg.substep = GetPrivateProfileIntA("hfr", "substep", 1, ini);
    cfg.log = GetPrivateProfileIntA("hfr", "log", 1, ini);
    cfg.fullscreen_refresh = GetPrivateProfileIntA("hfr", "fullscreen_refresh", 0, ini);
    cfg.enemy_interp = GetPrivateProfileIntA("hfr", "enemy_interp", 1, ini);
    cfg.replay_trace = GetPrivateProfileIntA("hfr", "replay_trace", 0, ini);
    cfg.replay_trace_from = GetPrivateProfileIntA("hfr", "replay_trace_from", 0, ini);
    cfg.replay_trace_to   = GetPrivateProfileIntA("hfr", "replay_trace_to", 0, ini);
    cfg.debug = GetPrivateProfileIntA("hfr", "debug", 0, ini); g_log_lazy = cfg.debug >= 3;
    cfg.subtick_input = GetPrivateProfileIntA("hfr", "subtick_input", 1, ini);
    cfg.d3d9ex = GetPrivateProfileIntA("hfr", "d3d9ex", 1, ini);
    cfg.external_renderer = GetPrivateProfileIntA("video", "external_renderer", -1, ini);
    cfg.max_frame_latency = GetPrivateProfileIntA("hfr", "max_frame_latency", 1, ini);
    cfg.flipex = GetPrivateProfileIntA("hfr", "flipex", 0, ini);
    cfg.scaling = GetPrivateProfileIntA("video", "scaling", 1, ini);
    GetPrivateProfileStringA("video", "filter", "sharp-bilinear", cfg.filter_name, sizeof cfg.filter_name, ini);
    ini_trim(cfg.filter_name);
    GetPrivateProfileStringA("video", "sharpen", "none", cfg.sharpen_name, sizeof cfg.sharpen_name, ini);
    ini_trim(cfg.sharpen_name);
    cfg.sharpen_strength = GetPrivateProfileIntA("video", "sharpen_strength", 50, ini);
    if (cfg.sharpen_strength < 0) cfg.sharpen_strength = 0;
    if (cfg.sharpen_strength > 100) cfg.sharpen_strength = 100;
    cfg.cursor = GetPrivateProfileIntA("video", "cursor", 2, ini);
    if (cfg.cursor < 0 || cfg.cursor > 2) cfg.cursor = 2;
    cfg.resizable = GetPrivateProfileIntA("video", "resizable", 1, ini);
    cfg.window_scale = GetPrivateProfileIntA("video", "window_scale", 0, ini);
    cfg.snap_aspect = GetPrivateProfileIntA("video", "snap_aspect", 0, ini);
    cfg.internal_scale = GetPrivateProfileIntA("video", "internal_scale", 1, ini);
    cfg.texture_scale = GetPrivateProfileIntA("video", "texture_scale", 0, ini);
    for (int i = 0; i < DIM_COUNT; ++i) { char key[32]; snprintf(key, sizeof key, "dim_%s", DIM_NAMES[i]); cfg.dim[i] = GetPrivateProfileIntA("video", key, 0, ini); }
    GetPrivateProfileStringA("video", "texture_filter", "xbr-lv2", cfg.texture_filter_name, sizeof cfg.texture_filter_name, ini);
    ini_trim(cfg.texture_filter_name);
    cfg.fullscreen_mode = GetPrivateProfileIntA("video", "fullscreen_mode", 1, ini);
    cfg.menu_key = GetPrivateProfileIntA("video", "menu_key", VK_F11, ini);
    cfg.size_cycle_key = GetPrivateProfileIntA("video", "size_cycle_key", VK_F10, ini);
    cfg.speed_slower_key = GetPrivateProfileIntA("video", "speed_slower_key", VK_NEXT, ini) & 0xff;
    cfg.speed_faster_key = GetPrivateProfileIntA("video", "speed_faster_key", VK_PRIOR, ini) & 0xff;
    cfg.speed_reset_key = GetPrivateProfileIntA("video", "speed_reset_key", VK_END, ini) & 0xff;
    cfg.speed_keys = GetPrivateProfileIntA("video", "speed_keys", 1, ini) != 0;
    cfg.own_present = GetPrivateProfileIntA("video", "own_present", -1, ini);
    cfg.warn_wrapper = GetPrivateProfileIntA("video", "warn_wrapper", 1, ini);
    {
        char lang_buf[32];
        GetPrivateProfileStringA("video", "language", "auto", lang_buf, sizeof lang_buf, ini);
        ini_trim(lang_buf);
        g_ui_language = ui_parse_language(lang_buf);
        g_ui_auto_zh = entry_detect_auto_zh_live();
    }
    for (size_t i = 0; g_game && i < g_class_count; i++) {
        char key[64]; snprintf(key, sizeof key, "sub_%s", g_classes[i].name);
        g_sub_enabled[i] = GetPrivateProfileIntA("systems", key, g_classes[i].mode == MODE_SUB, ini);
    }
}



/* ------------------------------------------------------------------ dinput8.dll proxy mode */
static DirectInput8CreateFn real_DirectInput8Create;   /* the type is in typing_block.c */
__declspec(dllexport) HRESULT WINAPI DirectInput8Create(HINSTANCE hinst, DWORD ver, REFIID riid, LPVOID* out, LPUNKNOWN outer) {
    if (!real_DirectInput8Create) {
        char sys[MAX_PATH], path[MAX_PATH];
        UINT n = GetSystemDirectoryA(sys, sizeof sys);
        if (n && n < sizeof sys && snprintf(path, sizeof path, "%s\\dinput8.dll", sys) < (int)sizeof path) {
            HMODULE m = LoadLibraryA(path);
            if (m) real_DirectInput8Create = (DirectInput8CreateFn)GetProcAddress(m, "DirectInput8Create");
        }
    }
    if (!real_DirectInput8Create) return E_FAIL;
    HRESULT r = real_DirectInput8Create(hinst, ver, riid, out, outer);
    typing_block_wrap_dinput(r, out);   /* the menu's typing is kept from the game's keyboard */
    return r;
}

/* ------------------------------------------------------------------ the late entry point
   Two things have to happen after this DLL's DllMain but before the game asks for Direct3D,
   and one function covers both.

   The first is a Steam release. That is the same executable inside a DRM wrapper: the game's
   .text is encrypted, and a stub in an appended section decrypts it, in memory, when the
   process starts. The loader runs DllMain *before* the executable's entry point, so at the
   moment the patch normally identifies the game there is nothing to identify -- every frozen
   signature still reads as ciphertext -- and it correctly concludes it does not know this
   executable. It has to look again once the game itself is running.

   The second is another patch. thcrap takes this patch's imports at the entry point and does
   not chain to what it replaced (imports.c), so they have to be taken back afterwards.

   Both want the same thing: something the game calls early, that no other patch redirects.
   kernel32.dll!QueryPerformanceCounter is that. These games call it before they ask for
   Direct3D -- verified, and it is why this is not hung on the Direct3D import itself, which
   is exactly the one thcrap takes -- it is cheap, and nothing translates or rewrites it,
   because unlike almost everything else patches detour it has no ANSI and Unicode pair and
   says nothing to the player. The import table is never encrypted, since the loader has to
   read it to start the process at all, so this can be armed while the wrapper's stub is
   still the only thing that has run.

   Callers before the game are expected -- the C runtime and the wrapper both use this clock
   -- so a call that finds the code still unreadable simply passes through and tries again.
   The stub stands down once the game is drawing, since nothing new redirects an import after
   that, or after a few thousand fruitless calls on an executable that is never going to
   identify. */
static struct ImportRedirect g_late_redirect;

/* Returns non-zero once there is nothing left for the late entry point to do. */
static int late_entry_work(void) {
    if (!g_game) {
        uint8_t* base=(uint8_t*)GetModuleHandleA(NULL);
        MEMORY_BASIC_INFORMATION mbi;
        const IMAGE_NT_HEADERS32* nt=NULL;
        if (base && VirtualQuery(base,&mbi,sizeof mbi)) { g_image_base=(uintptr_t)base; nt=image_header(base,mbi.RegionSize); }
        if (!nt || !select_game(base,nt->OptionalHeader.SizeOfImage)) return 0;   /* still ciphertext */
        /* Reload config now that g_game is known so legacy_ini fallback and [systems] sub_*
           switches are populated before install() inspects them. */
        read_config();
        if (!install()) { LOG("Identified after start-up but installation failed; HFR inactive"); return 1; }
        LOG("Identified once the executable had started: %s", g_game->identity->name);
        if (g_game->identity->id == 20) th20_load_zh_hans();
        return 0;                       /* stay armed: imports can still be taken from here */
    }
    reassert_imports();
    return g_frame_seen;                /* the game is drawing; nothing new will detour now */
}
static BOOL WINAPI late_entry(LARGE_INTEGER* count) {
    static LONG busy;
    static volatile LONG done;
    static int calls;
    /* This clock is read from more than one thread. The work is not re-entrant -- it can
       install the whole patch -- so one caller does it and the rest read the time. */
    if (!done && InterlockedCompareExchange(&busy,1,0)==0) {
        if (!done && (late_entry_work() || ++calls>20000)) {
            done=1;
            unredirect_import(&g_late_redirect,(void*)late_entry);
        }
        InterlockedExchange(&busy,0);
    }
    return ((BOOL (WINAPI *)(LARGE_INTEGER*))g_late_redirect.real)(count);
}
/* 1 armed, 0 there is no such import to arm from -- which would leave a wrapped executable
   unpatchable and an unwrapped one merely unable to take its imports back, so it is worth a
   log line either way. Every supported game imports this. */
static int arm_late_entry(void) {
    return redirect_import(&g_late_redirect,"kernel32.dll","QueryPerformanceCounter",(void*)late_entry);
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID res) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        /* only one instance may patch (the DLL can be loaded as touhou_hfr.dll and as dinput8.dll) */
        char mutex_name[80]; snprintf(mutex_name, sizeof mutex_name, "touhou_hfr_%lu", GetCurrentProcessId());
        HANDLE mtx = CreateMutexA(NULL, FALSE, mutex_name);
        if (!mtx) return FALSE;
        if (GetLastError() == ERROR_ALREADY_EXISTS) { CloseHandle(mtx);return TRUE; }
        uint8_t* base=(uint8_t*)GetModuleHandleA(NULL);
        MEMORY_BASIC_INFORMATION mbi;
        /* The loader has validated these headers; detection still checks all bounds. */
        const IMAGE_NT_HEADERS32* nt=NULL;
        if (base && VirtualQuery(base,&mbi,sizeof mbi)) { g_image_base=(uintptr_t)base; nt=image_header(base,mbi.RegionSize); }
        if (nt) select_game(base,nt->OptionalHeader.SizeOfImage);
        read_config();
        if (cfg.log) { char path[MAX_PATH]; if (exe_sibling_path(path, sizeof path, "touhou_hfr.log")) g_log = fopen(path, "w"); }
        LOG("Touhou HFR v" HFR_VERSION " loading; fps=%d vsync=%d substep=%d subtick_input=%d d3d9ex=%d max_frame_latency=%d flipex=%d enemy_interp=%d",
            cfg.fps, cfg.vsync, cfg.substep, cfg.subtick_input, cfg.d3d9ex, cfg.max_frame_latency, cfg.flipex, cfg.enemy_interp);
        LOG("video: scaling=%d filter=%s resizable=%d window_scale=%d snap_aspect=%d fullscreen_mode=%d internal_scale=%d texture_scale=%d (%s) dim=%d/%d/%d/%d/%d sharpen=%s/%d cursor=%d external_renderer=%d language=%s(zh=%d)",
            cfg.scaling, cfg.filter_name, cfg.resizable, cfg.window_scale, cfg.snap_aspect, cfg.fullscreen_mode, cfg.internal_scale, cfg.texture_scale, cfg.texture_filter_name, cfg.dim[0], cfg.dim[1], cfg.dim[2], cfg.dim[3], cfg.dim[4], cfg.sharpen_name, cfg.sharpen_strength, cfg.cursor, cfg.external_renderer, ui_language_ini_name(g_ui_language), ui_effective_zh());
        int installed = g_game && install();
        /* Armed when installed (to take imports back from a patch arriving later) or when the
           game has not been identified yet (a DRM-wrapped executable). Never armed after a
           failed install on an identified game, so rolled-back hooks cannot be reasserted. */
        int armed = (installed || !g_game) ? arm_late_entry() : 0;
        if (!installed) {
            uint8_t* img=(uint8_t*)GetModuleHandleA(NULL);
            MEMORY_BASIC_INFORMATION m;
            const IMAGE_NT_HEADERS32* h=NULL;
            if (img && VirtualQuery(img,&m,sizeof m)) h=image_header(img,m.RegionSize);
            int wrapped = !g_game && h && wrapped_executable(img,h->OptionalHeader.SizeOfImage);
            if (wrapped && armed)
                LOG("This executable's code is not readable yet, which is what a Steam release "
                    "looks like before its own start-up code has run. Trying again once the game is running.");
            else if (wrapped)
                LOG("This executable is wrapped and its code is not readable yet, but it does not import "
                    "kernel32.dll!QueryPerformanceCounter, so there is nothing to try again from; "
                    "HFR inactive. Please report this.");
            else
                LOG("Unsupported/modified executable or installation failure; HFR inactive (proxy forwarding available)");
        } else if (!armed)
            LOG("kernel32.dll!QueryPerformanceCounter is not imported; if another patch takes this "
                "one's imports later there will be no chance to take them back");
    }
    return TRUE;
}
