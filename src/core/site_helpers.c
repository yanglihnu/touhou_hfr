static void emit_factor(void) { E(0xd8, 0x0d); E32((uint32_t)(uintptr_t)&g_factor); }
/* Carry the extra truncation introduced by dividing fixed-point player movement.
   Keep the game's exact conversion at stock speed, including native slow motion. */
static void movement_ftol(uintptr_t addr, uintptr_t ftol, unsigned axis) {
    uint8_t* st = g_p;
    E(0x81,0x3d); E32((uint32_t)(uintptr_t)&g_factor); E32(0x3f800000);
    E(0x75,0x05); EJMP(ftol);
    E(0xd8,0x05); E32((uint32_t)(uintptr_t)&g_move_residual[axis]); E(0xd9,0xc0);
    ECALL(ftol); E(0x50,0xdb,0x04,0x24,0x58,0xde,0xe9);
    E(0xd9,0x1d); E32((uint32_t)(uintptr_t)&g_move_residual[axis]); E(0xc3);
    site_call(addr,st);
}

/* Gate a straight-line block; preserve the incoming flags on both branches.
   timer < 0 selects the global frame boundary, otherwise use the object's timer. */
static void gate_prefix(uintptr_t skip, int reg, int timer) {
    E(0x9c);
    if (timer < 0) E_not_major(); else E_timer_unchanged(reg, timer, timer + 4);
    E(0x75, 0x06, 0x9d); EJMP(skip);
    E(0x9d);
}
static void gate_block(uintptr_t addr, size_t n, uintptr_t skip, int reg, int timer) {
    STUB_BEGIN(); gate_prefix(skip, reg, timer); ECOPY(addr, n); EJMP(addr + n); site_hook(addr, n);
}

/* TH10-13 dispatch on EAX. Keep the common shot, animation and timer tail on every tick. */
static void gate_player_state(uintptr_t addr, uintptr_t tail) {
    STUB_BEGIN(); E(0x9c, 0x83, 0xf8, 0x01);        /* pushfd; cmp eax,1 */
    E(0x74, 0x0f);                                  /* alive: dispatch on every tick */
    E_not_major(); E(0x75, 0x06, 0x9d); EJMP(tail); /* minor non-alive: restore flags and skip */
    E(0x9d); ECOPY(addr, 7);                         /* popfd; original jump table */
    site_hook(addr, 7);
}

static const float player_timer_zero = 0.0f;
static int g_player_timer_prev_frame;

/* The death and stage-clear scripts (states 2 and 3) test exact integer frames. At a fractional
   refresh ratio, a sub-stepped timer sampled only on boundaries can skip or repeat those frames.
   Substitute the speed pointer in ECX for this timer only. EDX already holds its current integer. */
static void gate_player_state_timer(uintptr_t addr, int reg, uint32_t state_off) {
    STUB_BEGIN(); ECOPY(addr, 6); E(0x9c);           /* load the native speed pointer; pushfd */
    E(0x83, 0xb8 | reg); E32(state_off); E(2);       /* cmp [player+state],2 */
    uint8_t* before_death = g_p; E(0x72, 0);         /* jb: use the native speed pointer */
    E(0x83, 0xb8 | reg); E32(state_off); E(3);
    uint8_t* after_clear = g_p; E(0x77, 0);          /* ja: use the native speed pointer */
    E_not_major();
    E(0xb9); E32((uint32_t)(uintptr_t)&player_timer_zero);
    E(0x74, 0x0b);                                  /* minor tick: advance by zero */
    E(0x89, 0x15); E32((uint32_t)(uintptr_t)&g_player_timer_prev_frame);
    E(0xb9); E32((uint32_t)(uintptr_t)&g_logical);    /* boundary: advance by the logical speed */
    before_death[1] = (uint8_t)(g_p - (before_death + 2));
    after_clear[1] = (uint8_t)(g_p - (after_clear + 2));
    E(0x9d); EJMP(addr + 6); site_hook(addr, 6);
}

/* Gate the player life-state timer across all states (0..4) on frame boundaries:
   on minor ticks skip the timer tick completely so prev, cur and cur_f hold their
   boundary values (preserving state 4 deathbomb frame counts, invuln blink timing
   and native prev!=cur hit-test/slow-motion guards); on boundary ticks record the
   pre-tick integer for gate_player_death_effect and advance by g_logical. */
