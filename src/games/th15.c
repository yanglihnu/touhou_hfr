/* TH15 v1.00b, Legacy of Lunatic Kingdom. TH14's engine with one structural change that matters
   here: a timer no longer carries a rate *pointer*. It carries an index into a one-entry table
   at 0x4ca620 whose entry is the game speed, and every tick forces the index to 0 first -- so
   every timer in the game advances by the game speed, and none of them can be given another
   rate by swapping a pointer. docs/games/TH15_DEVNOTES.md has the address map and what each
   hook below is for; the reasoning behind each kind of hook is TH14's (TH14_DEVNOTES 8). */
#include "../game_profile.h"
#include "th14_family.h"

#define TH15_GAME_SPEED 0x4e73e8

/* The game's own writes to the game speed (0x4e73e8). Twenty-four stores; the sixteen that set
   or restore an absolute value are described here and the other eight compose by themselves. */
static const struct SpeedSite th15_speed_sites[] = {
    {0x4076ff, 10, SPEED_ONE_PERM,      SPEED_SRC_NONE},   /* the speed object's initialiser */
    {0x43c08b, 10, SPEED_ONE_PERM,      SPEED_SRC_NONE},   /* game state change */
    {0x43c6ca, 10, SPEED_ONE_PERM,      SPEED_SRC_NONE},   /* stage set-up */
    {0x43e139, 10, SPEED_ONE_PERM,      SPEED_SRC_NONE},   /* stage tear-down */
    {0x44c560, 10, SPEED_ONE_PERM,      SPEED_SRC_NONE},   /* supervisor reset */
    {0x454d5a, 10, SPEED_ONE_PERM,      SPEED_SRC_NONE},   /* end-of-stage sequence */
    /* Pause menu opens (shadow g_logical -> 1.0) and closes (restore g_logical). */
    {0x450f2b, 10, SPEED_PAUSE_SET,     SPEED_SRC_NONE},   /* pause menu opens; restored at 0x45149a/0x4529a0 */
    {0x4510cc, 10, SPEED_PAUSE_SET,     SPEED_SRC_NONE},
    {0x45126e, 10, SPEED_PAUSE_SET,     SPEED_SRC_NONE},
    {0x4513f0, 10, SPEED_PAUSE_SET,     SPEED_SRC_NONE},
    {0x45149a,  8, SPEED_PAUSE_RESTORE, SPEED_SRC_NONE},   /* pause menu closes: movss [0x4e73e8], xmm0 */
    {0x451540,  8, SPEED_PAUSE_RESTORE, SPEED_SRC_NONE},
    {0x451590,  8, SPEED_PAUSE_RESTORE, SPEED_SRC_NONE},
    {0x4529a0,  8, SPEED_PAUSE_RESTORE, SPEED_SRC_NONE},
    {0x477e46, 10, SPEED_ONE_TEMP,      SPEED_SRC_NONE},   /* a sprite flagged "unaffected by slow-motion" */
    {0x42d768,  8, SPEED_ECL,           SPEED_SRC_XMM0},   /* the script instruction that sets the speed */
};

static const uintptr_t th15_sprite_round_sites[] = { 0x47dc79, 0x47dc87, 0x47dc95, 0x47dca3 };

/* TH15's graze feedback, as two switches (menu: under the dimming sliders; INI: [game]).
   A bullet inside the graze radius is tinted and its sprite is thrown about by two cosmetic
   random offsets every pass for its first 45 frames there (0x419d0f..0x419d8e); and while any
   bullet is that close the player carries a large additive glow, effect.anm script 27, kept
   alive by a ten-frame timer at player+0x1622c that 0x4581d0 re-arms (0x45484f..0x454a62).
   Neither touches the simulation: the graze count and the item slow-down are set before either
   block, the bullets' frame-45 event is left alone, and with the shake off the stub still draws
   the block's two random numbers. */
static int th15_graze_bullets = 1, th15_graze_glow = 1;
static const struct GameToggle th15_toggles[] = {
    { "th15_graze_bullets", "Graze effect: bullets tint and shake",
      "Legacy of Lunatic Kingdom tints the bullets you are grazing and shakes their sprites.\n"
      "Off: they are drawn still, in their own colours. Their hitboxes never moved.", &th15_graze_bullets, 1 },
    { "th15_graze_glow", "Graze effect: glow around the player",
      "The large translucent glow around the player while bullets are within graze range.\n"
      "Grazing, its score and the item slow-down are unchanged either way.", &th15_graze_glow, 1 },
};

/* thiscall in, stdcall out, exactly as TH14's: the saver is stdcall with four arguments and the
   loader takes the manager in ECX and the filename pushed. */
typedef void (__stdcall *Th15ReplaySaveFn)(char*, char*, int, int);
void __stdcall __attribute__((used)) th15_replay_save_c(char* filename, char* name, int p3, int p4) {
    ((Th15ReplaySaveFn)g_game->addr.replay_save)(filename, name, p3, p4);
    replay_append_chunk(filename);
}
int __stdcall __attribute__((used)) th15_replay_load_c(void* mgr, char* filename) {
    restore_replay_settings(); g_replay_playing = 0;
    int r = call_this1(g_game->addr.replay_load, mgr, filename);
    replay_loaded(filename);
    return r;   /* callers test it: zero is success, and anything else abandons the playback */
}
__asm__(".intel_syntax noprefix\n.globl _th15_replay_load_entry\n_th15_replay_load_entry:\n"
        "push dword ptr [esp+4]\npush ecx\ncall _th15_replay_load_c@8\nret 4\n.att_syntax\n");
extern void th15_replay_load_entry(void);

static void th15_attack_speed_begin(void) {
    E(0xff, 0x35); E32((uint32_t)(uintptr_t)&g_factor);
    E(0xff, 0x35); E32(TH15_GAME_SPEED);
    E(0xc7, 0x05); E32((uint32_t)(uintptr_t)&g_factor); E32(0x3f800000);
    E(0xa1); E32((uint32_t)(uintptr_t)&g_logical);
    E(0xa3); E32(TH15_GAME_SPEED);
}

