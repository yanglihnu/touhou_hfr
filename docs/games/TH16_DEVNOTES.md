# Touhou 16 — Hidden Star in Four Seasons

Reference for the TH16 profile in the shared x86 runtime, written as a delta against
[TH15_DEVNOTES.md](TH15_DEVNOTES.md) (itself a delta against [TH14_DEVNOTES.md](TH14_DEVNOTES.md)):
read those first. Implementation: `src/games/th16.c`, `src/games/th16_signatures.h`,
`src/games/th16_conflicts.h`, and `src/games/th14_family.h` (shared with TH14, TH15 and TH18);
stub tests in `tools/test_th16_stubs.py`. Shared mechanisms are in
[DEVNOTES_RUNTIME.md](../DEVNOTES_RUNTIME.md).

## 1. Identity

| | |
|---|---|
| executable | Japanese `th16.exe`, v1.00a (`th16e.exe` is accepted by name, unverified) |
| SHA-256 | `c11776019f083978e66027e7394dafb1fb9543afca986f28049a49417e341929` |
| ImageBase / SizeOfImage | `0x400000` / `0xe3000` (not relocatable) |
| entry / TimeDateStamp | `0x47537b` / `0x597f974d` |
| platform | x86, Direct3D 9, `d3dx9_43.dll` |
| replay magic | `t16r` |
| replay directory | `%APPDATA%\ShanghaiAlice\th16\` (`addr.data_dir = 0x4d7d0d`) |
| conflict sites | none recorded (no `vpatch_th16.dll` has been read) |

64 frozen signatures, covering every patched site, read-only structural anchors, and
identification anchors.

## 2. State

Full Gen 3 parity: identification, video path (including `pp`), scheduler and all three
frame calls, draw attribution and dimming (with `dim_special` for season items), game speed,
six sub-stepped systems, enemy and 12-option interpolation (4 main + 8 sub-season), replay
`USER` extension, and desync trace (`th16_trace_state`, `th16_trace_dump`).

Not described: `sprite_round_sites`, script-level dim rules (`vm_script_off`), English/Steam
builds beyond accepting `th16e.exe` by name.

## 3. What is the same as TH15

Structurally TH16 is closer to TH15 than to TH18:

- Update runner (`RUNNER_ARG_ECX`, `REMOVE_NODE_RUNNER_THIS`, node argument `+0x24`,
  `runner_next +0x50`, `runner_ending +0x54`, `critical_flag_mask 0xff`, `runner_return8_ends`).
- Three frame-mode functions called from the window loop (`0x459f79` automatic latency,
  `0x459f97` wait mode `0x45ae70`, `0x459fa3` software mode `0x45ac50`) using the shared
  `frame_context_ptr`/`frame_flag`/`cleanup_fn` catch-up path (no custom `update_only` needed).
- Rate-index timers via a one-entry table at `0x490eb0` pointing to the game speed float at
  `0x4a5788` (initialized statically in `.data` to `1.0f`). Direct SSE store (`movss`) for the
  ECL speed instruction (`0x4225c4`).
- `0x248`-byte input object at `0x4a50b0` (`game_input` at `+0x218`, autofocus bit `0x200` at
  `0x4c12cc`, threshold 10 at `0x4a5244`).
- Replay manager at `0x4a6f08` with mode word at `+0x0c`, stage pointer table at `+0x1c`,
  frame at `+0x20c`, stage at `+0x214`; `replay_save` (`0x448400`, stdcall 4 args) and
  `replay_load` (`0x448c10`, thiscall with filename pushed). Two play loads (`0x447ad4`,
  `0x447c67`) are hooked; the two menu header peeks (`0x447f6b`, `0x451610`) stay unhooked.
- Memory-operand `cvttss2si` player movement truncations (`0x4420b5`, `0x4420bd`), 256 × `0x94`
  player shot array at `player+0xd114` with no shot age counter, and no 33-entry position
  history.
- `AnmManager` slot table at `+0x184f4f0` (`vm_slot_off = 0x1c`, `vm_layer_off = 0x18`), with
  31 slots (`0..30`, where slot `0x1e` holds the sub-season `pl0*sub.anm`).

## 4. TH16-specific mechanics audited

### Sub-season options (12 contiguous slots)

Player has 4 main options at `player+0x660` (`0xe4` bytes each) immediately followed by 8
sub-season options at `player+0x9f0` (`0x660 + 4 * 0xe4 = 0x9f0`, identical `0xe4`-byte struct
and field layout, ANM layer `0xe`, VM position `+0x5e0` = dword `0x178`). Both sets are updated
by the same loop (`0x442380`, gated at `0x442416`) and interpolated together by
`th14_family_place_options(0x660, 0xe4, 12, 0x178, ...)`. Option callbacks (`[option+0xdc]`)
are never set non-zero in TH16.

### Season items (ItemManager type `0x10`)

- **State 3 scatter deceleration (`0x42f723`):** When season items burst outward in state 3,
  gravity right above (`0x42f707`) multiplies `xmm5` (`0.03f`, `[0x49440c]`) by `[0x4a5788]`,
  but radial scatter speed `[edi+0xc20]` subtracts raw `xmm5` per pass without a speed
  multiply. Sub-stepped, scatter distance and state `3 -> 1/4` transition would shrink by N×.
  The stub scales `xmm5` by `g_factor` into dead `xmm1` and subtracts `xmm1` from `[edi+0xc20]`,
  leaving `xmm5` untouched.
- **Separate draw pass (priority 19):** `ItemManager` registers two draw callbacks: `0x430940`
  at priority `19` draws only season items (`type == 0x10`) behind enemies, while `0x430920` at
  priority `33` draws all normal items (`type != 0x10`). Priority `19` is mapped to
  `DIM_SPECIAL` (`.special_name = "season items"`) and priority `33` to `DIM_ITEMS`.

### Bomb and Season Release (`0x4a6da8` / `0x4a6da4`)

Both Bomb (update priority 24, draw priority 40) and Season Release (update priority 25, draw
priority 41) share the callback `0x40da60` and run in `MODE_FRAME`. Bomb writes a movement speed
modifier (`1.5f` for Aya at `0x40eed8`, `0.2f` slow-down at `0x40fc27`) into
`[player+0x16688]` once per frame, which `Player::update` (`MODE_SUB`, priority 22) resets to
`1.0f` at `0x442d7f`. Without gating `0x442d7f` to frame boundaries, the buff would only apply
on 1 out of N sub-ticks. `gate_block(0x442d7f, 10, 0x442d89, 0, -1)` preserves the buff across
minor ticks.

### Weapon update callbacks and muzzle step (`0x445759`, `0x4451eb`)

The five shot-object update callbacks in `0x4919a0` (`0x445ee0` Reimu/Spring homing,
`0x446260` Marisa/Cirno/Aya/Autumn, `0x446e00` speed `+1.0`, `0x4470f0` target-lock, `0x447480`
speed `+0.5`) advance per call without multiplying by speed, and `0x4470f0` calls
`Timer::tick` (`0x406190`). The dispatch at `0x445759` is gated to frame boundaries and swaps
`[0x4a5788]` to `g_logical` around `call eax` so `0x4470f0`'s timer advances by a full logical
frame while preserving the callback return value (`EAX`) and stack balance. Likewise, the
muzzle `Motion::step` (`0x402ff0`) called at shot creation (`0x4451eb`) runs with `g_logical`
in `[0x4a5788]` so newly fired shots spawn at the stock 60 Hz offset.

### Bullets, lasers, items

- **Bullets (`0x411e70`, `ESI = bullet`):** Outer timer (ticked at end of
  `BulletManager::update`, `0x4129b7`) is at `+0x144c` (prev) / `+0x1450` (integer). Four sites:
  behaviour wait (`0x41214b`, 11 B), tail wait & collision countdown (`0x412440`, 28 B), state 5
  cancel effect (`0x4121f9`, 21 B), and state `2 -> 1` promotion (`0x412008`, 12 B).
- **Lasers:** All laser timers use `0x490eb0` and all movement multiplies by `0x4a5788`; no
  laser site hooks needed (as TH15/TH18).
- **Items (`0x42f4e0`, `EDI = item`, stride `0xc78`):** Timer prev `+0xc28`, integer `+0xc2c`,
  counter `+0xc60`. State 6 despawn (`0x42f553`, 13 B), state 1 wait (`0x42f981`, 25 B — skips
  to `0x430057` so `xmm5` is reloaded), graze slow-down recovery (`0x4300a3`, 16 B,
  `[ecx+0xe4b974]`), and state 3 season scatter (`0x42f723`, 12 B).

## 5. Addresses

| | |
|---|---|
| speed / rate table | `0x4a5788` / `0x490eb0` (10 sites: 4 perm, 5 temp, ECL `movss` at `0x4225c4`) |
| update runner / its `ret` | `0x401460` / `0x40156f`; runner pointer `0x4a6d94` |
| frame function / calls | `0x45ae70` / `0x459f79`, `0x459f97`, `0x459fa3` |
| frame context / flag / cleanup | `0x4c17b8` (`0x4c1560`) / `0x4c17bc` (`2`) / `0x402f30` on `0x4c1a68` |
| remove node | `0x4017a0` |
| critical section, count | `0x4c0f58`, `0x4c10a8` |
| latency compare / screenshot | `0x45af90` / `0x43bbd0`, called at `0x45b106` |
| device, pp, window flags, misc flags | `0x4c10d8`, `0x4c11c4`, `0x4d9d1c`, `0x4c10b6` |
| raw input, pressed | `0x4a50b0`, `0x4a50bc` |
| input (`0x248` B) | `poll_input` `0x401d50`, `game_input` `0x4a52c8`, pressed `0x4a52d4`, released `0x4a52d8`, option flags `0x4c12cc` (bit `0x200`), autofocus `0x4a5244` (threshold 10) |
| player / callback / timer / position | `0x4a6ef8` / `0x443720` / `+0x62c` / `+0x61c` |
| enemy manager / list | `0x4a6dc0` / `+0x180`; enemy flags `+0x526c`, position `+0x1250`, skip mask `0x2000000` |
| bullet manager | `0x4a6dac`; 2000 bullets of `0x1478` at `+0x9c`, flags `+0x20`, pos `+0xc20`, state `+0xc72`, outer timer `+0x1450` |
| item manager | `0x4a6ddc`; `0x1258` items of `0xc78` at `+0x14`, pos `+0xc08`, state `+0xc50`, type `+0xc54` (`0x10` = season) |
| laser manager | `0x4a6ee0`; count `+0x5e4` |
| bomb / season release | `0x4a6da8` / `0x4a6da4` (callback `0x40da60`) |
| ANM manager / `get_vm` | `0x4c0f48` / `0x46efa0` |
| replay manager / save / load | `0x4a6f08` / `0x448400` / `0x448c10`; callbacks `0x448e20` (record), `0x448e30` (playback), `0x448e40` (speed); save calls `0x4403f1`, `0x454034`; play loads `0x447ad4`, `0x447c67`; peeks `0x447f6b`, `0x451610` unhooked |
| draw dispatch / flush / VM draw | `0x40160a` (node in EDI) / `0x465a80` / `0x468490` |
| sprite VM | layer `+0x18`, ANM slot `+0x1c`, slot table at manager `+0x184f4f0`, 31 slots (`0..30`) |

## 6. Classes and sites

Sub-stepped (`MODE_SUB`): `0x46e740` (`AnmSpritesEarly`, prio 9), `0x443720` (`Player`, 22),
`0x4316b0` (`LaserManager`, 27), `0x412c50` (`BulletManager`, 28), `0x4308f0` (`ItemManager`,
29), `0x46e710` (`AnmSpritesLate`, 33). Everything else is `MODE_FRAME` (`th16_classes`).

| site | length | what |
|---|---|---|
| `0x41214b`, `0x412440` | 11, 28 | bullet wait & collision countdowns; ESI = bullet, outer timer `+0x144c`/`+0x1450` |
| `0x4121f9` | 21 | bullet state 5 cancel effect on outer timer integer == 3 |
| `0x412008` | 12 | bullet state `2 -> 1` promotion, boundary tick only |
| `0x42f553`, `0x42f981` | 13, 25 | item state 6 & state 1 countdowns; EDI = item, timer `+0xc28`/`+0xc2c`, counter `+0xc60` |
| `0x4300a3` | 16 | graze slow-down recovery (`[ecx+0xe4b974]`) × `g_factor` |
| `0x42f723` | 12 | season item state 3 scatter deceleration × `g_factor` |
| `0x44259c` | 7 | player state dispatch (jump table `0x443708`, tail `0x442a20`) |
| `0x4420b5`, `0x4420bd` | 8, 8 | `movement_cvttss` y (`+0x16664` -> EAX) and x (`+0x16660` -> ECX) |
| `0x442bda` | 14 | invincibility blink guard (`g_ptf_prev`/`g_ptf_cur`) |
| `0x4421be` | 6 | focus counter (`gate_block`, EDI, `+0x624`) |
| `0x442416` | 9 | option approach (4 main + 8 sub-season, EAX counter), boundary tick only |
| `0x442d7f` | 10 | player speed modifier reset (`[edi+0x16688] = 1.0f`), boundary tick only |
| `0x442a4d`, `0x442a6e` | 12, 10 | shot array rates × `g_factor` |
| `0x442ad4` | 10 | shot hit-cadence timer, boundary tick only |
| `0x445759` | 12 | weapon update callback dispatch (main + seasonal), boundary tick + `g_logical` speed swap |
| `0x4451eb` | 5 | muzzle `Motion::step` at shot creation, called with `g_logical` |
| `0x445a50` | 8 | shot-against-enemy state-timer guard (`g_ptf_prev`/`g_ptf_cur`) |
| `0x43ac9f` | 7 | `timer_rewind` rate -> `&g_logical` |
| `0x4459b5` | 9 | weapon timer tick (`ESI = weapon+0x10`), boundary tick only |
| `0x4403f1`, `0x454034`, `0x447ad4`, `0x447c67` | 5 | replay save and play load calls |

Interpolation: `th16_enemy_sprites = {0x120c, 0x124, 0x164, 0x224, 0x4000000, 0x178, 0x0b}`
(sub-object `+0x120c`, VM position `+0x5e0`, parent contribution `+0x2c`, verified at
`0x41d35e..0x41d46a`); 12 contiguous options (4 main + 8 sub-season) of `0xe4` bytes at
`player+0x660`, VM position word `0x178`.

## 7. Dimming

`world_prio = 16` (first world ANM layer 6 after the prio 14–15 offscreen background
composite).

| prio | callback / ANM / layer | class |
|---|---|---|
| 1–13 | stage 3D (`0x40a7b0`/`0x40a7c0`), spell BG (`0x45c990`), SpellCard (`0x417ef0`), ANM L0–L5 | background (RT1 -> RT2 composite at 14–15) |
| 16, 18 | ANM L6, L7 | world start (above background dim quad) |
| 19 | `ItemManager` pass 1 (`0x430940`, season items `type == 0x10`) | `DIM_SPECIAL` (`"season items"`) |
| 20–24 | ANM L8–L11, `EnemyManager` (23) | none |
| 28–32 | `effect.anm` L13–L15 (focus ring, hitbox), `Player` (29), `pl*.anm` L14 (player & options, 31) | none |
| 28, 32 | `pl*.anm` / `pl*sub.anm` L13, L15 | `DIM_PLAYER_SHOTS` |
| 33 | `ItemManager` pass 2 (`0x430920`, normal items `type != 0x10`) | `DIM_ITEMS` |
| 35, 37, 45–46 | `LaserManager` (35), `BulletManager` (37), `bullet.anm` | none |
| 34–46 | `effect.anm` (outside focus/hitbox band) | `DIM_EFFECTS` |
| 56+ | playfield composite (`0x43d7c0`), HUD, UI (`front.anm`, `ascii.anm`, `title.anm`) | interface |

## 8. Verification

- Offline harness (`test_hfr.exe` against `th16.exe`), `verify_game.py`, `touhou_hfr.exe --check`,
  `gen_signature_json.py --check`, `check_docs.py`, `check_game_differences.py`, and
  `test_menu_logic.exe` all pass.
- Unicorn x86 emulation suite (`tools/test_th16_stubs.py`) verifies every emitted stub across
  major/minor ticks, sub-step factors, logical speeds, register preservation, and stack balance.
- Live Windows in-game smoke / replay-trace testing has not yet been run on this branch.
