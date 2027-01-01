/* TH10 v1.00a: timers carry a pointer to the shared speed at +0x0c.
   Scheduling, rendering, window controls, shaders and menu remain shared. */
static const struct SpeedSite th10_speed_sites[] = {
    {0x4178b1,10,SPEED_ONE_PERM,0}, {0x417ca9,10,SPEED_ONE_PERM,0},
    {0x4201b7,10,SPEED_ONE_PERM,0}, {0x425cc4,10,SPEED_ONE_PERM,0},
    {0x4027ea,10,SPEED_ONE_TEMP,0}, {0x43ee84,10,SPEED_ONE_TEMP,0},
    {0x422c20,10,SPEED_PAUSE_SET,0}, {0x42335f,10,SPEED_PAUSE_SET,0},
    {0x4234ff,10,SPEED_PAUSE_SET,0},
    {0x422c73,6,SPEED_PAUSE_RESTORE,0}, {0x423563,5,SPEED_PAUSE_RESTORE,0},
    {0x411c3d,6,SPEED_ECL,1},
};

/* Different native replay ABIs, identical file extension and playback policy. */
static void __fastcall th10_replay_save(void* manager, char* filename, char* name) {
    ((void (__fastcall*)(void*,char*,char*))0x429b60)(manager,filename,name);
    replay_append_chunk(filename);
}
int __stdcall __attribute__((used)) th10_replay_load_c(void* manager, char* filename) {
    restore_replay_settings(); g_replay_playing=0;
    uintptr_t s=(uintptr_t)manager; int result;
    __asm__ volatile("push %2\n\tcall *%3" : "=a"(result), "+S"(s)
        : "r"(filename), "r"((uintptr_t)0x42a200) : "ecx","edx","memory","cc");
    replay_loaded(filename);
    return result;
}
__asm__(".intel_syntax noprefix\n.globl _th10_replay_load_entry\n_th10_replay_load_entry:\n"
        "push dword ptr [esp+4]\npush esi\ncall _th10_replay_load_c@8\nret 4\n.att_syntax\n");
extern void th10_replay_load_entry(void);

