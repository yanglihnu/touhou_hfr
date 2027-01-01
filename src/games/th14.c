/* TH14 v1.00b, Double Dealing Character. The engine is TH13's, rebuilt with a newer compiler,
   and three of its calling conventions changed with it -- see docs/games/TH14_DEVNOTES.md:

     - the update runner takes its object in ECX rather than EBX,
     - the three window-manager frame functions are thiscall rather than stdcall,
     - remove_node is a method: the runner in ECX and the node pushed,
     - and the screenshot routine takes its filename pushed rather than in EAX.

   Each of those is a named field rather than an assumption, because this is the first game
   where they differ and TH15 on will differ again.

   What is described so far: identification, the whole video path, and the scheduler -- so the
   game runs at the display's rate with its simulation at 60 Hz. What is not: the UpdateFunc
   class table and the dimming map, both of which are read off a running game rather than out
   of the executable (DEVNOTES_RUNTIME 3b), and the per-frame hooks that sub-stepping needs.
   An empty class table means node_mode answers MODE_FRAME for every callback, so nothing is
   sub-stepped and nothing is mis-stepped; the menu offers no sub-step switches for this game
   and says why. */
#include "../game_profile.h"
#include "th14_family.h"

#define TH14_GAME_SPEED 0x4d8f58

/* Dimming (DEVNOTES_RUNTIME 3b, TH14_DEVNOTES 6). Written from a stage trace, and
   deliberately short: every line below is something the trace actually showed, and the classes
   it cannot yet place are left unclaimed rather than guessed at. `hfr_ui_get(UI_DIM_CLASSES)`
   reports which classes a profile really has, so the menu offers these and not the rest.

     prio 2,3,5,6   st01wl.anm, title.anm, front.anm -- the stage, drawn first
     prio 9         effect.anm layer 2 -- drawn under the world, as TH13's layer 2 is at its 8
     prio 19        enemy.anm layer 8 -- the first world object, so the world starts here
     prio 27..30    pl00.anm layers 13..15 -- the player, its shots and its focus ring
     prio 31, 35    bullet.anm -- lasers and bullets
     prio 42,43     effect.anm layers 20,21 -- effects over the world

   Not placed yet: items (none were on screen in the traced frames, and TH14 has no item.anm,
   so which ANM and layer they use is still unread), and which of pl00.anm's layers is the
   hitbox as against the shots -- so the whole of pl00.anm is left unfaded, which is the
   conservative half of TH13's split. */
/* The game's own writes to the game speed (`addr.speed`). Sub-stepping *is* the game speed --
   the runtime stores `logical * factor` there -- so every one of the game's stores has to say
   what it meant in game-frame units, or the next store puts the game back to one frame per
   tick and the sub-steps become six frames of motion. There are twenty-five stores. Twelve are
   described here; the other thirteen are correct untouched, and TH14_DEVNOTES 7 says why
   each one is. The short version: a store of a value *derived from the current speed* composes
   with the factor by itself, and so does a store of zero.

   The save/set-1.0/restore triples are `SPEED_ONE_TEMP` on the set only. The restore writes
   back the raw global the game saved, which is the scaled value, so patching it would be
   wrong -- `SPEED_PAUSE_SET`/`_RESTORE` are for the games that restore from a value the
   runtime has to reconstruct. */
static const struct SpeedSite th14_speed_sites[] = {
    /* stores 1.0 for good: the new logical speed really is 1.0 */
    {0x40747a, 10, SPEED_ONE_PERM, SPEED_SRC_NONE},   /* the speed object's initialiser */
    {0x435b44, 10, SPEED_ONE_PERM, SPEED_SRC_NONE},   /* game state change */
    {0x436100, 10, SPEED_ONE_PERM, SPEED_SRC_NONE},   /* supervisor reset */
    {0x444a00, 10, SPEED_ONE_PERM, SPEED_SRC_NONE},   /* player reset */
    {0x44df30, 10, SPEED_ONE_PERM, SPEED_SRC_NONE},   /* end-of-stage sequence */
    /* stores 1.0 for the duration of something, and the game restores the raw value after */
    {0x40da9a, 10, SPEED_ONE_TEMP,      SPEED_SRC_NONE},   /* around three slow-motion updates; restored 0x40dac5 */
    {0x448eb6, 10, SPEED_PAUSE_SET,     SPEED_SRC_NONE},   /* pause menu opens; restored 0x449097 */
    {0x448ff8, 10, SPEED_PAUSE_SET,     SPEED_SRC_NONE},   /* pause menu opens; restored 0x44a165 */
    {0x449eff, 10, SPEED_PAUSE_SET,     SPEED_SRC_NONE},   /* pause menu opens; restored 0x44af39 */
    {0x44a0b5, 10, SPEED_PAUSE_SET,     SPEED_SRC_NONE},   /* pause menu opens; restored 0x44b0e5 */
    {0x449097,  8, SPEED_PAUSE_RESTORE, SPEED_SRC_NONE},   /* pause menu closes: restore logical speed */
    {0x44a165,  8, SPEED_PAUSE_RESTORE, SPEED_SRC_NONE},
    {0x44af39,  8, SPEED_PAUSE_RESTORE, SPEED_SRC_NONE},
    {0x44b0e5,  8, SPEED_PAUSE_RESTORE, SPEED_SRC_NONE},
    {0x46fe8a, 10, SPEED_ONE_TEMP,      SPEED_SRC_NONE},   /* a sprite flagged "unaffected by slow-motion" */
    /* the script instruction that sets the game speed; the value is in xmm0 */
    {0x429796,  8, SPEED_ECL,           SPEED_SRC_XMM0},
};

static const struct DimRule th14_dim_rules[] = {
    /* Items. The manager's update (census priority 24, body at 0x438550) accumulates +0.2 a
       frame into a per-entity field and scales the rest by the game speed at 0x4d8f58 -- which
       is TH13's item fall model instruction for instruction -- and its draw at priority 31 is
       a separate bullet.anm stream from the bullet manager's at 35. TH14's items are drawn
       from the bullet texture, which is why three stages of looking for an item ANM found
       nothing. Matched on priority with no ANM, exactly as TH13's item rule is. */
    { 31, 31, NULL,          -1, -1, -1, -1, DIM_ITEMS },
    { 35, 35, "bullet.anm",  -1, -1, -1, -1, DIM_NONE },       /* bullets are what the rest is faded for */
    /* There was a rule here calling bullet.anm on layers 20 and 21 the items. The experiment
       it was: dim_items faded nothing, and a stage played with items everywhere produced no
       such row at all, so those draws are something else that happened to be on screen the
       one time -- bullet cancels, most likely, but nothing here has established that either.
       Removed rather than reassigned. Items turn out not to go through the sprite VM draw at
       all, which is why the VM census could never have shown them; the callback census added
       alongside this is what will. */
    {  9,  9, "effect.anm",   2,  2, -1, -1, DIM_EFFECTS },    /* under the world */
    /* The focus ring and the hitbox are drawn from effect.anm, not from pl00.anm, on the
       player's own layer and inside the player's priority band -- the trace shows exactly one
       of them, layer 14 at priority 29, between pl00.anm's layers 13 and 15. TH13 has the same
       carve-out (`effect.anm` layer 12, inside its 12..43 world band) and it was dropped when
       these rules were written, so the hitbox faded with the effects. The band is widened to
       the player's three layers rather than pinned to the one the trace caught: anything
       effect.anm draws inside the player's own band is the player's furniture, and the cost of
       being wrong that way is an effect near the player that does not fade, against a hitbox
       that disappears when you need it. */
    { 27, 30, "effect.anm",  13, 15, -1, -1, DIM_NONE },       /* the focus ring and the hitbox */
    /* The player's own layers, in TH13's shape: carve out what is her, fade what she fires,
       and leave anything else of hers alone. The census separates them by how often they draw
       against the number of frames -- her body's own callback at priority 28 draws about once
       a frame (5054 draws), while layer 13 at priority 27 and layer 15 at priority 30 draw
       fifteen and thirteen times a frame, which is a screenful of shots and not a character.
       Layer 14 is the once-a-frame one and stays unfaded, with the focus ring above. */
    { 19, 59, "pl*.anm",     14, 14, -1, -1, DIM_NONE },       /* the player herself */
    { 19, 59, "pl*.anm",     13, 15, -1, -1, DIM_PLAYER_SHOTS },
    { 19, 59, "pl*.anm",     -1, -1, -1, -1, DIM_NONE },       /* anything else of hers */
    { 19, 59, "effect.anm",  -1, -1, -1, -1, DIM_EFFECTS },
};

