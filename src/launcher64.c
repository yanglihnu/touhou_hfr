/* Architecture helper for the common launcher. Explicit DLL initialization runs
   outside DllMain while the game's main thread is still suspended. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "fixed_identity.h"
static int identify(const char* path) {
    return fixed_identify_file(path)!=NULL;
}
static int fail(const char* message) {
    fprintf(stderr,"%s (Windows error %lu)\n",message,GetLastError());
    if (!GetEnvironmentVariableA("HFR_TEST_MODE",NULL,0))
        MessageBoxA(NULL,message,"Touhou HFR x64",MB_ICONERROR);
    return 1;
}
static uintptr_t remote_module(DWORD pid,const char* name) {
    HANDLE snap=INVALID_HANDLE_VALUE;
    for (unsigned i=0;i<100;++i) {
        snap=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);
        if (snap!=INVALID_HANDLE_VALUE || GetLastError()!=ERROR_BAD_LENGTH) break;
        Sleep(1);
    }
    if (snap==INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32 m={0};m.dwSize=sizeof m;uintptr_t address=0;
    if (Module32First(snap,&m)) do {
        if (!_stricmp(m.szModule,name)) {address=(uintptr_t)m.modBaseAddr;break;}
    } while (Module32Next(snap,&m));
    CloseHandle(snap);return address;
}
static int remote_call(HANDLE process,uintptr_t fn,void* param,DWORD* result) {
    HANDLE t=CreateRemoteThread(process,NULL,0,(LPTHREAD_START_ROUTINE)fn,param,0,NULL);
    if (!t) return 0;
    int ok=WaitForSingleObject(t,15000)==WAIT_OBJECT_0 && GetExitCodeThread(t,result);
    CloseHandle(t);return ok;
}
/* Steam sets these for a process it launches, and a child inherits them. Their presence is
   how we know Steam started us, which decides two things: the game's own
   SteamAPI_RestartAppIfNecessary will return false (so it will not exit and ask Steam to
   relaunch it, throwing our injection away), and we should stay alive until it closes, or
   Steam stops counting the session. This is the `%command%` launch-option path; the dxgi
   proxy is the one that needs no configuration at all. */
