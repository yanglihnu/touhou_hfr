/* Native x86 regression harness. Maps a local game image as inert test data;
   never starts the game or invokes its imports. The linker reserves .fixture
   at 0x400000 so Windows cannot place the test process's heap/stack there. */
#define HFR_NO_UI
#include "../src/hfr.c"
#include <assert.h>
#include "test_replay.h"
#include "test_runner.h"
#include "test_speed.h"
#include "test_scaler.h"
#include "test_fixed_quad.h"
static uint8_t test_fixture[0x1600000] __attribute__((section(".fixture")));


/* The scheduler is game-independent, but recompute_rate now asks the profile whether anything
   can be sub-stepped at all -- correctly, since a rate above 60 is meaningless otherwise. So
   give it a profile that says yes, and test the scheduler rather than the profile. */
static const struct node_class test_schedule_classes[] = {{0x1000, MODE_SUB, "Fake"}};
static void test_schedule(void) {
    const struct GameProfile* schedule_real = g_game;
    struct GameProfile schedule_game = *schedule_real;
    schedule_game.classes = test_schedule_classes; schedule_game.class_count = 1;
    g_game = &schedule_game;
    cfg.substep=1;
    for (int rate=60;rate<=1000;++rate) {
        set_logic_rate(rate);
        unsigned major=0, units=0;
        for(int i=0;i<rate*10;++i) {
            advance_tick(); major+=g_major; units+=(unsigned)(g_dt*256);
            assert(g_dt>0 && g_dt<=1);
        }
        assert(major==600 && units==600*256);
    }
    const int rates[]={60,120,144,165,240,360,1000};
    for(size_t a=0;a<sizeof rates/sizeof *rates;++a)
        for(size_t b=0;b<sizeof rates/sizeof *rates;++b) {
            g_refresh=rates[a];set_logic_rate(rates[b]);
            unsigned ticks=0;
            for(int i=0;i<g_refresh;++i)ticks+=ticks_for_slot();
            assert(ticks==(unsigned)g_logic_rate);
        }
    cfg.substep=0;recompute_rate(360);
    assert(g_logic_rate==60 && g_refresh==360);
    cfg.substep=1;set_logic_rate(144);advance_tick();
    unsigned first=g_last_units;advance_tick();advance_tick();schedule_reset_here();
    assert(g_last_units==first && g_units_total==first && g_phase==0);
    g_replay_playing=1;g_replay_rate=144;
    advance_tick();unsigned tick=g_tick,acc=g_units_acc;
    recompute_rate(360);
    assert(g_logic_rate==144 && g_tick==tick && g_units_acc==acc);
    g_replay_playing=0;g_replay_rate=0;
    /* Game speed: a second of presentation runs speed% of a second's ticks, and the ticks are
       the same ones -- the slicing does not depend on how fast they are shown. */
    const int speeds[]={25,50,75,100,150,200,300,400,800};
    for(size_t k=0;k<sizeof speeds/sizeof *speeds;++k)
        for(size_t a=0;a<sizeof rates/sizeof *rates;++a) {
            g_refresh=rates[a];set_logic_rate(rates[a]);set_game_speed(speeds[k]);
            unsigned ticks=0;
            for(int i=0;i<g_refresh*4;++i)ticks+=ticks_for_slot();
            assert(ticks==(unsigned)(g_logic_rate*4*speeds[k]/100));
        }
    set_game_speed(100);
    {   /* the slicing of frame f is a function of f alone: walking there tick by tick and
           jumping there with schedule_to_frame agree, for every frame of the period, and
           schedule_to_frame preserves g_tick so the next advance_tick never misfires as tick 0 */
        set_logic_rate(144);schedule_reset_here();g_tick=1;   /* g_tick 0 would make the next tick a frame tick */
        for(unsigned f=1;f<200;++f) {
            do advance_tick(); while(!g_major);
            unsigned acc=g_units_acc,total=g_units_total,prev=g_prev_frame,saved_tick=g_tick; float dt=g_dt; double phase=g_phase;
            schedule_to_frame(f);
            assert(g_units_acc==acc && g_units_total==total && g_prev_frame==prev && g_dt==dt && g_phase==phase && g_major && g_tick==saved_tick);
        }
    }
    g_game = schedule_real;
    puts("PASS: scheduler at every integer rate 60..1000, cross-rate presentation, stage reset, stock mode, game speed, frame-canonical slicing");
}
static void test_replay_parser(void) {
    uint8_t chunk[40]={0};memcpy(chunk+12,"HFRI",4);
    uint16_t ver=1,rate=360;memcpy(chunk+16,&ver,2);memcpy(chunk+18,&rate,2);
    chunk[20]=1;chunk[24]=1;chunk[28]=5;chunk[32]=2;
    chunk[36]=3;chunk[37]=2;chunk[38]=17;chunk[39]=3;
    replay_parse_input_chunk(chunk,sizeof chunk);
    assert(g_play[1].n==5 && g_play[1].d[0]==3 && g_play[1].d[4]==17);
    chunk[32]=0xff;chunk[33]=0xff;chunk[34]=0xff;chunk[35]=0xff;
    replay_parse_input_chunk(chunk,sizeof chunk);assert(g_play[1].n==0);
    memset(chunk+32,0,4);chunk[32]=2;chunk[39]=4;
    replay_parse_input_chunk(chunk,sizeof chunk);assert(g_play[1].n==0);
    chunk[39]=3;chunk[36]=255;
    replay_parse_input_chunk(chunk,sizeof chunk);assert(g_play[1].n==0);
    puts("PASS: replay RLE decoding and malformed lengths/runs/input bits");
}
static void dump(const char* prefix,const char* suffix,const void* data,size_t n) {
    char name[MAX_PATH];snprintf(name,sizeof name,"%s%s",prefix,suffix);
    FILE*f=fopen(name,"wb");assert(f);assert(fwrite(data,1,n,f)==n);fclose(f);
}

/* The loader's import resolution, for the fixture. Libraries that are not present are left
   alone: the runtime already copes with an import it cannot reach. */