static void th15_attack_speed_end(void) {
    E(0x8f, 0x05); E32(TH15_GAME_SPEED);
    E(0x8f, 0x05); E32((uint32_t)(uintptr_t)&g_factor);
}

static void th15_install_sites(void) {
    g_p = stub_begin();

    /* --- Shared SSE countdown ceil helper (D5): at g_factor == 1.0f runs stock cvttss2si;
           while sub-stepped, positive values > 0.001f convert via trunc(f - 0.001f) + 1 so
           countdown timers expire at exact N.000 logical frames instead of (k-1)/k frames early.
           Preserves xmm0 bit-for-bit and all other XMM/GPRs except eax. --- */
    uintptr_t eps_addr = (uintptr_t)g_p;
    E32(0x3a83126fu);                                   /* 0.001f in stub arena (mapped in Unicorn) */
    uintptr_t sse_countdown_ceil = (uintptr_t)g_p;
    {
        E(0x81, 0x3d); E32((uint32_t)(uintptr_t)&g_factor); E32(0x3f800000);
        uint8_t* to_stock = g_p; E(0x74, 0x00);         /* je .stock */
        E(0x83, 0xec, 0x04);                            /* sub esp, 4 */
        E(0xf3, 0x0f, 0x11, 0x04, 0x24);                /* movss [esp], xmm0 */
        E(0x81, 0x3c, 0x24); E32(0x3a83126fu);          /* cmp dword [esp], +0.001f */
        uint8_t* to_pop = g_p; E(0x7e, 0x00);           /* jle .pop */
        E(0xf3, 0x0f, 0x5c, 0x05); E32((uint32_t)eps_addr);
        E(0xf3, 0x0f, 0x2c, 0xc0);                      /* cvttss2si eax, xmm0 */
        E(0x40);                                        /* inc eax */
        E(0xf3, 0x0f, 0x10, 0x04, 0x24);                /* movss xmm0, [esp] */
        E(0x83, 0xc4, 0x04);                            /* add esp, 4 */
        E(0xc3);                                        /* ret */
        to_pop[1] = (uint8_t)(g_p - (to_pop + 2));
        E(0x83, 0xc4, 0x04);                            /* .pop: add esp, 4 */
        to_stock[1] = (uint8_t)(g_p - (to_stock + 2));
        E(0xf3, 0x0f, 0x2c, 0xc0);                      /* .stock: cvttss2si eax, xmm0 */
        E(0xc3);                                        /* ret */
    }

    /* --- D5: Bullet & Laser countdown timers (Timer::sub + 7 inlined SSE countdowns). --- */
    { static const struct { uintptr_t addr; size_t size; } D5[] = {
          { 0x41270b,  9 },                             /* Timer::sub (bullet ex_wait/ex_freeze, LaserBeam ex_wait, AnmVm) */
          { 0x41dd5b, 12 },                             /* Bullet::ex_offscreen */
          { 0x44322e, 12 },                             /* LaserLine ex_wait */
          { 0x443481, 12 },                             /* LaserLine offscreen/duration [+0x5a4] */
          { 0x443510, 12 },                             /* LaserLine timer [+0x5b8] */
          { 0x448363, 12 },                             /* LaserCurve ex_wait */
          { 0x448610, 12 },                             /* LaserCurve offscreen/duration [+0x5a4] */
          { 0x44a300, 12 },                             /* LaserCurve::ex_offscreen */
      };
      for (size_t i = 0; i < sizeof D5 / sizeof *D5; ++i) {
          STUB_BEGIN();
          ECALL(sse_countdown_ceil);
          ECOPY(D5[i].addr + 4, D5[i].size - 4);
          EJMP(D5[i].addr + D5[i].size);
          site_hook(D5[i].addr, D5[i].size);
      } }

    /* --- D2: Bullet ex_moveto (0x41d9a0) + Interp3::step (0x40a540) + Interp1::step (0x41f070).
           D2A: capture start_pos once when ex_timer (+0x11fc/+0x1200) is on its initial tick.
           D2B: divide computed vel by g_factor so Bullet::update's vel * speed lands on P(t).
           D2C: scale mode 7 (vel) and mode 0x11 (vel, acc) by g_factor. --- */
    STUB_BEGIN();
    E_timer_unchanged(R_ESI, 0x11fc, 0x1200);
    EJCC(0x84, 0x41da45);
    ECOPY(0x41da29, 8);
    EJMP(0x41da31); site_hook(0x41da29, 8);

    STUB_BEGIN();
    E(0x81, 0x3d); E32((uint32_t)(uintptr_t)&g_factor); E32(0x3f800000);
    { uint8_t* orig = g_p; E(0x74, 0x00);
      E(0xf3, 0x0f, 0x10, 0x05); E32((uint32_t)(uintptr_t)&g_factor);   /* movss xmm0,[g_factor] */
      for (uint32_t off = 0xc44; off <= 0xc4c; off += 4) {
          E(0xf3, 0x0f, 0x10, 0x9e); E32(off);                          /* movss xmm3,[esi+off] */
          E(0xf3, 0x0f, 0x5e, 0xd8);                                    /* divss xmm3,xmm0 */
          E(0xf3, 0x0f, 0x11, 0x9e); E32(off);                          /* movss [esi+off],xmm3 */
      }
      orig[1] = (uint8_t)(g_p - (orig + 2)); }
    ECOPY(0x41dab8, 8);
    EJMP(0x41dac0); site_hook(0x41dab8, 8);

    /* Interp3::step (0x40a64c): ecx = mode, esi = this; join at 0x40a8ba, others at 0x40a71c. */
    STUB_BEGIN();
    E(0x83, 0xf9, 0x07);
    { uint8_t* m11 = g_p; E(0x75, 0x00);
      E(0xf3, 0x0f, 0x10, 0x15); E32((uint32_t)(uintptr_t)&g_factor);   /* movss xmm2,[g_factor] */
      for (uint8_t off = 0; off <= 8; off += 4) {
          E(0xf3, 0x0f, 0x10, 0x46, (uint8_t)(0x0c + off));             /* movss xmm0,[esi+0xc+off] */
          E(0xf3, 0x0f, 0x59, 0xc2);                                    /* mulss xmm0,xmm2 */
          if (off) E(0xf3, 0x0f, 0x58, 0x46, off); else E(0xf3, 0x0f, 0x58, 0x06);
          if (off) E(0xf3, 0x0f, 0x11, 0x46, off); else E(0xf3, 0x0f, 0x11, 0x06);
          E(0xf3, 0x0f, 0x11, 0x46, (uint8_t)(0x30 + off));
      }
      EJMP(0x40a8ba);
      m11[1] = (uint8_t)(g_p - (m11 + 2)); }
    E(0x83, 0xf9, 0x11);
    EJCC(0x85, 0x40a71c);
    E(0xf3, 0x0f, 0x10, 0x15); E32((uint32_t)(uintptr_t)&g_factor);     /* movss xmm2,[g_factor] */
    for (uint8_t off = 0; off <= 8; off += 4) {
        E(0xf3, 0x0f, 0x10, 0x4e, (uint8_t)(0x24 + off));               /* movss xmm1,[esi+0x24+off] (vel) */
        E(0x0f, 0x28, 0xc1);                                            /* movaps xmm0,xmm1 */
        E(0xf3, 0x0f, 0x59, 0xc2);                                      /* mulss xmm0,xmm2 */
        if (off) E(0xf3, 0x0f, 0x58, 0x46, off); else E(0xf3, 0x0f, 0x58, 0x06);
        if (off) E(0xf3, 0x0f, 0x11, 0x46, off); else E(0xf3, 0x0f, 0x11, 0x06);
        E(0xf3, 0x0f, 0x11, 0x46, (uint8_t)(0x30 + off));
        E(0xf3, 0x0f, 0x10, 0x46, (uint8_t)(0x0c + off));               /* movss xmm0,[esi+0xc+off] (acc) */
        E(0xf3, 0x0f, 0x59, 0xc2);                                      /* mulss xmm0,xmm2 */
        E(0xf3, 0x0f, 0x58, 0xc8);                                      /* addss xmm1,xmm0 */
        E(0xf3, 0x0f, 0x11, 0x4e, (uint8_t)(0x24 + off));               /* movss [esi+0x24+off],xmm1 */
    }
    EJMP(0x40a8ba); site_hook(0x40a64c, 5);

    /* Interp1::step (0x41f0ed): ecx = mode, esi = this; join at 0x41f104 (xmm0=out), others at 0x41f133. */
    STUB_BEGIN();
    E(0x83, 0xf9, 0x07);
    { uint8_t* m11 = g_p; E(0x75, 0x00);
      E(0xf3, 0x0f, 0x10, 0x46, 0x04);                                  /* movss xmm0,[esi+4] (vel) */
      E(0xf3, 0x0f, 0x59, 0x05); E32((uint32_t)(uintptr_t)&g_factor);   /* mulss xmm0,[g_factor] */
      E(0xf3, 0x0f, 0x58, 0x06);                                        /* addss xmm0,[esi] */
      E(0xf3, 0x0f, 0x11, 0x06);                                        /* movss [esi],xmm0 */
      E(0xf3, 0x0f, 0x11, 0x46, 0x10);                                  /* movss [esi+0x10],xmm0 */
      EJMP(0x41f104);
      m11[1] = (uint8_t)(g_p - (m11 + 2)); }
    E(0x83, 0xf9, 0x11);
    EJCC(0x85, 0x41f133);
    E(0xf3, 0x0f, 0x10, 0x15); E32((uint32_t)(uintptr_t)&g_factor);     /* movss xmm2,[g_factor] */
    E(0xf3, 0x0f, 0x10, 0x4e, 0x0c);                                    /* movss xmm1,[esi+0xc] (vel) */
    E(0x0f, 0x28, 0xc1);                                                /* movaps xmm0,xmm1 */
    E(0xf3, 0x0f, 0x59, 0xc2);                                          /* mulss xmm0,xmm2 */
    E(0xf3, 0x0f, 0x58, 0x06);                                          /* addss xmm0,[esi] */
    E(0xf3, 0x0f, 0x11, 0x06);                                          /* movss [esi],xmm0 */
    E(0xf3, 0x0f, 0x11, 0x46, 0x10);                                    /* movss [esi+0x10],xmm0 */
    E(0xf3, 0x0f, 0x10, 0x5e, 0x04);                                    /* movss xmm3,[esi+4] (acc) */
    E(0xf3, 0x0f, 0x59, 0xda);                                          /* mulss xmm3,xmm2 */
    E(0xf3, 0x0f, 0x58, 0xcb);                                          /* addss xmm1,xmm3 */
    E(0xf3, 0x0f, 0x11, 0x4e, 0x0c);                                    /* movss [esi+0xc],xmm1 */
    EJMP(0x41f104); site_hook(0x41f0ed, 5);

    /* --- D12: Cancel/hit spark drift reads g_logical instead of sub-stepped game_speed. --- */
    { uint8_t b[8] = { 0xf3, 0x0f, 0x10, 0x05 };
      uint32_t p = (uint32_t)(uintptr_t)&g_logical;
      memcpy(b + 4, &p, 4);
      patch_bytes(0x4197f2, b, 8, site_expected(0x4197f2, 8));
      patch_bytes(0x419c32, b, 8, site_expected(0x419c32, 8)); }

    /* --- Bullet (0x419390, ESI = bullet; timer prev +0x1468, integer +0x146c). The wait counter
           [+0x24]-- in the behaviour loop, and the same counter plus the collision countdown
           [+0xc78]-- at the end of the update: integers the update moves itself. --- */
    STUB_BEGIN();
    E_timer_unchanged(R_ESI, 0x1468, 0x146c); EJCC(0x84, 0x419676);
    ECOPY(0x41966b, 11); EJMP(0x419676); site_hook(0x41966b, 11);

    STUB_BEGIN();
    E_timer_unchanged(R_ESI, 0x1468, 0x146c); EJCC(0x84, 0x419a03);
    ECOPY(0x4199e7, 28); EJMP(0x419a03); site_hook(0x4199e7, 28);

    /* --- Bullet state 5: the cancel effect is spawned on the frame the timer's integer *is* 3.
           Keep the game's two branches and add "the integer changed on this tick". --- */
    STUB_BEGIN();
    E(0x8b, 0x86); E32(0x146c);                     /* mov eax,[esi+0x146c] */
    E(0x83, 0xf8, 0x03);                            /* cmp eax,3 */
    EJCC(0x8c, 0x4198cd);                           /* jl  */
    EJCC(0x85, 0x419865);                           /* jne */
    E_timer_unchanged(R_ESI, 0x1468, 0x146c);
    EJCC(0x84, 0x419865);                           /* the same frame again: motion only */
    EJMP(0x419715); site_hook(0x419700, 21);

    /* --- The state 2 -> 1 promotion, asked once a frame at the point stock asks it (TH14's
           0x416877; see TH14_DEVNOTES 13 for what this does and does not settle). --- */
    gate_block(0x419528, 12, 0x4198cd, 0, -1);

    /* --- D11: LaserManager deferred-deletion 2-bit counter ([esi+0xc] & 6) advances on frame
           boundaries only; minor ticks keep eax = ecx & ~1 intact for the stock cmp al,4. --- */
    STUB_BEGIN();
    E_not_major(); E(0x74, 0x0d);
    ECOPY(0x441800, 13);
    EJMP(0x44180d); site_hook(0x441800, 13);

    /* --- Lasers (0x441920, MODE_SUB). Each active laser kind counts [laser+0x5c8] down once a
           call, and checks graze_timer.int % 3 == 0 (0x4437a1 / 0x445c3f / 0x448852) without
           prev != int, multiplying laser graze by the sub-step factor. Gate [laser+0x5c8]-- on
           major ticks and require prev != int before grazing. --- */
    gate_block(0x443240, 8, 0x443251, 0, -1);   /* LaserLine: [ebx+0x5c8]-- */
    gate_block(0x44586f, 8, 0x445880, 0, -1);   /* LaserBeam: [ebx+0x5c8]-- */
    gate_block(0x448375, 8, 0x448386, 0, -1);   /* LaserCurve: [esi+0x5c8]-- */
    { static const struct { uintptr_t addr, skip; } G[] = {
          { 0x4437a1, 0x443826 },               /* LaserLine::check_hit */
          { 0x445c3f, 0x445cc4 },               /* LaserBeam::check_hit */
          { 0x448852, 0x44887b },               /* LaserCurve::check_hit */
      };
      for (size_t i = 0; i < sizeof G / sizeof *G; ++i) {
          STUB_BEGIN();
          ECOPY(G[i].addr, 3);                  /* mov eax,[esi+0x30] */
          E(0x3b, 0x46, 0x2c);                  /* cmp eax,[esi+0x2c] */
          EJCC(0x84, G[i].skip);                /* same frame as previous sub-tick: skip graze */
          ECOPY(G[i].addr + 3, 6);              /* mov ecx,3; cdq */
          EJMP(G[i].addr + 9);                  /* -> idiv ecx */
          site_hook(G[i].addr, 9);
      } }

    /* --- Items (0x43f830, EDI = item, stride 0xc88; timer prev +0xc3c, integer +0xc40): the
           state-5 despawn countdown and the state-1 "wait, then fall" countdown. --- */
    STUB_BEGIN();
    E_timer_unchanged(R_EDI, 0xc3c, 0xc40); EJCC(0x84, 0x44013f);
    E(0xff, 0x8f); E32(0xc74);                      /* dec dword [edi+0xc74] */
    EJCC(0x89, 0x44013f);                           /* jns: still waiting */
    EJMP(0x43f8af); site_hook(0x43f8a3, 12);

    STUB_BEGIN();
    E(0x8b, 0x87); E32(0xc74);                      /* mov eax,[edi+0xc74] */
    E(0x85, 0xc0);                                  /* test eax,eax */
    EJCC(0x8e, 0x43f8f5);                           /* jle: expired, the normal path every tick */
    E_timer_unchanged(R_EDI, 0xc3c, 0xc40); EJCC(0x84, 0x44013f);
    E(0x48);                                        /* dec eax */
    E(0x89, 0x87); E32(0xc74);                      /* mov [edi+0xc74],eax */
    E(0x85, 0xc0);                                  /* test eax,eax */
    EJCC(0x8f, 0x44013f);                           /* jg: still waiting */
    EJMP(0x43f8e3); site_hook(0x43f8ca, 25);

    /* --- C7: ItemManager magnet acceleration (+0.2f at [0x4cfe0c] toward 12.0f cap) has no
           speed multiply; scale the addend by g_factor at both magnet sites. --- */
    { static const uintptr_t M[] = { 0x43fca4, 0x43fe0f };
      for (size_t i = 0; i < sizeof M / sizeof *M; ++i) {
          STUB_BEGIN();
          E(0xf3, 0x0f, 0x11, 0x0d); E32((uint32_t)(uintptr_t)&g_xmm_scratch[0]);
          E(0xf3, 0x0f, 0x10, 0x0d); E32(0x4cfe0c);
          E(0xf3, 0x0f, 0x59, 0x0d); E32((uint32_t)(uintptr_t)&g_factor);
          E(0xf3, 0x0f, 0x58, 0xc1);
          E(0xf3, 0x0f, 0x10, 0x0d); E32((uint32_t)(uintptr_t)&g_xmm_scratch[0]);
          EJMP(M[i] + 8); site_hook(M[i], 8);
      } }

    /* --- New in TH15: grazing slows the items' fall. The factor at [manager+0xe5def0] is set
           to 0.3 by a graze and the item manager adds a constant back to it once per pass until
           it reaches 1.0 -- a per-frame rate with no speed multiply, so sub-stepped it would
           recover six times as fast. Scale the increment by the sub-step fraction. --- */
    STUB_BEGIN();
    E(0xf3, 0x0f, 0x10, 0x15); E32(0x4cfdf0);       /* movss xmm2,[the increment] */
    E(0xf3, 0x0f, 0x59, 0x15); E32((uint32_t)(uintptr_t)&g_factor);   /* mulss xmm2,[g_factor] */
    E(0xf3, 0x0f, 0x58, 0xc2);                      /* addss xmm0,xmm2 */
    E(0xf3, 0x0f, 0x11, 0x83); E32(0xe5def0);       /* movss [ebx+0xe5def0],xmm0 */
    EJMP(0x44018b); site_hook(0x44017b, 16);

    /* --- Player (0x454a70, EDI = player; life-state timer prev +0x62c, integer +0x630, float
           +0x634). The state dispatch: only state 1, alive, belongs at the display's rate. --- */
    STUB_BEGIN();
    E(0x83, 0xf8, 0x01);                            /* cmp eax,1 */
    E(0x74, 0x0d);                                  /* je: alive, always dispatch */
    E_not_major(); EJCC(0x84, 0x454de9);            /* minor tick: skip to the tail */
    E(0xff, 0x24, 0x85); E32(0x455950);             /* jmp [eax*4 + table] */
    site_hook(0x454a96, 7);

    /* --- C1/C6/C8: Player state_timer (+0x62c/+0x630/+0x634) advances on frame boundaries
           only by g_logical (matching TH14's 0x44e8d5), keeping exact frame-3/15/30 checks
           (Game Over never bypassed), exact 8-frame deathbomb, and native cur != prev enemy
           damage throttling under ECL slow-motion without a g_ptf hook at 0x4594ff. --- */
    STUB_BEGIN();
    E_not_major(); E(0x75, 0x0d);
    E(0xf3, 0x0f, 0x10, 0x0d); E32(0x4cfe98);       /* movss xmm1,[1.0f] for the following timers */
    EJMP(0x4556bd);
    E(0xb9); E32((uint32_t)(uintptr_t)&g_logical);  /* boundary tick: mov ecx,&g_logical */
    EJMP(0x455656); site_hook(0x45564f, 7);

    /* State 2 frame-3 death drops: guard on prev != cur so ECL slow-mo does not double-drop. */
    STUB_BEGIN();
    ECOPY(0x454bd2, 7);                             /* cmp dword [edi+0x630], 3 */
    EJCC(0x85, 0x454ca9);                           /* jne 0x454ca9 */
    E_timer_unchanged(R_EDI, 0x62c, 0x630);
    EJCC(0x84, 0x454ca9);                           /* same frame under slow-mo: skip */
    EJMP(0x454bdf); site_hook(0x454bd2, 7);

    /* State 2 lives < 0 branch ticks state_timer via 0x408ba0 (ret 4): swap speed = g_logical. */
    STUB_BEGIN();
    E(0xff, 0x35); E32(TH15_GAME_SPEED);            /* push dword [speed] */
    E(0xa1); E32((uint32_t)(uintptr_t)&g_logical);
    E(0xa3); E32(TH15_GAME_SPEED);
    E(0xff, 0x74, 0x24, 0x08);                      /* push caller's dummy arg */
    ECALL(0x408ba0);                                /* Timer::tick (ret 4) */
    E(0x8f, 0x05); E32(TH15_GAME_SPEED);            /* pop dword [speed] */
    E(0xc2, 0x04, 0x00);                            /* ret 4 */
    site_call(0x454d26, g_stub_start);

    /* --- Fixed-point position at [+0x624]/[+0x628]: carry the truncation residual. --- */
    movement_cvttss(0x45455b, 0x87, 0x162ac, R_EAX, 1);
    movement_cvttss(0x454563, 0x8f, 0x162a8, R_ECX, 0);

    /* --- Invincibility blink: run the native cur != prev && cur % 3 == 0 test on frame
           boundaries and hold the resulting sprite state across minor ticks (matching TH14). --- */
    gate_block(0x454fc8, 6, 0x455005, 0, -1);

    /* --- The focus counter [+0x162cc]++, once per frame on boundary ticks. --- */
    gate_block(0x454664, 6, 0x45466a, 0, -1);

    /* --- The options' exponential approach, on frame boundaries only; their sprites are
           interpolated by th15_queue_option_sprites. --- */
    STUB_BEGIN();
    E_not_major(); EJCC(0x84, 0x4547c2);
    E(0x83, 0xfa, 0x1e);                            /* cmp edx,0x1e */
    EJCC(0x8c, 0x4547c2);
    EJMP(0x4546f2); site_hook(0x4546e9, 9);

    /* --- S12: Player speed_mod = 1.0f reset on frame boundaries only, so bomb slowdowns
           (e.g. Marisa Master Spark 0.20f written at 60 Hz) persist across minor ticks. --- */
    gate_block(0x454de9, 10, 0x454df3, 0, -1);

    /* --- S13: Damage-volume loop gated to frame boundaries with logical speed around its
           Motion::step calls (matching TH14's 0x44dff6/0x44e012), avoiding spawn-frame
           early motion while keeping rates and hit-cadence timers on the same 60 Hz frame. --- */
    gate_block(0x454e13, 6, 0x454f36, 0, -1);
    STUB_BEGIN();
    th15_attack_speed_begin();
    ECALL(0x404050);
    ECOPY(0x454e33, 3);                             /* lea ecx,[edi-0x4c] */
    ECALL(0x404170);
    th15_attack_speed_end();
    EJMP(0x454e3b); site_hook(0x454e2e, 13);

    /* --- The shot's hit-cadence timer: tick it by one whole frame on the boundary tick and not
           at all on the others, so its integer changes on the tick the enemy asks. ECX holds
           the rate pointer at this point; the minor path reloads the float unchanged. --- */
    STUB_BEGIN();
    E(0x8b, 0x47, 0xfc);                            /* mov eax,[edi-4] */
    E(0x89, 0x47, 0xf8);                            /* mov [edi-8],eax */
    E_not_major(); E(0x75, 0x09);                   /* boundary tick: advance */
    E(0xf3, 0x0f, 0x10, 0x07);                      /* movss xmm0,[edi] */
    EJMP(0x454f06);
    E(0xb9); E32((uint32_t)(uintptr_t)&g_logical);  /* mov ecx,&g_logical */
    EJMP(0x454ece); site_hook(0x454ec4, 10);

    /* --- S5: Wrap the sole fire_bullets (0x458de0) caller at 0x4557f5 to run on frame
           boundaries only with logical speed (handles shot cycles, timer_rewind, SFX, and
           muzzle creation in one place without hooking timer_rewind directly). --- */
    STUB_BEGIN();
    E_not_major(); E(0x75, 0x03, 0x31, 0xc0, 0xc3); /* minor tick: xor eax,eax; ret */
    th15_attack_speed_begin();
    ECALL(0x458de0);
    th15_attack_speed_end();
    E(0xc3);
    site_call(0x4557f5, g_stub_start);

    /* --- S1: Live weapon loop (0x4591c0, called from 0x455935; 0x458ed0 is dead).
           Gate weapon update callbacks [shot_def+0x2c] at 0x459220 to boundary ticks with
           logical speed (preserving [ebp-0x38] this and eax return value). --- */
    STUB_BEGIN();
    E_not_major(); EJCC(0x84, 0x459234);            /* minor tick: skip callback -> Motion::step */
    E(0x8b, 0x40, 0x2c);                            /* mov eax,[eax+0x2c] */
    E(0x85, 0xc0); EJCC(0x84, 0x459234);            /* none */
    E(0xff, 0x35); E32(TH15_GAME_SPEED);            /* push dword [speed] */
    E(0x8b, 0x0d); E32((uint32_t)(uintptr_t)&g_logical);
    E(0x89, 0x0d); E32(TH15_GAME_SPEED);
    E(0x8b, 0x4d, 0xc8);                            /* mov ecx,[ebp-0x38] */
    E(0xff, 0xd0);                                  /* call eax */
    E(0x8f, 0x05); E32(TH15_GAME_SPEED);            /* pop dword [speed] */
    EJMP(0x45922c); site_hook(0x459220, 12);

    /* --- Shot creation muzzle Motion::step (0x4589d9 -> 0x404050): firing happens once per
           frame, so the initial muzzle step takes the full logical speed (matching TH16/TH18). --- */
    { uint8_t* st = g_p;
      E(0xff, 0x35); E32(TH15_GAME_SPEED);          /* push dword [speed] */
      E(0xa1); E32((uint32_t)(uintptr_t)&g_logical); E(0xa3); E32(TH15_GAME_SPEED);
      ECALL(0x404050);
      E(0x8f, 0x05); E32(TH15_GAME_SPEED); E(0xc3); /* pop dword [speed]; ret */
      site_call(0x4589d9, st); }

    /* --- S1: Live weapon timer (0x459463 inside 0x4591c0; EDI = weapon+0x10, prev -4, int +0,
           float +4): advance by g_logical on boundary ticks only, setting prev=cur on minor ticks
           so Marisa's laser hit check (cur != prev && cur % 4 == 0) fires on every 4th frame. --- */
    STUB_BEGIN();
    E(0x8b, 0x07);                                  /* mov eax,[edi] */
    E(0x89, 0x47, 0xfc);                            /* mov [edi-4],eax */
    E_not_major(); E(0x75, 0x05);                   /* boundary tick: advance */
    EJMP(0x4594aa);                                 /* minor: leave cur & cur_f untouched */
    E(0xb9); E32((uint32_t)(uintptr_t)&g_logical);
    EJMP(0x45946c); site_hook(0x459463, 9);

    /* --- The replay file: two saves, and the two loads that play (0x45bfd3 and 0x467e9f build
           a throwaway manager with 2 in [+0xc] to read a header for the menu, and stay
           unhooked). --- */
    site_call(0x4521d3, th15_replay_save_c);
    site_call(0x46ac14, th15_replay_save_c);
    site_call(0x45b9bc, th15_replay_load_entry);
    site_call(0x45bb46, th15_replay_load_entry);

    /* --- Graze feedback switches (see th15_toggles). --- */
    /* < 45 runs the th15_graze_bullets tint/shake switch; >= 45 exits unless == 45 AND the
       cumulative graze timer ([edi+0x1450/+0x1454]) crossed into frame 45 on this tick (without
       prev != int, sub-ticks repeat 0x419d9b..0x419deb and spawn k +5 graze items per bullet). */
    STUB_BEGIN();
    ECOPY(0x419d0f, 9);                             /* mov eax,[edi+0x1454]; cmp eax,0x2d */
    { uint8_t* jl = g_p; E(0x7c, 0x00);             /* < 0x2d: tint/shake toggle */
      EJCC(0x8f, 0x419d8e);                         /* > 0x2d: exit */
      E_timer_unchanged(R_EDI, 0x1450, 0x1454);     /* == 0x2d: gate on frame transition */
      EJCC(0x84, 0x419d8e);
      EJMP(0x419d9b);
      jl[1] = (uint8_t)(g_p - (jl + 2)); }
    E(0x83, 0x3d); E32((uint32_t)(uintptr_t)&th15_graze_bullets); E(0x00);   /* cmp dword [switch],0 */
    EJCC(0x85, 0x419d1a);                           /* on: the game's block */
    /* Off: draw the two random numbers the block would have. 0x4e9a40 is the generator replays
       do not restore, but a boss's drawn position follows it (the demo's enemy fingerprint moved
       for 430 frames without them), so the stream is kept exactly as the game leaves it. */
    E(0xb9); E32(0x4e9a40); ECALL(0x403840); E(0xdd, 0xd8);      /* mov ecx,rng; call; fstp st0 */
    E(0xb9); E32(0x4e9a40); ECALL(0x403840); E(0xdd, 0xd8);
    EJMP(0x419d8e); site_hook(0x419d0f, 11);

    STUB_BEGIN();
    E(0x83, 0x3d); E32((uint32_t)(uintptr_t)&th15_graze_glow); E(0x00);      /* cmp dword [switch],0 */
    E(0x75, 0x40);                                  /* jne original */
    E(0x83, 0xbf, 0x28, 0x62, 0x01, 0x00, 0x00);    /* cmp dword [edi+0x16228],0: is the glow's VM alive? */
    E(0x75, 0x23);                                  /* jne kill */
    E(0xc7, 0x87, 0x30, 0x62, 0x01, 0x00); E32(0);              /* no VM: disarm the timer, */
    E(0xc7, 0x87, 0x34, 0x62, 0x01, 0x00); E32(0);
    E(0xc7, 0x87, 0x2c, 0x62, 0x01, 0x00); E32(0xffffffffu);
    EJMP(0x454a62);                                 /* and skip the block */
    E(0xc7, 0x87, 0x30, 0x62, 0x01, 0x00); E32(1);              /* kill: one tick left, so the game's */
    E(0xc7, 0x87, 0x34, 0x62, 0x01, 0x00); E32(0x3f800000u);    /* own code below deletes the VM */
    ECOPY(0x45484f, 7);                             /* original: cmp dword [edi+0x16230],0 */
    EJCC(0x8e, 0x454a62);
    EJMP(0x45485c); site_hook(0x45484f, 13);

    stub_end();
    LOG("TH15 site patches installed (%u bytes of stubs)", (unsigned)g_stub_used);
}