static int launched_by_steam(void) {
    return GetEnvironmentVariableA("SteamAppId",NULL,0)!=0 ||
           GetEnvironmentVariableA("SteamGameId",NULL,0)!=0;
}
/* Append a single Windows command-line argument using standard CreateProcess quoting rules. */
static int append_quoted_arg(char* dst,size_t cap,int* used,const char* arg) {
    int need_quote = !*arg || strpbrk(arg," \t\"")!=NULL;
    if (*used+1>=(int)cap) return 0;
    dst[(*used)++]=' ';
    if (!need_quote) {
        size_t len=strlen(arg);
        if ((size_t)*used+len>=cap) return 0;
        memcpy(dst+*used,arg,len); *used+=(int)len; dst[*used]=0;
        return 1;
    }
    if (*used+1>=(int)cap) return 0;
    dst[(*used)++]='"';
    size_t slashes=0;
    for (const char* p=arg; *p; ++p) {
        if (*p=='\\') { ++slashes; continue; }
        if (*p=='"') {
            size_t add=slashes*2+2;
            if ((size_t)*used+add>=cap) return 0;
            memset(dst+*used,'\\',slashes*2+1); *used+=(int)(slashes*2+1);
            dst[(*used)++]='"'; slashes=0;
        } else {
            size_t add=slashes+1;
            if ((size_t)*used+add>=cap) return 0;
            if (slashes) { memset(dst+*used,'\\',slashes); *used+=(int)slashes; slashes=0; }
            dst[(*used)++]=*p;
        }
    }
    size_t tail=slashes*2+1;
    if ((size_t)*used+tail>=cap) return 0;
    if (slashes) { memset(dst+*used,'\\',slashes*2); *used+=(int)(slashes*2); }
    dst[(*used)++]='"'; dst[*used]=0;
    return 1;
}
int main(int argc,char** argv) {
    if (argc==3 && !strcmp(argv[1],"--check")) return identify(argv[2])?0:2;
    char dir[MAX_PATH],exe[MAX_PATH],dll[MAX_PATH],command[4096];
    if (!GetModuleFileNameA(NULL,dir,sizeof dir) || strlen(dir)>MAX_PATH-32) return fail("Launcher path is too long.");
    char* slash=strrchr(dir,'\\');if (!slash) return 1;*slash=0;
    snprintf(dll,sizeof dll,"%s\\touhou_hfr64.dll",dir);
    const struct FixedGame* matched=NULL;
    if (argc>1) {
        DWORD length=GetFullPathNameA(argv[1],sizeof exe,exe,NULL);
        if (!length || length>=sizeof exe) return fail("Cannot resolve the game path, or the path is too long.");
        matched=fixed_identify_file(exe);
    } else {
        exe[0]=0;
        for (size_t i=0;i<FIXED_GAME_COUNT;++i) {
            char candidate[MAX_PATH];
            int cw=snprintf(candidate,sizeof candidate,"%s\\%s",dir,fixed_games[i]->executable);
            if (cw<0 || cw>=(int)sizeof candidate) continue;
            if (fixed_identify_file(candidate)!=fixed_games[i]) continue;
            if (exe[0]) return fail("More than one x64 game is present. Pass an executable path.");
            strcpy(exe,candidate);
            matched=fixed_games[i];
        }
    }
    if (!matched) return fail("This executable is not the verified TH06 New Classic build. No game process was started.");
    HMODULE local=LoadLibraryExA(dll,NULL,DONT_RESOLVE_DLL_REFERENCES);
    if (!local) return fail("touhou_hfr64.dll is missing or invalid.");
    FARPROC entry=GetProcAddress(local,"hfr_start");
    uintptr_t entry_rva=(uintptr_t)entry-(uintptr_t)local;
    FreeLibrary(local);
    if (!entry) return fail("The x64 runtime has no initialization entry point.");
    char working[MAX_PATH];strcpy(working,exe);slash=strrchr(working,'\\');if (!slash) return 1;*slash=0;
    /* Anything after the executable is the game's own command line and is passed straight
       through. Steam's `%command%` expands to the executable followed by whatever arguments
       the app is configured with, so this is what makes the launcher usable as a wrapper. */
    int used=snprintf(command,sizeof command,"\"%s\"",exe);
    if (used<0 || used>=(int)sizeof command) return fail("The game's command line is too long.");
    for (int i=2;i<argc;++i) {
        if (!append_quoted_arg(command,sizeof command,&used,argv[i]))
            return fail("The game's command line is too long.");
    }
    /* Pass NULL environment so any inherited TOUHOU_HFR_LANG from the caller stays intact. */
    STARTUPINFOA si={0};si.cb=sizeof si;PROCESS_INFORMATION pi={0};
    if (!CreateProcessA(exe,command,NULL,NULL,FALSE,CREATE_SUSPENDED,NULL,working,&si,&pi)) return fail("Cannot start the game.");
    const char* error=NULL;DWORD result=0;
    void* remote=VirtualAllocEx(pi.hProcess,NULL,strlen(dll)+1,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    HMODULE kernel=GetModuleHandleA("kernel32.dll");
    uintptr_t load_rva=(uintptr_t)GetProcAddress(kernel,"LoadLibraryA")-(uintptr_t)kernel;
    uintptr_t remote_kernel=remote_module(pi.dwProcessId,"kernel32.dll");
    /* kernel32 is not loaded until the suspended process initializes its loader.
       System DLLs share their ASLR mapping within this same-architecture session. */
    uintptr_t load=remote_kernel ? remote_kernel+load_rva : (uintptr_t)GetProcAddress(kernel,"LoadLibraryA");
    if (!remote || !WriteProcessMemory(pi.hProcess,remote,dll,strlen(dll)+1,NULL) ||
        !remote_call(pi.hProcess,load,remote,&result) || !result)
        error="Could not load the runtime; the suspended game was stopped.";
    uintptr_t loaded=error?0:remote_module(pi.dwProcessId,"touhou_hfr64.dll");
    fprintf(stdout,"Loader result=%08lx module=%p\n",result,(void*)loaded);fflush(stdout);
    if (!error && (!loaded || !remote_call(pi.hProcess,loaded+entry_rva,NULL,&result) || result!=1))
        error="Runtime initialization failed. See touhou_hfr.log. The suspended game was stopped.";
    if (error) TerminateProcess(pi.hProcess,1);
    else {ResumeThread(pi.hThread);printf("Started pid=%lu\n",pi.dwProcessId);}
    if (remote) VirtualFreeEx(pi.hProcess,remote,0,MEM_RELEASE);
    /* Under Steam this process stands in for the game, so it has to outlive it. Started any
       other way it would only leave a console window open for the whole session. */
    if (!error && launched_by_steam() && !GetEnvironmentVariableA("HFR_TEST_MODE",NULL,0))
        WaitForSingleObject(pi.hProcess,INFINITE);
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
    return error?fail(error):0;
}