/* The replay extension's two ends -- built, checked, and not installed yet (see the site list in
   th14_install_sites). TH14 moved both conventions again: the save is stdcall with
   four stack arguments where TH13's is fastcall with one, and the load is thiscall -- the manager
   in ECX, the filename pushed -- with four call sites where the profile has a single slot. Rather
   than teach the shared installer two more shapes for one game, both get a wrapper here, which is
   what TH13's load already does.

   The save wrapper needs no assembly: it has the game function's own signature, so the game's
   call site pushes four arguments and the wrapper pops them, exactly as the original did. */
typedef void (__stdcall *Th14ReplaySaveFn)(char*, char*, int, int);
void __stdcall __attribute__((used)) th14_replay_save_c(char* filename, char* name, int p3, int p4) {
    ((Th14ReplaySaveFn)g_game->addr.replay_save)(filename, name, p3, p4);
    replay_append_chunk(filename);
}
int __stdcall __attribute__((used)) th14_replay_load_c(void* mgr, char* filename) {
    restore_replay_settings(); g_replay_playing = 0;
    int r = call_this1(g_game->addr.replay_load, mgr, filename);
    replay_loaded(filename);
    return r;   /* callers test it: zero is success, and anything else abandons the playback */
}
/* thiscall in, stdcall out: the filename the caller pushed becomes the second argument, ECX the
   first, and the `ret 4` at the end is the game function's own, so the caller's stack is left
   exactly as it expects. */
__asm__(".intel_syntax noprefix\n.globl _th14_replay_load_entry\n_th14_replay_load_entry:\n"
        "push dword ptr [esp+4]\npush ecx\ncall _th14_replay_load_c@8\nret 4\n.att_syntax\n");
extern void th14_replay_load_entry(void);

/* ------------------------------------------------------------------ per-frame hooks

   A system may only be MODE_SUB once everything it counts in whole frames still counts in
   whole frames when its update runs six times a frame. TH14 makes that far smaller a job than
   TH13 did, and the reason is worth stating once: *this engine's timers carry a rate pointer*.
   A timer is {prev, int, float, const float* rate} and its tick is "float += rate ? *rate : 1,
   int = (int)float, prev = the int before that" -- and the constructors store `&0x4d8f58`, the
   game speed, into that rate field in a hundred and ninety-nine places. So under sub-stepping
   every one of those timers advances by a sixth of a frame per tick all by itself, and its
   integer crosses a whole number on exactly one tick per frame. TH13's three hundred lines of
   hooks were mostly for timers that had no such pointer.

   What is left is the three things a rate pointer cannot fix:
     - an integer counter decremented by the update itself rather than by a timer,
     - a block gated on "the timer's integer *is* N", which stays true for a whole frame and so
       runs on every tick of it rather than once,
     - anything that consumes the replay RNG.
   Each hook below is one of those, and each is gated on the same question: did this tick cross
   a whole frame? The bullet's own timer answers it -- prev at +0x13c0 against int at +0x13c4,
   which the manager ticks after every update (0x4171b7). */
void __cdecl th14_gate_log(uint8_t* b);   /* debug: the bullet promotion gate, defined below */
/* These calls run with the frame's speed, including ANM code that reads g_factor. */
static void th14_attack_speed_begin(void) {
    E(0xff, 0x35); E32((uint32_t)(uintptr_t)&g_factor);
    E(0xff, 0x35); E32(TH14_GAME_SPEED);
    E(0xc7, 0x05); E32((uint32_t)(uintptr_t)&g_factor); E32(0x3f800000);
    E(0xa1); E32((uint32_t)(uintptr_t)&g_logical);
    E(0xa3); E32(TH14_GAME_SPEED);
}

static void th14_attack_speed_end(void) {
    E(0x8f, 0x05); E32(TH14_GAME_SPEED);
    E(0x8f, 0x05); E32((uint32_t)(uintptr_t)&g_factor);
}

static void th14_attack_call(uintptr_t call_site, uintptr_t target) {
    STUB_BEGIN();
    th14_attack_speed_begin();
    ECALL(target);
    th14_attack_speed_end();
    E(0xc3);
    site_call(call_site, g_stub_start);
}

/* A timer using the game-speed pointer takes the full logical step. Preserve the native
   handling of timers with a different rate pointer or none. */
static void th14_attack_timer_rate(unsigned reg) {
    E(0x81, 0xf8 | reg); E32(TH14_GAME_SPEED);
    E(0x75, 0x05, 0xb8 | reg); E32((uint32_t)(uintptr_t)&g_logical);
}

/* Shared SSE countdown ceiling helper (D5): when sub-stepping (g_factor != 1.0f) and
   xmm0 > +0.001f, return (int)(xmm0 - 0.001f) + 1 so decremented timers stay on each integer
   for a full frame instead of truncating early; preserves xmm0 and all registers except eax.
   Keeps the 0.001f constant inline on the stack so stubs stay self-contained without .rdata. */
static uint8_t* th14_emit_sse_countdown_ceil(void) {
    uint8_t* helper = g_p;
    E(0x81, 0x3d); E32((uint32_t)(uintptr_t)&g_factor); E32(0x3f800000);
    uint8_t* je_stock = g_p; E(0x74, 0x00);
    E(0x83, 0xec, 0x04);                                          /* sub esp,4 */
    E(0xf3, 0x0f, 0x11, 0x04, 0x24);                              /* movss [esp],xmm0 */
    E(0x81, 0x3c, 0x24); E32(0x3a83126f);                         /* cmp dword [esp], 0.001f */
    uint8_t* jle_pop = g_p; E(0x7e, 0x00);
    E(0x68); E32(0x3a83126f);                                     /* push 0.001f */
    E(0xf3, 0x0f, 0x5c, 0x04, 0x24);                              /* subss xmm0,[esp] */
    E(0x83, 0xc4, 0x04);                                          /* add esp,4 */
    E(0xf3, 0x0f, 0x2c, 0xc0);                                    /* cvttss2si eax,xmm0 */
    E(0x40);                                                      /* inc eax */
    E(0xf3, 0x0f, 0x10, 0x04, 0x24);                              /* movss xmm0,[esp] */
    E(0x83, 0xc4, 0x04);                                          /* add esp,4 */
    E(0xc3);                                                      /* ret */
    jle_pop[1] = (uint8_t)(g_p - (jle_pop + 2));
    E(0x83, 0xc4, 0x04);                                          /* add esp,4 */
    je_stock[1] = (uint8_t)(g_p - (je_stock + 2));
    E(0xf3, 0x0f, 0x2c, 0xc0);                                    /* cvttss2si eax,xmm0 */
    E(0xc3);                                                      /* ret */
    return helper;
}