static void th10_install_sites(void) {
    g_p=stub_begin();
    /* The shared frame hook owns pacing and presents every scheduled slot. */
    const uint8_t nops[6]={0x90,0x90,0x90,0x90,0x90,0x90};
    patch_bytes(0x4393b7,nops,6,site_expected(0x4393b7,6));
    patch_bytes(0x439488,nops,6,site_expected(0x439488,6));
    /* The FPS counter treats >65 FPS as a faulty clock: after two samples it
       rebases the native timer, after four it disables QPC. At HFR this produces
       clock jumps, 0.0 FPS readings and huge catch-up loops in 0x4393d0. Keep the
       measured FPS/slowdown accounting, but always take the watchdog's reset
       branch (EDI is already zero). This concerns presentation even at 60 Hz
       logic, so it must also apply with substep=0 and during stock replays. */
    const uint8_t skip_clock_watchdog[2]={0xeb,0x5b};
    patch_bytes(0x413508,skip_clock_watchdog,2,site_expected(0x413508,2));
    site_call(0x423f16,th10_replay_save); site_call(0x43399d,th10_replay_save);
    site_call(0x429257,th10_replay_load_entry); site_call(0x42948c,th10_replay_load_entry);
    /* 0x429765 is NOT hooked: it is the menu reading a file's header into a throwaway manager
       (it writes 2 into [+0x10] first), not a replay starting. Hooking it read simulation
       metadata off every replay on disk when the list was built, and puts a message box up for
       any the runtime does not recognise -- which is what took TH14 down when the same mistake
       was made there. 0x429257 and 0x42948c are the play sites, modes 1 and 2. */
    /* Only alive movement uses the per-tick state body. Advance the life-state timer only
       on frame boundaries across all states (0..4) so state 4 deathbomb windows, invuln
       blink cadence, death drops and the native 0x42863e hit-test guard all count exact
       logical frames without sub-tick drift or slow-motion double-hits. */
    gate_player_state(0x42574a, 0x425d72);
    gate_player_state_timer_all(0x426194, 0x4261f2);
    gate_player_death_effect(0x425aa9, 0x425b9d);
    /* Invuln blink reads state_timer before its tick; hold sprite tint flag across minor ticks. */
    STUB_BEGIN();
    E_not_major();
    { uint8_t* j = g_p; E(0x75, 0);                 /* major: run native blink test */
      E(0x8b, 0x85); E32(0x370); EJMP(0x425ef1);    /* minor: keep [ebp+0x370] unchanged */
      j[1] = (uint8_t)(g_p - (j + 2)); }
    ECOPY(0x425eb5, 6); EJMP(0x425ebb); site_hook(0x425eb5, 6);
    /* Bullet state 2->1 spawn promotion runs on boundary ticks only (D6). */
    gate_block(0x40636c, 7, 0x40651b, 0, -1);
    /* Timer::add (0x44bf40) scaled-path ftol (0x44bf8d, D5): ceil(f - 0.001f) on negative
       delta when sub-stepped so countdown timers (e.g. bullet offscreen 0x8000) do not
       truncate to 0 nearly a full frame early. */
    site_call(0x44bf8d, emit_ftol_countdown_ceil(0x463b2c, 8));
    /* Integer counters use the object's own timer. */
    gate_block(0x406584, 5, 0x4065a0, R_EBP, 0x3f8);
    /* Because state_timer holds prev != cur across minor ticks, 0x426285 requires both
       a boundary tick and an integer step (preserving ECL slow-motion cadence). */
    STUB_BEGIN(); E(0x9c);
    E_not_major(); E(0x75, 0x06, 0x9d); EJMP(0x4262b4);
    E_timer_unchanged(R_EBP, 0x474, 0x478); E(0x75, 0x06, 0x9d); EJMP(0x4262b4);
    E(0x9d); ECOPY(0x426285, 5); EJMP(0x42628a); site_hook(0x426285, 5);
    /* Option history, easing and callbacks are measured in original frames. */
    gate_block(0x425520,6,0x4256de,0,-1);
    gate_block(0x4251c1,7,0x4251c8,0,-1);
    movement_ftol(0x42540a,0x463b2c,0);
    movement_ftol(0x42541f,0x463b2c,1);
    /* Item homing acceleration is a rate rather than a constant offset. */
    const uintptr_t item_accel[]={0x41b28d,0x41b315};
    for(unsigned i=0;i<2;i++) {
        STUB_BEGIN(); E(0xd9,0x05); E32(0x470c38); emit_factor(); E(0xde,0xc1);
        EJMP(item_accel[i]+6); site_hook(item_accel[i],6);
    }
    /* Cartesian integration shared by player shots and hitboxes. */
    STUB_BEGIN();
    E(0xd9,0x46,0x0c);emit_factor();E(0xd8,0x06,0xd9,0x1e);
    E(0xd9,0x46,0x10);emit_factor();E(0xd8,0x46,0x04,0xd9,0x5e,0x04);
    E(0xd9,0x46,0x14);emit_factor();E(0xd8,0x46,0x08,0xd9,0x5e,0x08);
    EJMP(0x44c30f);site_hook(0x44c2aa,25);
    /* Repeated centipixel rounding would bias every subdivided displacement. */
    STUB_BEGIN(); E(0x81,0x3d);E32((uintptr_t)&g_factor);E32(0x3f800000);
    EJCC(0x85,0x44c347);ECOPY(0x44c30f,5);EJMP(0x44c314);site_hook(0x44c30f,5);
    const uintptr_t acceleration[]={0x425dab,0x4283a7};
    const uintptr_t turn[]={0x425db5,0x4283b1};
    for(unsigned i=0;i<2;i++) {
        STUB_BEGIN();ECOPY(acceleration[i],3);emit_factor();ECOPY(acceleration[i]+3,4);
        EJMP(acceleration[i]+7);site_hook(acceleration[i],7);
        STUB_BEGIN();ECOPY(turn[i],3);emit_factor();ECOPY(turn[i]+3,3);
        EJMP(turn[i]+6);site_hook(turn[i],6);
    }
    STUB_BEGIN();E(0xd9,0x47,0xe0);emit_factor();E(0xd8,0x03,0xd9,0x1b);
    E(0xd9,0x47,0xe8);emit_factor();E(0xd8,0x47,0xe4,0xd9,0x5f,0xe4);
    EJMP(0x425dde);site_hook(0x425dce,16);
    /* Damage-volume countdown (e.g. Marisa C explosion): tick by g_logical on boundary ticks
       only so short durations do not truncate to 0 and expire on minor ticks. */
    STUB_BEGIN();
    E_not_major(); EJCC(0x84, 0x425e31);            /* minor: keep dmgvol timer & active bit */
    E(0x8b, 0x4f, 0x24, 0x89, 0x4f, 0x20);          /* mov ecx,[edi+0x24]; mov [edi+0x20],ecx */
    E(0xb9); E32((uint32_t)(uintptr_t)&g_logical);  /* mov ecx,&g_logical */
    EJMP(0x425de7); site_hook(0x425dde, 9);
    /* Firing driver (0x4281d0, eax = player): run only on frame boundaries with game speed
       temporarily set to g_logical so shot-cycle tick and -15 rewind both step in whole
       logical frames without sub-tick cadence drift. */
    uint8_t* fire_wrap = g_p;
    E_not_major();
    E(0x75, 0x03, 0x31, 0xc0, 0xc3);                /* minor: xor eax,eax; ret */
    E(0xff, 0x35); E32(0x476f78);                   /* push dword [0x476f78] */
    E(0x50);                                        /* push eax (player) */
    E(0xa1); E32((uint32_t)(uintptr_t)&g_logical);  /* mov eax,[g_logical] */
    E(0xa3); E32(0x476f78);                         /* mov [0x476f78],eax */
    E(0x58);                                        /* pop eax (player) */
    ECALL(0x4281d0);                                /* call fire_bullets */
    E(0x8f, 0x05); E32(0x476f78);                   /* pop dword [0x476f78] */
    E(0xc3);                                        /* ret */
    site_call(0x4262c7, fire_wrap);
    /* Shot timer (used by Marisa B laser modulo-4 hit test 0x4287bb and Reimu homing):
       tick by g_logical on boundary ticks only, leaving prev/cur intact across minor ticks. */
    STUB_BEGIN();
    E_not_major(); EJCC(0x84, 0x4285c3);            /* minor: skip shot timer tick */
    E(0x8b, 0x44, 0x24, 0x10);                      /* mov eax,[esp+0x10] */
    E(0x8b, 0x57, 0xe4);                            /* mov edx,[edi-0x1c] */
    E(0x89, 0x10);                                  /* mov [eax],edx */
    E(0xb9); E32((uint32_t)(uintptr_t)&g_logical);  /* mov ecx,&g_logical */
    EJMP(0x428583); site_hook(0x428577, 12);
    /* Reimu homing callback (0x428b10, edx = shot): turns and accelerates by a fixed step per
       call; run once per logical frame (boundary tick with shot timer changed). */
    STUB_BEGIN(); E(0x9c);
    E_not_major(); E(0x75, 0x04, 0x9d, 0x31, 0xc0, 0xc3);
    E_timer_unchanged(R_EDX, 0, 4); E(0x75, 0x04, 0x9d, 0x31, 0xc0, 0xc3);
    E(0x9d); ECOPY(0x428b10, 8); EJMP(0x428b18); site_hook(0x428b10, 8);
    /* ANM wait offsets and bullet ex_wrap_x/y wrap counts subtract constants, not rates. */
    uint8_t* constant=g_p;
    E(0x8b,0x46,0x04,0x89,0x06,0xd9,0x44,0x24,0x04,0xd8,0x0d);E32((uintptr_t)&g_logical);
    E(0xd8,0x46,0x08,0xd9,0x56,0x08);ECALL(0x463b2c);
    E(0x89,0x46,0x04,0xc2,0x04,0x00);
    site_call(0x407e02,constant);site_call(0x407eba,constant);site_call(0x440e3d,constant);
    stub_end();
    LOG("TH10 site patches installed (%u bytes of stubs); >65 FPS clock-reset watchdog disabled",(unsigned)g_stub_used);
}

