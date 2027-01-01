/* TH13 v1.00c. The engine is TH12's with a few structural changes, each absorbed by a
   profile field rather than a fork of the runtime: the UpdateFunc grew a field (its argument
   is at +0x24), the runner keeps the next list node in itself at +0x50 and re-reads it after
   every callback, remove_node takes (runner, node), and the critical section is gated on a
   byte flag (0x4e49ed) instead of misc_flags & 0x8000. The player's state timer moved to
   +0x664/+0x668/+0x66c and the enemy hit test's guard with it.

   Both executables run the same code: th13e.exe is th13.exe plus an appended section that
   loads th13e.dll, so every address below holds for both (identity accepts either image size). */
static const struct SpeedSite th13_speed_sites[] = {
    {0x42ba24, 6, SPEED_ONE_PERM, 1},   /* stage start */
    {0x42bfb5, 6, SPEED_ONE_PERM, 1},   /* game start */
    {0x43a04b, 6, SPEED_ONE_PERM, 1},   /* supervisor reset */
    {0x443586, 6, SPEED_ONE_PERM, 1},   /* player death */
    {0x474f6c, 6, SPEED_ONE_PERM, 1},   /* speed object init */
    {0x40679d, 6, SPEED_ONE_TEMP, 1},   /* stage: around a 3D update, restored after */
    {0x4624c7, 6, SPEED_ONE_TEMP, 1},   /* anm: "unaffected by slow-motion" sprites */
    {0x43e572, 6, SPEED_PAUSE_SET, 1},
    {0x43e6e4, 6, SPEED_PAUSE_SET, 1},
    {0x43f702, 6, SPEED_PAUSE_SET, 1},
    {0x43f843, 6, SPEED_PAUSE_SET, 1},
    {0x43e743, 6, SPEED_PAUSE_RESTORE, 1},
    {0x43f8d9, 6, SPEED_PAUSE_RESTORE, 1},
    {0x440949, 6, SPEED_PAUSE_RESTORE, 1},
    {0x4407ab, 6, SPEED_PAUSE_RESTORE, 1},
    {0x41f24b, 6, SPEED_ECL, 1},        /* ECL instruction setting the game speed */
};

/* The replay loader takes the manager in EBX and the filename in ECX, and returns in EAX.
   The shared hook wants (manager, filename) on the stack, so give it that. */
int __stdcall __attribute__((used)) th13_replay_load_c(void* manager, char* filename) {
    restore_replay_settings(); g_replay_playing = 0;
    int result;
    char* fn_reg = filename;
    /* ECX is caller-saved and clobbered by 0x448c40; bind it as input+output so
       GCC cannot reuse the register holding `filename` after the inline asm. */
    __asm__ volatile("push %%ebx\n\tmov %%esi, %%ebx\n\tcall *%%edi\n\tpop %%ebx"
        : "=a"(result), "+c"(fn_reg) : "S"(manager), "D"((uintptr_t)0x448c40) : "edx", "memory", "cc");
    replay_loaded(filename);
    return result;
}
__asm__(".intel_syntax noprefix\n.globl _th13_replay_load_entry\n_th13_replay_load_entry:\n"
        "push ecx\npush ebx\ncall _th13_replay_load_c@8\nret\n.att_syntax\n");
extern void th13_replay_load_entry(void);

