/* Shared implementation for the original and Simplified Chinese launchers. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "identity.h"
#include "fixed_identity.h"
#include "games/th20_zh_hans.h"

#ifndef HFR_CHINESE_LAUNCHER
#define HFR_CHINESE_LAUNCHER 0
#endif

#if HFR_CHINESE_LAUNCHER
#define LMSG(en, zh) (zh)
#else
#define LMSG(en, zh) (en)
#endif

static int resolve_only;
static void die(const char* msg) {
    if (resolve_only) fprintf(stderr,"%s\n",msg);
#if HFR_CHINESE_LAUNCHER
    else {
        int n = MultiByteToWideChar(CP_UTF8, 0, msg, -1, NULL, 0);
        wchar_t* wmsg = n > 0 ? (wchar_t*)malloc((size_t)n * sizeof(wchar_t)) : NULL;
        if (wmsg && MultiByteToWideChar(CP_UTF8, 0, msg, -1, wmsg, n) > 0)
            MessageBoxW(NULL, wmsg, L"\u4e1c\u65b9 HFR\uff08\u7b80\u4f53\u4e2d\u6587\u542f\u52a8\u5668\uff09", MB_ICONERROR);
        else
            MessageBoxA(NULL, msg, "Touhou HFR (Simplified Chinese)", MB_ICONERROR);
        free(wmsg);
    }
#else
    else MessageBoxA(NULL,msg,"Touhou HFR launcher",MB_ICONERROR);
#endif
    ExitProcess(1);
}
static const struct GameIdentity* identify_file(const char* path) {
    FILE* f=fopen(path,"rb");if(!f)return NULL;
    fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
    if(n<=0 || n>16*1024*1024){fclose(f);return NULL;}
    uint8_t* data=malloc(n);const struct GameIdentity* id=NULL;
    if(data && fread(data,1,n,f)==(size_t)n) {
        size_t size=0;uint8_t* image=map_game_file(data,n,&size);
        if(image){id=identify_image(image,size);free(image);}
    }
    free(data);fclose(f);return id;
}
/* Whether the file is a game the patch knows, hidden inside a DRM wrapper. Nothing on disk
   can confirm which game it is -- the code is encrypted until the wrapper's stub runs -- so
   this only answers whether that is why identification failed, which is the difference
   between a useful message and "no supported executable found". */
static int wrapped_file(const char* path) {
    FILE* f=fopen(path,"rb");if(!f)return 0;
    fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
    if(n<=0 || n>16*1024*1024){fclose(f);return 0;}
    uint8_t* data=malloc(n);int wrapped=0;
    if(data && fread(data,1,n,f)==(size_t)n) {
        size_t size=0;uint8_t* image=map_game_file(data,n,&size);
        if(image){wrapped=wrapped_executable(image,size);free(image);}
    }
    free(data);fclose(f);return wrapped;
}
static int local_path(char* out,size_t cap,const char* dir,const char* name) {
    /* exe names are relative to the launcher, including optional subfolders. */
    int n=snprintf(out,cap,"%s\\%s",dir,name);return n>=0 && (size_t)n<cap;
}

#define THCRAP_CHINESE_STACK "lang_zh-hans-base_tasofro-base_tsa-taso-tsa"

struct LocalizedLaunch {
    char program[MAX_PATH];
    char directory[MAX_PATH];
    char arguments[MAX_PATH * 2 + 64];
    const char* kind;
};