static void gate_player_state_timer_all(uintptr_t addr, uintptr_t skip) {
    STUB_BEGIN();
    E(0x9c);                                        /* pushfd */
    E_not_major();                                  /* cmp dword [g_major],0 */
    E(0x75, 0x06, 0x9d); EJMP(skip);                /* minor: popfd; jmp skip */
    E(0x89, 0x15); E32((uint32_t)(uintptr_t)&g_player_timer_prev_frame);
    E(0xb9); E32((uint32_t)(uintptr_t)&g_logical);  /* boundary: advance by logical speed */
    E(0x9d); EJMP(addr + 6); site_hook(addr, 6);
}

/* x87 countdown ftol helper (D5): when sub-stepped (g_factor != 1.0f) and st(0) > 0.001f,
   return (int)(st(0) - 0.001f) + 1 so sub-stepped countdown timers hold each integer N..1
   for a full logical frame and absorb tiny positive drift near 0. Bit-exact ftol at 60 Hz.
   Emits 0.001f (0x3a83126f) inline on the stack (zero .rdata dependency for stub emulation).
   When delta_stack_off > 0, checks signed dword [esp+delta_stack_off] < 0 first (Timer::add)
   so positive/zero additions continue to use stock truncation. */
static uint8_t* emit_ftol_countdown_ceil(uintptr_t ftol, int delta_stack_off) {
    uint8_t* entry = g_p;
    if (delta_stack_off > 0) {
        E(0x83, 0x7c, 0x24, (uint8_t)delta_stack_off, 0x00); /* cmp dword [esp+off],0 */
        EJCC(0x8d, ftol);                                    /* jge ftol (non-negative add) */
    }
    E(0x81, 0x3d); E32((uint32_t)(uintptr_t)&g_factor); E32(0x3f800000);
    EJCC(0x84, ftol);                                        /* je ftol (stock 60 Hz) */
    E(0x50, 0xd9, 0x14, 0x24);                               /* push eax; fst dword [esp] */
    E(0x81, 0x3c, 0x24); E32(0x3a83126f);                    /* cmp dword [esp],0.001f */
    uint8_t* to_ftol = g_p; E(0x7e, 0x00);                   /* jle to_ftol (<= 0.001f) */
    E(0xc7, 0x04, 0x24); E32(0x3a83126f);                    /* mov dword [esp],0.001f */
    E(0xd8, 0x24, 0x24);                                     /* fsub dword [esp] */
    E(0x58);                                                 /* pop eax */
    ECALL(ftol);
    E(0x40, 0xc3);                                           /* inc eax; ret */
    to_ftol[1] = (uint8_t)(g_p - (to_ftol + 2));
    E(0x58); EJMP(ftol);                                     /* pop eax; jmp ftol */
    return entry;
}

static int g_external; /* defined in core/scaler.c */

/* Suppress TH11/TH12/TH13's native 4-step F10 size-cycle while HFR owns VK_F10 and the game
   is windowed ((window_flags & 0x0c) != 0); leaves native mode-0 fullscreen exit intact (W1).
   Zero GPRs clobbered; EFLAGS is overwritten by the native `test` at site_va anyway. */
static void gate_native_f10(uintptr_t site_va, uintptr_t skip_va, uintptr_t wflags_va) {
    STUB_BEGIN();
    E(0x83, 0x3d); E32((uint32_t)(uintptr_t)&cfg.size_cycle_key); E(0x79); /* cmp [size_cycle_key],VK_F10 */
    uint8_t* j1 = g_p; E(0x75, 0x00);                                      /* jne run_native */
    E(0x83, 0x3d); E32((uint32_t)(uintptr_t)&g_external); E(0x00);         /* cmp [g_external],0 */
    uint8_t* j2 = g_p; E(0x75, 0x00);                                      /* jne run_native */
    E(0xf6, 0x05); E32((uint32_t)wflags_va); E(0x0c);                      /* test byte [wflags_va],0x0c */
    uint8_t* j3 = g_p; E(0x74, 0x00);                                      /* je  run_native (mode 0) */
    EJMP(skip_va);
    j1[1] = (uint8_t)(g_p - (j1 + 2));
    j2[1] = (uint8_t)(g_p - (j2 + 2));
    j3[1] = (uint8_t)(g_p - (j3 + 2));
    ECOPY(site_va, 10);                                                    /* test dword [raw_pressed],0x800000 */
    EJCC(0x84, skip_va);                                                   /* je skip_va */
    EJMP(site_va + 12);                                                    /* jmp body_va */
    site_hook(site_va, 12);
}

