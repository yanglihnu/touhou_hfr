/* TH16 v1.00a, Hidden Star in Four Seasons. Gen 3 D3D9/SSE engine, structurally closest to TH15:
   rate-index timers through a one-entry table at 0x490eb0 pointing to the game speed at 0x4a5788,
   three frame-mode functions called from the window loop, memory-operand player movement
   truncations, and 256 x 0x94 player shot entries with no age counter. TH16 adds sub-season
   options (8 slots immediately following the 4 main options in the same 0xe4-byte array), season
   items (ItemManager type 0x10, drawn on their own priority 19 pass and decelerating in state 3
   without a speed multiply), a Bomb-written player speed modifier at player+0x16688 that Player
   resets every pass, and per-frame weapon update callbacks (including one that ticks a Timer).
   docs/games/TH16_DEVNOTES.md has the full address map and audit. */
#include "../game_profile.h"
#include "th14_family.h"

/* The game's own writes to the game speed (0x4a5788). Twenty-one stores; the ten that set an
   absolute value are listed here, and the other eleven are save/restore or clamp stores that
   compose by themselves. */
static const struct SpeedSite th16_speed_sites[] = {
    {0x42cbfb, 10, SPEED_ONE_PERM, SPEED_SRC_NONE},   /* game state change */
    {0x42d23f, 10, SPEED_ONE_PERM, SPEED_SRC_NONE},   /* stage set-up */
    {0x43b530, 10, SPEED_ONE_PERM, SPEED_SRC_NONE},   /* supervisor reset */
    {0x4428fd, 10, SPEED_ONE_PERM, SPEED_SRC_NONE},   /* player respawn / end-of-stage sequence */
    /* 1.0 for the duration of something; the game restores the raw value it saved */
    {0x43f1cb, 10, SPEED_ONE_TEMP, SPEED_SRC_NONE},   /* pause menu opens; restored from [menu+0x2e0] */
    {0x43f325, 10, SPEED_ONE_TEMP, SPEED_SRC_NONE},
    {0x43f4d6, 10, SPEED_ONE_TEMP, SPEED_SRC_NONE},
    {0x43f662, 10, SPEED_ONE_TEMP, SPEED_SRC_NONE},
    {0x45f9b9, 10, SPEED_ONE_TEMP, SPEED_SRC_NONE},   /* a sprite flagged "unaffected by slow-motion" */
    {0x4225c4,  8, SPEED_ECL,      SPEED_SRC_XMM0},   /* the script instruction that sets the speed */
};

/* Replay save is stdcall(filename, name, p3, p4) (ret 0x10); load is thiscall(this in ECX,
   filename on stack) (ret 4). */
typedef void (__stdcall *Th16ReplaySaveFn)(char*, char*, int, int);
void __stdcall __attribute__((used)) th16_replay_save_c(char* filename, char* name, int p3, int p4) {
    ((Th16ReplaySaveFn)g_game->addr.replay_save)(filename, name, p3, p4);
    replay_append_chunk(filename);
}
int __stdcall __attribute__((used)) th16_replay_load_c(void* mgr, char* filename) {
    restore_replay_settings(); g_replay_playing = 0;
    int r = call_this1(g_game->addr.replay_load, mgr, filename);
    replay_loaded(filename);
    return r;   /* callers test it: zero is success, non-zero abandons playback */
}
__asm__(".intel_syntax noprefix\n.globl _th16_replay_load_entry\n_th16_replay_load_entry:\n"
        "push dword ptr [esp+4]\npush ecx\ncall _th16_replay_load_c@8\nret 4\n.att_syntax\n");
extern void th16_replay_load_entry(void);