static void th14_install_sites(void) {
    g_p = stub_begin();
    uint8_t* sse_ceil = th14_emit_sse_countdown_ceil();

    /* --- Bullet (0x416700, ESI = bullet): the wait counter [+0x24]-- inside the behaviour
           loop, and the same counter plus the collision countdown [+0xbfc]-- at the end of the
           update. Three raw decrements per call, none of them through a timer. The copied
           bytes keep their own short jumps: each one skips exactly the instructions that follow
           it in the copy, and what follows the copy is the jump back, which is where they
           landed before. --- */
    STUB_BEGIN();
    E_timer_unchanged(R_ESI, 0x13c0, 0x13c4); EJCC(0x84, 0x416a85);
    ECOPY(0x416a7a, 11); EJMP(0x416a85); site_hook(0x416a7a, 11);

    STUB_BEGIN();
    E_timer_unchanged(R_ESI, 0x13c0, 0x13c4); EJCC(0x84, 0x416d25);
    ECOPY(0x416d09, 28); EJMP(0x416d25); site_hook(0x416d09, 28);

    /* --- Bullet state 5 (the cancel animation, jump-table arm at 0x416d6c): on the frame where
           the timer's integer *is* 3, and only then, it spawns the cancel effect -- `cmp eax,3`
           with a `jne` past the whole block. The integer sits at 3 for a frame, so six ticks a
           frame is six effects and six draws on the RNG. Keep the game's two branches and add
           the third: the integer has to have changed on this tick. --- */
    STUB_BEGIN();
    E(0x8b, 0x86); E32(0x13c4);                     /* mov eax,[esi+0x13c4] */
    E(0x83, 0xf8, 0x03);                            /* cmp eax,3 */
    EJCC(0x8c, 0x416c40);                           /* jl  : too early, no motion for this arm */
    EJCC(0x85, 0x416bd9);                           /* jne : past it, motion only */
    E_timer_unchanged(R_ESI, 0x13c0, 0x13c4);
    EJCC(0x84, 0x416bd9);                           /* the same frame again: motion only */
    EJMP(0x416b24); site_hook(0x416b0f, 21);

    /* --- A bullet in state 2 is still "entering"; the handler at 0x4167e4 promotes it to state 1
           at 0x416877 and falls straight through into the state-1 body, so the frame it is
           promoted on is the frame its delay countdown takes its first step. The promotion is
           gated on a word at [esi+0x4d4], which the bullet code never writes -- it comes from the
           motion state, and it is written later in the frame than the bullet update runs.

           At one tick a frame that write always lands after the check, so the bullet waits a
           whole frame and is promoted on the next one. Sub-stepped, the check runs another five
           times before the frame is out, and the second of them sees the write the first one
           missed: the bullet is promoted in the frame it should have waited through, and stays
           one frame ahead of stock for the rest of its life. Traced from two playbacks of one
           replay: every actively counting bullet exactly one frame ahead, nothing else in the
           object different, and this word reading zero at every frame boundary in both runs --
           it is only ever non-zero in the middle of a frame.

           That is a read-after-write across the update list, not an arithmetic error, and it does
           not have an arithmetic fix. Gate the promotion to the frame boundary: the bullet then
           asks the question exactly once a frame, at the same point in the list stock asks it,
           and the answer is the one stock gets. --- */
    gate_block(0x416877, 12, 0x416c40, 0, -1);

    /* --- D12: Bullet cancel/hit spark drift reads [game_speed] once per cancel -> load g_logical. --- */
    { static const uintptr_t d12_sites[2] = { 0x416b67, 0x416e8d };
      for (size_t i = 0; i < 2; ++i) {
          const uint8_t* exp = site_expected(d12_sites[i], 8);
          if (!exp) { g_patch_failed = 1; }
          else {
              uint8_t b[8]; memcpy(b, exp, 8);
              uint32_t ptr = (uint32_t)(uintptr_t)&g_logical;
              memcpy(b + 4, &ptr, 4);
              patch_bytes(d12_sites[i], b, 8, exp);
          }
      } }

    /* --- D2A: ex_moveto frame-0 start_pos capture runs only when ex_timer (+0x1180/+0x1184) changed. --- */
    STUB_BEGIN();
    E_timer_unchanged(R_ESI, 0x1180, 0x1184); EJCC(0x84, 0x41a595);
    ECOPY(0x41a579, 8); EJMP(0x41a581); site_hook(0x41a579, 8);

    /* --- D2B: ex_moveto velocity = P(t+dt) - pos, then Bullet::update integrates pos += vel * speed;
           divide vel by g_factor so each sub-tick lands on exact P(t+dt). xmm1/xmm2 live, xmm0/xmm3 dead. --- */
    STUB_BEGIN();
    E(0x81, 0x3d); E32((uint32_t)(uintptr_t)&g_factor); E32(0x3f800000);
    { uint8_t* je = g_p; E(0x74, 0x00);
      E(0xf3, 0x0f, 0x10, 0x05); E32((uint32_t)(uintptr_t)&g_factor);
      static const uint32_t voff[3] = { 0xbcc, 0xbd0, 0xbd4 };
      for (int i = 0; i < 3; ++i) {
          E(0xf3, 0x0f, 0x10, 0x9e); E32(voff[i]);                /* movss xmm3,[esi+off] */
          E(0xf3, 0x0f, 0x5e, 0xd8);                              /* divss xmm3,xmm0 */
          E(0xf3, 0x0f, 0x11, 0x9e); E32(voff[i]);                /* movss [esi+off],xmm3 */
      }
      je[1] = (uint8_t)(g_p - (je + 2)); }
    ECOPY(0x41a617, 8); EJMP(0x41a61f); site_hook(0x41a617, 8);

    /* --- D2C: Interp3::step (0x409cc4) and Interp1::step (0x414205) modes 7 & 0x11 scale by g_factor. --- */
    STUB_BEGIN();
    E(0x83, 0xf9, 0x07);                                          /* cmp ecx,7 */
    { uint8_t* jne7 = g_p; E(0x75, 0x00);
      E(0xf3, 0x0f, 0x10, 0x0d); E32((uint32_t)(uintptr_t)&g_factor); /* movss xmm1,[g_factor] */
      for (uint8_t k = 0; k < 3; ++k) {
          E(0xf3, 0x0f, 0x10, 0x46, (uint8_t)(0x0c + 4 * k));     /* movss xmm0,[esi+0xc+4k] */
          E(0xf3, 0x0f, 0x59, 0xc1);                              /* mulss xmm0,xmm1 */
          E(0xf3, 0x0f, 0x58, 0x46, (uint8_t)(4 * k));            /* addss xmm0,[esi+4k] */
          E(0xf3, 0x0f, 0x11, 0x46, (uint8_t)(4 * k));            /* movss [esi+4k],xmm0 */
          E(0xf3, 0x0f, 0x11, 0x46, (uint8_t)(0x30 + 4 * k));     /* movss [esi+0x30+4k],xmm0 */
      }
      EJMP(0x409f57);
      jne7[1] = (uint8_t)(g_p - (jne7 + 2)); }
    E(0x83, 0xf9, 0x11);                                          /* cmp ecx,0x11 */
    EJCC(0x85, 0x409db7);                                         /* jne other modes */
    E(0xf3, 0x0f, 0x10, 0x0d); E32((uint32_t)(uintptr_t)&g_factor);
    for (uint8_t k = 0; k < 3; ++k) {
        E(0xf3, 0x0f, 0x10, 0x46, (uint8_t)(0x24 + 4 * k));       /* vel */
        E(0xf3, 0x0f, 0x59, 0xc1);                                /* * g_factor */
        E(0xf3, 0x0f, 0x58, 0x46, (uint8_t)(4 * k));              /* + cur */
        E(0xf3, 0x0f, 0x11, 0x46, (uint8_t)(4 * k));              /* -> cur */
        E(0xf3, 0x0f, 0x11, 0x46, (uint8_t)(0x30 + 4 * k));       /* -> cached_out */
        E(0xf3, 0x0f, 0x10, 0x46, (uint8_t)(0x0c + 4 * k));       /* acc */
        E(0xf3, 0x0f, 0x59, 0xc1);                                /* * g_factor */
        E(0xf3, 0x0f, 0x58, 0x46, (uint8_t)(0x24 + 4 * k));       /* + vel */
        E(0xf3, 0x0f, 0x11, 0x46, (uint8_t)(0x24 + 4 * k));       /* -> vel */
    }
    EJMP(0x409f57); site_hook(0x409cc4, 5);

    STUB_BEGIN();
    E(0x83, 0xf9, 0x07);                                          /* cmp ecx,7 */
    { uint8_t* jne7 = g_p; E(0x75, 0x00);
      E(0xf3, 0x0f, 0x10, 0x0d); E32((uint32_t)(uintptr_t)&g_factor);
      E(0xf3, 0x0f, 0x10, 0x46, 0x04);                            /* movss xmm0,[esi+4] */
      E(0xf3, 0x0f, 0x59, 0xc1);                                  /* mulss xmm0,xmm1 */
      E(0xf3, 0x0f, 0x58, 0x06);                                  /* addss xmm0,[esi] */
      E(0xf3, 0x0f, 0x11, 0x06);                                  /* movss [esi],xmm0 */
      E(0xf3, 0x0f, 0x11, 0x46, 0x10);                            /* movss [esi+0x10],xmm0 */
      EJMP(0x41421c);
      jne7[1] = (uint8_t)(g_p - (jne7 + 2)); }
    E(0x83, 0xf9, 0x11);                                          /* cmp ecx,0x11 */
    EJCC(0x85, 0x41424b);
    E(0xf3, 0x0f, 0x10, 0x0d); E32((uint32_t)(uintptr_t)&g_factor);
    E(0xf3, 0x0f, 0x10, 0x46, 0x0c);                              /* vel */
    E(0xf3, 0x0f, 0x59, 0xc1);                                    /* * g_factor */
    E(0xf3, 0x0f, 0x58, 0x06);                                    /* + cur */
    E(0xf3, 0x0f, 0x11, 0x06);                                    /* -> cur */
    E(0xf3, 0x0f, 0x11, 0x46, 0x10);                              /* -> cached_out */
    E(0xf3, 0x0f, 0x10, 0x46, 0x04);                              /* acc */
    E(0xf3, 0x0f, 0x59, 0xc1);                                    /* * g_factor */
    E(0xf3, 0x0f, 0x58, 0x46, 0x0c);                              /* + vel */
    E(0xf3, 0x0f, 0x11, 0x46, 0x0c);                              /* -> vel */
    E(0xf3, 0x0f, 0x10, 0x46, 0x10);                              /* return value in xmm0 */
    EJMP(0x41421c); site_hook(0x414205, 5);

    /* --- D5: Timer::dec (0x4115d7) and 7 inlined Bullet/Laser countdown timers use ceiling rounding. --- */
    STUB_BEGIN();
    ECALL((uintptr_t)sse_ceil); ECOPY(0x4115d7 + 4, 5); EJMP(0x4115d7 + 9);
    site_hook(0x4115d7, 9);
    { static const uintptr_t d5_sites[7] = {
          0x4169ca, 0x416a68, 0x41a890, 0x43bf4d, 0x43c167, 0x440a52, 0x440ce6
      };
      for (size_t i = 0; i < 7; ++i) {
          STUB_BEGIN();
          ECALL((uintptr_t)sse_ceil); ECOPY(d5_sites[i] + 4, 8); EJMP(d5_sites[i] + 12);
          site_hook(d5_sites[i], 12);
      } }

    /* --- D11: LaserManager deferred-deletion counter increments only on frame boundary ticks. --- */
    STUB_BEGIN();
    E_not_major(); E(0x74, 0x0d);
    ECOPY(0x43a590, 13); EJMP(0x43a590 + 13); site_hook(0x43a590, 13);

    /* --- Lasers (the manager's list walk at 0x43a570, behind the callback 0x43a6a0; four laser
           classes whose vtables are at 0x4be2fc, 0x4be364, 0x4be3cc and 0x4be434, updated through
           `[vtable+0x10]`). This system needed almost nothing: every laser's motion multiplies by
           the game speed, every timer inside a laser has a rate pointer aimed at it, there is not
           one integer the updates count by hand, and not one "the timer is exactly N" gate. The
           updates do not touch the player either, so there is no once-a-frame reader to get out
           of step with.

           The one thing wrong is the *base* timer the manager ticks for every object it owns
           (prev +0x18, integer +0x1c, float +0x20, rate +0x24, ticked at 0x43a603). The laser
           classes leave that rate pointer null, and the manager's answer to a null rate is to add
           a whole 1.0 -- six times a frame, which is six times too fast, and the laser phases
           that compare against it (0x43e1bd, 0x43e207) would each last a sixth as long.

           So give it a rate. Not the game speed, which would also fold in the game's own
           slow-motion that this timer is deliberately not subject to, but the sub-step fraction
           alone: six ticks of a sixth come to exactly the 1.0 a frame was worth. With no
           sub-stepping the fraction is 1.0 and the game's own "within 1% of 1.0, call it 1.0"
           test (0x43a614) makes the result bit-for-bit what it was. The float staying continuous
           matters as well as the integer: one of the laser classes interpolates its width from it
           (0x43e240), and that is a thing you watch. --- */
    STUB_BEGIN();
    E(0x8b, 0x4e, 0x24);                            /* mov ecx,[esi+0x24] */
    E(0x8b, 0x46, 0x1c);                            /* mov eax,[esi+0x1c] */
    E(0x89, 0x46, 0x18);                            /* mov [esi+0x18],eax */
    E(0x85, 0xc9);                                  /* test ecx,ecx */
    E(0x75, 0x05);                                  /* jne: the object has a rate of its own */
    E(0xb9); E32((uint32_t)(uintptr_t)&g_factor);   /* mov ecx,&g_factor */
    EJMP(0x43a610); site_hook(0x43a603, 13);

    /* Each laser class counts [esi+0x5b4]-- once per call and grazes whenever
       graze_timer.int % 3 == 0 ([esi+0x30]) without checking prev != int ([esi+0x2c]). */
    gate_block(0x43bf5f, 8, 0x43bf70, 0, -1);       /* LaserLine: [esi+0x5b4]-- */
    gate_block(0x43e07d, 8, 0x43e08e, 0, -1);       /* LaserBeam: [esi+0x5b4]-- */
    gate_block(0x440a64, 8, 0x440a75, 0, -1);       /* LaserCurve: [esi+0x5b4]-- */
    { static const struct { uintptr_t addr, skip; } G[] = {
          { 0x43c389, 0x43c3a1 },                   /* LaserLine::check_hit */
          { 0x43e3eb, 0x43e403 },                   /* LaserBeam::check_hit */
          { 0x440efa, 0x440e88 },                   /* LaserCurve::check_hit */
      };
      for (size_t i = 0; i < sizeof G / sizeof *G; ++i) {
          STUB_BEGIN();
          ECOPY(G[i].addr, 3);                      /* mov eax,[esi+0x30] */
          E(0x3b, 0x46, 0x2c);                      /* cmp eax,[esi+0x2c] */
          EJCC(0x84, G[i].skip);                    /* same frame as previous sub-tick: skip graze */
          ECOPY(G[i].addr + 3, 6);                  /* cdq; mov ecx,3 */
          EJMP(G[i].addr + 9);                      /* -> idiv ecx */
          site_hook(G[i].addr, 9);
      } }

    /* --- Items (0x438550 behind the callback 0x439750, EDI = item, stride 0xc18, timer prev
           +0xbc8 / integer +0xbcc / float +0xbd0 / rate +0xbd4, ticked in the per-item tail at
           0x438d0c). Everything about an item's motion is already right: the velocity is
           `pos += vel * speed` (0x4386b6) and even the gravity is `speed * 0.2` (0x438716), so
           an item falls at the same rate however often it is stepped. What is not right is the
           two integer countdowns the update decrements itself -- the despawn countdown in state
           5, and the "wait, then start falling" countdown in state 1. Both are gated on the
           item's own timer having crossed a whole frame.

           The second keeps the game's own "already expired" branch ahead of the gate, so an item
           that is falling keeps being updated every tick; it is only the counting that is once a
           frame. --- */
    STUB_BEGIN();
    E_timer_unchanged(R_EDI, 0xbc8, 0xbcc); EJCC(0x84, 0x438d96);
    E(0xff, 0x8f); E32(0xc00);                      /* dec dword [edi+0xc00] */
    EJCC(0x89, 0x438d96);                           /* jns: still waiting */
    EJMP(0x4385cf); site_hook(0x4385c3, 12);

    STUB_BEGIN();
    E(0x8b, 0x87); E32(0xc00);                      /* mov eax,[edi+0xc00] */
    E(0x85, 0xc0);                                  /* test eax,eax */
    EJCC(0x8e, 0x43865c);                           /* jle: expired, the normal path every tick */
    E_timer_unchanged(R_EDI, 0xbc8, 0xbcc); EJCC(0x84, 0x438d96);
    E(0x48);                                        /* dec eax */
    E(0x89, 0x87); E32(0xc00);                      /* mov [edi+0xc00],eax */
    E(0x85, 0xc0);                                  /* test eax,eax */
    EJCC(0x8f, 0x438d96);                           /* jg: still waiting */
    EJMP(0x43864a); site_hook(0x438631, 25);

    /* --- C7: Item magnet acceleration (+0.2f per frame) scaled by g_factor at both sites. --- */
    { static const uintptr_t c7_sites[2] = { 0x43892f, 0x438a93 };
      for (size_t i = 0; i < 2; ++i) {
          STUB_BEGIN();
          E(0xf3, 0x0f, 0x11, 0x0d); E32((uint32_t)(uintptr_t)&g_xmm_scratch); /* save xmm1 */
          E(0xf3, 0x0f, 0x10, 0x0d); E32(0x4c1968);                            /* movss xmm1,[0.2f] */
          E(0xf3, 0x0f, 0x59, 0x0d); E32((uint32_t)(uintptr_t)&g_factor);      /* mulss xmm1,[g_factor] */
          E(0xf3, 0x0f, 0x58, 0xc1);                                           /* addss xmm0,xmm1 */
          E(0xf3, 0x0f, 0x10, 0x0d); E32((uint32_t)(uintptr_t)&g_xmm_scratch); /* restore xmm1 */
          EJMP(c7_sites[i] + 8); site_hook(c7_sites[i], 8);
      } }

    /* --- Player (0x44dbd0 behind the callback 0x44ec60, EDI = player). The life-state machine
           dispatches on [+0x684] through a table at 0x44ebf4: state 1 is alive and is the only
           one whose body belongs at the display's rate. The other four are the death, respawn
           and stage-clear sequences -- they count whole frames, spawn effects on exact frame
           numbers and draw on the RNG, and every one of them would do it six times. Rather than
           gate each, gate the dispatch: on a tick that is not a frame boundary, any state but 1
           goes straight to the update's tail, which is where the sprite VMs are stepped and so
           still runs every tick. --- */
    STUB_BEGIN();
    E(0x83, 0xf8, 0x01);                            /* cmp eax,1 */
    E(0x74, 0x0d);                                  /* je: alive, always dispatch */
    E_not_major(); EJCC(0x84, 0x44dfd1);            /* minor tick: skip to the tail */
    E(0xff, 0x24, 0x85); E32(0x44ebf4);             /* jmp [eax*4 + table] */
    site_hook(0x44dbf8, 7);

    /* --- The player's position is fixed point at [+0x5ec]/[+0x5f0], 1/128 of a pixel, advanced
           by the truncation of a velocity the game has already multiplied by the game speed
           (0x44d72f, 0x44d746). Carry the truncation residual across sub-steps, or six sixths
           of a velocity add up to less than one whole. --- */
    movement_cvttss(0x44d774, 0x8f, 0x604, R_ECX, 0);
    movement_cvttss(0x44d77c, 0x87, 0x608, R_EAX, 1);

    /* The blink reads the life-state timer before that frame's tick. Keep its native
       integer test and hold the resulting sprite state between frame boundaries. */
    gate_block(0x44e16f, 6, 0x44e1a5, 0, -1);

    /* --- The focus counter [+0x1830c]++ once per frame (0x44d924); the option-gather laser
           reads it against 30 at 0x44da0d. --- */
    gate_block(0x44d924, 6, 0x44d92a, 0, -1);

    /* --- The options chase the player by a fixed proportion of the remaining distance each
           frame (0x44d9aa: (target - pos) * [+0x182bc] / 100, with the blend at 30). An
           exponential approach run six times a frame is not the same approach: at 30% a tick the
           options would close 88% of the gap in a frame instead of 30%, and sit on the player
           instead of trailing her. Run the approach on frame boundaries only. The tail from
           0x44db3d, which puts the option's position into its sprite VM, still runs every tick.
           That leaves the options moving in 60 Hz steps while the player does not; making them
           smooth means interpolating between the two frame positions, as the enemy sprites
           already does for enemies, and that is a separate piece of work. --- */
    STUB_BEGIN();
    E_not_major(); EJCC(0x84, 0x44db3d);            /* minor tick: no approach this tick */
    E(0x83, 0xf8, 0x1e);                            /* cmp eax,0x1e */
    EJCC(0x8c, 0x44db3d);                           /* jl: the game's own branch */
    EJMP(0x44d9aa); site_hook(0x44d9a1, 9);

    /* --- The replay file. The four call sites that reach the loader at 0x455c20 are not four
           ways of starting a replay, which is what took the game down the first time this was
           installed: the wrapper fired twenty-five times when the save menu opened, once per
           file on disk. Reading the sites settles it, and they separate cleanly.

           The two that play: 0x4549bc and 0x454b40, both in the function that owns the game's
           one replay manager. It stores that manager in [0x4db688], writes the stage into
           [+0x218] and -1 into [+0x210] beside them, and dispatches to one or the other on a
           mode of 1 or 2.

           The two that peek: 0x454fd3 and 0x45ee0f. Each allocates a fresh 0x320 bytes, memsets
           it, writes 2 into [+0x10] and loads into *that*, then calls 0x454b60 to pull the
           header fields out and throws it away. That is the menu building its list, and it is
           the one that must not be hooked -- not because it would be slow, but because it would
           read simulation metadata off twenty-five unrelated files and, on any of them the
           runtime does not recognise, put a message box up inside the game's own loop.

           The saver at 0x455490 is stdcall with four stack arguments (the caller pushes four
           and does not adjust esp afterwards, and 0x44aa5c reaches the same local through
           [esp+0x2c] before the call and [esp+0x20] after). All four of its call sites are
           genuine saves. --- */
    site_call(0x449a29, th14_replay_save_c);
    site_call(0x44aa5c, th14_replay_save_c);
    site_call(0x44b973, th14_replay_save_c);
    site_call(0x4617b8, th14_replay_save_c);
    site_call(0x4549bc, th14_replay_load_entry);
    site_call(0x454b40, th14_replay_load_entry);


    /* S12: Player speed_mod = 1.0f reset runs once per frame so bomb slowdown survives minor ticks. */
    gate_block(0x44dfd1, 10, 0x44dfdb, 0, -1);

    /* Enemy hit tests run at 60 Hz. Step the damage volumes at the same rate so their motion,
       size, angle and hit timers all describe the same native frame. */
    gate_block(0x44dff6, 5, 0x44e0fa, 0, -1);
    STUB_BEGIN();
    th14_attack_speed_begin();
    ECALL(0x403cd0);
    ECOPY(0x44e017, 3);                             /* lea ecx,[ebx-0x4c] */
    ECALL(0x403df0);
    th14_attack_speed_end();
    EJMP(0x44e01f); site_hook(0x44e012, 13);

    STUB_BEGIN();
    ECOPY(0x44e08d, 9);                             /* copy the current integer to prev and load the rate */
    th14_attack_timer_rate(R_EAX);
    EJMP(0x44e096); site_hook(0x44e08d, 9);

    /* Enemy damage uses the life-state timer's native integer crossing. A float change
       on each sub-tick let damage through on frames that stock skips during slow motion. */
    STUB_BEGIN();
    E_not_major(); E(0x75, 0x0d);
    E(0xf3, 0x0f, 0x10, 0x0d); E32(0x4c19fc);      /* movss xmm1,[1.0f] for the following timer */
    EJMP(0x44e942);
    ECOPY(0x44e8d5, 6);                             /* mov ecx,[edi+0x698] (life-state timer rate) */
    th14_attack_timer_rate(R_ECX);
    EJMP(0x44e8db); site_hook(0x44e8d5, 6);

    /* Keep the firing cooldown, fire/reset logic and weapon pass together. The shot cycle
       spends an entire frame on its rewind. The weapon callbacks also apply per-call
       acceleration, homing and damage changes. Both must see the original 60 Hz cadence. */
    STUB_BEGIN();
    E_not_major(); EJCC(0x84, 0x44ebda);
    ECOPY(0x44e99f, 6);                             /* mov ecx,[edi+0x6c0] (firing cooldown rate) */
    th14_attack_timer_rate(R_ECX);
    EJMP(0x44e9a5); site_hook(0x44e99f, 6);
    th14_attack_call(0x44ea46, 0x450fb0);
    th14_attack_call(0x44ebd5, 0x451380);

    /* --- Debug only: count what the shot-versus-enemy test does, because "the player fires and
           nothing dies" has four possible answers inside one function and guessing between them
           is how a build ships with the wrong one fixed. tests = enemies tested, shots = shot
           slots examined, notick = rejected because the shot's timer integer did not change,
           cadence = rejected on its interval, hit = reached the shape test, melee = of those,
           the ones with the swept shape, which is what a focus weapon's damage volume is. --- */
    if (cfg.debug) {
        /* The promotion gate itself (see th14_gate_log). XMM is saved around the call for the same
           reason the speed stubs save it: the runtime is built with -mfpmath=sse and the C
           function is free to use any of it. */
        STUB_BEGIN();
        E(0x9c); E(0x60);                           /* pushfd; pushad (before sub esp so flags stay intact) */
        E(0x81, 0xec, 0x80, 0x00, 0x00, 0x00);      /* sub esp,0x80 */
        for (unsigned n = 0; n < 8; ++n) E(0x0f, 0x11, (uint8_t)(0x44 | (n << 3)), 0x24, (uint8_t)(n * 16));
        E(0x56);                                    /* push esi */
        ECALL((uintptr_t)th14_gate_log);
        E(0x83, 0xc4, 0x04);                        /* add esp,4 */
        for (unsigned n = 0; n < 8; ++n) E(0x0f, 0x10, (uint8_t)(0x44 | (n << 3)), 0x24, (uint8_t)(n * 16));
        E(0x81, 0xc4, 0x80, 0x00, 0x00, 0x00);      /* add esp,0x80 */
        E(0x61); E(0x9d);                           /* popad; popfd */
        ECOPY(0x41686a, 7); EJMP(0x416871); site_hook(0x41686a, 7);

        STUB_BEGIN();
        E_count(5, "tests");
        E(0x8b, 0x0d); E32(0x4db52c);               /* mov ecx,[0x4db52c] */
        EJMP(0x451469); site_hook(0x451463, 6);

        STUB_BEGIN();
        E_count(0, "shots");
        E(0x8b, 0x06);                              /* mov eax,[esi] */
        E(0x3b, 0x46, 0xfc);                        /* cmp eax,[esi-4] */
        E(0x75, 0x0b);                              /* changed: on to the interval */
        E_count(1, "notick");
        EJMP(0x45174a);
        EJMP(0x4514d9); site_hook(0x4514ce, 11);

        /* Count contact and applied damage after the timing and geometry checks. */
        STUB_BEGIN();
        E_count(6, "land");
        E(0x8b, 0x45, 0x24);                        /* mov eax,[ebp+0x24] */
        E(0x85, 0xc0);                              /* test eax,eax */
        E(0x74, 0x05);                              /* je: no token, skip the dedup */
        EJMP(0x45161f);
        EJMP(0x45162b); site_hook(0x451618, 7);

        STUB_BEGIN();
        E(0x8b, 0x4e, 0x10);                        /* mov ecx,[esi+0x10] */
        E_add_count_ecx(7, "dmg");
        E(0x01, 0x4e, 0x14);                        /* add [esi+0x14],ecx */
        EJMP(0x451677); site_hook(0x451671, 6);

        STUB_BEGIN();
        E(0x85, 0xd2);                              /* test edx,edx */
        E(0x74, 0x0b);                              /* zero: this shot hits */
        E_count(2, "cadence");
        EJMP(0x4516b7);
        E_count(3, "hit");
        E(0xf6, 0xc1, 0x02);                        /* test cl,2 -- the swept shape */
        E(0x74, 0x06);
        E_count(4, "melee");
        EJMP(0x4514e5); site_hook(0x4514dd, 8);
    }

    stub_end();
    LOG("TH14 site patches installed (%u bytes of stubs)", (unsigned)g_stub_used);
}