/* Native placement at 0x40e383 updates 8 VM ids at enemy+0x10fc via 0x449350/0x4492f0,
   writing entity_pos at vm+0x340 and direct children of root VMs (vm+0x18 == 0, list +0x14). */
static void th10_queue_vm_with_children(uint8_t* am, int id, const float delta[3]) {
    if (!id) return;
    uint8_t* vm = (uint8_t*)anm_get_vm(am, id);
    if (!vm) return;
    queue_sprite_offset(vm, 0x340, delta);
    if (*(const int*)(vm + 0x18) != 0) return;
    for (uint32_t* child = *(uint32_t**)(vm + 0x14); child; child = (uint32_t*)child[1])
        queue_sprite_offset((uint8_t*)child[0], 0x340, delta);
}

static void th10_queue_enemy_sprites(uint8_t* enemy, uint8_t* am, const float delta[3]) {
    const int* ids = (const int*)(enemy + 0x10fc);
    for (int i = 0; i < 8; ++i) th10_queue_vm_with_children(am, ids[i], delta);
}

/* Four options of 0x98 at player+0x32a0 (active +0x00, centipixel XY +0x3c, two VM ids +0x68).
   0x425520 is gated to boundary ticks, so interpolate their sprites across sub-ticks. */
static struct { int32_t last[2], prev[2]; uint64_t seen; } th10_opt[4];
static void th10_queue_option_sprites(uint8_t* am, float alpha, int capture) {
    uint8_t* player = g_game->addr.player ? *(uint8_t**)g_game->addr.player : NULL;
    if (!player) return;
    for (int i = 0; i < 4; ++i) {
        const uint8_t* option = player + 0x32a0 + i * 0x98;
        if (!*(const uint32_t*)option) { th10_opt[i].seen = 0; continue; }
        if (capture || th10_opt[i].seen != g_sprite_frame) {
            const int32_t* pos = (const int32_t*)(option + 0x3c);
            int continuous = capture && th10_opt[i].seen && th10_opt[i].seen == g_sprite_frame - 1;
            memcpy(th10_opt[i].prev, continuous ? th10_opt[i].last : pos, sizeof th10_opt[i].prev);
            memcpy(th10_opt[i].last, pos, sizeof th10_opt[i].last);
            th10_opt[i].seen = g_sprite_frame;
        }
        if (fabsf(alpha - 1.0f) < 1e-6f) continue;
        float dx = (float)((int64_t)th10_opt[i].last[0] - th10_opt[i].prev[0]);
        float dy = (float)((int64_t)th10_opt[i].last[1] - th10_opt[i].prev[1]);
        if ((dx == 0.0f && dy == 0.0f) || fabsf(dx) > 4800.0f || fabsf(dy) > 4800.0f) continue;
        float scale = (alpha - 1.0f) * 0.01f;
        const float delta[3] = { dx * scale, dy * scale, 0.0f };
        const int* ids = (const int*)(option + 0x68);
        th10_queue_vm_with_children(am, ids[0], delta);
        th10_queue_vm_with_children(am, ids[1], delta);
    }
}