static int file_exists(const char* path) {
    DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

/* File identity is used for dispatch. The runtime still verifies its hook sites. */
static int th20_steam_file(const char* path) {
    char hash[65];
    return hfr_file_sha256(path,hash) && !strcmp(hash,TH20_STEAM_SHA256);
}

static int th20_steam_zh_hans(const char* dir, struct LocalizedLaunch* launch) {
    char path[MAX_PATH];
    if (!local_path(path,sizeof path,dir,TH20_ZH_HANS_CONFIG) || !file_exists(path) ||
        !local_path(path,sizeof path,dir,TH20_ZH_HANS_DLL) || !file_exists(path)) return 0;
    DWORD size = sizeof launch->program;
    if (RegGetValueA(HKEY_CURRENT_USER,"Software\\Valve\\Steam","SteamExe",RRF_RT_REG_SZ,
                     NULL,launch->program,&size) != ERROR_SUCCESS || !file_exists(launch->program)) return 0;
    strcpy(launch->directory,dir);
    strcpy(launch->arguments,"-applaunch " TH20_STEAM_APP_ID " " TH20_ZH_HANS_ARG);
    launch->kind = "steam-zh-hans";
    return 1;
}

static void chinese_exe_name(const struct GameIdentity* game, char name[16]) {
    snprintf(name,16,"th%02uc.exe",game->id);
}

static const char* const chinese_exe_suffixes[] = {
    "c.exe", "cn.exe", "_cn.exe", "chs.exe", "_chs.exe", "_zh.exe",
};

static const char* path_basename(const char* name) {
    const char* basename = name;
    for (const char* c = name; *c; ++c) {
        if (*c == '/' || *c == '\\') basename = c + 1;
    }
    return basename;
}

static int is_chinese_named_exe(const struct GameIdentity* game, const char* name) {
    const char* basename = path_basename(name);
    for (size_t i = 0; i < sizeof chinese_exe_suffixes / sizeof *chinese_exe_suffixes; ++i) {
        char candidate[32];
        snprintf(candidate, sizeof candidate, "th%02u%s", game->id, chinese_exe_suffixes[i]);
        if (!_stricmp(basename, candidate)) return 1;
    }
    return 0;
}

static int dir_exists(const char* path) {
    DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

static int ends_with_ci(const char* s, const char* suffix) {
    size_t slen = strlen(s), suflen = strlen(suffix);
    return slen >= suflen && !_stricmp(s + slen - suflen, suffix);
}

static int contains_ci(const char* haystack, const char* needle) {
    size_t nlen = strlen(needle);
    if (!nlen) return 1;
    for (const char* p = haystack; *p; ++p) {
        if (!_strnicmp(p, needle, nlen)) return 1;
    }
    return 0;
}

static int mentions_chinese_tag(const char* text) {
    static const char* const tags[] = { "zh-hans", "zh-hant", "zh_hans", "zh_hant", "lang_zh" };
    for (size_t i = 0; i < sizeof tags / sizeof *tags; ++i) {
        if (contains_ci(text, tags[i])) return 1;
    }
    return 0;
}

/* TH15c, TH16c and TH18c identify themselves this way, including after their updater runs. */
static int localization_kernel(const char* path) {
    DWORD ignored;
    DWORD size = GetFileVersionInfoSizeA(path,&ignored);
    if (!size) return 0;
    void* version = malloc(size);
    if (!version) return 0;
    int matched = 0;
    struct Translation { WORD language, codepage; } *translations;
    UINT length;
    if (GetFileVersionInfoA(path,0,size,version) &&
        VerQueryValueA(version,"\\VarFileInfo\\Translation",(LPVOID*)&translations,&length)) {
        for (size_t i = 0; i < length / sizeof *translations; ++i) {
            char key[64];
            snprintf(key,sizeof key,"\\StringFileInfo\\%04x%04x\\InternalName",
                     (unsigned)translations[i].language,(unsigned)translations[i].codepage);
            char* name;
            UINT chars;
            if (VerQueryValueA(version,key,(LPVOID*)&name,&chars) && chars &&
                !strcmp(name,"Touhou localization kernel")) {
                matched = 1;
                break;
            }
        }
    }
    free(version);
    return matched;
}

static void ini_trim(char* s) {
    char* cut = s;
    for (char* p = s; *p; ++p) if (*p == ';' || *p == '#') { cut = p; break; } else cut = p + 1;
    while (cut > s && (cut[-1] == ' ' || cut[-1] == '\t')) --cut;
    *cut = 0;
    char* start = s;
    while (*start == ' ' || *start == '\t') ++start;
    if (start != s) memmove(s, start, strlen(start) + 1);
}
/* Resolve a thcrap root, loader executable, and config directory from candidate_dir.
   Supports <root>\bin\thcrap_loader.exe + <root>\config\, <root>\thcrap_loader.exe + <root>\config\,
   and <root>\bin (where loader is inside candidate_dir and config\ sits in its parent). */
static int thcrap_resolve_layout(const char* candidate_dir, char root_out[MAX_PATH],
                                 char loader_out[MAX_PATH], char config_dir_out[MAX_PATH]) {
    char norm[MAX_PATH];
    DWORD len = GetFullPathNameA(candidate_dir, sizeof norm, norm, NULL);
    if (!len || len >= sizeof norm) return 0;
    while (len > 3 && (norm[len - 1] == '\\' || norm[len - 1] == '/')) norm[--len] = 0;

    if (local_path(loader_out, MAX_PATH, norm, "bin\\thcrap_loader.exe") && file_exists(loader_out) &&
        local_path(config_dir_out, MAX_PATH, norm, "config") && dir_exists(config_dir_out)) {
        strcpy(root_out, norm);
        return 1;
    }
    if (local_path(loader_out, MAX_PATH, norm, "thcrap_loader.exe") && file_exists(loader_out)) {
        if (local_path(config_dir_out, MAX_PATH, norm, "config") && dir_exists(config_dir_out)) {
            strcpy(root_out, norm);
            return 1;
        }
        if (ends_with_ci(norm, "\\bin")) {
            char parent[MAX_PATH];
            size_t plen = len - 4;
            if (plen > 0 && plen < sizeof parent) {
                memcpy(parent, norm, plen);
                parent[plen] = 0;
                if (local_path(config_dir_out, MAX_PATH, parent, "config") && dir_exists(config_dir_out)) {
                    strcpy(root_out, parent);
                    return 1;
                }
            }
        }
    }
    return 0;
}

static int find_thcrap_layout(const char* dir, const char* ini, char root_out[MAX_PATH],
                              char loader_out[MAX_PATH], char config_dir_out[MAX_PATH]) {
    char setting[MAX_PATH], path[MAX_PATH];
    if (GetPrivateProfileStringA("launcher", "thcrap_dir", "", setting, sizeof setting, ini) >= sizeof setting - 1)
        return 0;
    ini_trim(setting);
    if (setting[0]) {
        const char* base = setting;
        if (setting[0] != '\\' && setting[0] != '/' && setting[1] != ':') {
            if (!local_path(path, sizeof path, dir, setting)) return 0;
            base = path;
        }
        return thcrap_resolve_layout(base, root_out, loader_out, config_dir_out);
    }
    static const char* const rel_probes[] = { "thcrap", "..\\thcrap", "..\\..\\thcrap" };
    for (size_t i = 0; i < sizeof rel_probes / sizeof *rel_probes; ++i) {
        if (local_path(path, sizeof path, dir, rel_probes[i]) &&
            thcrap_resolve_layout(path, root_out, loader_out, config_dir_out))
            return 1;
    }
    return 0;
}

static const char* const thcrap_std_profiles[] = {
    THCRAP_CHINESE_STACK,
    "lang_zh-hans",
    "zh-hans",
    "zh-hant",
    "lang_zh-hant",
};

static int safe_profile_name(const char* name) {
    if (!name[0] || strstr(name, "..")) return 0;
    for (const char* p = name; *p; ++p) {
        if (*p == '\\' || *p == '/' || *p == ':' || (unsigned char)*p < 0x20) return 0;
    }
    return 1;
}

static int strip_js_suffix(const char* in, char* out, size_t cap) {
    size_t len = strlen(in);
    if (len >= 3 && !_stricmp(in + len - 3, ".js")) len -= 3;
    if (!len || len >= cap) return 0;
    memcpy(out, in, len);
    out[len] = 0;
    return safe_profile_name(out);
}

/* Returns 0 if [launcher] thcrap_profile is empty, 1 if valid (written to out without .js),
   or -1 if set to an invalid/overlong value. */
static int read_thcrap_profile(const char* ini, char* out, size_t cap) {
    char raw[MAX_PATH];
    out[0] = 0;
    if (GetPrivateProfileStringA("launcher", "thcrap_profile", "", raw, sizeof raw, ini) >= sizeof raw - 1)
        return -1;
    ini_trim(raw);
    if (!raw[0]) return 0;
    return strip_js_suffix(raw, out, cap) ? 1 : -1;
}

static int profile_matches_request(const char* requested, const char* profile_base) {
    char with_js[MAX_PATH];
    if (!_stricmp(requested, profile_base)) return 1;
    int n = snprintf(with_js, sizeof with_js, "%s.js", profile_base);
    return n > 0 && (size_t)n < sizeof with_js && !_stricmp(requested, with_js);
}

static int shortcut_profile_name(const struct GameIdentity* game, const char* requested,
                                 char* out, size_t cap) {
    char prefix[16];
    int pn = snprintf(prefix, sizeof prefix, "th%02u (", game->id);
    if (pn <= 0) return 0;
    size_t plen = (size_t)pn, rlen = strlen(requested);
    if (rlen <= plen + 5 || _strnicmp(requested, prefix, plen) ||
        _stricmp(requested + rlen - 5, ").exe")) return 0;
    size_t mlen = rlen - plen - 5;
    if (!mlen || mlen >= cap) return 0;
    char inner[MAX_PATH];
    if (mlen >= sizeof inner) return 0;
    memcpy(inner, requested + plen, mlen);
    inner[mlen] = 0;
    return strip_js_suffix(inner, out, cap);
}

static int thcrap_config_is_chinese(const char* config_path, const char* profile_base) {
    if (mentions_chinese_tag(profile_base)) return 1;
    FILE* f = fopen(config_path, "rb");
    if (!f) return 0;
    char buf[16384];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    return mentions_chinese_tag(buf);
}

static int thcrap_try_config(const char* config_dir, const char* original,
                             const char* profile_base, struct LocalizedLaunch* launch) {
    char config[MAX_PATH], fname[MAX_PATH];
    int fn = snprintf(fname, sizeof fname, "%s.js", profile_base);
    if (fn < 0 || (size_t)fn >= sizeof fname) return 0;
    if (!local_path(config, sizeof config, config_dir, fname) || !file_exists(config)) return 0;
    int an = snprintf(launch->arguments, sizeof launch->arguments, "\"%s\" \"%s\"", config, original);
    if (an < 0 || (size_t)an >= sizeof launch->arguments) return 0;
    launch->kind = "thcrap-zh-hans";
    return 1;
}

static int thcrap_find_dir_shortcut(const char* dir, const struct GameIdentity* game,
                                    const char* config_dir, const char* original,
                                    struct LocalizedLaunch* launch) {
    char pattern[MAX_PATH];
    int n = snprintf(pattern, sizeof pattern, "%s\\th%02u (*).exe", dir, game->id);
    if (n < 0 || (size_t)n >= sizeof pattern) return 0;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int found = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        char prof[MAX_PATH], fname[MAX_PATH], cfg_path[MAX_PATH];
        if (!shortcut_profile_name(game, fd.cFileName, prof, sizeof prof)) continue;
        int fn = snprintf(fname, sizeof fname, "%s.js", prof);
        if (fn < 0 || (size_t)fn >= sizeof fname) continue;
        if (!local_path(cfg_path, sizeof cfg_path, config_dir, fname) || !file_exists(cfg_path)) continue;
        if (thcrap_config_is_chinese(cfg_path, prof) &&
            thcrap_try_config(config_dir, original, prof, launch)) {
            found = 1;
            break;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return found;
}

static int thcrap_scan_chinese_configs(const char* config_dir, const char* original,
                                       struct LocalizedLaunch* launch) {
    char pattern[MAX_PATH];
    if (!local_path(pattern, sizeof pattern, config_dir, "*.js")) return 0;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int found = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (!_stricmp(fd.cFileName, "config.js") || !_stricmp(fd.cFileName, "games.js")) continue;
        char prof[MAX_PATH], cfg_path[MAX_PATH];
        if (!strip_js_suffix(fd.cFileName, prof, sizeof prof)) continue;
        if (!local_path(cfg_path, sizeof cfg_path, config_dir, fd.cFileName)) continue;
        if (thcrap_config_is_chinese(cfg_path, prof) &&
            thcrap_try_config(config_dir, original, prof, launch)) {
            found = 1;
            break;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return found;
}

/* Resolve a Simplified Chinese launch route for `game`. Uses the verified Japanese original
   executable directly for thcrap so games.js overrides or vpatch wrappers cannot sidestep HFR. */
static int localized_launch(const char* dir, const char* ini, const struct GameIdentity* game,
                            const char* requested, struct LocalizedLaunch* launch) {
    char chinese[16], shortcut[96], original[MAX_PATH];
    if (!local_path(original, sizeof original, dir, game->executables[1])) return 0;
    if (game->id == 20 && (!requested || !_stricmp(requested, game->executables[1])) &&
        th20_steam_file(original)) return th20_steam_zh_hans(dir, launch);
    if (identify_file(original) != game) return 0;

    chinese_exe_name(game, chinese);
    char profile[MAX_PATH];
    int profile_state = read_thcrap_profile(ini, profile, sizeof profile);
    int use_kernel = !requested || !_stricmp(requested, chinese);

    if (use_kernel && (requested || profile_state == 0) &&
        local_path(launch->program, sizeof launch->program, dir, chinese) &&
        localization_kernel(launch->program)) {
        strcpy(launch->directory, dir);
        launch->arguments[0] = 0;
        launch->kind = "chinese-launcher";
        return 1;
    }
    if (profile_state < 0) return 0;
    char config_dir[MAX_PATH];
    if (!find_thcrap_layout(dir, ini, launch->directory, launch->program, config_dir))
        return 0;

    snprintf(shortcut, sizeof shortcut, "th%02u (" THCRAP_CHINESE_STACK ").exe", game->id);

    /* Explicit [launcher] thcrap_profile resolves directly without a shortcut marker. */
    if (profile_state > 0) {
        char prof_shortcut[MAX_PATH];
        int sn = snprintf(prof_shortcut, sizeof prof_shortcut, "th%02u (%s).exe", game->id, profile);
        int allowed = !requested ||
                      !_stricmp(requested, game->executables[1]) ||
                      profile_matches_request(requested, profile) ||
                      !_stricmp(requested, shortcut) ||
                      (sn > 0 && (size_t)sn < sizeof prof_shortcut && !_stricmp(requested, prof_shortcut));
        return allowed && thcrap_try_config(config_dir, original, profile, launch);
    }

    /* Explicit thXX (<profile>).exe shortcut marker requested via cn_exe or argv. */
    char marker[MAX_PATH], req_profile[MAX_PATH];
    if (requested && shortcut_profile_name(game, requested, req_profile, sizeof req_profile)) {
        return local_path(marker, sizeof marker, dir, requested) && file_exists(marker) &&
               thcrap_try_config(config_dir, original, req_profile, launch);
    }

    /* Explicit non-.exe profile name passed via cn_exe or argv (e.g. zh-hans or my_zh.js). */
    if (requested && !ends_with_ci(requested, ".exe") &&
        strip_js_suffix(requested, req_profile, sizeof req_profile)) {
        return thcrap_try_config(config_dir, original, req_profile, launch);
    }

    /* Automatic mode: standard shortcut -> any Chinese thXX (*).exe shortcut -> standard configs -> *.js scan. */
    if (!requested) {
        if (local_path(marker, sizeof marker, dir, shortcut) && file_exists(marker) &&
            thcrap_try_config(config_dir, original, THCRAP_CHINESE_STACK, launch))
            return 1;
        if (thcrap_find_dir_shortcut(dir, game, config_dir, original, launch))
            return 1;
        for (size_t i = 0; i < sizeof thcrap_std_profiles / sizeof *thcrap_std_profiles; ++i) {
            if (thcrap_try_config(config_dir, original, thcrap_std_profiles[i], launch))
                return 1;
        }
        return thcrap_scan_chinese_configs(config_dir, original, launch);
    }
    return 0;
}

/* Community standalone Chinese loader EXE explicitly requested via cn_exe or CLI:
   accept an existing .exe in the game dir (not a thcrap shortcut, not touhou_hfr*.exe,
   not an unverified original thXX.exe) alongside a verified or Steam-wrapped thXX.exe. */
static int standalone_chinese_loader(const char* dir, const char* requested,
                                     struct LocalizedLaunch* launch) {
    if (!requested || !ends_with_ci(requested, ".exe")) return 0;
    const char* base = path_basename(requested);
    if (!_strnicmp(base, "touhou_hfr", 10)) return 0;
    char full[MAX_PATH], tmp[MAX_PATH];
    if (!local_path(full, sizeof full, dir, requested) || !file_exists(full)) return 0;
    for (size_t g = 0; g < GAME_COUNT; ++g) {
        if (shortcut_profile_name(&game_identities[g], base, tmp, sizeof tmp)) return 0;
        if (!_stricmp(base, game_identities[g].executables[0]) ||
            !_stricmp(base, game_identities[g].executables[1])) return 0;
    }
    int has_game = 0;
    for (size_t g = 0; !has_game && g < GAME_COUNT; ++g) {
        for (int e = 1; !has_game && e >= 0; --e) {
            if (!local_path(tmp, sizeof tmp, dir, game_identities[g].executables[e])) continue;
            if (identify_file(tmp) == &game_identities[g] ||
                (g == GI_TH20 && e == 1 && th20_steam_file(tmp)) ||
                wrapped_file(tmp))
                has_game = 1;
        }
    }
    if (!has_game) return 0;
    strcpy(launch->program, full);
    strcpy(launch->directory, dir);
    launch->arguments[0] = 0;
    launch->kind = "standalone-chinese-launcher";
    return 1;
}

static int run_localized(const char* game_dir, const struct LocalizedLaunch* launch, int resolve) {
    if (resolve) {
        printf("%s\t%s\t%s\n",launch->kind,launch->program,launch->arguments);
        return 0;
    }
    char proxy[MAX_PATH], command[MAX_PATH * 3 + 70];
    if (!local_path(proxy,sizeof proxy,game_dir,"dinput8.dll") || !file_exists(proxy))
        die(LMSG(
            "The Chinese launchers load HFR through dinput8.dll. Put the HFR proxy next to the game executable.",
            "简体中文启动器需要通过 dinput8.dll 加载东方 HFR。\n\n"
            "请运行 install_cn.ps1（或双击 setup_cn.bat），或手动将 dinput8.dll、touhou_hfr.dll 与 touhou_hfr.ini "
            "放入游戏目录（与原版 thXX.exe 同级）。\n"
            "详细配置步骤请参阅 README_ZH.md。"));
    int cmd_n = snprintf(command,sizeof command,"\"%s\" %s",launch->program,launch->arguments);
    if (cmd_n < 0 || (size_t)cmd_n >= sizeof command)
        die(LMSG(
            "Simplified Chinese launcher command line is too long.",
            "简体中文启动器命令行过长，请缩短游戏目录或 [launcher] thcrap_dir 路径。"));
    SetEnvironmentVariableA("TOUHOU_HFR_LANG", "zh-CN");
    STARTUPINFOA si = {0};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi;
    if (!CreateProcessA(launch->program,command,NULL,NULL,FALSE,0,NULL,launch->directory,&si,&pi))
        die(LMSG(
            "Cannot start the Simplified Chinese launcher.",
            "无法启动简体中文游戏进程。\n\n"
            "请检查 thXXc.exe 或 [launcher] thcrap_dir / thcrap_profile 配置是否有效，并确认杀毒软件未拦截。\n"
            "也可运行 install_cn.ps1 重新配置，详见 README_ZH.md。"));
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}

static int run_x64(const char* dir,const char* exe) {
    char helper[MAX_PATH],command[MAX_PATH*2+8];
    if (!local_path(helper,sizeof helper,dir,"touhou_hfr64.exe") || GetFileAttributesA(helper)==INVALID_FILE_ATTRIBUTES)
        die(LMSG(
            "TH06 New Classic requires touhou_hfr64.exe and touhou_hfr64.dll next to this launcher. Build with build64.ps1.",
            "TH06 New Classic（64 位）需要与启动器同目录下的 touhou_hfr64.exe 和 touhou_hfr64.dll。\n\n"
            "也可直接使用 dxgi.dll + touhou_hfr64.dll 从 Steam 启动，详见 README_ZH.md。"));
    int cmd_n = snprintf(command,sizeof command,"\"%s\" \"%s\"",helper,exe);
    if (cmd_n < 0 || (size_t)cmd_n >= sizeof command)
        die(LMSG("x64 launcher helper command line is too long.", "64 位启动器辅助进程命令行过长。"));
    SetEnvironmentVariableA("TOUHOU_HFR_LANG", HFR_CHINESE_LAUNCHER ? "zh-CN" : "en");
    STARTUPINFOA si={0};si.cb=sizeof si;PROCESS_INFORMATION pi={0};
    if (!CreateProcessA(helper,command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,dir,&si,&pi))
        die(LMSG("Cannot start the x64 launcher helper.", "无法启动 64 位启动器辅助进程 touhou_hfr64.exe。"));
    WaitForSingleObject(pi.hProcess,INFINITE);
    DWORD code=1;GetExitCodeProcess(pi.hProcess,&code);
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return (int)code;
}
int main(int argc,char** argv) {
    /* Read-only diagnostic for scripts; no process is created. */
    if(argc==3 && !strcmp(argv[1],"--check"))
        return identify_file(argv[2]) || th20_steam_file(argv[2]) || fixed_identify_file(argv[2]) ? 0:2;
    resolve_only = argc > 1 && !strcmp(argv[1],"--resolve");
    char dir[MAX_PATH],exe[MAX_PATH],dll[MAX_PATH],ini[MAX_PATH],target[MAX_PATH]="";
    if(!GetModuleFileNameA(NULL,dir,sizeof dir) || strlen(dir)>=sizeof dir-1)
        die(LMSG("Launcher path is too long.", "启动器路径过长，请将游戏目录移至更短的路径。"));
    char* p=strrchr(dir,'\\');
    if(!p) die(LMSG("Cannot locate the launcher directory.", "无法定位启动器所在目录。"));
    *p=0;
    if(!local_path(ini,sizeof ini,dir,"touhou_hfr.ini") || !local_path(dll,sizeof dll,dir,"touhou_hfr.dll"))
        die(LMSG("Launcher path is too long.", "启动器目录路径过长。"));
    int common_ini=GetFileAttributesA(ini)!=INVALID_FILE_ATTRIBUTES;
    int first_arg = resolve_only ? 2 : 1;
    const char* exe_key = HFR_CHINESE_LAUNCHER ? "cn_exe" : "exe";
    if(argc>first_arg) {
        if(strlen(argv[first_arg])>=sizeof target)
            die(LMSG("Executable name is too long.", "指定的可执行文件名过长。"));
        strcpy(target,argv[first_arg]);
    }else { GetPrivateProfileStringA("launcher",exe_key,"",target,sizeof target,ini); ini_trim(target); }
    const struct GameIdentity* selected=NULL;
    int automatic = !target[0];
    if(automatic) {
        for(size_t g=0;g<GAME_COUNT;++g) {
            char cn_names[sizeof chinese_exe_suffixes / sizeof *chinese_exe_suffixes][32];
            const char* candidates[sizeof chinese_exe_suffixes / sizeof *chinese_exe_suffixes + 2];
            size_t count = 0;
            if (HFR_CHINESE_LAUNCHER) {
                for (size_t s = 0; s < sizeof chinese_exe_suffixes / sizeof *chinese_exe_suffixes; ++s) {
                    snprintf(cn_names[s], sizeof cn_names[s], "th%02u%s",
                             game_identities[g].id, chinese_exe_suffixes[s]);
                    candidates[count++] = cn_names[s];
                }
                candidates[count++] = game_identities[g].executables[1];
            } else {
                candidates[count++] = game_identities[g].executables[1];
                candidates[count++] = game_identities[g].executables[0];
            }
            for(size_t e=0;e<count;++e) {
                if(!local_path(exe,sizeof exe,dir,candidates[e]))continue;
                const struct GameIdentity* id=identify_file(exe);
                if (!id && HFR_CHINESE_LAUNCHER && g == GI_TH20 &&
                    !_stricmp(candidates[e], game_identities[g].executables[1]) && th20_steam_file(exe))
                    id = &game_identities[g];
                if(!id)continue;
                if(selected && selected!=id)die(LMSG(
                    "More than one supported game is present. Set [launcher] exe in touhou_hfr.ini or pass an executable name.",
                    "当前目录中检测到多个受支持的东方游戏。\n\n"
                    "请在 touhou_hfr.ini 的 [launcher] 中设置 cn_exe（或通过命令行指定启动文件名），详见 README_ZH.md。"));
                if(!selected){strcpy(target,candidates[e]);selected=id;}
            }
        }
        for (size_t f=0;f<FIXED_GAME_COUNT;++f) {
            if (!local_path(exe,sizeof exe,dir,fixed_games[f]->executable) || fixed_identify_file(exe) != fixed_games[f]) continue;
            if (target[0]) die(LMSG(
                "More than one supported game is present. Set [launcher] exe in touhou_hfr.ini or pass an executable name.",
                "当前目录中检测到多个受支持的东方游戏。\n\n"
                "请在 touhou_hfr.ini 的 [launcher] 中设置 cn_exe（或通过命令行指定启动文件名），详见 README_ZH.md。"));
            strcpy(target,fixed_games[f]->executable);
        }
        if(selected && !common_ini && selected->legacy_ini) {
            if(!local_path(ini,sizeof ini,dir,selected->legacy_ini))
                die(LMSG("Configuration path is too long.", "配置文件路径过长。"));
            char legacy[MAX_PATH];GetPrivateProfileStringA("launcher",exe_key,"",legacy,sizeof legacy,ini);
            ini_trim(legacy);
            if(legacy[0]){strcpy(target,legacy);automatic=0;}
        }
    }
    int have_path = target[0] && local_path(exe,sizeof exe,dir,target);
    if (have_path && fixed_identify_file(exe)) {
        if (resolve_only) { printf("native-x64\t%s\n",exe); return 0; }
        return run_x64(dir,exe);
    }
    const struct GameIdentity* direct = have_path ? identify_file(exe) : NULL;
    char explicit_prof[MAX_PATH];
    int explicit_prof_state = HFR_CHINESE_LAUNCHER ? read_thcrap_profile(ini, explicit_prof, sizeof explicit_prof) : 0;
    int allow_direct_cn = direct && (!automatic || (is_chinese_named_exe(direct, target) && explicit_prof_state == 0));
    if (HFR_CHINESE_LAUNCHER && !allow_direct_cn) {
        struct LocalizedLaunch launch;
        if (automatic && selected) {
            if (localized_launch(dir,ini,selected,NULL,&launch)) return run_localized(dir,&launch,resolve_only);
        } else if (!automatic && have_path) {
            for (size_t g=0;g<GAME_COUNT;++g) {
                if (localized_launch(dir,ini,&game_identities[g],target,&launch))
                    return run_localized(dir,&launch,resolve_only);
            }
            if (standalone_chinese_loader(dir, target, &launch))
                return run_localized(dir, &launch, resolve_only);
        }
        if (resolve_only) return 2;
        if ((automatic && selected == &game_identities[GI_TH20]) ||
            (!automatic && have_path && !_stricmp(target,"th20.exe") && th20_steam_file(exe)))
            die("未找到东方锦上京（TH20）简体中文汉化文件或 Steam 客户端。\n\n"
                "请运行 install_cn.ps1 -Th20Archive <汉化包.zip>（或 tools/prepare_th20_zh_hans.py）准备 "
                "th20_hfr_zh-hans 目录，并确认已安装 Steam 与 dinput8.dll；\n"
                "若直接玩 Steam 官方版，请放好 dinput8.dll、touhou_hfr.dll、touhou_hfr.ini（language=zh-cn）并直接从 Steam 启动。\n"
                "详细步骤请参阅 README_ZH.md。");
        {
            char candidate[MAX_PATH];
            int wrapped = target[0] && local_path(candidate, sizeof candidate, dir, target) && wrapped_file(candidate);
            for (size_t g = 0; !wrapped && g < GAME_COUNT; ++g)
                for (int e = 0; !wrapped && e < 2; ++e)
                    if (local_path(candidate, sizeof candidate, dir, game_identities[g].executables[e]))
                        wrapped = wrapped_file(candidate);
            if (wrapped)
                die("检测到 Steam 加密（DRM）版游戏可执行文件，其代码在启动前处于加密状态，启动器无法直接校验或启动。\n\n"
                    "请直接从 Steam 启动游戏：只要游戏目录中放有 dinput8.dll、touhou_hfr.dll 与 touhou_hfr.ini"
                    "（设置 [video] language=zh-cn），东方 HFR 与简体中文 F11 菜单就会自动生效。\n"
                    "也可运行 install_cn.ps1 -LaunchMode official 完成配置，详见 README_ZH.md。");
        }
        if (explicit_prof_state != 0) {
            char msg[1024];
            snprintf(msg, sizeof msg,
                "未找到指定的 thcrap 简体中文配置（[launcher] thcrap_profile=%s）。\n\n"
                "请检查：\n"
                "1. 游戏目录中存在未修改的原版 thXX.exe 以及 dinput8.dll；\n"
                "2. [launcher] thcrap_dir 指向包含 thcrap_loader.exe 与 config\\ 的 thcrap 目录（留空将自动探测 .\\thcrap / ..\\thcrap / ..\\..\\thcrap）；\n"
                "3. <thcrap>\\config\\ 下存在对应的 .js 配置文件；\n"
                "4. 若使用独立汉化（thXXc.exe 或自定义启动器）或官方中文版，请留空 thcrap_profile 并按需设置 cn_exe。\n\n"
                "也可运行 install_cn.ps1 自动配置，详见 README_ZH.md。",
                explicit_prof_state > 0 ? explicit_prof : "(无效名称)");
            die(msg);
        }
        die("未找到可用的简体中文启动方式。\n\n"
            "请按你的汉化类型确认配置：\n"
            "1. thcrap 汉化（TH07–TH18）：保留原版 thXX.exe 与 dinput8.dll，在 [launcher] 设置相对路径 thcrap_dir（及可选 thcrap_profile）；\n"
            "2. 独立汉化：放入 thXXc.exe / thXX_chs.exe 等，或在 [launcher] 设置 cn_exe=<独立汉化启动器或 thXX.exe>；\n"
            "3. 官方汉化 / 多语言版：TH06NC（64 位）直接支持；其他非加密直启版可设置 cn_exe=thXX.exe；Steam 加密版请放好 dinput8.dll 并从 Steam 启动；\n"
            "4. 也可运行 install_cn.ps1（或双击 setup_cn.bat）一键检测并配置。\n\n"
            "详细配置步骤请参阅 README_ZH.md。");
    }
    if (resolve_only) {
        if (!direct) return 2;
        printf("native-x86\t%s\n",exe);
        return 0;
    }
    if(!direct) {
        /* A wrapped executable is not a failure to support the game -- it is a build this
           launcher cannot verify or start, because its code is encrypted until its own
           start-up code has run and because starting it outside Steam is Steam's business,
           not ours. The patch installs itself perfectly well there through dinput8.dll. */
        char candidate[MAX_PATH];int wrapped=target[0] && local_path(candidate,sizeof candidate,dir,target) && wrapped_file(candidate);
        for(size_t g=0;!wrapped && g<GAME_COUNT;++g)for(int e=0;!wrapped && e<2;++e)
            if(local_path(candidate,sizeof candidate,dir,game_identities[g].executables[e]))
                wrapped=wrapped_file(candidate);
        if(wrapped)
            die("This looks like a Steam copy of the game. Its code is encrypted until the game "
                "itself starts, so this launcher cannot check it or start it.\n\n"
                "Start the game from Steam instead. With dinput8.dll, touhou_hfr.dll and "
                "touhou_hfr.ini in the game's folder, the patch installs itself on any launch -- "
                "the launcher is not needed.");
        char message[1024] = "No supported executable found. This build recognizes:";
        for (size_t g = 0; g < GAME_COUNT; ++g) {
            size_t used = strlen(message);
            snprintf(message + used, sizeof message - used, "\n%s", game_identities[g].name);
        }
        for (size_t g = 0; g < FIXED_GAME_COUNT; ++g) {
            size_t used = strlen(message);
            snprintf(message + used, sizeof message - used, "\n%s", fixed_games[g]->name);
        }
        size_t used = strlen(message);
        snprintf(message + used, sizeof message - used, "\n\nAn unrecognized or modified executable is not accepted. See the README for each game's available features.");
        die(message);
    }
    if(GetFileAttributesA(dll)==INVALID_FILE_ATTRIBUTES)
        die(LMSG(
            "touhou_hfr.dll is missing next to the launcher.",
            "启动器同目录下缺少 touhou_hfr.dll。\n\n请运行 install_cn.ps1 重新安装，详见 README_ZH.md。"));
    SetEnvironmentVariableA("TOUHOU_HFR_LANG", HFR_CHINESE_LAUNCHER ? "zh-CN" : "en");
    STARTUPINFOA si={0};si.cb=sizeof si;PROCESS_INFORMATION pi;
    char cmd[MAX_PATH+4];snprintf(cmd,sizeof cmd,"\"%s\"",exe);
    if(!CreateProcessA(exe,cmd,NULL,NULL,FALSE,CREATE_SUSPENDED,NULL,dir,&si,&pi))
        die(LMSG("CreateProcess failed.", "无法创建游戏进程（CreateProcess 失败）。"));
    SIZE_T len=strlen(dll)+1;
    void* rem=VirtualAllocEx(pi.hProcess,NULL,len,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    if(!rem || !WriteProcessMemory(pi.hProcess,rem,dll,len,NULL)){
        TerminateProcess(pi.hProcess,1);
        die(LMSG("Cannot write the DLL path into the game process.", "无法将 touhou_hfr.dll 路径写入游戏进程。"));
    }
    HANDLE thread=CreateRemoteThread(pi.hProcess,NULL,0,(LPTHREAD_START_ROUTINE)GetProcAddress(GetModuleHandleA("kernel32.dll"),"LoadLibraryA"),rem,0,NULL);
    if(!thread){
        TerminateProcess(pi.hProcess,1);
        die(LMSG("Cannot create the DLL loader thread.", "无法创建 DLL 加载线程。"));
    }
    if(WaitForSingleObject(thread,10000)!=WAIT_OBJECT_0){
        TerminateProcess(pi.hProcess,1);
        die(LMSG("Timed out loading Touhou HFR; the suspended game was stopped.", "加载 touhou_hfr.dll 超时，已终止挂起的游戏进程。"));
    }
    DWORD loaded=0;GetExitCodeThread(thread,&loaded);CloseHandle(thread);
    VirtualFreeEx(pi.hProcess,rem,0,MEM_RELEASE);
    if(!loaded){
        TerminateProcess(pi.hProcess,1);
        die(LMSG("Touhou HFR failed to load into the game.", "touhou_hfr.dll 未能成功加载到游戏进程，请查看 touhou_hfr.log 与 README_ZH.md。"));
    }
    ResumeThread(pi.hThread);CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return 0;
}
