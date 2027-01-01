static int test_frame_calls,test_sub_calls,test_result,test_edges;
static uint32_t test_held,test_released;
static int __thiscall fake_frame(void* arg) {++test_frame_calls;return test_result;}
static int __thiscall fake_sub(void* arg) {
    ++test_sub_calls;
    assert(G_GAME_SPEED==g_logical*g_dt);
    test_edges=input_read(g_game->addr.game_pressed);
    test_held=G_GAME_INPUT;
    test_released=input_read(g_game->addr.game_released);
    return 1;
}
/* These tests drive the runner through the profile's own globals, which is the point: the
   macros that read them are part of what is under test. A game whose structures are not
   described yet has zeroes there, so the fields get somewhere real to point and the described
   path is still exercised end to end.

   This is a fixture convenience and nothing more. It is emphatically NOT the answer to "what
   happens when a profile leaves an address out" -- that is test_runner_undescribed() below,
   and handing the fixture an address instead of writing that test is how TH14 shipped a build
   that page-faulted on its first tick. */
static uint8_t test_missing_globals[7][8];
static void test_fill_missing(struct GameProfile* g) {
    uintptr_t* fields[] = { &g->addr.speed, &g->addr.player, &g->addr.enemy_manager, &g->addr.game_manager,
                            &g->addr.game_input, &g->addr.game_pressed, &g->addr.game_released };
    for (size_t i=0;i<sizeof fields/sizeof *fields;++i)
        if (!*fields[i]) *fields[i]=(uintptr_t)test_missing_globals[i];
}
static void test_runner(void) {
    const struct GameProfile* real=g_game;
    if (real->identity->id >= 10) assert(real->mask_minor_player_edges);
    struct GameProfile game=*real;
    struct node_class classes[]={{(uintptr_t)fake_frame,MODE_FRAME,"Frame"},{(uintptr_t)fake_sub,MODE_SUB,"Sub"}};
    game.classes=classes;game.class_count=2;game.addr.player_callback=(uintptr_t)fake_sub;
    test_fill_missing(&game);
    g_game=&game;g_sub_enabled[0]=g_sub_enabled[1]=1;
    uint8_t runner[0x60]={0},manager[0x100]={0};
    assert(game.layout.gm_pause_flags + 4 <= sizeof manager);
    assert(game.layout.runner_next + 4 <= sizeof runner && game.layout.runner_ending + 4 <= sizeof runner);
    /* The game initialises its critical section at startup; the fixture is bare memory. TH11
       and TH12 only enter it when misc_flags has 0x8000 set, which this test never sets, so
       they never noticed. TH10's runner enters it unconditionally -- confirmed at the
       instruction level, `push 0x492274; call EnterCriticalSection` with no flag test -- and
       EnterCriticalSection on a zeroed section waits forever. */
    InitializeCriticalSection((LPCRITICAL_SECTION)game.addr.crit);
    struct UpdateFunc frame={0},sub={0};
    frame.flags=sub.flags=2;frame.func=fake_frame;sub.func=fake_sub;
    struct ListNode second={&sub,NULL,NULL},first={&frame,&second,NULL};
    *(struct ListNode**)(runner+0x18)=&first;G_UPDATE_RUNNER=runner;
    G_MISC_FLAGS=0;G_REPLAY_MANAGER=NULL;G_ENEMY_MANAGER=NULL;*(void**)game.addr.player=NULL;
    cfg.substep=1;cfg.subtick_input=0;g_major=1;g_skip_update=0;g_dt=0.25f;g_logical=1;
    uint32_t held=1u|IN_FOCUS|0x10u;
    input_write(game.addr.game_pressed,2);input_write(game.addr.game_released,4);set_game_input(held|2u);
    test_result=1;test_frame_calls=test_sub_calls=0;
    assert(hfr_runner(runner)==2 && test_frame_calls==1 && test_sub_calls==1 && test_edges==2);
    assert(test_held==(held|2u) && test_released==4);
    g_major=0;assert(hfr_runner(runner)==2 && test_frame_calls==1 && test_sub_calls==2);
    assert(test_edges==(game.mask_minor_player_edges?0:2));
    assert(test_released==(game.mask_minor_player_edges?0:4));
    assert(test_held==(game.mask_minor_player_edges?held:(held|2u)));
    assert(input_read(game.addr.game_pressed)==2 && input_read(game.addr.game_released)==4 && G_GAME_INPUT==(held|2u));
    assert(G_GAME_SPEED==1);
    g_skip_update=1;assert(hfr_runner(runner)==1 && test_sub_calls==2);g_skip_update=0;
    g_major=1;test_result=3;assert(hfr_runner(runner)==1 && test_sub_calls==2);
    g_major=0;assert(hfr_runner(runner)==1 && test_sub_calls==2);
    /* A new pause raised between boundary ticks must cut off the player. */
    g_stop_id=NULL;game.addr.gm_callback=(uintptr_t)fake_frame;
    *(void**)game.addr.game_manager=manager;*(uint32_t*)(manager+game.layout.gm_pause_flags)=0x10;
    assert(hfr_runner(runner)==1 && test_sub_calls==2);
    *(uint32_t*)(manager+game.layout.gm_pause_flags)=0;test_result=1;
    assert(hfr_runner(runner)==2 && test_sub_calls==3);
    DeleteCriticalSection((LPCRITICAL_SECTION)game.addr.crit);
    memset((void*)game.addr.crit, 0, sizeof(CRITICAL_SECTION));   /* keep the fixture dump comparable between runs */
    G_UPDATE_RUNNER=NULL;*(void**)game.addr.game_manager=NULL;g_game=real;g_stop_id=NULL;g_major=1;g_dt=1;
    puts("PASS: shared runner boundary/minor/duplicate ticks, input edges, list stop and immediate pause");
}