/* The native placement path at 0x424810 supplies the ANM positions. */
static void th14_queue_enemy_sprites(uint8_t* enemy, uint8_t* am, const float delta[3]) {
    queue_anm_sprites(am, (const int*)(enemy + 0x11f0 + 0x124), 14, 0x59c, delta);
}

static struct Th14OptionState th14_opt[8];
static struct Th14WeaponPose {
    int vm_id;
    uint64_t frame;
    float last[2], motion[2];
} th14_weapon_pose[256];

static void th14_queue_option_sprites(uint8_t* am, float alpha, int capture) {
    /* The option loop at 0x44db3d places both VMs from the position at option +0x5c. */
    th14_family_queue_options(0xd6ec, 0xe4, 8, 0x59c, th14_opt, am, alpha, capture);

    /* 0x4510b0 copies each weapon's position at +0x54 into its sprite. Interpolate it
       during drawing so that the simulation continues to see the native position. */
    const uint8_t* player = g_game->addr.player ? *(uint8_t**)g_game->addr.player : NULL;
    if (!player) return;
    for (int i = 0; i < 256; ++i) {
        const uint8_t* weapon = player + 0x6c8 + i * 0xd0;
        int id = *(const int*)(weapon + 0x14);
        struct Th14WeaponPose* pose = &th14_weapon_pose[i];
        if (!id || !*(const int*)(weapon + 0x98)) { pose->vm_id = 0; continue; }
        if (capture || pose->vm_id != id || pose->frame != g_sprite_frame) {
            const float* position = (const float*)(weapon + 0x54);
            int continuous = capture && pose->vm_id == id && pose->frame == g_sprite_frame - 1;
            for (int axis = 0; axis < 2; ++axis) {
                pose->motion[axis] = continuous ? position[axis] - pose->last[axis] : 0.0f;
                pose->last[axis] = position[axis];
            }
            pose->vm_id = id;
            pose->frame = g_sprite_frame;
        }
        float dx = pose->motion[0], dy = pose->motion[1];
        if (fabsf(alpha - 1.0f) < 1e-6f || (dx == 0.0f && dy == 0.0f)) continue;
        if (!isfinite(dx) || !isfinite(dy) || fabsf(dx) > 48.0f || fabsf(dy) > 48.0f) continue;
        const float delta[3] = { dx * (alpha - 1.0f), dy * (alpha - 1.0f), 0.0f };
        queue_anm_sprites(am, &id, 1, 0x59c, delta);
    }
}