static void th13_install_sites(void) {
    g_p = stub_begin();
    /* Replay playback load at 0x447c1b and 0x447d41: the manager arrives in EBX, so the shared
       stdcall hook cannot take the call directly. Both are play sites -- the game dispatches on a
       mode of 1 or 2 and the two differ only in that mode 1 also stores the manager in a global.
       The loader's other three call sites (0x448043, 0x4523de, 0x4524d6) build a throwaway
       manager and write 2 into its [+0x10] to read a file's header for the menu's list; those
       must not be hooked, or every replay on disk gets its metadata read when the menu opens. */
    site_call(0x447c1b, th13_replay_load_entry);
    site_call(0x447d41, th13_replay_load_entry);
    uint8_t FMUL_SPEED[6] = { 0xD8, 0x0D, 0, 0, 0, 0 };
    { uint32_t a = (uint32_t)(uintptr_t)&g_factor; memcpy(FMUL_SPEED + 2, &a, 4); }
#define FMUL_FACTOR() E(FMUL_SPEED[0], FMUL_SPEED[1], FMUL_SPEED[2], FMUL_SPEED[3], FMUL_SPEED[4], FMUL_SPEED[5])

    /* MotionState (0x4736a0 pre-step, 0x473780 step) needs no hook here, unlike TH12's: the
       pre-step recomputes the velocity from speed and angle every call and multiplies by the
       game speed, which the runtime already sets per tick. Scaling the step too would double
       the motion of every player shot and bullet. */

    /* --- Player speed modifier reset (S12, 0x44365e, 14B): always load EDI = &dmgvol[0]+0x68,
           but only reset [esi+0xa2b4] to 1.0f on frame boundaries so ECL speed modifiers
           written by frame-rate enemy/boss scripts survive minor ticks. --- */
    { STUB_BEGIN();
      E(0x8D, 0xBE); E32(0xaa5c);                   /* lea edi,[esi+0xaa5c] */
      E_not_major(); E(0x74, 0x0A);                 /* minor: preserve speed_mod */
      E(0xC7, 0x86); E32(0xa2b4); E32(0x3f800000);  /* mov dword [esi+0xa2b4],1.0f */
      EJMP(0x44366c); site_hook(0x44365e, 14); }

    /* --- Player's shot array (0x443660 loop in the player update, 0x100 entries of 0x9c bytes
           at +0xaa5c, EDI = entry + 0x68): two per-frame rates applied outside the MotionState,
           [-0x64] += [-0x60] and the angle [-0x5c] += [-0x58]. 16 bytes, then the game's
           angle normalisation. --- */
    STUB_BEGIN();
    E(0xD9, 0x47, 0xA0); FMUL_FACTOR(); E(0xD8, 0x47, 0x9C, 0x51, 0xD9, 0x5F, 0x9C);
    E(0xD9, 0x47, 0xA8); FMUL_FACTOR(); E(0xD8, 0x47, 0xA4);
    EJMP(0x4436a1); site_hook(0x443691, 16);
    /* --- The same array's countdown timer (prev/int/float/speed at -0x8/-0x4/+0/+4 from EDI),
           ticked inline right after (0x4436b4). It is not motion: it is the shot's lifetime and,
           through "int changed this tick && int % interval == 0" in the enemy hit test
           (0x446870), its hit cadence in frames. The enemy code runs on the boundary tick
           only, so the int must change there and nowhere else -- sub-stepped, it changed on
           whichever tick the float happened to cross an integer, and at rates where dt is not
           exact in float32 (360 Hz: 1/6) that was never the boundary tick, so no shot ever
           registered a hit. Tick it by the logical speed on the boundary tick and leave it
           alone on minor ticks (prev = cur, so the guard reads "unchanged").
           Note: the loop at 0x443674 holds a hoisted fld1 in st(0), popped at 0x443683 and
           re-pushed inside the timer tick before 0x443702, so the minor-tick skip must re-push
           fld1 to preserve the x87 stack invariant for subsequent entries and 0x4437ca. --- */
    STUB_BEGIN();
    E(0x8B, 0x47, 0xFC, 0x89, 0x47, 0xF8);          /* mov eax,[edi-4]; mov [edi-8],eax */
    E_not_major(); E(0x74, 0x0A);                   /* minor tick: skip the tick */
    E(0xB9); E32((uint32_t)(uintptr_t)&g_logical);  /* mov ecx,&g_logical (the speed the game reads) */
    EJMP(0x4436bd);
    E(0xD9, 0xE8);                                  /* fld1: restore loop-hoisted 1.0 */
    EJMP(0x443702);                                 /* eax = cur; the game stores it back unchanged */
    site_hook(0x4436b4, 9);

    /* --- Player movement: pos += ftol(vel * speed) in fixed point at 0x442d9b / 0x442dae;
           carry the truncation residual across sub-steps. --- */
    movement_ftol(0x442d9b, 0x4971f0, 0);
    movement_ftol(0x442dae, 0x4971f0, 1);

    /* --- Player: life-state dispatch, all-state boundary timer (C6/C9/S6), invuln blink hold
           and frame-three death particles.
           At 0x443a93, the compiler hoists qword[0x4ae9d8] (0.99), dword[0x4ae9d0] (1.01) and
           fld1 (1.0) onto the x87 stack for the two timers that immediately follow at 0x443aff
           and 0x443b63. On minor ticks skip ticking state_timer (leaving prev/cur/cur_f intact
           so native 0x446888 cmp eax,[esi+0x664] works across all refresh rates and 0.5x ECL
           slow-motion) while pushing the exact three hoisted x87 constants before 0x443aff. --- */
    gate_player_state(0x44326c, 0x44365e);
    { STUB_BEGIN();
      E(0x9C);                                      /* pushfd */
      E_not_major();
      uint8_t* to_major = g_p; E(0x75, 0x00);       /* jne major */
      E(0x9D);                                      /* popfd */
      E(0xDD, 0x05); E32(0x4ae9d8);                 /* fld qword [0x4ae9d8] (0.99) */
      E(0xD9, 0x05); E32(0x4ae9d0);                 /* fld dword [0x4ae9d0] (1.01) */
      E(0xD9, 0xE8);                                /* fld1 (1.0) */
      EJMP(0x443aff);
      to_major[1] = (uint8_t)(g_p - (to_major + 2));
      E(0x89, 0x15); E32((uint32_t)(uintptr_t)&g_player_timer_prev_frame);
      E(0xB9); E32((uint32_t)(uintptr_t)&g_logical);
      E(0x9D); EJMP(0x443a99); site_hook(0x443a93, 6); }
    gate_player_death_effect(0x44341c, 0x4434d8);
    gate_block(0x443792, 6, 0x4437d3, 0, -1);       /* invuln blink hold on minor ticks */

    /* --- Player: option position history shift (0x442e9d -> 0x442f13), option gather counter
           (0x442f34), option callback (0x442f90) and exponential chase (0x442fa3) once per
           logical frame (S8); option visuals are smoothed at draw by th13_queue_option_sprites. --- */
    gate_block(0x442e9d, 6, 0x442f13, 0, -1);
    STUB_BEGIN();
    E_not_major(); EJCC(0x84, 0x442f3a);
    E_timer_unchanged(R_EDI, 0x664, 0x668); EJCC(0x84, 0x442f3a);
    E(0xFF, 0x87, 0x9C, 0x46, 0x01, 0x00); EJMP(0x442f3a); site_hook(0x442f34, 6);
    gate_block(0x442f90, 5, 0x442f99, 0, -1);
    gate_block(0x442fa3, 6, 0x443135, 0, -1);

    /* --- Player firing driver (S3/S5, 0x443bff -> 0x4460d0, eax = player, no stack args):
           run on frame boundaries only with [0x4c0a28] = g_logical so Youmu's charge slash
           and normal shot cadence/rewind (-14) stay exact at any refresh rate and slow-mo. --- */
    { uint8_t* fire_wrap = g_p;
      E_not_major();
      E(0x75, 0x03, 0x31, 0xC0, 0xC3);              /* minor: xor eax,eax; ret */
      E(0xFF, 0x35); E32(0x4c0a28);                 /* push dword [0x4c0a28] */
      E(0x50);                                      /* push eax (player) */
      E(0xA1); E32((uint32_t)(uintptr_t)&g_logical);
      E(0xA3); E32(0x4c0a28);                       /* [0x4c0a28] = g_logical */
      E(0x58);                                      /* pop eax (player) */
      ECALL(0x4460d0);
      E(0x8F, 0x05); E32(0x4c0a28);                 /* pop dword [0x4c0a28] */
      E(0xC3);
      site_call(0x443bff, fire_wrap); }

    /* --- Shot timer tick (S2, 0x44669d -> Timer::tick 0x401400, esi = &shot.timer):
           skip on minor ticks and tick by g_logical on boundaries so shot-timer cadence and
           behaviours match 60 Hz with zero phase shift. --- */
    { uint8_t* shot_timer_wrap = g_p;
      E_not_major(); E(0x75, 0x01, 0xC3);           /* minor: return without ticking */
      E(0xFF, 0x76, 0x0C);                          /* push dword [esi+0xc] */
      E(0xC7, 0x46, 0x0C); E32((uint32_t)(uintptr_t)&g_logical);
      ECALL(0x401400);
      E(0x8F, 0x46, 0x0C);                          /* pop dword [esi+0xc] */
      E(0xC3);
      site_call(0x44669d, shot_timer_wrap); }

    /* --- Marisa laser callback (S9, 0x446f20): scale per-frame length growth (+= 18.0 at
           0x447040) by g_factor, and gate hit_this_frame check/clear (0x4471f5) to frame
           boundaries so hit sparks do not flicker out on minor ticks. --- */
    { STUB_BEGIN();
      E(0xDD, 0x05); E32(0x4aeb30);                 /* fld qword [0x4aeb30] (18.0) */
      emit_factor();                                /* fmul dword [g_factor] */
      E(0xDE, 0xC1);                                /* faddp st(1),st */
      EJMP(0x447046); site_hook(0x447040, 6); }
    { STUB_BEGIN();
      E_not_major(); EJCC(0x84, 0x447221);          /* minor: keep hit_this_frame & hit spark */
      E(0x39, 0x7E, 0x7C);                          /* cmp dword [esi+0x7c],edi */
      EJCC(0x85, 0x44721e);                         /* jne 0x44721e */
      EJMP(0x4471fa); site_hook(0x4471f5, 5); }

    /* --- Bullet (0x40db10, EBX = bullet, timer +0x133c/+0x1340):
           state 2->1 promotion (D6), EX-loop invuln decrement (D7), wait counters (0x40e1fa),
           state-3 bounce/spawn trigger (D8), and spawn-velocity logical speed (D12). --- */
    gate_block(0x40dd9a, 5, 0x40e1a6, 0, -1);
    { STUB_BEGIN();
      E_timer_unchanged(R_EBX, 0x133c, 0x1340); EJCC(0x84, 0x40deb7);
      ECOPY(0x40deac, 11); EJMP(0x40deb7); site_hook(0x40deac, 11); }
    { STUB_BEGIN();
      E(0x8B, 0x83, 0x2C, 0x13, 0x00, 0x00);        /* mov eax,[ebx+0x132c] */
      E(0x83, 0xF8, 0x03);                          /* cmp eax,3 */
      EJCC(0x8C, 0x40e1a6);                         /* jl 0x40e1a6 */
      EJCC(0x85, 0x40e136);                         /* jne 0x40e136 */
      E_timer_unchanged(R_EBX, 0x1328, 0x132c);
      EJCC(0x84, 0x40e136);                         /* already triggered this frame */
      EJMP(0x40e096); site_hook(0x40e081, 21); }
    { uint8_t rep[6] = { 0xD9, 0x05, 0, 0, 0, 0 };
      uint32_t a = (uint32_t)(uintptr_t)&g_logical;
      memcpy(rep + 2, &a, 4);
      patch_bytes(0x40dff9, rep, 6, site_expected(0x40dff9, 6));
      patch_bytes(0x40e0da, rep, 6, site_expected(0x40e0da, 6)); }
    STUB_BEGIN(); E_timer_unchanged(R_EBX, 0x133c, 0x1340); EJCC(0x84, 0x40e216);
    E(0x8B, 0x43, 0x24, 0x85, 0xC0); EJMP(0x40e1ff); site_hook(0x40e1fa, 5);

    /* --- Bullet ex_moveto (D2A 0x410d91, D2B 0x410e20) and Interp3/Interp1 modes 7 & 0x11 (D2C) --- */
    { STUB_BEGIN();
      E_timer_unchanged(R_ESI, 0x1130, 0x1134); EJCC(0x84, 0x410db5);
      ECOPY(0x410d91, 6); EJMP(0x410d97); site_hook(0x410d91, 6); }
    { STUB_BEGIN();
      E(0x81, 0x3D); E32((uint32_t)(uintptr_t)&g_factor); E32(0x3f800000);
      uint8_t* to_orig = g_p; E(0x74, 0x00);
      for (uint32_t off = 0xb7c; off < 0xb88; off += 4) {
          E(0xD9, 0x86); E32(off);
          E(0xD8, 0x35); E32((uint32_t)(uintptr_t)&g_factor);
          E(0xD9, 0x9E); E32(off);
      }
      to_orig[1] = (uint8_t)(g_p - (to_orig + 2));
      ECOPY(0x410e20, 6); EJMP(0x410e26); site_hook(0x410e20, 6); }
    { STUB_BEGIN();
      E(0x83, 0xF8, 0x07);
      uint8_t* not7 = g_p; E(0x75, 0x00);
      for (uint8_t off = 0; off < 12; off += 4) {
          E(0xD9, 0x47, (uint8_t)(0x0c + off)); emit_factor();
          E(0xD8, 0x47, off, 0xD9, 0x5F, off);
      }
      E(0x8B, 0x07, 0x8B, 0x4F, 0x04, 0x8B, 0x57, 0x08);
      EJMP(0x4026e8);
      not7[1] = (uint8_t)(g_p - (not7 + 2));
      E(0x83, 0xF8, 0x11); EJCC(0x85, 0x402556);
      for (uint8_t off = 0; off < 12; off += 4) {
          E(0xD9, 0x47, (uint8_t)(0x24 + off)); emit_factor();
          E(0xD8, 0x47, off, 0xD9, 0x5F, off);
      }
      for (uint8_t off = 0; off < 12; off += 4) {
          E(0xD9, 0x47, (uint8_t)(0x0c + off)); emit_factor();
          E(0xD8, 0x47, (uint8_t)(0x24 + off), 0xD9, 0x5F, (uint8_t)(0x24 + off));
      }
      E(0x8B, 0x07, 0x8B, 0x4F, 0x04, 0x8B, 0x57, 0x08);
      EJMP(0x4026e8); site_hook(0x40249b, 5); }
    { STUB_BEGIN();
      E(0x83, 0xF8, 0x07);
      uint8_t* not7 = g_p; E(0x75, 0x00);
      E(0xD9, 0x47, 0x04); emit_factor();
      E(0xD8, 0x07, 0xD9, 0x17, 0xD9, 0x57, 0x10);
      EJMP(0x412173);
      not7[1] = (uint8_t)(g_p - (not7 + 2));
      E(0x83, 0xF8, 0x11); EJCC(0x85, 0x41219a);
      E(0xD9, 0x47, 0x0C); emit_factor();
      E(0xD8, 0x07, 0xD9, 0x17, 0xD9, 0x5F, 0x10);
      E(0xD9, 0x47, 0x04); emit_factor();
      E(0xD8, 0x47, 0x0C, 0xD9, 0x5F, 0x0C);
      E(0xD9, 0x47, 0x10);
      EJMP(0x412173); site_hook(0x41215b, 5); }

    /* --- Countdown ceil (D5): Timer::add (0x473315, [ebp+8] = [esp+12]) + 3 Laser ftols --- */
    site_call(0x473315, emit_ftol_countdown_ceil(0x4971f0, 12));
    { uint8_t* laser_ceil = emit_ftol_countdown_ceil(0x4971f0, 0);
      site_call(0x43171d, laser_ceil);
      site_call(0x435756, laser_ceil);
      site_call(0x43598b, laser_ceil); }

    /* --- LaserManager deferred-deletion counter (D11): increment only on boundary ticks --- */
    STUB_BEGIN(); E_not_major(); E(0x74, 0x05); ECOPY(0x42fcf3, 5);
    EJMP(0x42fcf8); site_hook(0x42fcf3, 5);
    gate_native_f10(0x439f3a, 0x439f62, 0x4df0e0);

    /* --- Items (0x42e380, ESI = item): "+= 0.2 per frame" gravity on the y velocity at +0xbac
           (fadd qword [0x4aebd0]) -> += 0.2 * g_factor, at both sites --- */
    { static const uintptr_t sites[] = { 0x42e6fc, 0x42e7be };
      for (int i = 0; i < 2; i++) {
          STUB_BEGIN();
          E(0xDD, 0x05, 0xD0, 0xEB, 0x4A, 0x00);        /* fld qword [0x4aebd0] */
          emit_factor();                                /* fmul dword [g_factor] */
          E(0xDE, 0xC1);                                /* faddp st(1),st */
          EJMP(sites[i] + 6); site_hook(sites[i], 6);
      } }
    /* --- Items: state-5 countdown [esi+0xbb0]-- once per frame (0x42e3dd; state-5 items do
           not tick their timer, so gate on the frame boundary). The five fstp that follow do not
           touch the flags; "cmp esi,esi" leaves SF clear for the game's jns. --- */
    STUB_BEGIN(); E_not_major(); E(0x74, 0x0B);   /* je over the dec and its jmp */
    E(0xFF, 0x8E, 0xB0, 0x0B, 0x00, 0x00); EJMP(0x42e3e3);
    E(0x39, 0xF6); EJMP(0x42e3e3); site_hook(0x42e3dd, 6);

    /* --- Lasers: ex wait counter [laser+0x5b4]-- once per frame; the per-object timer at
           +0x14/+0x18 is ticked inline by the manager after every update, as in TH12 --- */
    { struct { uintptr_t addr; uint8_t reg; uintptr_t skip, cont; } L[] = {
          { 0x431728, R_EDI, 0x431739, 0x43172e },   /* LaserLine  (0x4315d0) */
          { 0x435761, R_ESI, 0x435772, 0x435767 },   /* LaserCurve (0x4355f0) */
          { 0x4334c6, R_EDI, 0x4334d7, 0x4334cc } }; /* LaserBeam  (0x433470) */
      for (int i = 0; i < 3; i++) {
          STUB_BEGIN(); E_timer_unchanged(L[i].reg, 0x14, 0x18); EJCC(0x84, L[i].skip);
          E(0x8B, (uint8_t)(0x80 | L[i].reg), 0xB4, 0x05, 0x00, 0x00); EJMP(L[i].cont);
          site_hook(L[i].addr, 6);
      } }
    /* --- LaserLine: graze every 3 frames on the graze timer +0x28/+0x2c (0x431a01). The curve
           laser computes the same test in TH13 but no longer acts on it, and the beam has no
           graze branch at all, so only the line laser needs the gate. --- */
    STUB_BEGIN(); E(0x8B, 0x47, 0x2C, 0x3B, 0x47, 0x28); EJCC(0x84, 0x431a1f);
    E(0x99, 0xB9, 0x03, 0x00, 0x00, 0x00); EJMP(0x431a0a); site_hook(0x431a01, 9);

    /* --- Stage (0x406680, EBX = stage): the spell/bomb background distortion consumes RNG every
           frame; run it on frame ticks only, and count its frames on frame ticks only --- */
    STUB_BEGIN(); E(0x8B, 0x8B, 0x6C, 0x40, 0x00, 0x00, 0x85, 0xC9); EJCC(0x84, 0x406d6a);
    E_not_major(); EJCC(0x84, 0x406d6a); EJMP(0x4067f2); site_hook(0x4067e4, 14);
    STUB_BEGIN(); E(0xB8, 0x01, 0x00, 0x00, 0x00); E_not_major(); EJCC(0x84, 0x406d7a);
    E(0x01, 0x83, 0x68, 0x40, 0x00, 0x00); EJMP(0x406d7a); site_hook(0x406d6f, 11);

    /* --- Timer::add (0x4732c0) site whose argument is a constant in frames, not a rate:
           add value * logical speed instead of value * logical * dt.
           0x4629ef: ANM "timer -= N" (inlined in AnmVm::update in TH13; 0x44647c is now
           covered by the 0x443bff fire_bullets boundary wrapper). --- */
    { uint8_t* constant = g_p;
      E(0x8B, 0x46, 0x04, 0x89, 0x06);                              /* mov eax,[esi+4]; mov [esi],eax */
      E(0xD9, 0x44, 0x24, 0x04);                                    /* fld dword [esp+4] */
      E(0xD8, 0x0D); E32((uint32_t)(uintptr_t)&g_logical);          /* fmul dword [g_logical] */
      E(0xD8, 0x46, 0x08, 0xD9, 0x56, 0x08);                        /* fadd [esi+8]; fst [esi+8] */
      ECALL(0x4971f0);                                              /* ftol */
      E(0x89, 0x46, 0x04, 0xC2, 0x04, 0x00);                        /* mov [esi+4],eax; ret 4 */
      site_call(0x4629ef, constant); }

    /* --- Enemy death ring effect callback (0x415e20): shrink/fade once per frame at 0x415e59,
           gated on the effect's own timer at +0xc/+0x10 --- */
    STUB_BEGIN(); E_timer_unchanged(R_EDI, 0x0c, 0x10); EJCC(0x84, 0x415e69);
    ECOPY(0x415e59, 16); EJMP(0x415e69); site_hook(0x415e59, 16);

    /* --- Scrolling-mesh effect VM callback (0x46b9d0, ECX = vm, timer at +0x538/+0x53c):
           per-frame UV scroll; run once per frame --- */
    STUB_BEGIN(); E(0x50); E(0x8B, 0x81); E32(0x538); E(0x3B, 0x81); E32(0x53c); E(0x58);
    E(0x75, 0x03); E(0x31, 0xC0, 0xC3);
    ECOPY(0x46b9d0, 12); EJMP(0x46b9dc); site_hook(0x46b9d0, 12);

    /* --- Player shot behaviours (table 0x4bb4d8, called with EDX = shot from the per-shot
           update 0x4464d0; the shot array is 256 x 0x9c at player+0x6a0, MotionState at +0x2c,
           state +0x70, shot-type data +0x94): homing 0x446cb0 (turn towards the target, speed
           +-0.2 per call), 0x447590 (speed += 1 per call) and 0x447510 (speed *= 0.8 per call)
           advance per call. Because 0x44669d skips Timer::tick on minor ticks (leaving prev !=
           cur), require both g_major and prev != cur so each runs once per logical frame
           (including 0.5x ECL slow-motion). --- */
    { struct { uintptr_t addr; size_t n; } S[] = { { 0x446cb0, 6 }, { 0x447590, 6 }, { 0x447510, 6 } };
      for (size_t i = 0; i < sizeof S / sizeof *S; ++i) {
          STUB_BEGIN(); E(0x9C);
          E_not_major(); E(0x75, 0x04, 0x9D, 0x31, 0xC0, 0xC3);
          E_timer_unchanged(R_EDX, 0x18, 0x1c);
          E(0x75, 0x04, 0x9D, 0x31, 0xC0, 0xC3);
          E(0x9D); ECOPY(S[i].addr, S[i].n); EJMP(S[i].addr + S[i].n); site_hook(S[i].addr, S[i].n);
      } }
#undef FMUL_FACTOR
    stub_end();
    LOG("TH13 site patches installed (%u bytes of stubs)", (unsigned)g_stub_used);
}