/* AnmManager sprite quad builders (0x4426fc and 0x442b5c) round all four corners via frndint. */
static const uintptr_t th10_sprite_round_sites[] = {
    0x442702, 0x442710, 0x44271e, 0x44272c,
    0x442b62, 0x442b70, 0x442b7e, 0x442b8c,
};
static const struct node_class th10_classes[] = {
    {0x406770,MODE_SUB,"BulletManager"}, {0x426500,MODE_SUB,"Player"},
    {0x405840,MODE_FRAME,"Bomb"}, {0x41ba00,MODE_SUB,"ItemManager"},
    {0x41c480,MODE_FRAME,"LaserManager"}, {0x415ae0,MODE_FRAME,"Gui"},
    {0x403050,MODE_FRAME,"Stage"},
    {0x4485d0,MODE_SUB,"AnmManagerWorld"}, {0x4485e0,MODE_SUB,"AnmManagerUI"},
    {0x40b050,MODE_FRAME,"Spellcard"}, {0x40d810,MODE_FRAME,"EnemyManager"},
    {0x4187c0,MODE_FRAME,"GameManager"},
};
/* Dimming classes (DEVNOTES_RUNTIME 3b): ItemManager 25, LaserManager 27, BulletManager 29; the
   world's sprite layers run from 11 to 40. bullet.anm carries items (layer 7), bullets (13) and
   the effects; the player's shots are pl0X.anm layers 8 and 13. */
