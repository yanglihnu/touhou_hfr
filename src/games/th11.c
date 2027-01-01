/* TH11: reviewed game-specific hooks and object layout. */
static const struct SpeedSite th11_speed_sites[] = {
    {0x41f963, 6, SPEED_ONE_PERM, 1},
    {0x41fe23, 6, SPEED_ONE_PERM, 1},
    {0x42956d, 6, SPEED_ONE_PERM, 1},
    {0x4314b8, 6, SPEED_ONE_PERM, 1},
    {0x459b0c, 6, SPEED_ONE_PERM, 1},
    {0x402b7c, 6, SPEED_ONE_TEMP, 1},
    {0x44b4f3, 6, SPEED_ONE_TEMP, 1},
    {0x42c73f, 6, SPEED_PAUSE_SET, 1},
    {0x42c85d, 6, SPEED_PAUSE_SET, 1},
    {0x42d696, 6, SPEED_PAUSE_SET, 1},
    {0x42d7db, 6, SPEED_PAUSE_SET, 1},
    {0x42c8b6, 6, SPEED_PAUSE_RESTORE, 1},
    {0x42d845, 6, SPEED_PAUSE_RESTORE, 1},
    {0x42e6a5, 6, SPEED_PAUSE_RESTORE, 1},
    {0x4169d0, 6, SPEED_ECL, 1},
};