/* The native placement at 0x41a8a0 uses the 14 VM ids at enemy + 0x11ec + 0x120. */
static void th13_queue_enemy_sprites(uint8_t* enemy, uint8_t* am, const float delta[3]) {
    queue_anm_sprites(am, (const int*)(enemy + 0x11ec + 0x120), 14, 0x574, delta);
}

/* Eight options of 0xe4 at player+0xa2b8 (active +0x00, 1/128-px XY +0x5c, two VM ids +0xb0
   placed into vm+0x574). Option callbacks & chase are gated to boundary ticks (S8), so
   interpolate their sprites across sub-ticks (R6). */
static struct { int32_t last[2], prev[2]; uint64_t seen; } th13_opt[8];
static void th13_queue_option_sprites(uint8_t* am, float alpha, int capture) {
    uint8_t* player = g_game->addr.player ? *(uint8_t**)g_game->addr.player : NULL;
    if (!player) return;
    for (int i = 0; i < 8; ++i) {
        const uint8_t* option = player + 0xa2b8 + i * 0xe4;
        if (!*(const uint32_t*)option) { th13_opt[i].seen = 0; continue; }
        if (capture || th13_opt[i].seen != g_sprite_frame) {
            const int32_t* pos = (const int32_t*)(option + 0x5c);
            int continuous = capture && th13_opt[i].seen && th13_opt[i].seen == g_sprite_frame - 1;
            memcpy(th13_opt[i].prev, continuous ? th13_opt[i].last : pos, sizeof th13_opt[i].prev);
            memcpy(th13_opt[i].last, pos, sizeof th13_opt[i].last);
            th13_opt[i].seen = g_sprite_frame;
        }
        if (fabsf(alpha - 1.0f) < 1e-6f) continue;
        float dx = (float)((int64_t)th13_opt[i].last[0] - th13_opt[i].prev[0]);
        float dy = (float)((int64_t)th13_opt[i].last[1] - th13_opt[i].prev[1]);
        if ((dx == 0.0f && dy == 0.0f) || fabsf(dx) > 6144.0f || fabsf(dy) > 6144.0f) continue;
        float scale = (alpha - 1.0f) / 128.0f;
        const float delta[3] = { dx * scale, dy * scale, 0.0f };
        queue_anm_sprites(am, (const int*)(option + 0xb0), 2, 0x574, delta);
    }
}