/* A per-frame fingerprint for the replay-desync trace, debug only.

   The player is the wrong thing to watch. She is a pure function of the recorded inputs, so two
   playbacks of one file will agree on her position right up to the frame she dies -- which is what
   the first pair of logs showed: 633 identical frames, then one run frozen at the last position it
   held and its trace ending 442 frames early. That is a death, and a death is the *symptom*; the
   divergence that caused it happened in something the trace could not see.

   So hash what kills her. The bullets live in a flat array of 2001 slots of 0x13f4 bytes at
   manager+0x8c -- ZUN constructs it in one call at 0x416510 -- with the state word at +0x20 and
   the position floats at +0x28. Hashing every slot, live or not, is both cheap and deliberate:
   a dead slot keeps the bytes the last bullet left in it, which is itself a function of the run's
   history, so a stale slot that differs is a divergence that has already been overwritten in the
   live ones. The enemies are the same list the interpolation walks. Raw bits, not values: the
   question is whether two runs are identical, not whether they are close. */
static void th14_trace_state(uint32_t out[3]) {
    uint32_t hb = 2166136261u, he = 2166136261u, live = 0;
#define MIX(h, v) do { (h) ^= (uint32_t)(v); (h) *= 16777619u; } while (0)
    uint8_t* bm = *(uint8_t**)0x4db530;
    if (bm) {
        uint8_t* b = bm + 0x8c;
        for (int i = 0; i < 0x7d1; ++i, b += 0x13f4) {
            uint32_t f = *(const uint32_t*)(b + 0x20);
            MIX(hb, f);
            MIX(hb, *(const uint32_t*)(b + 0x28));
            MIX(hb, *(const uint32_t*)(b + 0x2c));
            /* The first three were not enough. They cover the bullet's flags and where it is, and
               a delay that starts a frame early shows up in neither until it has had time to move
               something -- so the "first divergence" they reported was 372 when the countdowns had
               already been a frame apart for longer than the window. Mix in everything that
               decides: the state word the update dispatches on, both countdowns, the flag word
               that carries the delay bits, the age and k. */
            MIX(hb, *(const uint32_t*)(b + 0x24));
            MIX(hb, *(const uint32_t*)(b + 0xc04));
            MIX(hb, *(const uint16_t*)(b + 0xc0e));
            MIX(hb, *(const uint32_t*)(b + 0x10ac));
            MIX(hb, *(const uint32_t*)(b + 0x12ec));
            MIX(hb, *(const uint32_t*)(b + 0x13c4));
            MIX(hb, *(const uint32_t*)(b + 0x13d8));
            if (f) ++live;
        }
    }
    uint8_t* em = *(uint8_t**)0x4db52c;
    if (em) {
        for (uint32_t* node = *(uint32_t**)(em + 0xd0); node; node = (uint32_t*)node[1]) {
            const uint8_t* e = (const uint8_t*)node[0];
            if (!e) continue;
            MIX(he, *(const uint32_t*)(e + 0x5244));
            MIX(he, *(const uint32_t*)(e + 0x1234));
            MIX(he, *(const uint32_t*)(e + 0x1238));
        }
    }
#undef MIX
    out[0] = hb; out[1] = he; out[2] = live;
}