static void th16_install_sites(void) {
    g_p = stub_begin();

    /* --- Bullet (0x411e70, ESI = bullet; outer timer ticked at the end of BulletManager::update:
           prev +0x144c, integer +0x1450). The wait counter [+0x24]-- in the behaviour loop, and
           the same counter plus the collision countdown [+0xc58]-- at the end of the update. --- */
    STUB_BEGIN();
    E_timer_unchanged(R_ESI, 0x144c, 0x1450); EJCC(0x84, 0x412156);
    ECOPY(0x41214b, 11); EJMP(0x412156); site_hook(0x41214b, 11);

    STUB_BEGIN();
    E_timer_unchanged(R_ESI, 0x144c, 0x1450); EJCC(0x84, 0x41245c);
    ECOPY(0x412440, 28); EJMP(0x41245c); site_hook(0x412440, 28);

    /* --- Bullet state 5: the cancel effect is spawned on the frame the outer timer's integer is
           3. Keep the game's two branches and add "the integer changed on this tick". --- */
    STUB_BEGIN();
    E(0x8b, 0x86); E32(0x1450);                     /* mov eax,[esi+0x1450] */
    E(0x83, 0xf8, 0x03);                            /* cmp eax,3 */
    EJCC(0x8c, 0x412326);                           /* jl  */
    EJCC(0x85, 0x4122bf);                           /* jne */
    E_timer_unchanged(R_ESI, 0x144c, 0x1450);
    EJCC(0x84, 0x4122bf);                           /* the same frame again: motion only */
    EJMP(0x41220e); site_hook(0x4121f9, 21);

    /* --- The state 2 -> 1 promotion, asked once a frame at the point stock asks it. --- */
    gate_block(0x412008, 12, 0x412326, 0, -1);

    /* Lasers need nothing: all laser timers use the rate-index table at 0x490eb0 and all laser
       motion multiplies by the game speed at 0x4a5788. */

    /* --- Items (0x42f4e0, EDI = item, stride 0xc78; timer prev +0xc28, integer +0xc2c): the
           state-6 despawn countdown and the state-1 "wait, then fall" countdown (counter at
           +0xc60). Note state 1 jumps to 0x430057 on skip so xmm5 ([0x49440c]) is reloaded. --- */
    STUB_BEGIN();
    E_timer_unchanged(R_EDI, 0xc28, 0xc2c); EJCC(0x84, 0x43005f);
    E(0x83, 0x87); E32(0xc60); E(0xff);             /* add dword [edi+0xc60],-1 */
    EJCC(0x89, 0x43005f);                           /* jns: still waiting */
    EJMP(0x42f560); site_hook(0x42f553, 13);

    STUB_BEGIN();
    E(0x8b, 0x87); E32(0xc60);                      /* mov eax,[edi+0xc60] */
    E(0x85, 0xc0);                                  /* test eax,eax */
    EJCC(0x8e, 0x42f9a6);                           /* jle: expired, the normal path every tick */
    E_timer_unchanged(R_EDI, 0xc28, 0xc2c); EJCC(0x84, 0x430057);
    E(0x48);                                        /* dec eax */
    E(0x89, 0x87); E32(0xc60);                      /* mov [edi+0xc60],eax */
    E(0x85, 0xc0);                                  /* test eax,eax */
    EJCC(0x8f, 0x430057);                           /* jg: still waiting */
    EJMP(0x42f99a); site_hook(0x42f981, 25);

    /* --- Graze slow-down recovery: ItemManager adds [0x494438] to [ecx+0xe4b974] once per pass
           without a speed multiply; scale the increment by the sub-step fraction. --- */
    STUB_BEGIN();
    E(0xf3, 0x0f, 0x10, 0x15); E32(0x494438);       /* movss xmm2,[0x494438] */
    E(0xf3, 0x0f, 0x59, 0x15); E32((uint32_t)(uintptr_t)&g_factor);   /* mulss xmm2,[g_factor] */
    E(0xf3, 0x0f, 0x58, 0xc2);                      /* addss xmm0,xmm2 */
    E(0xf3, 0x0f, 0x11, 0x81); E32(0xe4b974);       /* movss [ecx+0xe4b974],xmm0 */
    EJMP(0x4300b3); site_hook(0x4300a3, 16);

    /* --- TH16-specific: season item scatter deceleration (state 3, 0x42f723). Gravity right
           above multiplies xmm5 (0.03f) by game speed, but the radial scatter speed [edi+0xc20]
           subtracts raw xmm5 once per pass. Scale xmm5 by g_factor into dead xmm1 so scatter
           distance and transition to state 1/4 match 60 Hz; xmm5 is preserved. --- */
    STUB_BEGIN();
    E(0xf3, 0x0f, 0x10, 0x0d); E32((uint32_t)(uintptr_t)&g_factor);   /* movss xmm1,[g_factor] */
    E(0xf3, 0x0f, 0x59, 0xcd);                      /* mulss xmm1,xmm5 */
    E(0xf3, 0x0f, 0x10, 0x87); E32(0xc20);          /* movss xmm0,[edi+0xc20] */
    E(0xf3, 0x0f, 0x5c, 0xc1);                      /* subss xmm0,xmm1 */
    EJMP(0x42f72f); site_hook(0x42f723, 12);

    /* --- Player (0x442560, EDI = player; life-state timer prev +0x624, integer +0x628, float
           +0x62c). The state dispatch: only state 1 (alive) runs on minor ticks. --- */
    STUB_BEGIN();
    E(0x83, 0xf8, 0x01);                            /* cmp eax,1 */
    E(0x74, 0x0d);                                  /* je: alive, always dispatch */
    E_not_major(); EJCC(0x84, 0x442a20);            /* minor tick: skip to the tail */
    E(0xff, 0x24, 0x85); E32(0x443708);             /* jmp [eax*4 + table] */
    site_hook(0x44259c, 7);

    /* --- Fixed-point position at [+0x61c]/[+0x620]: carry the truncation residual. --- */
    movement_cvttss(0x4420b5, 0x87, 0x16664, R_EAX, 1);
    movement_cvttss(0x4420bd, 0x8f, 0x16660, R_ECX, 0);

    /* --- Invincibility blink: check g_ptf_prev vs g_ptf_cur across this tick's Player call. --- */
    STUB_BEGIN();
    E(0x50, 0xa1); E32((uint32_t)(uintptr_t)&g_ptf_prev);
    E(0x3b, 0x05); E32((uint32_t)(uintptr_t)&g_ptf_cur); E(0x58);
    EJCC(0x84, 0x442c19);
    E(0x8b, 0x87); E32(0x628);                      /* mov eax,[edi+0x628] */
    EJMP(0x442be8); site_hook(0x442bda, 14);

    /* --- The focus counter [+0x16684]++, once per frame. --- */
    gate_block(0x4421be, 6, 0x4421c4, R_EDI, 0x624);

    /* --- The options' exponential approach (covers both the 4 main options and the 8 sub-season
           options in 0x442380), on frame boundaries only; their sprites are interpolated by
           th16_place_options. The counter is in EAX here. --- */
    STUB_BEGIN();
    E_not_major(); EJCC(0x84, 0x4424c4);
    E(0x83, 0xf8, 0x1e);                            /* cmp eax,0x1e */
    EJCC(0x8c, 0x4424c4);
    EJMP(0x44241f); site_hook(0x442416, 9);

    /* --- TH16-specific: Player resets its speed modifier [edi+0x16688] to 1.0f at the end of
           every update. Bomb (MODE_FRAME, prio 24) writes 1.5f (Aya speed-up, 0x40eed8) or 0.2f
           (slow-down, 0x40fc27) into that field once per frame; resetting it on minor ticks would
           discard the buff for (k-1)/k of each frame. Reset on frame boundaries only. --- */
    gate_block(0x442d7f, 10, 0x442d89, 0, -1);

    /* --- The shot array's two per-frame rates (256 x 0x94 at player+0xd114; EDI = entry+0x68),
           scaled by the sub-step fraction. --- */
    STUB_BEGIN();
    E(0xf3, 0x0f, 0x10, 0x47, 0xa0);                /* movss xmm0,[edi-0x60] */
    E(0xf3, 0x0f, 0x59, 0x05); E32((uint32_t)(uintptr_t)&g_factor);
    E(0x33, 0xc9);                                  /* xor ecx,ecx */
    E(0xf3, 0x0f, 0x58, 0x47, 0x9c);                /* addss xmm0,[edi-0x64] */
    EJMP(0x442a59); site_hook(0x442a4d, 12);

    STUB_BEGIN();
    E(0xf3, 0x0f, 0x10, 0x47, 0xa8);                /* movss xmm0,[edi-0x58] */
    E(0xf3, 0x0f, 0x59, 0x05); E32((uint32_t)(uintptr_t)&g_factor);
    E(0xf3, 0x0f, 0x58, 0x47, 0xa4);                /* addss xmm0,[edi-0x5c] */
    EJMP(0x442a78); site_hook(0x442a6e, 10);

    /* --- The shot's hit-cadence timer: tick by one whole frame on the boundary tick and not at
           all on the others, so its integer changes on the tick the enemy asks. --- */
    STUB_BEGIN();
    E(0x8b, 0x47, 0xfc);                            /* mov eax,[edi-4] */
    E(0x89, 0x47, 0xf8);                            /* mov [edi-8],eax */
    E_not_major(); E(0x75, 0x09);                   /* boundary tick: advance */
    E(0xf3, 0x0f, 0x10, 0x07);                      /* movss xmm0,[edi] */
    EJMP(0x442b16);
    E(0xb9); E32((uint32_t)(uintptr_t)&g_logical);  /* mov ecx,&g_logical */
    EJMP(0x442ade); site_hook(0x442ad4, 10);

    /* --- Weapon/shot-object update callbacks (0x445759, table 0x4919a0: Reimu/Spring homing
           0x445ee0, Marisa/Cirno/Aya/Autumn 0x446260, speed ramps 0x446e00/0x447480, target-lock
           0x4470f0). All five advance per call without multiplying by speed, and 0x4470f0 ticks
           an internal Timer via 0x406190. Gate the dispatch to boundary ticks and temporarily
           swap [0x4a5788] to g_logical around the call so 0x4470f0's timer advances by a full
           logical frame while preserving EAX and ESP. --- */
    STUB_BEGIN();
    E_not_major(); EJCC(0x84, 0x44576d);            /* minor tick: skip callback */
    E(0x8b, 0x47, 0x2c);                            /* mov eax,[edi+0x2c] */
    E(0x85, 0xc0); EJCC(0x84, 0x44576d);            /* none */
    E(0xff, 0x35); E32(0x4a5788);                   /* push dword [speed] */
    E(0x8b, 0x0d); E32((uint32_t)(uintptr_t)&g_logical);   /* mov ecx,[g_logical] */
    E(0x89, 0x0d); E32(0x4a5788);                   /* mov [speed],ecx */
    E(0x8b, 0x4d, 0xc8);                            /* mov ecx,[ebp-0x38] */
    E(0xff, 0xd0);                                  /* call eax */
    E(0x8f, 0x05); E32(0x4a5788);                   /* pop dword [speed] */
    EJMP(0x445765); site_hook(0x445759, 12);

    /* --- Shot creation muzzle Motion::step (0x4451eb -> 0x402ff0): a fire is a once-a-frame
           event, so the initial motion step takes the full logical speed. --- */
    { uint8_t* st = g_p;
      E(0xff, 0x35); E32(0x4a5788);                 /* push dword [speed] */
      E(0xa1); E32((uint32_t)(uintptr_t)&g_logical); E(0xa3); E32(0x4a5788);
      ECALL(0x402ff0);
      E(0x8f, 0x05); E32(0x4a5788); E(0xc3);        /* pop dword [speed]; ret */
      site_call(0x4451eb, st); }

    /* --- Player shots against enemies (0x445a30): the state-timer guard. --- */
    STUB_BEGIN();
    E(0x50, 0xa1); E32((uint32_t)(uintptr_t)&g_ptf_prev);
    E(0x3b, 0x05); E32((uint32_t)(uintptr_t)&g_ptf_cur); E(0x58);
    EJCC(0x85, 0x445a63);                           /* changed: the game's own jne target */
    EJMP(0x445a58); site_hook(0x445a50, 8);

    /* --- Shot cycles' rewind (`timer_rewind`, 0x43ac80): only two callers, both in the shot
           cycle driver (0x445649 rewinds by 14, 0x445685 by 119). A rewind is a discrete reset
           and takes the logical speed. --- */
    STUB_BEGIN();
    E(0xba); E32((uint32_t)(uintptr_t)&g_logical);  /* mov edx,&g_logical */
    EJMP(0x43aca6); site_hook(0x43ac9f, 7);

    /* --- The weapons' own timer (0x4459b5, ESI = weapon+0x10; prev -4, integer +0, float +4):
           one whole frame on the boundary tick, nothing on the others. --- */
    STUB_BEGIN();
    E(0x8b, 0x06);                                  /* mov eax,[esi] */
    E(0x89, 0x46, 0xfc);                            /* mov [esi-4],eax */
    E_not_major(); E(0x75, 0x0a);                   /* boundary tick: advance */
    E(0xf3, 0x0f, 0x10, 0x46, 0x04);                /* movss xmm0,[esi+4] */
    EJMP(0x4459f1);                                 /* minor: store unchanged int & float back */
    E(0xb9); E32((uint32_t)(uintptr_t)&g_logical);  /* mov ecx,&g_logical */
    EJMP(0x4459be); site_hook(0x4459b5, 9);

    /* --- Replays: two saves, and the two loads that play. 0x447f6b and 0x451610 build a
           throwaway manager with mode 2 to peek headers for the menu and stay unhooked. --- */
    site_call(0x4403f1, th16_replay_save_c);        /* pause menu */
    site_call(0x454034, th16_replay_save_c);        /* end of game */
    site_call(0x447ad4, th16_replay_load_entry);    /* play, mode 1 */
    site_call(0x447c67, th16_replay_load_entry);    /* play, mode 2 */

    stub_end();
    LOG("TH16 site patches installed (%u bytes of stubs)", (unsigned)g_stub_used);
}