/* The native placement path at 0x4289b1 supplies the ANM positions. */
static void th15_queue_enemy_sprites(uint8_t* enemy, uint8_t* am, const float delta[3]) {
    queue_anm_sprites(am, (const int*)(enemy + 0x120c + 0x124), 14, 0x5ec, delta);
}

static struct Th14OptionState th15_opt[8];
static void th15_queue_option_sprites(uint8_t* am, float alpha, int capture) {
    th14_family_queue_options(0x668, 0xe4, 8, 0x5ec, th15_opt, am, alpha, capture);
}

/* Debug only (replay_trace): a per-frame fingerprint of the bullets and the enemies, as TH14's.
   2001 bullets of 0x1494 at manager+0x98; flags +0x20, position +0xc38, timer integer +0x146c. */
static void th15_trace_state(uint32_t out[3]) {
    uint32_t hb = 2166136261u, he = 2166136261u, live = 0;
#define MIX(h, v) do { (h) ^= (uint32_t)(v); (h) *= 16777619u; } while (0)
    uint8_t* bm = *(uint8_t**)0x4e9a6c;
    if (bm) {
        uint8_t* b = bm + 0x98;
        for (int i = 0; i < 0x7d1; ++i, b += 0x1494) {
            uint32_t f = *(const uint32_t*)(b + 0x20);
            MIX(hb, f);
            if (!f) continue;
            for (int k = 0; k < 3; ++k) MIX(hb, *(const uint32_t*)(b + 0xc38 + k * 4));
            MIX(hb, *(const uint16_t*)(b + 0xc8a));
            MIX(hb, *(const uint32_t*)(b + 0x146c));
            ++live;
        }
    }
    uint8_t* em = *(uint8_t**)0x4e9a80;
    if (em) {
        for (uint32_t* node = *(uint32_t**)(em + 0x180); node; node = (uint32_t*)node[1]) {
            const uint8_t* e = (const uint8_t*)node[0];
            if (!e) continue;
            MIX(he, *(const uint32_t*)(e + 0x526c));
            MIX(he, *(const uint32_t*)(e + 0x1250));
            MIX(he, *(const uint32_t*)(e + 0x1254));
        }
    }
#undef MIX
    out[0] = hb; out[1] = he; out[2] = live;
}