/* Keep frame-three drops and particles single-shot during native slow motion. The native
   prev field can be overwritten by minor ticks, so compare against the last boundary's value. */
static void gate_player_death_effect(uintptr_t addr, uintptr_t skip) {
    STUB_BEGIN(); E(0x9c, 0x83, 0x3d); E32((uint32_t)(uintptr_t)&g_player_timer_prev_frame); E(3);
    E(0x75, 0x06, 0x9d); EJMP(skip);
    E(0x9d); ECOPY(addr, 7); EJMP(addr + 7); site_hook(addr, 7);
}

static void gate_callback(uintptr_t addr, size_t n) {
    STUB_BEGIN(); E(0x9c); E_timer_unchanged(R_ECX, 0x5c, 0x60);
    E(0x75, 0x04, 0x9d, 0x31, 0xc0, 0xc3); /* unchanged: restore flags, return 0 */
    E(0x9d); ECOPY(addr, n); EJMP(addr + n); site_hook(addr, n);
}
static void gate_shot_callback(uintptr_t addr) {
    STUB_BEGIN(); E(0x9c); E_timer_unchanged(R_EDX, 0, 4);
    E(0x75,0x04,0x9d,0x31,0xc0,0xc3);
    E(0x9d); ECOPY(addr,6); EJMP(addr+6); site_hook(addr,6);
}

/* The SSE form of movement_ftol, for the builds whose compiler emits `cvttss2si reg, dword
   [base+disp]` inline instead of loading the FPU and calling the game's ftol.

   The problem is the same: a position kept in fixed-point integers, advanced by the truncation
   of a float velocity that the game has already multiplied by the game speed. At one tick a
   frame the velocity is a whole number of fixed-point units and the truncation loses nothing;
   at a sixth of a frame it loses the fraction six times, and a velocity under six units a frame
   truncates to zero and the player does not move at all. So the fraction is carried: the
   residual is added back before the truncation and what the truncation dropped is kept for the
   next tick. With no sub-stepping the site runs exactly the instruction it replaced, because
   the game's own slow-motion truncates the same way it always did and that is not ours to fix.

   `src_modrm` is the modrm byte and disp32 of the original instruction's memory operand; it is
   re-emitted unchanged, so the operand must not be esp- or eip-relative (these sites are
   [edi+disp32]). The two XMM registers used are saved to static scratch rather than the stack
   so that the operand's base+disp stays valid. */