static const struct DimRule th10_dim_rules[] = {
    { 25, 25, NULL,          -1, -1, -1, -1, DIM_ITEMS },
    { 27, 29, NULL,          -1, -1, -1, -1, DIM_NONE },
    { 14, 14, "stgenm*.anm", -1, -1, -1, -1, DIM_BACKGROUND },   /* the spell-card backgrounds, drawn by 0x409230 above the world */
    { 11, 40, "pl*.anm",      8, 13, -1, -1, DIM_PLAYER_SHOTS },
    { 11, 40, "pl*.anm",     -1, -1, -1, -1, DIM_NONE },
    { 11, 40, "enemy.anm",    4,  4, -1, -1, DIM_EFFECTS },      /* enemy.anm's effect layer under the enemies: spawn-in flashes, auras */
    { 11, 40, "enemy.anm",   -1, -1, -1, -1, DIM_NONE },
    { 11, 40, "bullet.anm",   7,  7, -1, -1, DIM_NONE },
    { 11, 40, "bullet.anm",  13, 13, 351, 352, DIM_NONE },     /* the player's hitbox: two sprites turning about the player while focused */
    { 11, 40, "bullet.anm",  -1, -1, -1, -1, DIM_EFFECTS },
};
static const struct GameProfile th10_profile = {
    .identity=&game_identities[GI_TH10],
    .addr={
        .speed=0x476f78,.update_runner=0x491be4,.device=0x491c30,.pp=0x491d0c,
        .frame_time=0x4923a0,.misc_flags=0x491ff4,
        .raw_input=0x474e30,.raw_pressed=0x474e36,.game_input=0x474e5c,
        .game_pressed=0x474e62,.game_released=0x474e64,
        .option_flags=0x491d78,.autofocus=0x474e5a,.poll_input=0x44a5f0,
        .replay_manager=0x477838,.frame_fn=0x439390,
        .enemy_manager=0x477704,.anm_manager=0x491c10,.anm_get_vm=0x4491c0,
        .remove_node=0x449f60,.crit=0x492274,.crit_count=0x49231c,
        .gm_callback=0x4187c0,.game_manager=0x477810,
        .record_callback=0x42a3d0,.playback_callback=0x42a3d0,
        .player_callback=0x426500,.player=0x477834,
        .frame_context_ptr=0x491fac,.frame_flag=0x491fb0,.frame_context_value=0x491e94,
        .cleanup_fn=0x44c150,.cleanup_this=0x492254,
        .frame_calls={0x438d31},.runner_fn=0x449c00,.runner_ret=0x449d0e,
        .screenshot_fn=0x420670,.screenshot_call=0x4392c1,
    },
    .layout={
        .replay_stage=0x1d0,.replay_frame=0x1c8,.replay_stages=0x1c,
        .player_timer=0x47c,.gm_pause_flags=0x58,
        .enemy_list=0x58,.enemy_flags=0x2480,.enemy_position=0x1068,.enemy_skip_mask=0x20000,
        .input_size=0x6a,.input_width=2,.focus_mask=4,
    },
    .speed_sites=th10_speed_sites,.speed_site_count=sizeof th10_speed_sites/sizeof *th10_speed_sites,
    .classes=th10_classes,.class_count=sizeof th10_classes/sizeof *th10_classes,
    .runner_arg=RUNNER_ARG_STACK,.mask_minor_player_edges=1,.d3dx="d3dx9_31.dll",
    .sprite_round_sites=th10_sprite_round_sites,.sprite_round_count=sizeof th10_sprite_round_sites/sizeof *th10_sprite_round_sites,
    .draw = { .dispatch = 0x449da3, .dispatch_len = 6, .node_reg = R_ESI, .prio_off = 0, .flush_fn = 0x442f50, .flush_reg = R_ESI, .flush_this = 0x491c10, .world_prio = 11, .rules = th10_dim_rules, .rule_count = sizeof th10_dim_rules / sizeof *th10_dim_rules, .special_name = NULL,
              .vm_draw = 0x4451c0, .vm_draw_len = 6, .vm_reg = R_EAX, .vm_anm_off = 0x308, .vm_layer_off = 0x20, .vm_script_off = 0x38a },
    .install_sites=th10_install_sites,
    .queue_enemy_sprites=th10_queue_enemy_sprites,
    .queue_option_sprites=th10_queue_option_sprites,
    .provisional=0, /* validated: full patch plan in the harness, and a live run under Wine
                       that boots, plays gameplay at 240 Hz with 0 repeated frames, records and
                       replays HFR replays with per-tick input, borderless + resize + filters */
};