/* Debug only: every dword of each live bullet, for the frames in the replay_trace window. Diff two
   runs; the differing line and column name the field. */
static void th15_trace_dump(void) {
    uint8_t* bm = *(uint8_t**)0x4e9a6c;
    if (!bm) return;
    uint8_t* b = bm + 0x98;
    for (int i = 0; i < 0x7d1; ++i, b += 0x1494) {
        if (!*(const uint32_t*)(b + 0x20)) continue;
        for (uint32_t o = 0; o < 0x1494; o += 0x80) {
            char line[32 * 9 + 1]; int n = 0;
            for (uint32_t k = 0; k < 32 && o + k * 4 < 0x1494; ++k)
                n += snprintf(line + n, sizeof line - (size_t)n, "%08x ", *(const uint32_t*)(b + o + k * 4));
            LOG("bm i=%d +%04x %s", i, o, line);
        }
    }
}

/* Dimming. TH14's map with the draw priorities after the player's moved up by one: enemies are
   enemy.anm layer 8 at 19 (the first world object), the player's band is 27..31, the item
   manager draws at 32 and the bullet manager at 36, both from bullet.anm layer 0. */
static const struct DimRule th15_dim_rules[] = {
    { 32, 32, NULL,          -1, -1, -1, -1, DIM_ITEMS },
    { 36, 36, "bullet.anm",  -1, -1, -1, -1, DIM_NONE },
    { 27, 31, "effect.anm",  13, 15, -1, -1, DIM_NONE },       /* the focus ring and the hitbox */
    {  0, 59, "pl*.anm",     14, 14, -1, -1, DIM_NONE },       /* the player herself */
    {  0, 59, "pl*.anm",     13, 15, -1, -1, DIM_PLAYER_SHOTS },
    {  0, 59, "pl*.anm",     -1, -1, -1, -1, DIM_NONE },
    {  0, 59, "effect.anm",  -1, -1, -1, -1, DIM_EFFECTS },
};