/* AnmManager sprite quad builder (0x467350): with the VM's flag bit 0 set -- nearly every
   sprite -- the four corners go through frndint before the half-texel offset. */
static const uintptr_t th13_sprite_round_sites[] = { 0x4673f9, 0x467407, 0x467415, 0x467423 };

static const struct node_class th13_classes[] = {
    { 0x40e780, MODE_SUB,   "BulletManager"   },
    { 0x443de0, MODE_SUB,   "Player"          },
    { 0x44ad40, MODE_FRAME, "Bomb"            },
    { 0x42efb0, MODE_SUB,   "ItemManager"     },
    { 0x42fe30, MODE_SUB,   "LaserManager"    },
    { 0x438e70, MODE_FRAME, "Gui"             },
    { 0x407680, MODE_SUB,   "Stage"           },
    { 0x46f360, MODE_SUB,   "AnmManagerWorld" },
    { 0x46f330, MODE_SUB,   "AnmManagerUI"    },
    { 0x413250, MODE_FRAME, "Spellcard"       },
    { 0x418ef0, MODE_FRAME, "EnemyManager"    },
    { 0x403d60, MODE_FRAME, "Effects"         },
    { 0x42cb90, MODE_FRAME, "GameManager"     },
};

/* Dimming classes (DEVNOTES_RUNTIME 3b). The ItemManager draws at 26; the world's free-standing
   VMs are drawn by the sprite-layer callbacks between 12 and 43. astral.anm is the divine spirits.
   The player's own shots sit on sprite layers 10..13 of pl0X.anm, the body has none. */