static void th11_install_sites(void) {
    g_p = stub_begin();
    /* Bullet lifetime / collision grace counters; object Timer is +0x464. */
    gate_block(0x408cbc, 5, 0x408cd8, R_EBX, 0x464);
    /* Bullet state 2->1 spawn promotion runs on boundary ticks only (D6). */
    gate_block(0x408a4b, 5, 0x408c5f, 0, -1);
    /* Bullet ex_moveto (D2B): divide computed per-subtick velocity by g_factor so
       Bullet::update's vel * speed produces the exact intended displacement. */
    { STUB_BEGIN();
      E(0x81, 0x3d); E32((uint32_t)(uintptr_t)&g_factor); E32(0x3f800000);
      uint8_t* to_orig = g_p; E(0x74, 0x00);
      for (uint32_t off = 0x448; off < 0x454; off += 4) {
          E(0xd9, 0x86); E32(off);
          E(0xd8, 0x35); E32((uint32_t)(uintptr_t)&g_factor);
          E(0xd9, 0x9e); E32(off);
      }
      to_orig[1] = (uint8_t)(g_p - (to_orig + 2));
      ECOPY(0x40ad49, 6); EJMP(0x40ad4f); site_hook(0x40ad49, 6); }
    /* Interp3::step modes 7 and 0x11 (D2C): scale per-call velocity and acceleration
       additions by g_factor (no-op in MODE_FRAME where g_factor == 1.0f). */
    { STUB_BEGIN();
      E(0x83, 0xf8, 0x07);
      uint8_t* not7 = g_p; E(0x75, 0x00);
      for (uint8_t off = 0; off < 12; off += 4) {
          E(0xd9, 0x47, (uint8_t)(0x0c + off)); emit_factor();
          E(0xd8, 0x47, off, 0xd9, 0x57, off, 0xd9, 0x5b, off);
      }
      E(0x8b, 0xc3); EJMP(0x4053c9);
      not7[1] = (uint8_t)(g_p - (not7 + 2));
      E(0x83, 0xf8, 0x11); EJCC(0x85, 0x4053ce);
      for (uint8_t off = 0; off < 12; off += 4) {
          E(0xd9, 0x47, (uint8_t)(0x24 + off)); emit_factor();
          E(0xd8, 0x47, off, 0xd9, 0x57, off, 0xd9, 0x5b, off);
      }
      for (uint8_t off = 0; off < 12; off += 4) {
          E(0xd9, 0x47, (uint8_t)(0x0c + off)); emit_factor();
          E(0xd8, 0x47, (uint8_t)(0x24 + off), 0xd9, 0x5f, (uint8_t)(0x24 + off));
      }
      E(0x8b, 0xc3); EJMP(0x4053c9); site_hook(0x4052dd, 5); }
    /* Timer::add scaled-path ftol (D5): ceil(f - 0.001f) on negative delta when sub-stepped. */
    site_call(0x459265, emit_ftol_countdown_ceil(0x4864e0, 8));

    /* Stage distortion consumes RNG and advances phase once per frame. */
    gate_block(0x402bc5, 10, 0x40311b, 0, -1);
    gate_block(0x403121, 6, 0x403127, 0, -1);

    /* State-5 items leave five values on the FPU stack. Retain the original pops
       and branch: on minor ticks synthesize SF=0 without decrementing. */
    STUB_BEGIN(); E_not_major(); E(0x75,0x07); E(0x39,0xff); EJMP(0x4235b6);
    ECOPY(0x4235af,7); EJMP(0x4235b6); site_hook(0x4235af,7);
    const uintptr_t item_accel[] = {0x4238f9, 0x4239a1};
    for (int i=0; i<2; ++i) {
        STUB_BEGIN(); E(0xdd,0x05); E32(0x498130); /* double 0.2 */
        emit_factor(); E(0xde,0xc1);
        EJMP(item_accel[i]+6); site_hook(item_accel[i],6);
    }

    /* TH11 has line and beam lasers (no TH12 curved-laser class). */
    gate_block(0x425de0, 6, 0x425df1, R_EBP, 0x14);
    gate_block(0x426097, 9, 0x4260f6, R_EBP, 0x28);
    gate_block(0x427580, 9, 0x4275ec, R_ESI, 0x14);
    /* LaserManager deferred-deletion counter (D11): increment only on boundary ticks. */
    STUB_BEGIN(); E_not_major(); E(0x74, 0x05); ECOPY(0x424c2c, 5);
    EJMP(0x424c31); site_hook(0x424c2c, 5);

    /* Player life-state dispatch, all-state boundary timer (C6/C9/S6), invuln blink tint hold,
       and frame-three death drops. */
    gate_player_state(0x43108e, 0x43155b);
    gate_player_state_timer_all(0x4319c5, 0x431a2f);
    gate_player_death_effect(0x4312c6, 0x4313e6);
    gate_block(0x4316c8, 6, 0x431704, 0, -1);
    /* state_timer holds prev != cur across minor ticks, so 0x431ab6 requires both boundary
       tick and an integer step (preserving ECL slow-motion cadence). */
    STUB_BEGIN(); E(0x9c);
    E_not_major(); E(0x75, 0x06, 0x9d); EJMP(0x431af7);
    E_timer_unchanged(R_ESI, 0x944, 0x948); E(0x75, 0x06, 0x9d); EJMP(0x431af7);
    E(0x9d); ECOPY(0x431ab6, 6); EJMP(0x431abc); site_hook(0x431ab6, 6);

    /* Reimu C speed bonus: frame-counted warmup and particle emission, but the
       doubled movement amount still applies on every sub-tick. */
    gate_block(0x43065f, 6, 0x430665, 0, -1);
    STUB_BEGIN(); E_not_major(); E(0x75,0x0d);
    E(0xd1,0x64,0x24,0x2c, 0xd1,0x64,0x24,0x10); /* shl movement x/y,1 */
    EJMP(0x4306ce);
    ECOPY(0x43066e,7); EJMP(0x430675); site_hook(0x43066e,7);
    /* Reimu B auto-collect, Yukari warp state, option loss timer. */
    gate_block(0x43078f, 6, 0x4307ab, 0, -1);
    STUB_BEGIN(); E(0x9c); E_not_major(); E(0x75,0x02,0x9d,0xc3);
    E(0x9d); ECOPY(0x430e50,9); EJMP(0x430e59); site_hook(0x430e50,9);
    gate_block(0x430b48, 6, 0x430b4e, 0, -1);
    /* Options include per-call easing and shot-specific callbacks. Keep their
       update at 60 Hz; the player itself and its shots remain sub-stepped. */
    gate_block(0x430b4e, 6, 0x430d91, 0, -1);

    /* Fixed-point movement is in 1/128 px units. Carry sub-tick truncation. */
    movement_ftol(0x430722, 0x4864e0, 0);
    movement_ftol(0x430735, 0x4864e0, 1);

    /* Shared MotionState Cartesian integration (also used by player shots). */
    STUB_BEGIN();
    E(0xd9,0x43,0x0c); emit_factor(); E(0xd8,0x03,0xd9,0x1b);
    E(0xd9,0x43,0x10); emit_factor(); E(0xd8,0x43,0x04,0xd9,0x5b,0x04);
    E(0xd9,0x43,0x14); emit_factor(); E(0xd8,0x43,0x08,0xd9,0x5b,0x08);
    E(0x8b,0xf3); EJMP(0x4595b7); site_hook(0x45959c,27);

    /* Player damage-source acceleration and displacement. */
    STUB_BEGIN(); E(0xd9,0x47,0x18); emit_factor(); E(0x51,0xd8,0x47,0x14);
    EJMP(0x4315ac); site_hook(0x4315a5,7);
    STUB_BEGIN(); E(0xd9,0x47,0xe0); emit_factor(); E(0x8b,0x44,0x24,0x10,0xd8,0x00,0xd9,0x18);
    E(0xd9,0x47,0xe8); emit_factor(); E(0xd8,0x47,0xe4,0xd9,0x5f,0xe4);
    EJMP(0x4315e4); site_hook(0x4315d0,20);
    /* Damage-volume countdown (S4): tick by g_logical on boundary ticks only.
       The loop at 0x43155b..0x431652 keeps 1.0 on st(0) at 0x431641 (popped by 0x431580
       and re-pushed by 0x43160e/0x431619), so the minor-tick skip must push fld1. */
    STUB_BEGIN();
    E_not_major(); E(0x75, 0x07, 0xd9, 0xe8); EJMP(0x431641);
    E(0x8b, 0x57, 0x2c, 0x89, 0x57, 0x28);          /* mov edx,[edi+0x2c]; mov [edi+0x28],edx */
    E(0xb9); E32((uint32_t)(uintptr_t)&g_logical);  /* mov ecx,&g_logical */
    EJMP(0x4315ed); site_hook(0x4315e4, 9);
    /* Firing driver (S5, 0x434380, eax = player): run only on boundary ticks with game speed
       temporarily set to g_logical so shot-cycle tick and -14 rewind step in whole frames. */
    { uint8_t* fire_wrap = g_p;
      E_not_major();
      E(0x75, 0x03, 0x31, 0xc0, 0xc3);
      E(0xff, 0x35); E32(0x4a7948);
      E(0x50);
      E(0xa1); E32((uint32_t)(uintptr_t)&g_logical);
      E(0xa3); E32(0x4a7948);
      E(0x58);
      ECALL(0x434380);
      E(0x8f, 0x05); E32(0x4a7948);
      E(0xc3);
      site_call(0x431b15, fire_wrap); }
    /* Shot timer tick (S2, 0x434724): skip on minor ticks and tick by g_logical on boundary
       ticks so piercing/laser modulo-4 hit tests (0x433d60) land at exact 60 Hz DPS. */
    STUB_BEGIN();
    E_not_major(); EJCC(0x84, 0x43479d);
    E(0x8b, 0x4c, 0x24, 0x14, 0x8b, 0x56, 0xe4, 0x89, 0x11); /* mov ecx,[esp+0x14]; mov edx,[esi-0x1c]; mov [ecx],edx */
    E(0xb9); E32((uint32_t)(uintptr_t)&g_logical);
    EJMP(0x434730); site_hook(0x434724, 12);
    STUB_BEGIN(); E(0xd9,0x46,0x18); emit_factor(); E(0x51,0xd8,0x46,0x14);
    EJMP(0x434569); site_hook(0x434562,7);
    const uintptr_t turn_sites[]={0x4315af,0x43456c};
    for (int i=0;i<2;++i) {
        STUB_BEGIN(); ECOPY(turn_sites[i],3); emit_factor();
        ECOPY(turn_sites[i]+3,3); EJMP(turn_sites[i]+6); site_hook(turn_sites[i],6);
    }

    /* Bullet ex_wrap_x/y wrap counts (D1) and ANM wait offsets are constants, not rates. */
    uint8_t* add_constant=g_p;
    E(0x8b,0x46,0x04,0x89,0x06,0xd9,0x44,0x24,0x04,0xd8,0x0d); E32((uint32_t)(uintptr_t)&g_logical);
    E(0xd8,0x46,0x08,0xd9,0x56,0x08); ECALL(0x4864e0);
    E(0x89,0x46,0x04,0xc2,0x04,0x00);
    site_call(0x40aac0,add_constant); site_call(0x40ab4e,add_constant);
    site_call(0x4355cd,add_constant);

    /* Mesh distortion/UV callbacks consume random numbers or advance per call. */
    gate_callback(0x408070,7); gate_callback(0x452420,9);
    /* Shot callback table at 0x4a3a3c: homing turn/acceleration and gravity advance per call.
       Run only on boundary ticks with shot timer changed (0x434724 holds prev != cur on minor
       ticks); 0x435330 anchors an option's laser every tick and remains unguarded. */
    { const uintptr_t shot_cbs[] = { 0x434e30, 0x4352a0 };
      for (size_t i = 0; i < sizeof shot_cbs / sizeof *shot_cbs; ++i) {
          STUB_BEGIN(); E(0x9c);
          E_not_major(); E(0x75, 0x04, 0x9d, 0x31, 0xc0, 0xc3);
          E_timer_unchanged(R_EDX, 0, 4); E(0x75, 0x04, 0x9d, 0x31, 0xc0, 0xc3);
          E(0x9d); ECOPY(shot_cbs[i], 6); EJMP(shot_cbs[i] + 6); site_hook(shot_cbs[i], 6);
      } }
    gate_native_f10(0x42908a, 0x4290b2, 0x4c3dc0);
    stub_end();
    LOG("TH11 site patches installed (%u bytes of stubs)",(unsigned)g_stub_used);
}