static float g_xmm_scratch[8] __attribute__((aligned(16)));
static void movement_cvttss(uintptr_t addr, uint8_t src_modrm, uint32_t src_disp,
                            unsigned dst_reg, unsigned axis) {
    uint8_t* st = g_p;
    E(0x9c);                                                       /* pushfd */
    E(0x81, 0x3d); E32((uint32_t)(uintptr_t)&g_factor); E32(0x3f800000);
    uint8_t* to_plain = g_p; E(0x74, 0x00);                        /* je plain */
    E(0x0f, 0x11, 0x05); E32((uint32_t)(uintptr_t)&g_xmm_scratch[0]);   /* movups [s0],xmm0 */
    E(0x0f, 0x11, 0x0d); E32((uint32_t)(uintptr_t)&g_xmm_scratch[4]);   /* movups [s1],xmm1 */
    /* The same memory operand, but into xmm0: the modrm is re-used for its mod and rm bits and
       its reg field forced to 0, because the byte came from an instruction whose destination
       was a general register. Taking it unchanged puts the value in whichever XMM register
       matches that general register's number, which for the first of these two sites is xmm1
       and leaves xmm0 holding whatever the game left there. */
    E(0xf3, 0x0f, 0x10, (uint8_t)(src_modrm & 0xc7)); E32(src_disp);   /* movss xmm0,[base+disp] */
    E(0xf3, 0x0f, 0x58, 0x05); E32((uint32_t)(uintptr_t)&g_move_residual[axis]);
    E(0xf3, 0x0f, 0x2c, (uint8_t)(0xc0 | (dst_reg << 3)));         /* cvttss2si dst,xmm0 */
    E(0xf3, 0x0f, 0x2a, (uint8_t)(0xc8 | dst_reg));                /* cvtsi2ss xmm1,dst */
    E(0xf3, 0x0f, 0x5c, 0xc1);                                     /* subss xmm0,xmm1 */
    E(0xf3, 0x0f, 0x11, 0x05); E32((uint32_t)(uintptr_t)&g_move_residual[axis]);
    E(0x0f, 0x10, 0x05); E32((uint32_t)(uintptr_t)&g_xmm_scratch[0]);
    E(0x0f, 0x10, 0x0d); E32((uint32_t)(uintptr_t)&g_xmm_scratch[4]);
    E(0x9d); E(0xc3);                                              /* popfd; ret */
    to_plain[1] = (uint8_t)(g_p - (to_plain + 2));
    ECOPY(addr, 8); E(0x9d); E(0xc3);                              /* plain: the original; popfd; ret */
    patch_call_n(addr, st, 8, site_expected(addr, 8));
}

/* The same for a compiler that truncates from a register: `cvttss2si dst, xmmS`, the velocity
   already scaled by the game speed and still in XMM. Several such truncations in a row (x
   then y) are one site, so the four-byte instructions add up to a hookable length. Two XMM
   registers other than the source are borrowed and given back. */
struct CvttssXmm { uint8_t dst, src, axis; };
static void movement_cvttss_xmm(uintptr_t addr, size_t n, const struct CvttssXmm* ops, int count) {
    STUB_BEGIN();
    E(0x9c);                                                       /* pushfd */
    E(0x81, 0x3d); E32((uint32_t)(uintptr_t)&g_factor); E32(0x3f800000);
    uint8_t* to_plain = g_p; E(0x0f, 0x84); E32(0);                /* je plain */
    for (int i = 0; i < count; ++i) {
        uint8_t d = ops[i].dst, s = ops[i].src, t0 = s == 0 ? 3 : 0, t1 = s == 4 ? 5 : 4;
        uint32_t res = (uint32_t)(uintptr_t)&g_move_residual[ops[i].axis];
        E(0x0f, 0x11, (uint8_t)(0x05 | (t0 << 3))); E32((uint32_t)(uintptr_t)&g_xmm_scratch[0]);   /* movups [s0],t0 */
        E(0x0f, 0x11, (uint8_t)(0x05 | (t1 << 3))); E32((uint32_t)(uintptr_t)&g_xmm_scratch[4]);   /* movups [s1],t1 */
        E(0xf3, 0x0f, 0x10, (uint8_t)(0xc0 | (t0 << 3) | s));       /* movss t0,src */
        E(0xf3, 0x0f, 0x58, (uint8_t)(0x05 | (t0 << 3))); E32(res); /* addss t0,[residual] */
        E(0xf3, 0x0f, 0x2c, (uint8_t)(0xc0 | (d << 3) | t0));       /* cvttss2si dst,t0 */
        E(0xf3, 0x0f, 0x2a, (uint8_t)(0xc0 | (t1 << 3) | d));       /* cvtsi2ss t1,dst */
        E(0xf3, 0x0f, 0x5c, (uint8_t)(0xc0 | (t0 << 3) | t1));      /* subss t0,t1 */
        E(0xf3, 0x0f, 0x11, (uint8_t)(0x05 | (t0 << 3))); E32(res); /* movss [residual],t0 */
        E(0x0f, 0x10, (uint8_t)(0x05 | (t0 << 3))); E32((uint32_t)(uintptr_t)&g_xmm_scratch[0]);
        E(0x0f, 0x10, (uint8_t)(0x05 | (t1 << 3))); E32((uint32_t)(uintptr_t)&g_xmm_scratch[4]);
    }
    E(0x9d); EJMP(addr + n);                                       /* popfd; back */
    { int32_t rel = (int32_t)(g_p - (to_plain + 6)); memcpy(to_plain + 2, &rel, 4); }
    E(0x9d); ECOPY(addr, n); EJMP(addr + n);                       /* plain: the original */
    site_hook(addr, n);
}