static const struct DimRule th13_dim_rules[] = {
    { 26, 26, NULL,          -1, -1, -1, -1, DIM_ITEMS },
    { 29, 31, NULL,          -1, -1, -1, -1, DIM_NONE },          /* lasers, bullets */
    {  8,  8, "effect.anm",   2,  2, -1, -1, DIM_EFFECTS },       /* petals, the stage's and the enemies' deaths', drawn under the world */
    { 12, 43, "astral.anm",  -1, -1, -1, -1, DIM_SPECIAL },
    { 12, 43, "pl*.anm",     12, 12, -1, -1, DIM_NONE },          /* the hitbox */
    { 12, 43, "effect.anm",  12, 12, -1, -1, DIM_NONE },          /* the focus ring */
    { 12, 43, "pl*.anm",     10, 13, -1, -1, DIM_PLAYER_SHOTS },
    { 12, 43, "pl*.anm",     -1, -1, -1, -1, DIM_NONE },
    { 12, 43, "enemy.anm",   -1, -1, -1, -1, DIM_NONE },
    { 12, 43, "effect.anm",  -1, -1, -1, -1, DIM_EFFECTS },
    { 12, 43, "bullet.anm",   6,  6, -1, -1, DIM_EFFECTS },       /* bullet cancels */
    { 12, 43, "bullet.anm",  16, 16, -1, -1, DIM_EFFECTS },
};
static const struct GameProfile th13_profile = {
    .identity = &game_identities[GI_TH13],
    .addr = {
        .speed = 0x4c0a28,
        .update_runner = 0x4dc658,
        .device = 0x4dc6a8,
        .pp = 0x4dc794,
        .window_flags = 0x4df0e0,
        .frame_time = 0x4dcf58,
        .misc_flags = 0x4e49ed,          /* a byte: whether the runner locks; see critical_flag_mask */
        .raw_input = 0x4e49f0,
        .raw_pressed = 0x4e49fc,
        .replay_manager = 0x4c22c8,
        .frame_fn = 0x45d570,
        .enemy_manager = 0x4c2188,
        .anm_manager = 0x4dc688,
        .anm_get_vm = 0x46fb90,
        .game_input = 0x4e4c08,
        .option_flags = 0x4dc8a8,
        .autofocus = 0x4e4b84,
        .poll_input = 0x471620,
        .remove_node = 0x470e90,
        .crit = 0x4e48a8,
        .crit_count = 0x4e49e0,
        .gm_callback = 0x42cb90,
        .game_manager = 0x4c2194,
        .record_callback = 0x448e30,
        .playback_callback = 0x448e40,
        .player_callback = 0x443de0,
        .game_pressed = 0x4e4c14,
        .game_released = 0x4e4c18,
        .player = 0x4c22c4,
        .frame_context_ptr = 0x4dcc18,
        .frame_flag = 0x4dcc1c,
        .frame_context_value = 0x4dc9d0,
        .cleanup_fn = 0x473590,
        .cleanup_this = 0x4dcebc,
        .replay_save = 0x4484d0,
        .frame_calls = {0x45c5de, 0x45c5fb, 0x45c607},
        .replay_saves = {0x43f26b, 0x440280, 0x4412e0, 0x454e15},
        .runner_fn = 0x470af0, .runner_ret = 0x470c04,
        .latency_cmp = 0x45d69e,
        .screenshot_fn = 0x43a950, .screenshot_call = 0x45d856,
        .data_dir = 0x4dd0d1,            /* "%APPDATA%\\ShanghaiAlice\\th13\\", built at startup */
    },
    .layout = {
        .runner_ending = 0x54, .gm_pause_flags = 0x60, .input_size = 0x130, .input_width = 4,
        .node_arg = 0x24, .runner_next = 0x50,
        .replay_stage = 0x218,
        .replay_frame = 0x210,
        .replay_stages = 0x20,
        .player_timer = 0x66c,
        .enemy_list = 0xb0, .enemy_flags = 0x521c, .enemy_position = 0x1230, .enemy_skip_mask = 0x4000000,
    },
    .speed_sites = th13_speed_sites, .speed_site_count = sizeof th13_speed_sites / sizeof *th13_speed_sites,
    .critical_flag_mask = 0xff, .runner_return8_ends = 1, .remove_node_abi = REMOVE_NODE_RUNNER_FIRST,
    .classes = th13_classes, .class_count = sizeof th13_classes / sizeof *th13_classes,
    .mask_minor_player_edges = 1, .d3dx = "d3dx9_43.dll",
    /* 0 because TH13 has no F10 of its own. Its window procedure handles WM_SYSCOMMAND and
       swallows SC_KEYMENU so that F10 does not open keyboard menu mode, and nothing in the
       executable compares anything against VK_F10 or indexes a key array at 0x79. The flag said
       1 for TH11, TH12, TH13 and TH14 alike; TH14 was found to be wrong when a player pressed
       F10 and nothing happened, and the same check clears the other three. */
    .native_size_cycle = 0,
    .sprite_round_sites = th13_sprite_round_sites, .sprite_round_count = 4,
    /* Draw runner 0x470c30: for each node (ESI) `mov ecx,[esi+0x24]; mov edx,[esi+8]; call edx`.
       Sprite batch flush 0x4679a0 wants the AnmManager (pointer at 0x4dc688) in ESI. Draw
       priorities: 1..10 stage 3D, sprite layers 0..3 and the spell background, all into the stage
       target; 12/14 copy that into the world target; 15 on is the world (enemies 21, items 26,
       lasers 29, bullets 31 ...); 44 on the interface (TH13_DEVNOTES has the table). */
    .draw = { .dispatch = 0x470c9e, .dispatch_len = 8, .node_reg = R_ESI, .prio_off = 0,
              .flush_fn = 0x4679a0, .flush_reg = R_ESI, .flush_this = 0x4dc688,
              .world_prio = 12, .rules = th13_dim_rules, .rule_count = sizeof th13_dim_rules / sizeof *th13_dim_rules, .special_name = "spirits",
              .vm_draw = 0x46a700, .vm_draw_len = 6, .vm_reg = R_EAX, .vm_anm_off = 0x30, .vm_layer_off = 0x24, .vm_script_off = 0x4aa,
              .vm_parent_off = 0x570, .vm_parent_flags_off = 0x1c, .vm_ignore_parent_pos_mask = 0x10000 },
    .install_sites = th13_install_sites, .queue_enemy_sprites = th13_queue_enemy_sprites,
    .queue_option_sprites = th13_queue_option_sprites,
};