/* Native placement at 0x4563a0 places a VM and, when it is a root VM ([vm+0x18] == 0),
   walks its flat child list at [vm+0x14] (identical intrusive doubly-linked list layout to TH10). */
static void th11_queue_vm_with_children(uint8_t* am, int id, const float delta[3]) {
    if (!id) return;
    uint8_t* vm = (uint8_t*)anm_get_vm(am, id);
    if (!vm) return;
    queue_sprite_offset(vm, 0x3e8, delta);
    if (*(const int*)(vm + 0x18) != 0) return;
    for (uint32_t* child = *(uint32_t**)(vm + 0x14); child; child = (uint32_t*)child[1])
        queue_sprite_offset((uint8_t*)child[0], 0x3e8, delta);
}

static void th11_queue_enemy_sprites(uint8_t* enemy, uint8_t* am, const float delta[3]) {
    const int* ids = (const int*)(enemy + 0x111c);
    for (int i = 0; i < 8; ++i) th11_queue_vm_with_children(am, ids[i], delta);
}

/* Eight options of 0xe4 at player+0x7570 (active +0x00, 1/128-px XY +0x5c, two VM ids +0xb0).
   0x430b4e is gated to boundary ticks, so interpolate their sprites across sub-ticks (R6). */
static struct { int32_t last[2], prev[2]; uint64_t seen; } th11_opt[8];
static void th11_queue_option_sprites(uint8_t* am, float alpha, int capture) {
    uint8_t* player = g_game->addr.player ? *(uint8_t**)g_game->addr.player : NULL;
    if (!player) return;
    for (int i = 0; i < 8; ++i) {
        const uint8_t* option = player + 0x7570 + i * 0xe4;
        if (!*(const uint32_t*)option) { th11_opt[i].seen = 0; continue; }
        if (capture || th11_opt[i].seen != g_sprite_frame) {
            const int32_t* pos = (const int32_t*)(option + 0x5c);
            int continuous = capture && th11_opt[i].seen && th11_opt[i].seen == g_sprite_frame - 1;
            memcpy(th11_opt[i].prev, continuous ? th11_opt[i].last : pos, sizeof th11_opt[i].prev);
            memcpy(th11_opt[i].last, pos, sizeof th11_opt[i].last);
            th11_opt[i].seen = g_sprite_frame;
        }
        if (fabsf(alpha - 1.0f) < 1e-6f) continue;
        float dx = (float)((int64_t)th11_opt[i].last[0] - th11_opt[i].prev[0]);
        float dy = (float)((int64_t)th11_opt[i].last[1] - th11_opt[i].prev[1]);
        if ((dx == 0.0f && dy == 0.0f) || fabsf(dx) > 6144.0f || fabsf(dy) > 6144.0f) continue;
        float scale = (alpha - 1.0f) / 128.0f;
        const float delta[3] = { dx * scale, dy * scale, 0.0f };
        const int* ids = (const int*)(option + 0xb0);
        for (int k = 0; k < 2; ++k) th11_queue_vm_with_children(am, ids[k], delta);
    }
}