/* Enemy sprites and the player's options, interpolated between 60 Hz positions (TH14_DEVNOTES 9).
   The enemy's sub-object is at +0x120c (position +0x44 -> enemy+0x1250, flags +0x4060 ->
   enemy+0x526c), 14 VM ids at +0x124, offsets at +0x164, parent slots at +0x224; VM position at
   +0x5e0 (dword 0x178) and parent VM position at +0x2c (dword 0x0b, 0x41d3ea).
   Options: 4 main options at player+0x660 (stride 0xe4) immediately followed by 8 sub-season
   options at player+0x9f0 (same stride 0xe4, same fields) = 12 contiguous slots total. */
static const struct Th14EnemySprites th16_enemy_sprites = { 0x120c, 0x124, 0x164, 0x224, 0x4000000, 0x178, 0x0b };
static void th16_place_enemy(uint8_t* e, uint8_t* am, uint32_t flags, const float* R) {
    th14_family_place_enemy(&th16_enemy_sprites, e, am, flags, R);
}
static struct Th14OptionState th16_opt[12];
static unsigned th16_opt_frames;
static void th16_place_options(uint8_t* am, float alpha, int capture) {
    th14_family_place_options(0x660, 0xe4, 12, 0x178, th16_opt, &th16_opt_frames, am, alpha, capture);
}