static const struct node_class th15_classes[] = {
    { 0x487b40, MODE_SUB,   "AnmSpritesEarly" },   /* priority 9 */
    { 0x487b10, MODE_SUB,   "AnmSpritesLate"  },   /* priority 34 */
    { 0x41a5b0, MODE_SUB,   "BulletManager"   },   /* 28 */
    { 0x441920, MODE_SUB,   "LaserManager"    },   /* 27 */
    { 0x4559c0, MODE_SUB,   "Player"          },   /* 23 */
    { 0x440870, MODE_SUB,   "ItemManager"     },   /* 29 */
    { 0x44c3f0, MODE_FRAME, "Update01"        },
    { 0x44c310, MODE_FRAME, "Update03"        },
    { 0x40c340, MODE_FRAME, "Ascii"           },
    { 0x460ea0, MODE_FRAME, "Title"           },
    { 0x4503c0, MODE_FRAME, "Update10"        },
    { 0x43d190, MODE_FRAME, "Stage"           },
    { 0x45ce90, MODE_FRAME, "ReplayRecord"    },
    { 0x40f000, MODE_FRAME, "Update17"        },
    { 0x45ef40, MODE_FRAME, "Update21"        },
    { 0x4147c0, MODE_FRAME, "Update25"        },
    { 0x426bd0, MODE_FRAME, "EnemyManager"    },
    { 0x4203e0, MODE_FRAME, "Update31"        },
    { 0x4228c0, MODE_FRAME, "Effects?"        },
    { 0x4374f0, MODE_FRAME, "Front"           },
    { 0x45cea0, MODE_FRAME, "ReplayPlayback"  },   /* latches the recorded input (0x45c150) */
    { 0x45ceb0, MODE_FRAME, "ReplaySpeed"     },   /* fast-forward only */
};