/* The native VM lookup takes the id on the stack and the manager in EDX or ECX. */
static void __attribute__((naked, used)) test_enemy_vm_lookup_edx(void) {
    __asm__ volatile ("mov 4(%esp), %eax\n\tmov (%edx,%eax,4), %eax\n\tret $4");
}
static void __attribute__((naked, used)) test_enemy_vm_lookup_ecx(void) {
    __asm__ volatile ("mov 4(%esp), %eax\n\tmov (%ecx,%eax,4), %eax\n\tret $4");
}

static void test_sprite_position(const float* position, const float native[3], const float* delta) {
    for (int axis = 0; axis < 3; ++axis)
        assert(position[axis] == native[axis] + (delta ? delta[axis] : 0.0f));
}

static void test_enemy_sprite_placement(void) {
    static const struct {
        unsigned game;
        size_t ids, vm_position, options;
    } layouts[] = {
        {11, 0x111c, 0x3e8, 0},
        {12, 0x1120, 0x430, 0},
        {13, 0x130c, 0x574, 0},
        {14, 0x1314, 0x59c, 0xd6ec},
        {15, 0x1330, 0x5ec, 0x668},
        {16, 0x1330, 0x5e0, 0x660},
        {18, 0x1350, 0x5f0, 0x670}
    };
    const struct GameProfile* original = g_game;
    size_t layout = 0;
    while (layout < sizeof layouts / sizeof *layouts && layouts[layout].game != original->identity->id) ++layout;
    if (layout == sizeof layouts / sizeof *layouts) return;

    struct GameProfile game = *original;
    uint32_t enemy_data[0x6380 / sizeof(uint32_t)] = {0};
    uint32_t enemy_manager_data[0x200 / sizeof(uint32_t)] = {0};
    uint32_t player_data[0xe000 / sizeof(uint32_t)] = {0};
    uint8_t* enemy = (uint8_t*)enemy_data;
    uint8_t* enemy_manager = (uint8_t*)enemy_manager_data;
    uint8_t* player = (uint8_t*)player_data;
    uintptr_t enemy_node[] = {(uintptr_t)enemy, 0};
    uint32_t enemy_list = game.layout.enemy_list ? game.layout.enemy_list : 0x68;
    *(uintptr_t*)(enemy_manager + enemy_list) = (uintptr_t)enemy_node;

    float sprites[3][0x600 / sizeof(float)] = {{0}};
    void* vm_table[] = {NULL, sprites[0], sprites[1], sprites[2]};
    uint8_t* anm_manager = (uint8_t*)vm_table;
    game.addr.enemy_manager = (uintptr_t)&enemy_manager;
    game.addr.anm_manager = (uintptr_t)&anm_manager;
    game.addr.player = (uintptr_t)&player;
    game.addr.anm_get_vm = (uintptr_t)(game.anm_get_vm_ecx ? test_enemy_vm_lookup_ecx : test_enemy_vm_lookup_edx);
    memset(&game.draw, 0, sizeof game.draw);
    g_game = &game;

    int* ids = (int*)(enemy + layouts[layout].ids);
    uintptr_t child_node[] = {(uintptr_t)sprites[1], 0};
    ids[0] = 1;
    if (original->identity->id == 11) *(uintptr_t*)((uint8_t*)sprites[0] + 0x14) = (uintptr_t)child_node;
    else ids[3] = 2;  /* A separate animation such as Kyouko's ring. */
    int32_t* option_position = NULL;
    if (layouts[layout].options) {
        uint8_t* option = player + layouts[layout].options;
        *(int*)option = 1;
        *(int*)(option + 0xb0) = 3;
        option_position = (int32_t*)(option + 0x5c);
    }

    /* Use the final anchors that native placement and animation calculated, including
       per-sprite offsets, parent motion and screen-space translation. */
    const float native[3][3] = {{-97, 140, 1}, {96, 162, 3}, {48, 155, 5}};
    float* positions[3];
    for (int i = 0; i < 3; ++i) {
        positions[i] = (float*)((uint8_t*)sprites[i] + layouts[layout].vm_position);
        memcpy(positions[i], native[i], sizeof native[i]);
    }
    cfg.substep = cfg.enemy_interp = 1;
    g_logic_rate = 160;
    g_major = 1;
    g_skip_update = 0;
    g_dt = 0.25f;
    reset_enemy_interp();
    enemy_interp(0);
    assert(!g_sprite_offset_count);   /* newly seen objects */

    float* enemy_position = (float*)(enemy + game.layout.enemy_position);
    enemy_position[0] = 16;
    enemy_position[1] = 8;
    enemy_position[2] = 4;
    if (option_position) { option_position[0] = 16 * 128; option_position[1] = -4 * 128; }
    enemy_interp(0.25);
    for (int i = 0; i < 3; ++i) test_sprite_position(positions[i], native[i], NULL);

    const float delta[] = {-12, -6, -3};
    g_draw_prio = 12;
    g_vm = (uint8_t*)sprites[0];
    assert(dim_vm_enter(0x1234) == 1);
    test_sprite_position(positions[0], native[0], delta);
    assert(dim_vm_enter(0x2345) == 1); /* re-entering the same VM applies its motion only once */
    test_sprite_position(positions[0], native[0], delta);
    assert(dim_vm_exit() == 0x2345);
    test_sprite_position(positions[0], native[0], delta);

    g_vm = (uint8_t*)sprites[1];
    assert(dim_vm_enter(0x3456) == 1);
    test_sprite_position(positions[1], native[1], delta);
    assert(dim_vm_exit() == 0x3456);
    test_sprite_position(positions[1], native[1], NULL);
    test_sprite_position(positions[0], native[0], delta);
    assert(dim_vm_exit() == 0x1234);
    for (int i = 0; i < 3; ++i) test_sprite_position(positions[i], native[i], NULL);

    const float option_delta[] = {-12, 3, 0};
    g_vm = (uint8_t*)sprites[2];
    assert(dim_vm_enter(0x4567) == 1);
    test_sprite_position(positions[2], native[2], option_position ? option_delta : NULL);
    assert(dim_vm_exit() == 0x4567);
    test_sprite_position(positions[2], native[2], NULL);

    /* Depth-32 VM stack overflow must return 0 cleanly without overwriting return addresses. */
    g_vm = (uint8_t*)sprites[0];
    for (int d = 0; d < 32; ++d) assert(dim_vm_enter(0x8000u + (uint32_t)d) == 1);
    assert(dim_vm_enter(0x9999u) == 0);
    for (int d = 31; d >= 0; --d) assert(dim_vm_exit() == 0x8000u + (uint32_t)d);
    test_sprite_position(positions[0], native[0], NULL);

    /* Dimming flush flag stays 0 when all dim sliders and debug are off, and flips on when needed. */
    memset(cfg.dim, 0, sizeof cfg.dim);
    cfg.debug = 0;
    dim_update_flush_flag();
    assert(!g_dim_flush_enabled);
    cfg.dim[DIM_ITEMS] = 50;
    dim_update_flush_flag();
    assert(g_dim_flush_enabled);
    cfg.dim[DIM_ITEMS] = 0;
    dim_update_flush_flag();
    assert(!g_dim_flush_enabled);

    g_skip_update = 1;
    enemy_interp(0.25);
    g_vm = (uint8_t*)sprites[0];
    assert(dim_vm_enter(0x5678) == 1);
    test_sprite_position(positions[0], native[0], delta);
    assert(dim_vm_exit() == 0x5678);
    enemy_interp(1.0);                /* phase 1.0: the VM already has its native position */
    assert(!g_sprite_offset_count);
    g_skip_update = 0;
    enemy_position[0] += 49;
    enemy_interp(0);
    assert(!g_sprite_offset_count);   /* teleport */

    enemy_position[0] += 12;
    reset_enemy_interp();
    enemy_interp(0);
    assert(!g_sprite_offset_count);   /* a stage start breaks history even with reused addresses */

    enemy_position[0] += 12;
    enemy_interp(0);
    assert(g_sprite_offset_count);
    /* Uniform non-60-multiple interpolation steps (144 Hz): no clamping plateaus. */
    {
        float prev_x = 0.0f, min_step = 1e9f, max_step = 0.0f;
        int samples = 0;
        set_logic_rate(144);
        schedule_reset_here();
        reset_enemy_interp();
        enemy_position[0] = 0.0f;
        enemy_position[1] = 0.0f;
        enemy_position[2] = 0.0f;
        g_major = 1; g_skip_update = 0;
        enemy_interp(0.0);
        for (int t = 0; t < 24; ++t) {
            advance_tick();
            if (g_major) enemy_position[0] += 10.0f;
            enemy_interp(g_phase);
            float shown_x = enemy_position[0];
            if (g_sprite_offset_count) {
                /* Offset applied to sprite 0 equals enemy motion delta. */
                g_vm = (uint8_t*)sprites[0];
                assert(dim_vm_enter(0x7001) == 1);
                shown_x += positions[0][0] - native[0][0];
                assert(dim_vm_exit() == 0x7001);
            }
            if (t > 2) {
                float step = shown_x - prev_x;
                if (step < min_step) min_step = step;
                if (step > max_step) max_step = step;
                ++samples;
            }
            prev_x = shown_x;
        }
        assert(samples >= 15 && min_step > 0.0f && max_step / min_step < 1.15f);
    }
    g_logic_rate = 60;
    enemy_interp(0);
    assert(!g_sprite_offset_count);   /* the stock replay path never shifts sprites */

    reset_enemy_interp();
    g_vm = NULL;
    g_draw_prio = -1;
    g_dt = 1.0f;
    g_game = original;
    puts("PASS: native sprite anchors survive update, nested drawing, duplicate frames and scene resets");
}