/* AnmManager sprite quad builder (0x44f920) rounds all four corners via frndint (R2). */
static const uintptr_t th11_sprite_round_sites[] = { 0x44f92a, 0x44f938, 0x44f946, 0x44f954 };

static const struct node_class th11_classes[] = {
    /* func (UpdateFunc callback address) , mode , name */
    { 0x408ec0, MODE_SUB,   "BulletManager"   },
    { 0x431c50, MODE_SUB,   "Player"          },
    { 0x4064d0, MODE_FRAME, "Bomb"            },
    { 0x424090, MODE_SUB,   "ItemManager"     },
    { 0x424d70, MODE_SUB,   "LaserManager"    },
    { 0x41cfb0, MODE_FRAME, "Gui"             },
    { 0x403900, MODE_SUB,   "Stage"           },
    { 0x455120, MODE_SUB,   "AnmManagerWorld" },
    { 0x455130, MODE_SUB,   "AnmManagerUI"    },
    { 0x40e300, MODE_FRAME, "Spellcard"       },
    { 0x4111a0, MODE_FRAME, "EnemyManager"    },
    { 0x421b20, MODE_FRAME, "PlayerBomb?"     },
    { 0x420840, MODE_FRAME, "GameManager"     },
};

/* Dimming classes (DEVNOTES_RUNTIME 3b): ItemManager 25, LaserManager 27, BulletManager 29; the
   world's sprite layers run from 11 to 43. bullet.anm carries items (layer 9), bullets (15) and
   the effects; the player's shots are pl0X.anm layer 10. */