static void resolve_fixture_imports(uint8_t* base) {
    IMAGE_NT_HEADERS* nt=(void*)(base+((IMAGE_DOS_HEADER*)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return;
    for (IMAGE_IMPORT_DESCRIPTOR* imp=(void*)(base+dir.VirtualAddress); imp->Name; ++imp) {
        const char* dll=(const char*)(base+imp->Name);
        HMODULE mod=LoadLibraryA(dll);
        if (!mod || !imp->OriginalFirstThunk) continue;
        IMAGE_THUNK_DATA* t=(void*)(base+imp->FirstThunk);
        IMAGE_THUNK_DATA* o=(void*)(base+imp->OriginalFirstThunk);
        for (; o->u1.AddressOfData; ++t,++o) {
            FARPROC p = (o->u1.Ordinal & IMAGE_ORDINAL_FLAG)
                ? GetProcAddress(mod,(LPCSTR)(o->u1.Ordinal & 0xffff))
                : GetProcAddress(mod,(const char*)((IMAGE_IMPORT_BY_NAME*)(base+o->u1.AddressOfData))->Name);
            if (p) t->u1.Function=(uintptr_t)p;
        }
    }
}

/* ------------------------------------------------- surviving another patch's import detour
 * A translation patch that injects after this one -- thcrap stops the game's thread at the
 * executable's entry point, which is after the loader has run this DLL's DllMain -- rewrites
 * the same import table, matching by name and chaining to GetProcAddress rather than to the
 * pointer it replaced. This patch is then not called again, silently.
 *
 * What has to hold is that taking the import back afterwards puts the other patch *inside*
 * this one rather than throwing it away, so both still run; and that this patch never does to
 * anyone else what was done to it. Both are checked here against thcrap's actual algorithm,
 * reproduced on the fixture's own import table. */
static IDirect3D9* __stdcall other_patch_d3d9(UINT sdk) { (void)sdk; return NULL; }
static void* thcrap_style_detour(const char* dll, const char* func, void* theirs) {
    /* Their chain pointer, the way thcrap builds it: the library's own export, never the
       pointer they are replacing. */
    void* chain=(void*)GetProcAddress(GetModuleHandleA(dll),func);
    void** slot=iat_slot(dll,func);
    assert(slot);
    assert(iat_write(slot,theirs));   /* overwritten unconditionally, matched by name */
    return chain;
}
/* Calls into the game keep their calling convention. Each probe answers with where its argument
   arrived, so a call compiled with the wrong convention -- which is what GCC made of two calls
   through one pointer differing only in the convention attribute -- is an assertion here rather
   than a crash on TH14's first frame. */
extern int probe_ecx(void), probe_stack(void), probe_ecx_stack(void);
__asm__(".intel_syntax noprefix\n"
        ".globl _probe_ecx\n_probe_ecx:\n  mov eax, ecx\n  ret\n"
        ".globl _probe_stack\n_probe_stack:\n  mov eax, [esp+4]\n  ret 4\n"
        ".globl _probe_ecx_stack\n_probe_ecx_stack:\n  mov eax, ecx\n  xor eax, [esp+4]\n  ret 4\n"
        ".att_syntax\n");
static void test_calling_conventions(void) {
    const struct GameProfile* real = g_game; struct GameProfile game = {0};
    g_game = &game;
    game.addr.frame_fn = (uintptr_t)probe_ecx; game.frame_ctx_ecx = 1;
    assert(frame_call_original((void*)0x1234567) == 0x1234567);
    game.addr.frame_fn = (uintptr_t)probe_stack; game.frame_ctx_ecx = 0;
    assert(frame_call_original((void*)0x7654321) == 0x7654321);
    assert(call_this0((uintptr_t)probe_ecx, (void*)0x1111) == 0x1111);
    assert(call_this1((uintptr_t)probe_ecx_stack, (void*)0x1100, (void*)0x0011) == 0x1111);
    g_game = real;
    puts("PASS: stdcall and ECX calls into the game keep their conventions");
}
static void test_import_redirection(void) {
    /* The Direct3D factory the game imports: Direct3DCreate9, or Direct3DCreate8 for an engine
       that reaches Direct3D 9 through the bridge. Same slot discipline either way. */
    const char* dll = g_game->d3d8 ? "d3d8.dll" : "d3d9.dll";
    const char* func = g_game->d3d8 ? "Direct3DCreate8" : "Direct3DCreate9";
    void* ours = g_game->d3d8 ? (void*)hook_Direct3DCreate8 : (void*)hook_Direct3DCreate9;
    void** orig = g_game->d3d8 ? (void**)&orig_Direct3DCreate8 : (void**)&orig_Direct3DCreate9;
    void** slot=iat_slot(dll,func);
    assert(slot && *slot==ours);                                 /* the import was taken */
    assert(*orig && *orig!=ours);

    /* They take it, and this patch is out of the call path entirely. */
    void* theirs_chain=thcrap_style_detour(dll,func,(void*)other_patch_d3d9);
    assert(*slot==(void*)other_patch_d3d9);
    assert(theirs_chain!=ours);

    /* Taking it back must not repeat their mistake: they have to end up as what this patch
       calls, not as something discarded. */
    assert(reassert_imports()>=1);
    assert(*slot==ours);                                         /* ours again */
    assert(*orig==(void*)other_patch_d3d9);                      /* and they are next */

    /* Idempotent: nothing to take back when nothing has changed hands. */
    assert(reassert_imports()==0);
    assert(*orig==(void*)other_patch_d3d9);

    /* Nothing outside the game's own import table is touched. The process's view of these
       libraries -- which is what every other module in it resolves, overlays included -- has
       to be exactly what it was; redirecting an export instead was tried, and it crashed the
       game under the Steam overlay. */
    struct { const char* dll; const char* func; void* hook; } exports[] = {
        {"d3d9.dll","Direct3DCreate9",(void*)hook_Direct3DCreate9},
        {"winmm.dll","joyGetPosEx",(void*)hook_joyGetPosEx},
        {"user32.dll","ShowCursor",(void*)hook_ShowCursor},
    };
    for (size_t i=0;i<sizeof exports/sizeof *exports;++i) {
        HMODULE m=GetModuleHandleA(exports[i].dll);
        if (m) assert((void*)GetProcAddress(m,exports[i].func)!=exports[i].hook);
    }
    puts("PASS: an import taken by another patch is taken back with that patch chained to,\n"
         "      and no library's exports are altered for the rest of the process");
}

/* The menu's typing is kept from the game's keyboard (ui/typing_block.h): every key reads up
   while typing, and a key down then stays up until the game has seen it released. */
static void test_typing_block(void) {
    struct typing_block t; memset(&t, 0, sizeof t);
    assert(typing_block_key(&t, 0, 0x0d, 1) == 1);     /* not typing: as it is */
    assert(typing_block_key(&t, 1, 0x0d, 1) == 0);     /* typing: nothing */
    assert(typing_block_key(&t, 1, 0x41, 0) == 0);
    assert(typing_block_key(&t, 0, 0x0d, 1) == 0);     /* the Enter that confirmed it, still held */
    assert(typing_block_key(&t, 0, 0x0d, 1) == 0);
    assert(typing_block_key(&t, 0, 0x0d, 0) == 0);     /* let go */
    assert(typing_block_key(&t, 0, 0x0d, 1) == 1);     /* the next press is a press */
    assert(typing_block_key(&t, 0, 0x41, 0) == 0);     /* a key up at the end of typing is free */
    assert(typing_block_key(&t, 0, 0x41, 1) == 1);     /* from the next read on */
    /* A key never pressed while typing must not be marked held_back or swallow its first press after typing ends. */
    assert(typing_block_key(&t, 1, 0x42, 0) == 0);
    assert(typing_block_key(&t, 0, 0x42, 1) == 1);
    unsigned char keys[256]; memset(keys, 0, sizeof keys); keys[0x0d] = 0x81; keys[0x14] = 0x01;
    memset(&t, 0, sizeof t); t.held_back[0x0d] = 1;
    typing_block_state(&t, keys, 0);                   /* HFR_NO_UI: the menu types nothing */
    assert(keys[0x0d] == 0x01 && keys[0x14] == 0x01);  /* the down bit goes, the toggle bit stays */
    printf("PASS: typing into the menu is kept from the game, and a held key until it is let go\n");
}

static void test_th07_motion(void) {
    int refresh = g_refresh, logic = g_logic_rate, speed = g_speed_pct, skip = g_skip_update;
    unsigned acc = g_lacc;
    static const int rates[] = {120, 144, 160, 165, 240, 320, 360};
    g_logic_rate = 60;
    g_speed_pct = 100;
    for (unsigned i = 0; i < sizeof rates / sizeof *rates; ++i) {
        g_refresh = rates[i];
        g_lacc = 0;
        unsigned completed = 0;
        for (int slot = 0; slot < g_refresh; ++slot) {
            int ticks = ticks_for_slot();
            g_skip_update = !ticks;
            double at = completed + th07_motion_fraction();
            assert(fabs(at - slot * 60.0 / g_refresh) < 1e-5);
            completed += (unsigned)ticks;
        }
        assert(completed == 60);
    }
    g_refresh = refresh;
    g_logic_rate = logic;
    g_speed_pct = speed;
    g_skip_update = skip;
    g_lacc = acc;

    uint8_t* marker = (uint8_t*)TH07_EFFECTS;
    uintptr_t callback = *(uintptr_t*)(marker + 0x2c8);
    uint8_t live = marker[0x2cc];
    *(uintptr_t*)(marker + 0x2c8) = TH07_FOCUS_EFFECT_UPDATE;
    marker[0x2cc] = 1;
    assert(th07_player_quad(TH07_PLAYER) && th07_player_quad(marker));
    marker[0x2cc] = 0;
    assert(!th07_player_quad(marker));
    marker[0x2cc] = live;
    *(uintptr_t*)(marker + 0x2c8) = callback;

    struct Th07Vertex saved[4];
    memcpy(saved, TH07_QUAD_VERTICES, sizeof saved);
    int smooth = th07_smooth_playfield;
    th07_smooth_playfield = 1;
    TH07_QUAD_VERTICES[0].position[0] = 81.25f;
    TH07_QUAD_VERTICES[0].position[1] = 112.75f;
    assert(th07_subpixel_quad(TH07_BULLETS));
    assert(TH07_QUAD_VERTICES[0].position[0] == 80.75f);
    assert(TH07_QUAD_VERTICES[0].position[1] == 112.25f);
    assert(!th07_subpixel_quad(TH07_STAGE));
    th07_smooth_playfield = smooth;
    memcpy(TH07_QUAD_VERTICES, saved, sizeof saved);

    /* R9: TH07 3D camera respects cfg.predict and recomputes unit direction & orthogonal right. */
    {
        struct Th07View saved_view, saved_prev = th07_view_previous, saved_cur = th07_view_current, stock;
        int saved_valid = th07_view_valid, saved_predict = cfg.predict, saved_interp = cfg.enemy_interp;
        int saved_refresh = g_refresh, saved_speed = g_speed_pct;
        float saved_alpha = th07_alpha;
        const void* saved_stage_data = TH07_STAGE_DATA;
        uint32_t saved_flags = *(uint32_t*)0x62f648;
        uint8_t saved_pause = *(uint8_t*)0x62627c;
        th07_read_view(&saved_view);

        *(const void**)(TH07_STAGE + 0x49c) = (const void*)1;
        *(uint32_t*)0x62f648 = 4;
        *(uint8_t*)0x62627c = 0;
        cfg.enemy_interp = 1; g_refresh = 120; g_speed_pct = 100; th07_alpha = 0.5f;

        struct Th07View v0 = {{0}, {0}}, v1 = {{0}, {0}};
        v0.scroll[1] = 10.0f; v1.scroll[1] = 20.0f;
        v0.camera[0] = 0.0f; v0.camera[3] = 0.0f; v0.camera[5] = 1.0f; v0.camera[7] = 1.0f;
        v0.camera[9] = 0.0f; v0.camera[11] = 1.0f; v0.camera[15] = 0.52f;
        v1.camera[0] = 4.0f; v1.camera[3] = 0.2f; v1.camera[5] = 0.9797959f; v1.camera[7] = 1.0f;
        v1.camera[9] = 0.2f; v1.camera[11] = 0.9797959f; v1.camera[15] = 0.54f;

        th07_write_view(&v0); th07_capture_view(0);
        th07_write_view(&v1); th07_capture_view(1);
        assert(th07_view_valid);

        cfg.predict = 0;
        assert(th07_place_view(&stock) == 1);
        struct Th07View placed; th07_read_view(&placed);
        assert(fabsf(placed.scroll[1] - 15.0f) < 1e-4f && fabsf(placed.camera[0] - 2.0f) < 1e-4f);
        float dlen = sqrtf(placed.camera[9]*placed.camera[9] + placed.camera[10]*placed.camera[10] + placed.camera[11]*placed.camera[11]);
        float rlen = sqrtf(placed.camera[12]*placed.camera[12] + placed.camera[13]*placed.camera[13] + placed.camera[14]*placed.camera[14]);
        float dot = placed.camera[9]*placed.camera[12] + placed.camera[10]*placed.camera[13] + placed.camera[11]*placed.camera[14];
        assert(fabsf(dlen - 1.0f) < 1e-5f && fabsf(rlen - 1.0f) < 1e-5f && fabsf(dot) < 1e-5f);
        th07_write_view(&stock);

        cfg.predict = 1;
        assert(th07_place_view(&stock) == 1);
        th07_read_view(&placed);
        assert(fabsf(placed.scroll[1] - 25.0f) < 1e-4f && fabsf(placed.camera[0] - 6.0f) < 1e-4f);
        dlen = sqrtf(placed.camera[9]*placed.camera[9] + placed.camera[10]*placed.camera[10] + placed.camera[11]*placed.camera[11]);
        rlen = sqrtf(placed.camera[12]*placed.camera[12] + placed.camera[13]*placed.camera[13] + placed.camera[14]*placed.camera[14]);
        dot = placed.camera[9]*placed.camera[12] + placed.camera[10]*placed.camera[13] + placed.camera[11]*placed.camera[14];
        assert(fabsf(dlen - 1.0f) < 1e-5f && fabsf(rlen - 1.0f) < 1e-5f && fabsf(dot) < 1e-5f);

        th07_write_view(&saved_view);
        th07_view_previous = saved_prev; th07_view_current = saved_cur; th07_view_valid = saved_valid;
        cfg.predict = saved_predict; cfg.enemy_interp = saved_interp;
        g_refresh = saved_refresh; g_speed_pct = saved_speed; th07_alpha = saved_alpha;
        *(const void**)(TH07_STAGE + 0x49c) = saved_stage_data;
        *(uint32_t*)0x62f648 = saved_flags;
        *(uint8_t*)0x62627c = saved_pause;
    }
    puts("PASS: TH07 uniform draw phase, active focus-marker association, subpixel vertices and predicted 3D camera");
}

static void test_th08_phase2b(void) {
    /* D9: per-frame dyadic partition sums to exact 1.0 on every frame at all rates,
       matches timing.c bit-for-bit on multiples of 60, and flags only the frame's last tick. */
    int saved_sub = cfg.substep, saved_rate = g_logic_rate, saved_major = g_major;
    int saved_fixed = cfg.fixed_substep, saved_subtick = cfg.subtick_input;
    static const int rates[] = {60, 120, 144, 160, 165, 240, 360};
    cfg.substep = 1;
    for (size_t r = 0; r < sizeof rates / sizeof *rates; ++r) {
        set_logic_rate(rates[r]);
        schedule_reset_here();
        g_tick = 1;
        for (int frame = 0; frame < 60; ++frame) {
            if (frame > 0) advance_tick();
            assert(g_major);
            th08_frame_begin();
            unsigned n = th08_frame_ticks;
            assert(n >= 1 && n < 32);
            float sum = 0.0f;
            int last_hits = 0;
            for (unsigned j = 0; j < n; ++j) {
                if (j > 0) {
                    advance_tick();
                    assert(!g_major);
                    if (th08_frame_idx + 1 < th08_frame_ticks) ++th08_frame_idx;
                    th08_frame_step_update();
                }
                float f = th08_slice_dt();
                assert(f > 0.0f && f <= 1.0f);
                if (rates[r] % 60 == 0) assert(f == g_dt);
                sum += f;
                int last = th08_is_last_tick();
                assert(last == (j + 1 == n));
                last_hits += last;
                double a = th08_alpha();
                if (rates[r] > 60) {
                    assert(a > 0.0 && a <= 1.0);
                    if (last) assert(a == 1.0);
                }
            }
            assert(sum == 1.0f && last_hits == 1);
        }
    }

    /* R7a: fixed_substep=1 with subtick_input=0 must NOT enable forward player prediction lead. */
    {
        int saved_interp = cfg.enemy_interp, saved_pred = cfg.predict, saved_refresh = g_refresh, saved_speed = g_speed_pct;
        int saved_guard = th08_guard_failed;
        int saved_sub_en[MAX_NODE_CLASSES]; memcpy(saved_sub_en, g_sub_enabled, sizeof saved_sub_en);
        for (size_t i = 0; i < g_class_count; ++i) g_sub_enabled[i] = 1;
        uint64_t saved_t = th08_tick, saved_wt = th08_world_tick, saved_pt = th08_player_tick;
        cfg.enemy_interp = 1; cfg.predict = 1; cfg.substep = 1; cfg.fixed_substep = 1; cfg.subtick_input = 0;
        g_refresh = 120; g_speed_pct = 100; g_logic_rate = 120; th08_guard_failed = 0;
        th08_tick = th08_world_tick = th08_player_tick = 10;
        assert(!th08_player_sub() && th08_projectiles_sub());
        th08_frame_lead(0.5);
        assert(!th08_lead_on);
        /* R7b: player VM classification distinguishes body (1), pinned effects (2), options (3). */
        assert(th08_player_vm(TH08_PLAYER + 0x10) == 1);
        assert(th08_player_vm(TH08_PLAYER + 0x40c) == 3);
        assert(th08_player_vm(TH08_PLAYER + 0x40c + 3 * 0x2f4) == 3);
        memcpy(g_sub_enabled, saved_sub_en, sizeof saved_sub_en);
        cfg.enemy_interp = saved_interp; cfg.predict = saved_pred; g_refresh = saved_refresh; g_speed_pct = saved_speed;
        th08_guard_failed = saved_guard; th08_tick = saved_t; th08_world_tick = saved_wt; th08_player_tick = saved_pt;
    }

    /* R15: TH08 3D camera renormalizes direction (+0x63b8 = at[12..14]) and right (+0x63c4 = at[15..17]). */
    {
        float saved_cam[TH08_CAM_N], saved_prev[TH08_CAM_N], saved_cur[TH08_CAM_N];
        th08_camera_read(saved_cam);
        memcpy(saved_prev, th08_cam_prev, sizeof saved_prev);
        memcpy(saved_cur, th08_cam_cur, sizeof saved_cur);
        uint64_t saved_t = th08_tick, saved_ct = th08_cam_tick;
        int saved_cv = th08_cam_valid, saved_guard = th08_guard_failed, saved_interp = cfg.enemy_interp;
        int saved_pred = cfg.predict, saved_refresh = g_refresh, saved_speed = g_speed_pct;
        double saved_phase = th08_phase;

        float c0[TH08_CAM_N] = {0}, c1[TH08_CAM_N] = {0};
        c0[6] = 0.0f; c0[8] = 1.0f; c0[10] = 1.0f; c0[12] = 0.0f; c0[14] = 1.0f; c0[21] = 0.52f;
        c1[6] = 0.25f; c1[8] = 0.9682458f; c1[10] = 1.0f; c1[12] = 0.25f; c1[14] = 0.9682458f; c1[21] = 0.52f;
        cfg.enemy_interp = 1; cfg.predict = 0; cfg.substep = 0; g_refresh = 120; g_speed_pct = 100;
        th08_guard_failed = 0; th08_phase = 0.5; th08_tick = 5;
        th08_camera_write(c0); th08_camera_tick();
        th08_tick = 6;
        th08_camera_write(c1); th08_camera_tick();
        assert(th08_cam_valid);
        assert(th08_camera_place() == 1);
        float placed[TH08_CAM_N]; th08_camera_read(placed);
        float dlen = sqrtf(placed[12]*placed[12] + placed[13]*placed[13] + placed[14]*placed[14]);
        float rlen = sqrtf(placed[15]*placed[15] + placed[16]*placed[16] + placed[17]*placed[17]);
        float dot = placed[12]*placed[15] + placed[13]*placed[16] + placed[14]*placed[17];
        assert(fabsf(dlen - 1.0f) < 1e-5f && fabsf(rlen - 1.0f) < 1e-5f && fabsf(dot) < 1e-5f);
        th08_camera_restore();

        th08_camera_write(saved_cam);
        memcpy(th08_cam_prev, saved_prev, sizeof saved_prev);
        memcpy(th08_cam_cur, saved_cur, sizeof saved_cur);
        th08_tick = saved_t; th08_cam_tick = saved_ct; th08_cam_valid = saved_cv;
        th08_guard_failed = saved_guard; cfg.enemy_interp = saved_interp; cfg.predict = saved_pred;
        g_refresh = saved_refresh; g_speed_pct = saved_speed; th08_phase = saved_phase;
    }

    cfg.substep = saved_sub; cfg.fixed_substep = saved_fixed; cfg.subtick_input = saved_subtick;
    set_logic_rate(saved_rate); g_major = saved_major;
    th08_frame_ticks = 1; th08_frame_idx = 0; th08_slice_u = UNITS_PER_FRAME; th08_frame_elapsed_u = UNITS_PER_FRAME;
    puts("PASS: TH08 per-frame dyadic partition, player-vs-bullet phase lock, option class, and camera unit vectors");
}

static void test_phase2b_render_core(void) {
    /* R1: parent-chain child VM offsetting, ignore-parent-pos mask, cycle guard, direct conflict preservation. */
    const struct GameProfile* real = g_game;
    struct GameProfile game = *real;
    game.draw.vm_parent_off = 0x40;
    game.draw.vm_parent_flags_off = 0x1c;
    game.draw.vm_ignore_parent_pos_mask = 0x8000;
    g_game = &game;

    uint8_t root[0x80] = {0}, child[0x80] = {0}, grand[0x80] = {0}, cyc_a[0x80] = {0}, cyc_b[0x80] = {0};
    float* rpos = (float*)(root + 0x20);
    rpos[0] = 100.0f; rpos[1] = 200.0f; rpos[2] = 0.0f;
    *(uint8_t**)(child + 0x40) = root;
    *(uint8_t**)(grand + 0x40) = child;
    *(uint8_t**)(cyc_a + 0x40) = cyc_b;
    *(uint8_t**)(cyc_b + 0x40) = cyc_a;

    clear_sprite_offsets();
    const float delta[3] = {-12.0f, 6.0f, 0.0f};
    queue_sprite_offset(root, 0x20, delta);

    struct SpritePositionOverride p1, p2;
    sprite_position_begin(child, &p1);
    assert(p1.entry && rpos[0] == 88.0f && rpos[1] == 206.0f);
    sprite_position_end(&p1);
    assert(rpos[0] == 100.0f && rpos[1] == 200.0f);

    /* Multi-level grandchild walks up to root. */
    sprite_position_begin(grand, &p1);
    assert(p1.entry && rpos[0] == 88.0f && rpos[1] == 206.0f);
    /* Nested draw of child while root is already offset must NOT double-apply. */
    sprite_position_begin(child, &p2);
    assert(!p2.entry && rpos[0] == 88.0f && rpos[1] == 206.0f);
    sprite_position_end(&p2);
    assert(rpos[0] == 88.0f && rpos[1] == 206.0f);
    sprite_position_end(&p1);
    assert(rpos[0] == 100.0f && rpos[1] == 200.0f);

    /* Ignore-parent-pos mask blocks child AND its descendants from inheriting root's offset. */
    *(uint32_t*)(child + 0x1c) = 0x8000;
    sprite_position_begin(child, &p1);
    assert(!p1.entry && rpos[0] == 100.0f);
    sprite_position_begin(grand, &p1);
    assert(!p1.entry && rpos[0] == 100.0f);
    *(uint32_t*)(child + 0x1c) = 0;

    /* Cycle in unregistered VMs terminates cleanly. */
    sprite_position_begin(cyc_a, &p1);
    assert(!p1.entry);

    /* Direct conflicting registration on child stays invalidated (does not fall back to parent). */
    const float d1[3] = {1.0f, 0.0f, 0.0f}, d2[3] = {2.0f, 0.0f, 0.0f};
    queue_sprite_offset(child, 0x20, d1);
    queue_sprite_offset(child, 0x20, d2);
    sprite_position_begin(child, &p1);
    assert(!p1.entry && rpos[0] == 100.0f);
    clear_sprite_offsets();

    /* R11: interp_phase() matches cumulative MODE_SUB motion with zero 1-subtick lag at all rates,
       and g_pass_cut freezes enemy_interp mid-frame without creeping or snapping on pause. */
    if (real->queue_enemy_sprites && real->addr.anm_get_vm) {
        uint32_t enemy_data[0x6380 / sizeof(uint32_t)] = {0};
        uint32_t em_data[0x200 / sizeof(uint32_t)] = {0};
        uint8_t* enemy = (uint8_t*)enemy_data;
        uint8_t* em = (uint8_t*)em_data;
        uintptr_t node[] = {(uintptr_t)enemy, 0};
        uint32_t elist = game.layout.enemy_list ? game.layout.enemy_list : 0x68;
        *(uintptr_t*)(em + elist) = (uintptr_t)node;
        float spr[0x600 / sizeof(float)] = {0};
        void* vmtab[] = {NULL, spr};
        uint8_t* am = (uint8_t*)vmtab;
        game.addr.enemy_manager = (uintptr_t)&em;
        game.addr.anm_manager = (uintptr_t)&am;
        game.addr.anm_get_vm = (uintptr_t)(game.anm_get_vm_ecx ? test_enemy_vm_lookup_ecx : test_enemy_vm_lookup_edx);
        /* Wire enemy's first ANM id for any profile with layouts in test_runner.h. */
        static const struct { unsigned id; size_t ids, vm_pos; } ls[] = {
            {11, 0x111c, 0x3e8}, {12, 0x1120, 0x430}, {13, 0x130c, 0x574},
            {14, 0x1314, 0x59c}, {15, 0x1330, 0x5ec}, {16, 0x1330, 0x5e0}, {18, 0x1350, 0x5f0}
        };
        size_t li = 0;
        while (li < sizeof ls / sizeof *ls && ls[li].id != real->identity->id) ++li;
        if (li < sizeof ls / sizeof *ls) {
            *(int*)(enemy + ls[li].ids) = 1;
            float* spos = (float*)((uint8_t*)spr + ls[li].vm_pos);
            float* epos = (float*)(enemy + game.layout.enemy_position);
            cfg.substep = cfg.enemy_interp = 1;
            static const int rates[] = {120, 144, 160, 165, 240, 360};
            for (size_t r = 0; r < sizeof rates / sizeof *rates; ++r) {
                set_logic_rate(rates[r]);
                reset_enemy_interp();
                g_pass_cut = 0; g_skip_update = 0;
                epos[0] = 0.0f; spos[0] = 0.0f;
                g_major = 1;
                enemy_interp(0.0);
                float sub_x = 0.0f, prev_x = 0.0f, min_s = 1e9f, max_s = 0.0f;
                int samples = 0;
                for (int t = 0; t < 24; ++t) {
                    advance_tick();
                    if (g_major) epos[0] += 10.0f;
                    sub_x += 10.0f * g_dt;
                    enemy_interp(interp_phase());
                    float shown_x = epos[0];
                    struct SpritePositionOverride po;
                    sprite_position_begin((const uint8_t*)spr, &po);
                    shown_x += spos[0];
                    sprite_position_end(&po);
                    assert(fabsf(shown_x - sub_x) < 1e-3f);
                    if (t >= 3) {
                        float step = shown_x - prev_x;
                        if (step < min_s) min_s = step;
                        if (step > max_s) max_s = step;
                        ++samples;
                    }
                    prev_x = shown_x;
                }
                assert(samples >= 15 && min_s > 0.0f && max_s / min_s < 1.15f);
            }
            /* Mid-frame pause freeze at 120 Hz: hold exact sub-pixel across minor and major paused ticks. */
            set_logic_rate(120);
            reset_enemy_interp();
            g_pass_cut = 0; g_skip_update = 0;
            epos[0] = 0.0f; spos[0] = 0.0f;
            g_major = 1; enemy_interp(0.0);
            advance_tick(); epos[0] = 10.0f;
            enemy_interp(interp_phase()); /* alpha = 0.5 -> shown_x = 5.0 */
            struct SpritePositionOverride po;
            sprite_position_begin((const uint8_t*)spr, &po);
            assert(fabsf((epos[0] + spos[0]) - 5.0f) < 1e-4f);
            sprite_position_end(&po);
            /* Pause starts mid-frame on minor tick: must stay frozen at 5.0 (no creep to 10.0). */
            advance_tick(); assert(!g_major);
            g_pass_cut = 1;
            enemy_interp(interp_phase());
            sprite_position_begin((const uint8_t*)spr, &po);
            assert(fabsf((epos[0] + spos[0]) - 5.0f) < 1e-4f);
            sprite_position_end(&po);
            /* Still paused on next major tick: must NOT snap to 10.0 either. */
            advance_tick(); assert(g_major);
            enemy_interp(interp_phase());
            sprite_position_begin((const uint8_t*)spr, &po);
            assert(fabsf((epos[0] + spos[0]) - 5.0f) < 1e-4f);
            sprite_position_end(&po);
            /* Unpaused on next major tick: resumes smoothly (10 -> 20, alpha = 0.5 -> 15.0). */
            g_pass_cut = 0; epos[0] = 20.0f;
            enemy_interp(interp_phase());
            sprite_position_begin((const uint8_t*)spr, &po);
            assert(fabsf((epos[0] + spos[0]) - 15.0f) < 1e-4f);
            sprite_position_end(&po);
            reset_enemy_interp();
            set_logic_rate(60); g_pass_cut = 0; g_major = 1; g_dt = 1.0f;
        }
    }
    g_game = real;
    puts("PASS: parent-VM child interpolation, zero-lag end-of-tick phase, and mid-frame pause freeze");
}

int main(int argc,char**argv) {
    /* Unbuffered, so that a run which hangs still shows how far it got. Under Wine stdout is
       block-buffered into a pipe and a hang otherwise prints nothing at all. */
    setvbuf(stdout, NULL, _IONBF, 0);
    g_log = stdout;   /* the patch's own log lines are the diagnosis when install() refuses */
    assert(argc==3);
    uint8_t*base=test_fixture;assert(base==(void*)0x400000);
    FILE*f=fopen(argv[1],"rb");assert(f);fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
    uint8_t* file=malloc(n);assert(file && fread(file,1,n,f)==(size_t)n);fclose(f);
    IMAGE_NT_HEADERS*nt=(void*)(file+((IMAGE_DOS_HEADER*)file)->e_lfanew);
    assert(nt->OptionalHeader.ImageBase==0x400000);
    assert(nt->OptionalHeader.SizeOfImage<=sizeof test_fixture);
    memcpy(base,file,nt->OptionalHeader.SizeOfHeaders);
    IMAGE_SECTION_HEADER*s=IMAGE_FIRST_SECTION(nt);
    for(int i=0;i<nt->FileHeader.NumberOfSections;++i)
        if(s[i].SizeOfRawData)memcpy(base+s[i].VirtualAddress,file+s[i].PointerToRawData,s[i].SizeOfRawData);
    /* Resolve the fixture's imports the way the loader does before any DLL sees the process.
       Without this the import slots hold the raw file's unresolved thunks, and every check
       about who owns an import -- which is the whole question when another patch is present
       -- would be answered against values no running game ever has. */
    resolve_fixture_imports(base);
    assert(select_game(base,nt->OptionalHeader.SizeOfImage));
    const struct GameIdentity* id=g_game->identity;
    for(size_t i=0;i<id->signature_count;++i) {
        uint8_t* p=(uint8_t*)id->signatures[i].addr;
        *p^=1;assert(!identify_image(base,nt->OptionalHeader.SizeOfImage));*p^=1;
    }
    assert(!identify_image(base,64));
    puts("PASS: executable detection rejects every individually modified signature and truncated headers");

    /* A Steam release is this same executable wrapped: an extra section holds a stub, the
       entry point moves into it, and .text is encrypted until the stub runs. Identification
       must survive the parts that are not the code -- the bigger image, the extra section --
       and must still refuse while the code is unreadable, because at that moment it really
       cannot tell which game this is. Getting the first of those wrong is what made every
       Steam copy of these games unpatchable. */
    {
        /* The headers that matter are the ones in the mapped fixture, not in the file buffer:
           that is what both the runtime and this test read. */
        IMAGE_NT_HEADERS* bnt=(void*)(base+((IMAGE_DOS_HEADER*)base)->e_lfanew);
        IMAGE_SECTION_HEADER* sec=IMAGE_FIRST_SECTION(bnt);
        unsigned count=bnt->FileHeader.NumberOfSections;
        uint32_t plain_size=bnt->OptionalHeader.SizeOfImage, plain_entry=bnt->OptionalHeader.AddressOfEntryPoint;
        IMAGE_SECTION_HEADER stub=sec[count-1];
        memcpy(stub.Name,".bind\0\0",8);
        stub.VirtualAddress=plain_size; stub.Misc.VirtualSize=0x2000;
        assert(!wrapped_executable(base,plain_size));
        assert(identify_image(base,plain_size)==id);

        sec[count]=stub; bnt->FileHeader.NumberOfSections=count+1;
        bnt->OptionalHeader.SizeOfImage=plain_size+0x2000;
        bnt->OptionalHeader.AddressOfEntryPoint=stub.VirtualAddress+0x10;
        assert(bnt->OptionalHeader.SizeOfImage<=sizeof test_fixture);

        /* Wrapped, but the code is in the clear: this is the state the runtime reaches after
           the stub has decrypted, and it must identify exactly as the unwrapped build does. */
        assert(wrapped_executable(base,bnt->OptionalHeader.SizeOfImage));
        assert(identify_image(base,bnt->OptionalHeader.SizeOfImage)==id);

        /* Wrapped with the code still encrypted: refuse, and say it is the wrapper. The
           whole code section goes, as the real wrapper encrypts it -- scrambling only the
           start would leave games whose first signature sits further in still identifying. */
        uint8_t* code=base+sec[0].VirtualAddress;
        uint32_t code_size=sec[0].Misc.VirtualSize;
        for (uint32_t i=0;i<code_size;++i) code[i]^=0xa5;
        assert(!identify_image(base,bnt->OptionalHeader.SizeOfImage));
        assert(wrapped_executable(base,bnt->OptionalHeader.SizeOfImage));
        for (uint32_t i=0;i<code_size;++i) code[i]^=0xa5;

        /* A stub section under a name nobody has seen before is still a stub, because the
           entry point of a wrapped image is outside the game's own code section. */
        memcpy(sec[count].Name,".zzz\0\0\0",8);
        assert(wrapped_executable(base,bnt->OptionalHeader.SizeOfImage));

        /* An image smaller than the build we know is never that build. The floor is the
           profile's own image size, not this file's: an English or Steam build carries extra
           sections of its own, so shrinking it by a fixed amount can still leave it above the
           floor and identifying correctly -- which is how this test used to pass everywhere
           except on th13e.exe, the one executable that has a section the JP build does not. */
        bnt->OptionalHeader.SizeOfImage=id->image_size-1;
        assert(!identify_image(base,plain_size));

        bnt->FileHeader.NumberOfSections=count;
        bnt->OptionalHeader.SizeOfImage=plain_size;
        bnt->OptionalHeader.AddressOfEntryPoint=plain_entry;
        memset(&sec[count],0,sizeof sec[count]);
        assert(!wrapped_executable(base,plain_size));
        assert(identify_image(base,plain_size)==id);
        puts("PASS: a DRM-wrapped image identifies once its code is readable, and is named as wrapped while it is not");
    }

    /* The guard against another patch owning the frame loop. The clean executable that was
       just identified must not trip it -- a false positive here would refuse to install for
       someone whose game is fine -- and every guarded site must be noticed on its own. */
    assert(conflict_scan(id,base,nt->OptionalHeader.SizeOfImage)==-1);
    for (size_t i=0;i<id->conflict_count;++i) {
        uint8_t* p=(uint8_t*)id->conflicts[i].addr;
        for (size_t b=0;b<id->conflicts[i].size;++b) {
            p[b]^=0xff;
            assert(conflict_scan(id,base,nt->OptionalHeader.SizeOfImage)>=0);
            p[b]^=0xff;
        }
        /* vpatch writes a jump over the site; that is what this must catch in practice. */
        uint8_t saved[8];memcpy(saved,p,id->conflicts[i].size);
        p[0]=0xe9;assert(conflict_scan(id,base,nt->OptionalHeader.SizeOfImage)==(int)i);
        memcpy(p,saved,id->conflicts[i].size);
    }
    assert(conflict_scan(id,base,nt->OptionalHeader.SizeOfImage)==-1);
    /* Identification must not depend on these sites: a game patched by vpatch is still the
       game, and must be reported as a conflict rather than as an unsupported executable. */
    for (size_t i=0;i<id->conflict_count;++i) {
        uint8_t* p=(uint8_t*)id->conflicts[i].addr;
        uint8_t saved=*p;*p=0xe9;
        assert(identify_image(base,nt->OptionalHeader.SizeOfImage)==id);
        *p=saved;
    }
    /* thprac's launcher stamps four bytes into the DOS header padding before the PE header,
       which is how this patch knows who started the game. A game as it ships has zeroes
       there, so a clean image must not be mistaken for one thprac launched. */
    {
        uint32_t lfanew=*(uint32_t*)(base+0x3c);
        uint8_t saved[4];memcpy(saved,base+lfanew-4,4);
        assert(!thprac_present());
        memcpy(base+lfanew-4,"PRAC",4);assert(thprac_present());
        memcpy(base+lfanew-4,"PRAX",4);assert(!thprac_present());
        memcpy(base+lfanew-4,saved,4);assert(!thprac_present());
        puts("PASS: thprac's launcher marker is recognised; a clean executable does not carry it");
    }
    /* A game with no conflict sites recorded yet must pass, not fail. */
    for (size_t g=0;g<GAME_COUNT;++g)
        if (!game_identities[g].conflicts)
            assert(conflict_scan(&game_identities[g],base,nt->OptionalHeader.SizeOfImage)==-1);
    printf("PASS: %u frame-loop sites guarded against another patch, and a clean executable trips none\n",
        (unsigned)id->conflict_count);
    /* Some of these drive the game's own structures through the profile's addresses. A profile
       that does not describe the simulation has none, so run what does not depend on one and
       say which were skipped -- the same split install() makes. */
    int sim = g_game->addr.runner_fn && g_game->addr.frame_calls[0];
    /* And a third state between "no simulation" and "everything": the scheduler is described
       but the UpdateFunc class table is not, so the game runs at the display's rate with its
       simulation at 60 Hz. The runner tests build their own class table and hold either way;
       the replay round-trip drives a real sub-step switch and needs a real class. */
    int subs = sim && g_class_count;
    test_fixed_quad();test_schedule();test_calling_conventions();test_speed_sites();test_movement_residual();test_replay_parser();test_scale_rect();test_snap_client();test_menu_key();test_typing_block();
    test_enemy_sprite_placement();
    test_phase2b_render_core();
    if (id->id == 7) {
        const D3DVIEWPORT9 playfield = {32, 16, 384, 448, 0.0f, 1.0f};
        const D3DVIEWPORT9 full_window = {0, 0, 640, 480, 0.0f, 1.0f};
        D3DVIEWPORT9 saved = *TH07_VIEWPORT;
        int skip = g_skip_update;
        th07_viewport_before_draw = playfield;
        g_skip_update = 1;
        *TH07_VIEWPORT = full_window;
        void* saved_manager = TH07_ANM;
        uint8_t* manager = calloc(1, TH07_ANM_CURRENT_TEXTURE + sizeof(void*));
        assert(manager);
        TH07_ANM = manager;
        void** cached_texture = (void**)(manager + TH07_ANM_CURRENT_TEXTURE);
        *cached_texture = manager;
        assert(th07_update(NULL) == 1);
        assert(!memcmp(TH07_VIEWPORT, &playfield, sizeof playfield));
        assert(!*cached_texture);
        TH07_ANM = saved_manager;
        free(manager);
        *TH07_VIEWPORT = saved;
        g_skip_update = skip;
        puts("PASS: TH07 extra draws restore the viewport and invalidate the unbound texture");
        test_th07_motion();
    }
    if (id->id == 8) test_th08_phase2b();
    if (sim && g_game->runner_wrap) test_runner_wrapped();   /* the game keeps its own runner: no list, lock or ending of ours */
    else if (sim) { test_runner();test_runner_undescribed();test_runner_tail(); }
    else puts("SKIP: the shared runner (this game's simulation is not described)");
    if (subs) test_replay_roundtrip();
    else puts("SKIP: replay round-trip (this game has no sub-steppable systems described)");
    /* A failed patch transaction must leave all game code unchanged. */
    patch_begin();uint8_t changed[6]={0};
    uintptr_t addr=id->signatures[0].addr;
    assert(patch_bytes(addr,changed,5,NULL));
    /* addr+1 is deliberately not a frozen site, so this must be refused. The
       "INTERNAL ERROR: missing signature" line it prints is that refusal working. */
    assert(!patch_bytes(addr+1,changed,5,NULL));
    assert(!patch_commit());assert(!memcmp((void*)addr,id->signatures[0].bytes,5));
    /* The harness links these but never calls into them, so nothing has pulled them in. The
       game always has them loaded by the time the patch installs; load them here so that the
       import redirection runs against the real modules and can be checked afterwards. */
    LoadLibraryA("d3d9.dll");LoadLibraryA("d3d8.dll");LoadLibraryA("winmm.dll");
    cfg.subtick_input=1;cfg.d3d9ex=1;
    /* A profile may install extra sites only when the ini asks for debug -- counters inside the
       game's own guards, for working out why a sub-stepped system does nothing. Those are code
       written into the game like any other patch, so they are validated here rather than being
       a path only the person testing ever runs. */
    cfg.debug=1;
    if (g_game->provisional && !getenv("HFR_VALIDATE_PROVISIONAL")) {
        assert(!install());          /* a provisional game must be left completely alone */
        puts("SKIP: hook installation (this game is provisional; the patch does not touch it)");
        printf("PASS: %u executable signatures verified; nothing patched\n", (unsigned)id->signature_count);
        free(file); return 0;
    }
    if (g_game->provisional) { g_validate_provisional=1; puts("NOTE: validating a provisional profile's patch plan"); }
    assert(install() && !g_patch_failed);
    /* the frame hook exists exactly when the profile describes one -- through the TH10-15
       runner, or through an older engine's own presentation hooks */
    assert(g_frame_hook_installed == (sim || g_game->install_presentation != NULL));
    if (g_game->d3d8) assert(orig_Direct3DCreate8);   /* the bridge resolves Direct3DCreate9 itself, at run time */
    else assert(orig_Direct3DCreate9 && orig_D3DXCreateTexture && cfg.d3d9ex &&
                (orig_D3DXCreateTextureFromFileInMemoryEx || !iat_slot(g_game->d3dx,"D3DXCreateTextureFromFileInMemoryEx")));
    assert(!sim || orig_joyGetPosEx);   /* sub-tick input only where there is a simulation */
    cfg.debug=0;
    puts("PASS: complete patch plan has frozen signatures, no overlaps; failed transaction leaves code intact");
    dump(argv[2],".game",base,nt->OptionalHeader.SizeOfImage);
    dump(argv[2],".stubs",g_stub_mem,g_stub_used);
    /* Every byte this patch writes into the game, so a tool can check it against another
       patch's own list of addresses (tools/check_patch_overlap.py). */
    {
        char* w=malloc(128+(g_patch_count+id->signature_count+id->conflict_count)*32);size_t n=0;
        n+=sprintf(w+n,"{\"game\":\"%s\",\"patches\":[",id->name);
        for (size_t i=0;i<g_patch_count;++i)
            n+=sprintf(w+n,"%s[%u,%u]",i?",":"",(unsigned)g_patches[i].addr,(unsigned)g_patches[i].size);
        n+=sprintf(w+n,"],\"signatures\":[");
        for (size_t i=0;i<id->signature_count;++i)
            n+=sprintf(w+n,"%s[%u,%u]",i?",":"",(unsigned)id->signatures[i].addr,(unsigned)id->signatures[i].size);
        n+=sprintf(w+n,"],\"conflicts\":[");
        for (size_t i=0;i<id->conflict_count;++i)
            n+=sprintf(w+n,"%s[%u,%u]",i?",":"",(unsigned)id->conflicts[i].addr,(unsigned)id->conflicts[i].size);
        n+=sprintf(w+n,"]}");
        dump(argv[2],".patches.json",w,n);free(w);
    }
    char info[1024];snprintf(info,sizeof info,
        "{\"stub_base\":%u,\"major\":%u,\"factor\":%u,\"logical\":%u,\"residual\":%u,\"ptf_prev\":%u,\"ptf_cur\":%u,"
        "\"xmm_scratch\":%u,\"player_timer_zero\":%u,\"player_timer_prev_frame\":%u,\"site_census\":%u,"
        "\"size_cycle_key\":%u,\"external\":%u}",
        (unsigned)g_stub_mem,(unsigned)&g_major,(unsigned)&g_factor,(unsigned)&g_logical,
        (unsigned)g_move_residual,(unsigned)&g_ptf_prev,(unsigned)&g_ptf_cur,(unsigned)g_xmm_scratch,
        (unsigned)&player_timer_zero,(unsigned)&g_player_timer_prev_frame,(unsigned)g_site_census,
        (unsigned)&cfg.size_cycle_key,(unsigned)&g_external);
    /* this game's own switches, by INI key, so a stub test can flip them */
    for(size_t i=0;i<g_game->toggle_count;++i) {
        size_t n=strlen(info)-1;
        snprintf(info+n,sizeof info-n,",\"%s\":%u}",g_game->toggles[i].key,(unsigned)g_game->toggles[i].value);
    }
    dump(argv[2],".json",info,strlen(info));
    printf("PASS: %u executable signatures; emitted %u bytes of real hook stubs\n",
        (unsigned)id->signature_count,(unsigned)g_stub_used);
    test_import_redirection();
    free(file);return 0;
}