/* Debug only (replay_trace): per-frame fingerprint of bullets and enemies.
   2000 bullets of 0x1478 at manager+0x9c; flags +0x20, pos +0xc20, state +0xc72, outer timer
   integer +0x1450. */
static void th16_trace_state(uint32_t out[3]) {
    uint32_t hb = 2166136261u, he = 2166136261u, live = 0;
#define TH16_MIX(h, v) do { (h) ^= (uint32_t)(v); (h) *= 16777619u; } while (0)
    uint8_t* bm = *(uint8_t**)0x4a6dac;
    if (bm) {
        uint8_t* b = bm + 0x9c;
        for (int i = 0; i < 0x7d0; ++i, b += 0x1478) {
            uint32_t f = *(const uint32_t*)(b + 0x20);
            TH16_MIX(hb, f);
            if (!f) continue;
            for (int k = 0; k < 3; ++k) TH16_MIX(hb, *(const uint32_t*)(b + 0xc20 + k * 4));
            TH16_MIX(hb, *(const uint16_t*)(b + 0xc72));
            TH16_MIX(hb, *(const uint32_t*)(b + 0x1450));
            ++live;
        }
    }
    uint8_t* em = *(uint8_t**)0x4a6dc0;
    if (em) {
        for (uint32_t* node = *(uint32_t**)(em + 0x180); node; node = (uint32_t*)node[1]) {
            const uint8_t* e = (const uint8_t*)node[0];
            if (!e) continue;
            TH16_MIX(he, *(const uint32_t*)(e + 0x526c));
            TH16_MIX(he, *(const uint32_t*)(e + 0x1250));
            TH16_MIX(he, *(const uint32_t*)(e + 0x1254));
        }
    }
#undef TH16_MIX
    out[0] = hb; out[1] = he; out[2] = live;
}