/* A profile that describes the scheduler and nothing else. Every optional address is zero and
   the ini has both sub-step switches on, which is exactly the state TH14 shipped in: the pass
   must run, take its minor ticks, and touch none of them. The crash this exists for was
   set_factor writing the game speed through a null addr.speed, on the first tick, inside the
   first call the frame function makes. */
static int test_bare_calls;
static int __thiscall fake_bare(void* arg) { ++test_bare_calls; return 1; }
static void test_runner_undescribed(void) {
    const struct GameProfile* real=g_game;
    struct GameProfile game=*real;
    game.classes=NULL;game.class_count=0;game.queue_enemy_sprites=NULL;game.queue_option_sprites=NULL;game.update_only=NULL;
    game.addr.speed=0;game.addr.player=0;game.addr.player_callback=0;
    game.addr.enemy_manager=0;game.addr.anm_manager=0;
    game.addr.game_manager=0;game.addr.gm_callback=0;
    game.addr.game_input=0;game.addr.game_pressed=0;game.addr.game_released=0;
    game.addr.poll_input=0;game.addr.record_callback=0;game.addr.playback_callback=0;
    g_game=&game;
    InitializeCriticalSection((LPCRITICAL_SECTION)game.addr.crit);
    uint8_t runner[0x60]={0};
    struct UpdateFunc a={0},b={0};
    a.flags=b.flags=2;a.func=fake_bare;b.func=fake_bare;
    struct ListNode second={&b,NULL,NULL},first={&a,&second,NULL};
    *(struct ListNode**)(runner+0x18)=&first;G_UPDATE_RUNNER=runner;
    G_MISC_FLAGS=0;G_REPLAY_MANAGER=NULL;
    cfg.substep=1;cfg.subtick_input=1;g_skip_update=0;g_dt=0.25f;g_logical=1;
    /* A boundary tick runs both nodes; every callback is unclassified, so both are MODE_FRAME. */
    g_major=1;test_bare_calls=0;assert(hfr_runner(runner)==2 && test_bare_calls==2);
    /* And a minor tick runs none of them, and must reach the end rather than a null write. */
    g_major=0;test_bare_calls=0;assert(hfr_runner(runner)==2 && test_bare_calls==0);
    /* The catch-up tick is the other thing the frame hook calls on its own initiative, and
       the second TH14 crash: it sets up the game's frame context by hand through three
       addresses and may call the game's cleanup through two more. It has to decline, not
       fault, and the frame hook has to stop asking for extra ticks once it does. */
    game.addr.frame_context_ptr=0;game.addr.frame_flag=0;game.addr.frame_context_value=0;
    game.addr.cleanup_fn=0;game.addr.cleanup_this=0;
    assert(!catchup_available());
    g_major=1;test_bare_calls=0;
    assert(update_only_tick()==0 && test_bare_calls==0);
    /* And the debug stats line, which is where the third crash lived: it prints the game's
       input word, and had been reading it through a null addr.game_input. Only reachable with
       debug on, which is exactly when a new game is being worked out. Drive it across a window
       boundary so the once-a-second block actually runs. */
    cfg.debug=1;
    /* The line is only printed when the game has a replay manager, so the fixture needs one --
       without it the crash this covers is simply not reached, which is how a first attempt at
       this test passed with the guard removed. */
    uint8_t fake_rm[0x300]={0};
    assert(game.layout.replay_mode + 4 <= sizeof fake_rm &&
           game.layout.replay_stage + 4 <= sizeof fake_rm &&
           game.layout.replay_frame + 4 <= sizeof fake_rm);
    G_REPLAY_MANAGER=fake_rm;
    g_stat_last=0;g_rate_win_start=0;limiter_stats(6.0);   /* the block runs every five seconds */
    limiter_stats(12.0);                                    /* ... and this one prints the stats line too */
    cfg.debug=0;G_REPLAY_MANAGER=NULL;
    DeleteCriticalSection((LPCRITICAL_SECTION)game.addr.crit);
    memset((void*)game.addr.crit,0,sizeof(CRITICAL_SECTION));
    G_UPDATE_RUNNER=NULL;g_game=real;g_major=1;g_dt=1;g_stop_id=NULL;
    /* ... and the answer for the real profile is whatever that profile actually says, which
       is the point: TH10-13 describe these, TH14 does not, and TH18 brings its own catch-up
       tick (update_only) instead; all three are legitimate. */
    assert(catchup_available() == (real->update_only || (real->addr.frame_context_ptr && real->addr.frame_flag &&
                                   real->addr.frame_context_value && real->addr.cleanup_fn &&
                                   real->addr.cleanup_this) ? 1 : 0));
    puts("PASS: a profile that describes only the scheduler survives a pass and a catch-up tick, writing through none of the addresses it lacks");
}