/* The fingerprint says which frame and which system; this says which bullet and which field.

   One line per live slot, raw hex throughout, for the frames between `replay_trace_from` and
   `replay_trace_to`. The slot index is part of the line because it is stable: the array is indexed,
   not allocated, so slot 37 in one run is slot 37 in the other as long as the runs have agreed up
   to that point -- which, by construction, is exactly the situation the window is opened in. Diff
   the two logs over the window and the lines that differ name the bullet, and the column that
   differs names the field.

   The second round added `st` (the state word at `+0xc0e`, which the update dispatches on through
   the jump table at `0x4167dd` and which is 0 for a bullet the update skips entirely), `k`
   (`+0x13c4`), the bullet's age timer at `+0x13d4`, and all three rate pointers. The rate pointers
   are there to be looked at rather than reasoned about: a null one is a timer running per tick
   instead of per frame, and reading it off a live bullet settles in one line what reading the
   constructors settles only for the paths the constructors are on. */
static void th14_trace_dump(void) {
    uint8_t* bm = *(uint8_t**)0x4db530;
    if (!bm) return;
    uint8_t* b = bm + 0x8c;
    for (int i = 0; i < 0x7d1; ++i, b += 0x13f4) {
        uint32_t st = *(const uint32_t*)(b + 0x20);
        if (!st) continue;
        const uint32_t* w = (const uint32_t*)(b + 0x24);
        LOG("bd i=%d s=%08x t=%08x p=%08x,%08x,%08x v=%08x,%08x,%08x m=%08x,%08x,%08x,%08x"
            " g=%08x c1=%d c2=%d st=%u k=%d age=%d,%d,%08x r=%08x,%08x,%08x",
            i, st, w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7], w[8], w[9], w[10],
            *(const uint32_t*)(b + 0xc04), *(const int*)(b + 0x10ac), *(const int*)(b + 0x12ec),
            (unsigned)*(const uint16_t*)(b + 0xc0e), *(const int*)(b + 0x13c4),
            *(const int*)(b + 0x13d4), *(const int*)(b + 0x13d8), *(const uint32_t*)(b + 0x13dc),
            *(const uint32_t*)(b + 0x13e0), *(const uint32_t*)(b + 0x10b4),
            *(const uint32_t*)(b + 0x12f4));
        /* A bullet in state 2 is the one that matters: it is still "entering", and the gate that
           lets it out into state 1 at `0x41686a` is a word at `+0x4d4`, which nothing in the bullet
           code writes -- it is written through the motion state the bullet carries at `+0x28`. So
           print that whole block for exactly those bullets, 32 dwords a line with the offset in
           front. Diff two runs over the window and the line that differs localises the field to a
           128-byte chunk and then to a dword, which is an address to go and look up rather than
           another guess. */
        if (*(const uint16_t*)(b + 0xc0e) != 2) continue;
        for (uint32_t o = 0x28; o < 0x610; o += 0x80) {
            char line[32 * 9 + 1]; int n = 0;
            for (uint32_t k = 0; k < 32 && o + k * 4 < 0x610; ++k)
                n += snprintf(line + n, sizeof line - (size_t)n, "%08x ",
                              *(const uint32_t*)(b + o + k * 4));
            LOG("bm i=%d +%03x %s", i, o, line);
        }
    }
}