static const struct GameProfile th15_profile = {
    .identity = &game_identities[GI_TH15],
    .addr = {
        .speed = 0x4e73e8,
        .device = 0x4e77d8,
        .window_flags = 0x51bbec,
        .misc_flags = 0x503d86,
        .raw_input = 0x4e6d10,
        /* Sub-tick input, as TH14: one 0x248-byte object, hardware layer at +0, the game's copy
           from +0x218. The record node latches it at 0x45c050; the player reads it at 0x4540ed;
           "hold shot to focus" is option bit 0x200 with a threshold of 10 (0x45c06b). */
        .poll_input = 0x401f50,
        .game_input = 0x4e6f28, .game_pressed = 0x4e6f34, .game_released = 0x4e6f38,
        .option_flags = 0x4e79cc, .autofocus = 0x4e6ea4,
        .raw_pressed = 0x4e6d1c,
        .replay_manager = 0x4e9bc4,
        .replay_save = 0x45c460, .replay_load = 0x45cc80,
        .data_dir = 0x519bdd,            /* "%APPDATA%\\ShanghaiAlice\\th15\\", in the object at 0x519bb0 */
        .player = 0x4e9bb8, .player_callback = 0x4559c0,
        .anm_manager = 0x503c18, .anm_get_vm = 0x488510,
        .enemy_manager = 0x4e9a80,            /* stored by its constructor at 0x426471 */
        .gm_callback = 0x43d190, .game_manager = 0x4e9a94,
        .record_callback = 0x45ce90, .playback_callback = 0x45cea0,
        .update_runner = 0x4e9a54,
        .frame_fn = 0x4729c0,
        .remove_node = 0x4018a0,
        .crit = 0x503c28,
        .crit_count = 0x503d78,
        .frame_context_ptr = 0x4e7ec0, .frame_flag = 0x4e7ec4, .frame_context_value = 0x4e7c68,
        .cleanup_fn = 0x403f30, .cleanup_this = 0x4e8170,
        .frame_calls = {0x471a8d, 0x471aab, 0x471ab7},
        .runner_fn = 0x4014f0, .runner_ret = 0x4015fa,
        .latency_cmp = 0x472af0,
        .screenshot_fn = 0x44cbf0, .screenshot_call = 0x472c66,
    },
    .layout = {
        .node_arg = 0x24, .runner_next = 0x50, .runner_ending = 0x54, .gm_pause_flags = 0x90, .input_width = 4, .input_size = 0x248, .autofocus_frames = 10,
        .player_timer = 0x634,
        .enemy_list = 0x180, .enemy_flags = 0x526c, .enemy_position = 0x1250,
        .enemy_skip_mask = 0x2000000,
        /* One dword earlier than TH14 throughout: the mode word is at +0x0c. */
        .replay_mode = 0x0c, .replay_stage = 0x214, .replay_frame = 0x20c, .replay_stages = 0x1c,
        .player_pos = 0x624,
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
    .mask_minor_player_edges = 1,
    .install_sites = th15_install_sites, .queue_enemy_sprites = th15_queue_enemy_sprites,
    .queue_option_sprites = th15_queue_option_sprites,
    .trace_state = th15_trace_state, .trace_dump = th15_trace_dump,
    .anm_get_vm_ecx = 1,
    .speed_sites = th15_speed_sites, .speed_site_count = sizeof th15_speed_sites / sizeof *th15_speed_sites,
    .sprite_round_sites = th15_sprite_round_sites, .sprite_round_count = sizeof th15_sprite_round_sites / sizeof *th15_sprite_round_sites,
    .toggles = th15_toggles, .toggle_count = sizeof th15_toggles / sizeof *th15_toggles,
    .classes = th15_classes, .class_count = sizeof th15_classes / sizeof *th15_classes,
    .draw = { .dispatch = 0x40168a, .dispatch_len = 8, .node_reg = R_EDI, .prio_off = 0,
              .flush_fn = 0x47e3f0, .flush_reg = R_ECX, .flush_this = 0x503c18,
              .vm_draw = 0x4817d0, .vm_draw_len = 9, .vm_stack_arg = 1,
              .vm_anm_off = 0, .vm_layer_off = 0x24, .vm_script_off = 0,
              /* AnmVm::transform_pos (0x4096ab/0x4096bc): root-parent pointer at +0x5b8
                 (set by child creation at 0x48836c), ignore-parent-pos bit 0x10000 at +0x1c. */
              .vm_parent_off = 0x5b8, .vm_parent_flags_off = 0x1c, .vm_ignore_parent_pos_mask = 0x10000,
              .vm_slot_off = 0x28, .anm_table_off = 0x187f4d8, .anm_slots = 32,
              .world_prio = 19, .rules = th15_dim_rules,
              .rule_count = sizeof th15_dim_rules / sizeof *th15_dim_rules },
    .d3dx = "d3dx9_43.dll",
};