/* The same decisions for an engine that keeps its own runner (GameProfile.runner_wrap): the
   adapter hooks the runner's entry, its node call and its exit and points them at
   hfr_wrap_begin/_node/_end. Nodes are cdecl there. What the game's loop does with the
   answers is the game's; what is tested is the answers: a per-frame node is called on the
   frame's first tick and answered "continue" (1) on the others, a sub-stepped node is called
   on all of them at the sub-step's share of the game speed, a skipped pass calls nothing, and
   a node that ended the list on the first tick cuts it (3) at the same place on the rest. */
static int __cdecl fake_frame_cdecl(void* arg) {++test_frame_calls;return test_result;}
static int __cdecl fake_sub_cdecl(void* arg) {
    ++test_sub_calls;
    assert(G_GAME_SPEED==g_logical*g_dt);
    test_edges=input_read(g_game->addr.game_pressed);
    return 1;
}
static void test_runner_wrapped(void) {
    const struct GameProfile* real=g_game;
    struct GameProfile game=*real;
    struct node_class classes[]={{(uintptr_t)fake_frame_cdecl,MODE_FRAME,"Frame"},{(uintptr_t)fake_sub_cdecl,MODE_SUB,"Sub"}};
    game.classes=classes;game.class_count=2;game.addr.player_callback=(uintptr_t)fake_sub_cdecl;
    game.addr.record_callback=game.addr.playback_callback=0;game.queue_enemy_sprites=NULL;
    test_fill_missing(&game);
    g_game=&game;g_sub_enabled[0]=g_sub_enabled[1]=1;
    if (game.addr.replay_manager) G_REPLAY_MANAGER=NULL;
    *(void**)game.addr.player=NULL;
    cfg.substep=1;cfg.subtick_input=0;g_skip_update=0;g_dt=0.25f;g_logical=1;
    input_write(game.addr.game_pressed,2);input_write(game.addr.game_released,4);set_game_input(2);
    int arg_a=0,arg_b=0;
    test_result=1;test_frame_calls=test_sub_calls=0;
    g_major=1;assert(hfr_wrap_begin()==0);
    assert(hfr_wrap_node((uint32_t)(uintptr_t)fake_frame_cdecl,&arg_a)==1 && test_frame_calls==1);
    assert(hfr_wrap_node((uint32_t)(uintptr_t)fake_sub_cdecl,&arg_b)==1 && test_sub_calls==1 && test_edges==2);
    hfr_wrap_end();assert(G_GAME_SPEED==1);
    g_major=0;assert(hfr_wrap_begin()==0);
    assert(hfr_wrap_node((uint32_t)(uintptr_t)fake_frame_cdecl,&arg_a)==1 && test_frame_calls==1);
    assert(hfr_wrap_node((uint32_t)(uintptr_t)fake_sub_cdecl,&arg_b)==1 && test_sub_calls==2);
    assert(test_edges==(game.mask_minor_player_edges?0:2));
    hfr_wrap_end();
    assert(input_read(game.addr.game_pressed)==2 && input_read(game.addr.game_released)==4 && G_GAME_INPUT==2);
    assert(G_GAME_SPEED==1);
    g_skip_update=1;assert(hfr_wrap_begin()==1 && test_sub_calls==2);g_skip_update=0;
    /* The per-frame node ends the list on the first tick: the same node cuts it on the others. */
    g_major=1;test_result=3;assert(hfr_wrap_begin()==0);
    assert(hfr_wrap_node((uint32_t)(uintptr_t)fake_frame_cdecl,&arg_a)==3 && test_frame_calls==2);hfr_wrap_end();
    g_major=0;assert(hfr_wrap_begin()==0);
    assert(hfr_wrap_node((uint32_t)(uintptr_t)fake_frame_cdecl,&arg_a)==3 && test_frame_calls==2);hfr_wrap_end();
    /* ... and the same function with another argument is another node. */
    g_major=0;assert(hfr_wrap_begin()==0);
    assert(hfr_wrap_node((uint32_t)(uintptr_t)fake_frame_cdecl,&arg_b)==1 && test_frame_calls==2);hfr_wrap_end();
    g_game=real;g_stop_id=NULL;g_major=1;g_dt=1;
    puts("PASS: wrapped runner boundary/minor/skipped ticks, input edges and the list cut");
}