static void th16_trace_dump(void) {
    uint8_t* bm = *(uint8_t**)0x4a6dac;
    if (!bm) return;
    uint8_t* b = bm + 0x9c;
    for (int i = 0; i < 0x7d0; ++i, b += 0x1478) {
        if (!*(const uint32_t*)(b + 0x20)) continue;
        for (uint32_t o = 0; o < 0x1478; o += 0x80) {
            char line[32 * 9 + 1]; int n = 0;
            for (uint32_t k = 0; k < 32 && o + k * 4 < 0x1478; ++k)
                n += snprintf(line + n, sizeof line - (size_t)n, "%08x ", *(const uint32_t*)(b + o + k * 4));
            LOG("bm i=%d +%04x %s", i, o, line);
        }
    }
}

/* Dimming. Stage and spell backgrounds render to offscreen buffer 1 (prios 1..13) and composite
   onto buffer 2 at prios 14..15; world layers begin at prio 16 (ANM layer 6). ItemManager splits
   its draw into two passes: season items (type 0x10) at prio 19 (0x430940) -> DIM_SPECIAL, and
   all other items at prio 33 (0x430920) -> DIM_ITEMS. Player's band is 28..32 (Player at 29,
   options on pl*.anm/pl*sub.anm layer 14 at 31); LaserManager at 35, BulletManager at 37. */
