# TH07 — Perfect Cherry Blossom

The adapter targets the Japanese 1.00b x86 executable, base 0x400000, image size
0xf67000, SHA-256 35467eaf8dc7fc85f024f16fb2037255f151cefda33cf4867bc9122aaa2e80ca.
It uses the original game binary and data. The function and layout reference is
[some100/th07](https://github.com/some100/th07/tree/c41a77d). Hook boundaries and
registers were checked against the local executable.

## Timing and rendering

The native Render function draws, advances the update chain and sound queue, then
presents. The adapter hands pacing to the shared scheduler and retains that order.
At a presentation slot with no update, it draws and presents. The scheduler can also
run an update and the sound queue without presenting when it is catching up.
Before every update the original frame function resets the viewport to the full window.
GameManager normally restores the playfield viewport. On a presentation without an
update, the adapter restores the viewport the draw started with. Render also unbinds texture zero. The
adapter invalidates the native texture cache on a skipped update, so the next draw
binds its texture even if it uses the same atlas. Replay slot and name entry use
the ASCII atlas at both ends of the draw pass and require this reset.

| Site | Purpose |
| --- | --- |
| 0x4341f7 | Take over WinMain's render call. The original Render starts at 0x4346e0. |
| 0x434718 / 0x434820 | Bypass the native render-skip check and limiter. |
| 0x434752 / 0x4347df / 0x4347ec | Draw, update and sound calls. |
| 0x42fe48 | Wrap the draw dispatch and supply a consistent camera for each background pass. |
| 0x44f049 | Keep fractional vertex positions for live bullets and the player's attached sprites. |
| 0x44f56c | Smooth the completed quad before the native batch copies it. |
| 0x4346bb | Let the screenshot path obtain a lockable back buffer. |
| 0x439274 | Store the logic FPS in the native replay's FPS field. |

The update chain and game replay recorder run at 60 Hz. Sprite history uses the VM,
script and age. A reused VM, camera cut or missed update sample falls back to the
native geometry. For the player's own sprites, prediction reads the current controls
and draws with the same movement limits as the next native update. The game keeps its
own position, hitboxes and input word. The player, options and focus marker share one
subpixel displacement, including during replay. A live projectile's full-precision
quad is translated as a whole so its radius and shape follow the native animation.
The sample is taken at the start of each presentation slot. This keeps positions
evenly spaced when the display rate is a non-integer multiple of 60 Hz.

The two background callbacks use one camera pose per presentation. On extra draws they
interpolate between native poses. Culling, fog, projection and scroll all use that pose.
The projected background quads go straight to the native batch. After an extra draw,
the adapter restores the background VMs because the native renderer writes its projected
positions and scales back into them. The draw before a native update uses the native
camera and retains the game's usual writeback.

Use [fixed60] interpolate to control sprite and camera smoothing, and [fixed60]
predict to choose forward playfield prediction or interpolation. Menu and HUD quads
use interpolation. [hfr] fps sets the presentation target. The F11 menu exposes
the available timing and video controls. The background, items, effects and player
shots can be dimmed.

## Replays and regression

TH07 keeps the native T7RP replay format. The FPS sample uses the 60 Hz simulation
rate because the replay reserves the high bit of that byte for a native timing flag.
The in-game FPS counter still measures presentation. The adapter recognizes replay
playback from the native manager and leaves its fast-forward and stage loading to
the original chain.

Set [hfr] debug=1 and replay_trace=1 together to write th07_trace.txt. Compare
matching stage and replay frame numbers across presentation rates.

Run test.ps1 against th07.exe for the frozen signatures, patch transaction, launcher
detection and emitted-stub tests. The in-game cases in test-games.ps1 check the
title, F10 and F11, the attract replay, 60 Hz logic and a driven stage.

## Windows verification

A driven stage reached 144 presentations/s with 60 native updates/s. The same
stage-one replay matched on all 1,518 compared frames at 144 and 320 presentations/s.
The 60 and 144 presentations/s runs matched on all 577 overlapping frames. The
trace compares RNG, player position and state, and a hash of bullets, lasers and items.

F10 completed all five requested window-size changes on a DPI-scaled desktop.
The Simplified Chinese launcher displayed the localized TH07 title with the HFR
menu initialized. When a local D3D9 wrapper owns the final presentation, it
controls aspect fitting and borderless fullscreen.