/* Debug only: report every time a state-2 bullet reaches the promotion gate at 0x41686a, with the
   gate's own value, which tick of the frame it is, and whether that tick is a frame boundary.

   This exists because gating the promotion to the frame boundary changed nothing -- two playbacks
   after the gate went in are bit-identical to the two before it, over all 667 frames. A gate that
   never fires means no bullet was ever promoted on a minor tick, which kills the read-after-write
   story: the promotion happens on the boundary tick in both modes, at the same point in the update
   list, and still comes out differently. So stop modelling and read the gate. */
void __cdecl th14_gate_log(uint8_t* b) {
    if (!cfg.debug || !cfg.replay_trace || !cfg.replay_trace_to) return;
    if (!g_game->addr.replay_manager) return;
    uint8_t* rm = *(uint8_t**)g_game->addr.replay_manager;
    if (!rm) return;
    int f = *(int*)(rm + g_game->layout.replay_frame);
    if (f < cfg.replay_trace_from || f > cfg.replay_trace_to) return;
    uint8_t* bm = *(uint8_t**)0x4db530;
    if (!bm) return;
    int i = (int)(((size_t)(b - (bm + 0x8c))) / 0x13f4);
    LOG("bg f=%d i=%d major=%d tick=%u gate=%08x st=%u k=%d c1=%d age=%d",
        f, i, g_major, g_tick, *(const uint32_t*)(b + 0x4d4),
        (unsigned)*(const uint16_t*)(b + 0xc0e), *(const int*)(b + 0x13c4),
        *(const int*)(b + 0x10ac), *(const int*)(b + 0x13d8));
}

/* Which of the update list's callbacks may run more than once a frame.

   Only the two sprite-manager passes do, and that is a deliberate stopping point rather than a
   first instalment. A sprite VM interpolates its own position, scale, colour and rotation
   between the keyframes its script sets, in units of the game speed -- `0x473139` onwards is a
   run of `mulss xmm0,[0x4d8f58]`, and half a dozen sites store the speed's *address* into an
   interpolator field -- so running a pass six times with the speed at a sixth gives the
   interpolation six times the resolution and changes nothing else: no entity moved, no timer
   advanced, no script instruction ran early. That is the menu, the HUD, the title screen, the
   dialogue portraits and the spell-card plate at the display's rate.

   Everything else stays MODE_FRAME. A gameplay system sub-stepped without the per-frame hooks
   that keep its own counters in whole frames is DEVNOTES_RUNTIME § 7: it looks smoother and is
   quietly wrong, and the wrongness is in hit detection. The identification below is good
   enough to name BulletManager, and naming it is not the same as being ready to step it.

   The two passes are the pair registered from one function at 0x47a780 (`0x47aa5b` priority
   29, `0x47aac8` priority 8), and they are two walks over two lists of one manager object --
   the same `this`, the same body, the same `call 0x46fe50` per VM, over `[this+0xfe8208]` and
   `[this+0xfe8210]`. TH13 calls its pair world and UI; which of these two is which is not
   established here, so they are named for when they run. The late one is reached through a
   gate (`0x47e7c0`) that skips it on a flag in the supervisor, which is the shape of the pass
   that stops when the game does -- a signal, not a reading. Both are MODE_SUB either way, so
   the labels are labels.

   Systems that step their own VMs by calling 0x46fe50 directly from a MODE_FRAME callback are
   unaffected and still advance once a frame, which is what keeps this consistent. */
static const struct node_class th14_classes[] = {
    { 0x47e7f0, MODE_SUB,   "AnmSpritesEarly" },   /* priority 8  -> 0x47e6c0 */
    { 0x47e7c0, MODE_SUB,   "AnmSpritesLate"  },   /* priority 29 -> 0x47e5e0, behind a gate */
    /* The rest, named where the dev notes could name them, so that the census has somewhere to
       report against and a later change is an edit to one line rather than a new table. */
    { 0x417610, MODE_SUB,   "BulletManager"   },
    { 0x43a6a0, MODE_SUB,   "LaserManager"    },
    { 0x40b8e0, MODE_FRAME, "Ascii"           },
    { 0x459f30, MODE_FRAME, "Title"           },
    { 0x431a40, MODE_FRAME, "Front"           },
    { 0x41ee80, MODE_FRAME, "Effects?"        },
    { 0x444890, MODE_FRAME, "Update01"        },
    { 0x4447b0, MODE_FRAME, "Update03"        },
    { 0x448bd0, MODE_FRAME, "Update09"        },
    { 0x436d70, MODE_FRAME, "Update11"        },
    { 0x455e40, MODE_FRAME, "ReplayRecord"    },
    { 0x40eb70, MODE_FRAME, "Update13"        },
    { 0x457ee0, MODE_FRAME, "Update17"        },
    { 0x44ec60, MODE_SUB,   "Player"          },
    { 0x411eb0, MODE_FRAME, "Update20"        },
    { 0x422a60, MODE_FRAME, "Update21"        },
    { 0x439750, MODE_SUB,   "ItemManager"     },
    { 0x41cb50, MODE_FRAME, "Update26"        },
    { 0x455e50, MODE_FRAME, "ReplayPlayback"  },   /* priority 12 in a replay: latches the recorded input (0x455180) */
    { 0x455e60, MODE_FRAME, "ReplaySpeed"     },   /* priority 30: fast-forward only; it never advances the replay */
};

static const uintptr_t th14_sprite_round_sites[4] = { 0x4757ba, 0x4757c8, 0x4757d6, 0x4757e4 };