/* A handful of counters a game's own site hooks can increment, printed on the debug stats line.
   The update and draw censuses answer "what is there"; this answers "which of this game's own
   guards is rejecting, and how often", which is the question left when a system is sub-stepped,
   looks right and quietly does nothing. Debug-only: the counting stubs are installed only when
   the ini asks for them, so a normal build has no extra code in the game's hot loops. */
enum { SITE_CENSUS = 12 };
static unsigned g_site_census[SITE_CENSUS];
static const char* g_site_census_name[SITE_CENSUS];
/* emit "inc dword [&g_site_census[i]]" -- 6 bytes, clobbers the flags */
static void E_count(unsigned i, const char* name) {
    g_site_census_name[i] = name;
    E(0xff, 0x05); E32((uint32_t)(uintptr_t)&g_site_census[i]);
}
/* emit "add dword [&g_site_census[i]], ecx" -- for totalling a quantity rather than counting
   events, which is what it takes to answer "is more damage being done" rather than "are more
   things happening". 6 bytes, clobbers the flags. */
static void E_add_count_ecx(unsigned i, const char* name) {
    g_site_census_name[i] = name;
    E(0x01, 0x0d); E32((uint32_t)(uintptr_t)&g_site_census[i]);
}
/* Game frames -- boundary ticks -- since the last report, so the counts can be read as a rate.
   Without that the numbers are per five seconds and cannot be compared between a run with
   sub-stepping and a run without, which is the comparison that answers "is this doing more of
   something than the unmodified game". */
static unsigned g_site_census_frames;
static void site_census_report(void) {
    char line[320]; line[0] = 0; int n = 0, any = 0;
    if (!cfg.debug) return;
    unsigned f = g_site_census_frames ? g_site_census_frames : 1;
    for (unsigned i = 0; i < SITE_CENSUS; ++i) if (g_site_census_name[i]) {
        any = 1;
        if (n < (int)sizeof line - 1) {
            int w = snprintf(line + n, sizeof line - (size_t)n, "%s%s=%.2f",
                             n ? " " : "", g_site_census_name[i], (double)g_site_census[i] / f);
            if (w > 0) n += (w < (int)sizeof line - n) ? w : (int)sizeof line - 1 - n;
        }
        g_site_census[i] = 0;
    }
    if (any) LOG("site census, per game frame over %u frames: %s", g_site_census_frames, line);
    g_site_census_frames = 0;
}

/* One line a game frame, for finding where two runs of the same replay stop agreeing. Print the
   replay's own frame number, the player's fixed-point position and a fingerprint of the bullets
   and the enemies: two playbacks of one file
   diff cleanly, and the first line that differs is the frame the simulation diverged on, which is
   worth more than any amount of reasoning about which system it was. Debug-only and off by
   default, because it is 60 lines a second. */
static void replay_trace_frame(void) {
    if (!cfg.debug || !cfg.replay_trace) return;
    if (!g_game->addr.replay_manager || !g_game->addr.player || !g_game->layout.player_pos) return;
    uint8_t* rm = *(uint8_t**)g_game->addr.replay_manager;
    uint8_t* pl = *(uint8_t**)g_game->addr.player;
    if (!rm || !pl) return;
    const int32_t* p = (const int32_t*)(pl + g_game->layout.player_pos);
    uint32_t st[3] = { 0, 0, 0 };
    int f = *(int*)(rm + g_game->layout.replay_frame);
    if (g_game->trace_state) g_game->trace_state(st);
    LOG("trace f=%d x=%d y=%d b=%08x e=%08x n=%u", f, p[0], p[1], st[0], st[1], st[2]);
    if (g_game->trace_dump && cfg.replay_trace_to &&
        f >= cfg.replay_trace_from && f <= cfg.replay_trace_to) g_game->trace_dump();
}