static const struct DimRule th16_dim_rules[] = {
    { 19, 19, NULL,          -1, -1, -1, -1, DIM_SPECIAL },      /* season items (ItemManager pass 1) */
    { 33, 33, NULL,          -1, -1, -1, -1, DIM_ITEMS },        /* normal items (ItemManager pass 2) */
    { 35, 35, "bullet.anm",  -1, -1, -1, -1, DIM_NONE },         /* lasers */
    { 37, 37, "bullet.anm",  -1, -1, -1, -1, DIM_NONE },         /* bullets */
    { 45, 46, "bullet.anm",  -1, -1, -1, -1, DIM_NONE },         /* high-layer lasers */
    { 28, 32, "effect.anm",  13, 15, -1, -1, DIM_NONE },         /* focus ring and hitbox */
    { -1, -1, "pl*.anm",     14, 14, -1, -1, DIM_NONE },         /* the player herself and her options */
    { -1, -1, "pl*.anm",     13, 15, -1, -1, DIM_PLAYER_SHOTS }, /* main & sub-season shots */
    { -1, -1, "pl*.anm",     -1, -1, -1, -1, DIM_NONE },
    { -1, -1, "effect.anm",  -1, -1, -1, -1, DIM_EFFECTS },
};

static const struct node_class th16_classes[] = {
    { 0x46e740, MODE_SUB,   "AnmSpritesEarly" },   /* priority 9 */
    { 0x46e710, MODE_SUB,   "AnmSpritesLate"  },   /* 33 */
    { 0x412c50, MODE_SUB,   "BulletManager"   },   /* 28 */
    { 0x4316b0, MODE_SUB,   "LaserManager"    },   /* 27 */
    { 0x443720, MODE_SUB,   "Player"          },   /* 22 */
    { 0x4308f0, MODE_SUB,   "ItemManager"     },   /* 29 */
    { 0x43b3d0, MODE_FRAME, "Supervisor"      },   /* 1 */
    { 0x43b3b0, MODE_FRAME, "Update03"        },   /* 3 */
    { 0x408070, MODE_FRAME, "Ascii"           },   /* 4 */
    { 0x44b5d0, MODE_FRAME, "Title"           },   /* 6 */
    { 0x43e720, MODE_FRAME, "PauseMenu"       },   /* 10 */
    { 0x42ef90, MODE_FRAME, "Update11"        },   /* 11 */
    { 0x42db70, MODE_FRAME, "Stage"           },   /* 15 */
    { 0x448e20, MODE_FRAME, "ReplayRecord"    },   /* 16 */
    { 0x448e30, MODE_FRAME, "ReplayPlayback"  },   /* 16: latches the recorded input (0x448130) */
    { 0x40a7a0, MODE_FRAME, "StageBackground" },   /* 17 */
    { 0x44a440, MODE_FRAME, "Update20"        },   /* 20 */
    { 0x40da60, MODE_FRAME, "Bomb"            },   /* 24 (Bomb) & 25 (SeasonRelease) */
    { 0x41b4f0, MODE_FRAME, "EnemyManager"    },   /* 26 */
    { 0x417ee0, MODE_FRAME, "SpellCard"       },   /* 30 */
    { 0x418ab0, MODE_FRAME, "Effects"         },   /* 31 */
    { 0x429af0, MODE_FRAME, "Front"           },   /* 32 */
    { 0x448e40, MODE_FRAME, "ReplaySpeed"     },   /* 34: fast-forward only */
    { 0x4197a0, MODE_FRAME, "Update35"        },   /* 35 */
};