/* ---------------------------------------------------------------- the runner's ending
   The replacement runner is entered by a jump written over the game's own, so the whole
   function is ours from that point -- including its last instruction, where thprac puts its
   menu hook in all four games. It must therefore finish on the game's instruction and not on
   one of its own. Three things to establish: the profile points at a real ending, the choice
   falls back rather than jumping somewhere arbitrary when it does not, and the thunk actually
   lands there with the stack the calling convention promises and the return value intact. */
int test_tail_reached, test_tail_esp;
__asm__(
    ".intel_syntax noprefix\n"
    ".globl _test_tail_pad\n_test_tail_pad:\n"       /* stands in for a game's `ret` ... */
    "  inc dword ptr [_test_tail_reached]\n  ret\n"
    ".globl _test_tail_pad4\n_test_tail_pad4:\n"     /* ... and for TH10's `ret 4` */
    "  inc dword ptr [_test_tail_reached]\n  ret 4\n"
    /* The three ways the game enters the runner: its argument in EBX, on the stack, or -- TH14
       on -- in ECX. Each is a separate thunk in update_runner.c and so a separate caller here;
       an untested one is how a game gets a runner that reads the wrong pointer every frame. */
    ".globl _test_call_runner_ecx_entry\n_test_call_runner_ecx_entry:\n"
    "  mov ecx, [esp+4]\n"
    "  mov [_test_tail_esp], esp\n  call _hfr_runner_ecx_entry\n  sub [_test_tail_esp], esp\n"
    "  ret\n"
    /* The two ways the game enters the runner: its argument in EBX, or on the stack. */
    ".globl _test_call_runner_entry\n_test_call_runner_entry:\n"
    "  push ebx\n  mov ebx, [esp+8]\n"
    "  mov [_test_tail_esp], esp\n  call _hfr_runner_entry\n  sub [_test_tail_esp], esp\n"
    "  pop ebx\n  ret\n"
    ".globl _test_call_runner_stack_entry\n_test_call_runner_stack_entry:\n"
    "  push dword ptr [esp+4]\n"
    "  mov [_test_tail_esp], esp\n  call _hfr_runner_stack_entry\n  sub [_test_tail_esp], esp\n"
    "  ret\n"
    ".att_syntax\n"
);
extern int test_call_runner_entry(void* runner);
extern int test_call_runner_stack_entry(void* runner);
extern int test_call_runner_ecx_entry(void* runner);
extern void test_tail_pad(void), test_tail_pad4(void);