static const struct DimRule th11_dim_rules[] = {
    { 25, 25, NULL,          -1, -1, -1, -1, DIM_ITEMS },
    { 27, 29, NULL,          -1, -1, -1, -1, DIM_NONE },
    { 11, 43, "pl*.anm",     10, 10, -1, -1, DIM_PLAYER_SHOTS },
    { 11, 43, "pl*.anm",     -1, -1, -1, -1, DIM_NONE },
    { 11, 43, "enemy.anm",    6,  6, -1, -1, DIM_EFFECTS },      /* enemy.anm's effect layer under the enemies: spawn-in flashes, auras */
    { 11, 43, "enemy.anm",   -1, -1, -1, -1, DIM_NONE },
    { 11, 43, "bullet.anm",   9,  9, -1, -1, DIM_NONE },
    { 11, 43, "bullet.anm",  15, 15, 73, 74, DIM_NONE },       /* the player's hitbox: two sprites turning about the player while focused */
    { 11, 43, "bullet.anm",  -1, -1, -1, -1, DIM_EFFECTS },
};
static const struct GameProfile th11_profile = {
    .identity = &game_identities[GI_TH11],
    .addr = {
        .speed = 0x4a7948,
        .update_runner = 0x4c3234,
        .device = 0x4c3288,
        .pp = 0x4c3374,
        .window_flags = 0x4c3dc0,
        .frame_time = 0x4c3c38,
        .misc_flags = 0x4c3810,
        .raw_input = 0x4c92a8,
        .raw_pressed = 0x4c92b4,
        .replay_manager = 0x4a8eb8,
        .frame_fn = 0x446650,
        .enemy_manager = 0x4a8d7c,
        .anm_manager = 0x4c3268,
        .anm_get_vm = 0x4561e0,
        .game_input = 0x4c93c0,
        .option_flags = 0x4c3480,
        .autofocus = 0x4c93bc,
        .poll_input = 0x4576b0,
        .remove_node = 0x457080,
        .crit = 0x4c3a90,
        .crit_count = 0x4c3bb0,
        .gm_callback = 0x420840,
        .game_manager = 0x4a8e88,
        .record_callback = 0x436d20,
        .playback_callback = 0x436d30,
        .player_callback = 0x431c50,
        .game_pressed = 0x4c93cc,
        .game_released = 0x4c93d0,
        .player = 0x4a8eb4,
        .frame_context_ptr = 0x4c37cc,
        .frame_flag = 0x4c37d0,
        .frame_context_value = 0x4c359c,
        .cleanup_fn = 0x459430,
        .cleanup_this = 0x4c3a70,
        .replay_save = 0x436420,
        .replay_load = 0x436b60,
        .frame_calls = {0x44587e,0x44589b,0x4458a7},
        .replay_saves = {0x42d2ae,0x42e21b,0x42ef4b,0x4403c5},
        .replay_load_calls = {0x435a0d, 0x435c2e},   /* play, modes 1 and 2 */
        .runner_fn = 0x456cb0, .runner_ret = 0x456deb,
        .screenshot_fn = 0x429ca0, .screenshot_call = 0x446901,
        .latency_cmp = 0x446799,
    },
    .layout = {
        .runner_ending = 0x48, .gm_pause_flags = 0x60, .input_size = 0x130, .input_width = 4,
        .replay_stage = 0x1d4,
        .replay_frame = 0x1cc,
        .replay_stages = 0x1c,
        .player_timer = 0x94c,
        .enemy_flags = 0x25bc,
        .enemy_position = 0x1070,
        .enemy_skip_mask = 0x400000,
    },
    .speed_sites = th11_speed_sites, .speed_site_count = sizeof th11_speed_sites / sizeof *th11_speed_sites,
    .critical_flag_mask = 0x8000, .runner_return8_ends = 1,
    .classes = th11_classes, .class_count = sizeof th11_classes / sizeof *th11_classes,
    .mask_minor_player_edges = 1, .d3dx = "d3dx9_37.dll",
    /* 0 because TH11 has no F10 of its own. Its window procedure handles WM_SYSCOMMAND and
       swallows SC_KEYMENU so that F10 does not open keyboard menu mode, and nothing in the
       executable compares anything against VK_F10 or indexes a key array at 0x79. The flag said
       1 for TH11, TH12, TH13 and TH14 alike; TH14 was found to be wrong when a player pressed
       F10 and nothing happened, and the same check clears the other three. */
    .native_size_cycle = 0,
    .sprite_round_sites = th11_sprite_round_sites,
    .sprite_round_count = sizeof th11_sprite_round_sites / sizeof *th11_sprite_round_sites,
    .draw = { .dispatch = 0x456e81, .dispatch_len = 8, .node_reg = R_ESI, .prio_off = 0, .flush_fn = 0x44fd10, .flush_reg = R_ESI, .flush_this = 0x4c3268, .world_prio = 11, .rules = th11_dim_rules, .rule_count = sizeof th11_dim_rules / sizeof *th11_dim_rules, .special_name = NULL,
              .vm_draw = 0x451ef0, .vm_draw_len = 6, .vm_reg = R_EAX, .vm_anm_off = 0x3b0, .vm_layer_off = 0x20, .vm_script_off = 0x3a2 },
    .install_sites = th11_install_sites,
    .queue_enemy_sprites = th11_queue_enemy_sprites,
    .queue_option_sprites = th11_queue_option_sprites,
};