static const struct GameProfile th16_profile = {
    .identity = &game_identities[GI_TH16],
    .addr = {
        .speed = 0x4a5788,
        .device = 0x4c10d8, .pp = 0x4c11c4,
        .window_flags = 0x4d9d1c,
        .misc_flags = 0x4c10b6,
        /* Sub-tick input: one 0x248-byte object at 0x4a50b0, hardware layer at +0, game's copy
           from +0x218. The record node latches it at 0x447ffd; "hold shot to focus" is option
           bit 0x200 at 0x4c12cc with threshold 10 at 0x4a5244 (0x448018). */
        .raw_input = 0x4a50b0, .raw_pressed = 0x4a50bc,
        .poll_input = 0x401d50,
        .game_input = 0x4a52c8, .game_pressed = 0x4a52d4, .game_released = 0x4a52d8,
        .option_flags = 0x4c12cc, .autofocus = 0x4a5244,
        .replay_manager = 0x4a6f08,
        .replay_save = 0x448400, .replay_load = 0x448c10,
        .data_dir = 0x4d7d0d,            /* "%APPDATA%\\ShanghaiAlice\\th16\\", in object at 0x4d7ce0 */
        .player = 0x4a6ef8, .player_callback = 0x443720,
        .anm_manager = 0x4c0f48, .anm_get_vm = 0x46efa0,
        .enemy_manager = 0x4a6dc0,
        .record_callback = 0x448e20, .playback_callback = 0x448e30,
        .update_runner = 0x4a6d94,
        .frame_fn = 0x45ae70,
        .remove_node = 0x4017a0,
        .crit = 0x4c0f58,
        .crit_count = 0x4c10a8,
        .frame_context_ptr = 0x4c17b8, .frame_flag = 0x4c17bc, .frame_context_value = 0x4c1560,
        .cleanup_fn = 0x402f30, .cleanup_this = 0x4c1a68,
        .frame_calls = {0x459f79, 0x459f97, 0x459fa3},
        .runner_fn = 0x401460, .runner_ret = 0x40156f,
        .latency_cmp = 0x45af90,
        .screenshot_fn = 0x43bbd0, .screenshot_call = 0x45b106,
    },
    .layout = {
        .node_arg = 0x24, .runner_next = 0x50, .runner_ending = 0x54, .input_width = 4, .input_size = 0x248, .autofocus_frames = 10,
        .player_timer = 0x62c,
        .enemy_list = 0x180, .enemy_flags = 0x526c, .enemy_position = 0x1250,
        .enemy_skip_mask = 0x2000000,
        .replay_mode = 0x0c, .replay_stage = 0x214, .replay_frame = 0x20c, .replay_stages = 0x1c,
        .player_pos = 0x61c,
    },
    .critical_flag_mask = 0xff,
    .runner_return8_ends = 1,
    .runner_arg = RUNNER_ARG_ECX,
    .frame_ctx_ecx = 1,
    .screenshot_stack_arg = 1,
    .cleanup_this_ecx = 1,
    .frame_flag_value = 2,
    .remove_node_abi = REMOVE_NODE_RUNNER_THIS,
    .native_size_cycle = 0,
    .install_sites = th16_install_sites, .place_enemy = th16_place_enemy, .place_options = th16_place_options,
    .trace_state = th16_trace_state, .trace_dump = th16_trace_dump,
    .anm_get_vm_ecx = 1,
    .speed_sites = th16_speed_sites, .speed_site_count = sizeof th16_speed_sites / sizeof *th16_speed_sites,
    .classes = th16_classes, .class_count = sizeof th16_classes / sizeof *th16_classes,
    .draw = { .dispatch = 0x40160a, .dispatch_len = 8, .node_reg = R_EDI, .prio_off = 0,
              .flush_fn = 0x465a80, .flush_reg = R_ECX, .flush_this = 0x4c0f48,
              .vm_draw = 0x468490, .vm_draw_len = 9, .vm_stack_arg = 1,
              .vm_anm_off = 0, .vm_layer_off = 0x18, .vm_script_off = 0,
              .vm_slot_off = 0x1c, .anm_table_off = 0x184f4f0, .anm_slots = 31,
              .world_prio = 16, .rules = th16_dim_rules,
              .rule_count = sizeof th16_dim_rules / sizeof *th16_dim_rules,
              .special_name = "season items" },
    .d3dx = "d3dx9_43.dll",
};