static const struct GameProfile th14_profile = {
    .identity = &game_identities[GI_TH14],
    .addr = {
        /* The game speed, which is also the sub-step factor: `th14_speed_sites` below is the
           other half of describing it, and the two are only correct together. */
        .speed = TH14_GAME_SPEED,
        .device = 0x4d8f68,
        .window_flags = 0x4f7a54,
        .misc_flags = 0x4f5815,          /* a byte: whether the runner locks */
        .raw_input = 0x4d6878,
        .raw_pressed = 0x4d6884,
        /* Sub-tick input. One 0x248-byte object holds both layers: the hardware reading at +0
           (word, previous, repeat, pressed, released, hold counters) and, from +0x218, the
           game's copy of it that the replay node latches at 0x455050, records, and the player
           reads at 0x44d33e. `poll_input` is the supervisor's per-frame read (keyboard by
           GetKeyboardState or DirectInput, joystick merged by 0x4018b0); it takes nothing and
           writes the hardware layer and one word above it (+0x22c), so `input_size` is the whole
           object; the save is put back before the game input word is touched. "Hold shot to focus" is
           option bit 0x200, synthesised at 0x455071 once the shot's hold counter reaches 10. */
        .poll_input = 0x401cd0,
        .game_input = 0x4d6a90, .game_pressed = 0x4d6a9c, .game_released = 0x4d6aa0,
        .option_flags = 0x4d916c, .autofocus = 0x4d6a0c,
        .replay_manager = 0x4db688,
        /* Saving and loading a replay file, both wrapped by th14_install_sites because both
           moved convention: the save is stdcall with four arguments, the load is thiscall. */
        .replay_save = 0x455490, .replay_load = 0x455c20,
        /* "%APPDATA%\\ShanghaiAlice\\th14\\", built at startup into the global object at
           0x4f5a18 by 0x46a160: GetEnvironmentVariableA("APPDATA") into [obj+0x2d], then
           "\\ShanghaiAlice", then "\\th14", then a separator. TH14 keeps its replays there
           as TH13 does, so the bare "th14_01.rpy" the saver is handed is not a path. */
        .data_dir = 0x4f5a45,
        /* The player and its update callback. */
        .player = 0x4db67c, .player_callback = 0x44ec60,
        /* The sprite/ANM manager, which is also what the batch flush takes, and its "the VM
           with this id" accessor -- which takes the manager in ECX here, where TH10-13 take it
           in EDX (`anm_get_vm_ecx`). */
        .anm_manager = 0x4f56cc, .anm_get_vm = 0x47f0a0,
        /* The enemy manager, from the shot-versus-enemy test at 0x451463; its enemy list is at
           +0xd0, walked as {enemy, next} by the update at 0x422974. */
        .enemy_manager = 0x4db52c,
        /* The replay nodes, from the draw trace's pairing and from where OpenInputLagPatch
           puts its replay speed-control patch (0x455e82, inside the playback one). */
        .record_callback = 0x455e40, .playback_callback = 0x455e50,
        .update_runner = 0x4db51c,
        .gm_callback = 0x436d70, .game_manager = 0x4db558,
        .frame_fn = 0x46a950,
        .remove_node = 0x401630,
        .crit = 0x4f56d0,
        .crit_count = 0x4f5808,
        /* The frame function's own "this is a frame pass" context, which the catch-up tick
           reproduces: `mov [0x4d9640], 0x4d93e8` at 0x46a965 and `mov [0x4d9644], 2` at
           0x46a994, the pair TH13 writes as 0x4dcc18/0x4dc9d0 and 1. */
        .frame_context_ptr = 0x4d9640, .frame_flag = 0x4d9644, .frame_context_value = 0x4d93e8,
        /* ... and what it calls when the pass says stop, at 0x46a9a7 and 0x46a9bf. */
        .cleanup_fn = 0x403bb0, .cleanup_this = 0x4d98ec,
        .frame_calls = {0x469a27, 0x469a45, 0x469a51},
        .runner_fn = 0x401280, .runner_ret = 0x40138a,
        .latency_cmp = 0x46aa80,
        .screenshot_fn = 0x445000, .screenshot_call = 0x46abf6,
    },
    .layout = {
        .node_arg = 0x24,        /* as TH13 */
        .runner_next = 0x50, .runner_ending = 0x54,     /* as TH13: the runner keeps the walk's next node in itself */
        .gm_pause_flags = 0x80,
        .input_width = 4, .input_size = 0x248, .autofocus_frames = 10,
        /* The player's life-state timer: prev +0x68c, integer +0x690, float +0x694, and its
           rate pointer at +0x698 -- which the constructor points at the game speed (0x44dd2a),
           so the timer sub-steps by itself. */
        .player_timer = 0x694,
        /* The enemy list and the two words the interpolation reads off each enemy. The skip mask
           is the bit the manager itself tests before updating an enemy (0x422995), which is the
           same word the sprite placement reads its "positions are absolute" bit from. */
        .enemy_list = 0xd0, .enemy_flags = 0x5244, .enemy_position = 0x1234,
        .enemy_skip_mask = 0x2000000,
        /* The replay manager's stage index, its frame counter and its eight stage records --
           the same three offsets TH13 has, and read here rather than copied: 0x455f7f stores the
           index at +0x218 and indexes the array at +0x20 with it in the very next instruction. */
        .replay_stage = 0x218, .replay_frame = 0x210, .replay_stages = 0x20,
        .player_pos = 0x5ec,
    },
    .critical_flag_mask = 0xff,
    .runner_return8_ends = 1,
    .runner_arg = RUNNER_ARG_ECX,
    .frame_ctx_ecx = 1,
    .screenshot_stack_arg = 1,
    .cleanup_this_ecx = 1,
    .frame_flag_value = 2,
    .remove_node_abi = REMOVE_NODE_RUNNER_THIS,
    /* TH14 has no F10 of its own. Its window procedure at 0x469e61 handles exactly two system
       keys -- WM_SYSKEYDOWN with VK_RETURN, which is Alt+Enter, and SC_KEYMENU, which it
       swallows so F10 does not put the window into keyboard menu mode -- and nothing anywhere
       reads VK_F10. This was set to 1 because TH11-13 have their own and the profile was
       written from TH13's, which is a copy nobody checked: F10 simply did nothing. At 0 the
       patch supplies the size cycle, as it does for TH10. */
    .native_size_cycle = 0,
    /* The draw path, as far as it is read so far. The dispatch is the draw runner's own
       `mov ecx,[edi+0x24]; mov eax,[edi+8]; call eax` at 0x40141a, the same three instructions
       TH13 has at 0x470c9e with the node in ESI instead. The flush and its manager come off
       the frame function's first act, which is where TH13's were read from too.

       `world_prio` is deliberately left at zero: which priority the world starts at is read
       off a running game, not out of the executable, and a wrong one fades the wrong half of
       the screen. Zero means the menu reports dimming as unavailable -- but the dispatch is
       still wrapped, which is what makes the debug draw trace run, which is what will supply
       the priority and the rules. The sprite VM draw is not described yet either, so the
       per-VM rules stay inert; dimming.c already treats both as optional. */
    .install_sites = th14_install_sites, .queue_enemy_sprites = th14_queue_enemy_sprites,
    .replay_revision = 3,
    .mask_minor_player_edges = 1,
    .queue_option_sprites = th14_queue_option_sprites,
    .trace_state = th14_trace_state, .trace_dump = th14_trace_dump,
    .anm_get_vm_ecx = 1,
    .speed_sites = th14_speed_sites, .speed_site_count = sizeof th14_speed_sites / sizeof *th14_speed_sites,
    .classes = th14_classes, .class_count = sizeof th14_classes / sizeof *th14_classes,
    .sprite_round_sites = th14_sprite_round_sites, .sprite_round_count = 4,
    .draw = { .dispatch = 0x40141a, .dispatch_len = 8, .node_reg = R_EDI, .prio_off = 0,
              .flush_fn = 0x475eb0, .flush_reg = R_ECX, .flush_this = 0x4f56cc,
              .world_prio = 19, .rules = th14_dim_rules,
              .rule_count = sizeof th14_dim_rules / sizeof *th14_dim_rules,
              /* The per-VM draw, so the trace can say which ANM and layer each sprite came
                 from. The VM is this function's first stack argument here, where TH10-13
                 pass it in a register -- the fifth convention this rebuild changed.
                 The three field offsets are deliberately zero: the debug trace scans the VM's
                 words for a pointer to a loaded ANM record and prints the offset it finds, so
                 they get read off a running game rather than guessed. Until they are set, no
                 VM is classified and no rule can match the wrong thing. */
              .vm_draw = 0x478f60, .vm_draw_len = 9, .vm_stack_arg = 1,
              /* Read off a running game: every VM's loaded-ANM pointer is at +0x30 and its
                 sprite layer at +0x24, the same two places TH13 keeps them, which the trace
                 found rather than TH13's numbers being assumed. The script index is left
                 unknown -- no rule here needs one, and the dump the trace prints stops just
                 short of where TH13's sits. */
              .vm_anm_off = 0x30, .vm_layer_off = 0x24, .vm_script_off = 0,
              .vm_parent_off = 0x594, .vm_parent_flags_off = 0x1c, .vm_ignore_parent_pos_mask = 0x8000 },
    .d3dx = "d3dx9_43.dll",
};