static void test_runner_tail(void) {
    int stack = g_game->runner_arg == RUNNER_ARG_STACK;
    uintptr_t tail = g_game->addr.runner_ret;
    /* The profile's ending is inside the game, past the runner's entry, and is the return
       instruction that matches how the runner takes its argument. */
    assert(tail > g_game->addr.runner_fn && tail < 0x400000 + g_game->identity->image_size);
    assert(*(uint8_t*)tail == (stack ? 0xc2 : 0xc3));
    if (stack) assert(*(uint16_t*)(tail + 1) == 4);
    /* Someone else's breakpoint on that instruction is the case this exists for, not a
       reason to stop using it. Anything that is not an ending at all is. */
    uint8_t real = *(uint8_t*)tail;
    assert(runner_tail_usable(tail, stack));
    *(uint8_t*)tail = 0xcc; assert(runner_tail_usable(tail, stack));
    *(uint8_t*)tail = 0x90; assert(!runner_tail_usable(tail, stack));
    runner_tail_select(); assert(g_runner_tail == (stack ? (void*)hfr_runner_tail_ret4 : (void*)hfr_runner_tail_ret));
    *(uint8_t*)tail = real;
    runner_tail_select(); assert(g_runner_tail == (void*)tail);
    assert(!runner_tail_usable(0, stack));

    /* And now run it. The same fixture test_runner() uses: two nodes, both called, so the
       pass returns 2 and a tail that never ran would be visible as a missing count. */
    const struct GameProfile* real_game = g_game;
    struct GameProfile game = *real_game;
    struct node_class classes[] = {{(uintptr_t)fake_frame,MODE_FRAME,"Frame"},{(uintptr_t)fake_sub,MODE_SUB,"Sub"}};
    game.classes=classes;game.class_count=2;game.addr.player_callback=(uintptr_t)fake_sub;
    test_fill_missing(&game);
    g_game=&game;g_sub_enabled[0]=g_sub_enabled[1]=1;
    InitializeCriticalSection((LPCRITICAL_SECTION)game.addr.crit);
    uint8_t runner[0x60]={0};
    struct UpdateFunc frame={0},sub={0};
    frame.flags=sub.flags=2;frame.func=fake_frame;sub.func=fake_sub;
    struct ListNode second={&sub,NULL,NULL},first={&frame,&second,NULL};
    *(struct ListNode**)(runner+0x18)=&first;G_UPDATE_RUNNER=runner;
    G_MISC_FLAGS=0;G_REPLAY_MANAGER=NULL;G_ENEMY_MANAGER=NULL;*(void**)game.addr.player=NULL;
    cfg.substep=1;cfg.subtick_input=0;g_major=1;g_skip_update=0;g_dt=0.25f;g_logical=1;
    test_result=1;test_frame_calls=test_sub_calls=0;test_tail_reached=0;

    /* A stand-in ending, which records that it ran. The stack it leaves behind is the whole
       point: nothing but the game's own epilogue may have moved it. */
    g_runner_tail = stack ? (void*)test_tail_pad4 : (void*)test_tail_pad;
    int r = stack ? test_call_runner_stack_entry(runner)
          : real_game->runner_arg == RUNNER_ARG_ECX ? test_call_runner_ecx_entry(runner)
          : test_call_runner_entry(runner);
    assert(test_tail_reached == 1);              /* the pass ended on it, not on a ret of ours */
    assert(r == 2);                              /* ... and the return value survived the jump */
    assert(test_tail_esp == (stack ? -4 : 0));   /* cdecl leaves the argument, `ret 4` takes it */

    /* And now the game's own bytes. The harness maps the game as inert data and never
       executes it in place, so they are copied somewhere executable and jumped to there --
       which is the same three bytes reaching the same processor, and would catch an ending
       that returns but does not unwind the stack the way the game's callers expect. */
    uint8_t* copy = VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    assert(copy);
    memcpy(copy, (void*)tail, 3);
    g_runner_tail = copy;
    test_frame_calls=test_sub_calls=0;
    r = stack ? test_call_runner_stack_entry(runner) : test_call_runner_entry(runner);
    assert(r == 2 && test_tail_esp == (stack ? -4 : 0));
    VirtualFree(copy, 0, MEM_RELEASE);

    DeleteCriticalSection((LPCRITICAL_SECTION)game.addr.crit);
    memset((void*)game.addr.crit, 0, sizeof(CRITICAL_SECTION));
    G_UPDATE_RUNNER=NULL;g_game=real_game;g_stop_id=NULL;g_major=1;g_dt=1;g_runner_tail=NULL;
    printf("PASS: the update pass ends on the game's own instruction at 0x%06x, stack and result intact\n",
           (unsigned)tail);
}
