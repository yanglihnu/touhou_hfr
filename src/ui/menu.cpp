/* ------------------------------------------------------------------ in-game menu
 * A Dear ImGui overlay drawn into the real back buffer after the game's image has been
 * scaled into it, so the menu is always at the display's resolution rather than being
 * magnified along with the game.
 *
 * The menu is mouse-driven on purpose. The game reads the keyboard directly rather than
 * through the message queue, so anything typed here would also reach the player; keeping
 * the menu to sliders, combo boxes and check boxes means the game can go on running
 * underneath without its input being intercepted.
 */
#include "../version.h"
#include "ui_api.h"
#include "speed_keys.h"
#include "../../third_party/imgui/imgui.h"
#include "../../third_party/imgui/imgui_internal.h"   /* TempInputIsActive: a typed speed applies once confirmed */
#include "menu_renderer.h"
#include "../../third_party/imgui/backends/imgui_impl_win32.h"
#include <cstdio>
#include <cstring>
#include <cwchar>

#ifndef WM_MOUSEHWHEEL
#define WM_MOUSEHWHEEL 0x020E
#endif

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

/* Set when ImGui reports misuse; the menu stops drawing rather than the game stopping. */
static bool g_menu_failed = false;
extern "C" void hfr_imgui_failed(const char* expr, const char* file, int line) {
    if (g_menu_failed) return;
    g_menu_failed = true;
    const char* base = file;
    for (const char* p = file; *p; ++p) if (*p == '/' || *p == '\\') base = p + 1;
    hfr_ui_report("menu: disabled after an internal check failed (%s at %s:%d)", expr, base, line);
}

namespace {
bool g_ready = false;
bool g_visible = false;
/* Set whenever the menu is opened, and whenever the surface it is drawn on changes size.
   ImGui's own "place this window when it appears" condition cannot be used for either: while
   the menu is hidden this file does not call NewFrame at all, so ImGui's frame counter is
   frozen and the window never counts as newly appearing when it comes back. That is what left
   the menu holding a position from a viewport that no longer existed -- open at 1817x1156,
   game switches resolution to 640x480, and the window is now off the edge of the screen with
   no way to bring it back, because reopening did not move it either. */
bool g_place_next = true;
ImVec2 g_last_display(0, 0);
int  g_last_width = 0, g_last_height = 0;
float g_last_mouse_sx = 1.0f, g_last_mouse_sy = 1.0f;
bool g_objects = false;
ImGuiContext* g_ctx = nullptr;
int  g_hint_frames = 0;      /* a short "press this for settings" note after startup */
bool g_typing = false;

ImFont* g_font_en = nullptr;
ImFont* g_font_zh = nullptr;
bool    g_font_zh_tried = false;
bool    g_frame_zh = false;
ImVector<ImWchar> g_zh_ranges;

/* Single source of truth for every user-facing UI string (EN + Simplified Chinese).
   Every field is a `const char*`; the X-macro generates both the struct and a flat array
   of all Chinese literals so the CJK glyph builder can never miss a character. */
#define UI_STRING_LIST(X) \
    X(win_title,            "Touhou HFR v" HFR_VERSION "###hfr",                "东方 HFR v" HFR_VERSION "###hfr") \
    X(tab_display,          "Display###tab_display",                            "画面###tab_display") \
    X(tab_timing,           "Timing###tab_timing",                              "时序与补帧###tab_timing") \
    X(tab_present,          "Presentation###tab_present",                       "呈现###tab_present") \
    X(tab_diag,             "Diagnostics###tab_diag",                           "诊断###tab_diag") \
    X(save_btn,             "Save to touhou_hfr.ini###save",                    "保存到 touhou_hfr.ini###save") \
    X(save_note,            "changes apply now; saving keeps them",             "修改立即生效；保存后下次启动继续生效") \
    X(hint_fmt,             "Press %s for Touhou HFR settings",                 "按 %s 打开东方 HFR 设置") \
    X(menu_key_fallback,    "the menu key",                                     "菜单键") \
    X(speed_badge_fmt,      "Speed %d%%",                                       "速度 %d%%") \
    X(lang_label,           "Language###ui_lang",                               "界面语言###ui_lang") \
    X(lang_auto,            "Auto (follow launcher)",                           "自动（跟随启动器）") \
    X(lang_en,              "English",                                          "English") \
    X(lang_zh,              "Simplified Chinese (zh-CN)",                       "简体中文") \
    X(lang_tip,             "Auto follows the launcher (touhou_hfr_cn.exe -> Chinese, touhou_hfr.exe -> English)\n" \
                            "and localization markers. Saved as video.language in touhou_hfr.ini.", \
                            "“自动”会跟随启动器（touhou_hfr_cn.exe 默认简体中文，touhou_hfr.exe 默认英文）\n" \
                            "及汉化标记。保存后写入 touhou_hfr.ini 的 [video] language。") \
    X(no_video_backend,     "Scaling, filters and window controls are not available in this experimental graphics backend yet -- use the game's own display settings for those. Dimming does not go through them and works here:", \
                            "当前实验性图形后端暂不支持画面缩放、滤镜与窗口控制，请先使用游戏自带的显示设置。下方的画面淡化功能不依赖缩放器，可直接使用：") \
    X(wrapper_note_1,       "A d3d9 wrapper is presenting this game, so it decides how the", \
                            "检测到外部 d3d9 封装器正在负责画面呈现，因此画面如何铺满窗口由其决定。") \
    X(wrapper_note_2,       "image fills the window. Scaling and borderless fullscreen below", \
                            "下方的缩放模式与无边框全屏将不会生效；滤镜依然可用。若需使用这两项功能，") \
    X(wrapper_note_3,       "cannot take effect; filters still can. Rename d3d9.dll in the", \
                            "请重命名游戏目录中的 d3d9.dll（本补丁可替代其功能）。") \
    X(wrapper_note_4,       "game's folder to use them -- this patch replaces what it does.", "") \
    X(scaling_label,        "Scaling###scaling",                                "缩放模式###scaling") \
    X(scale_stretch,        "Stretch to fill",                                  "拉伸铺满") \
    X(scale_aspect,         "Fit, keep aspect ratio",                           "保持纵横比适应") \
    X(scale_integer,        "Pixel perfect (whole multiples)",                  "像素完美（整数倍缩放）") \
    X(scaling_tip,          "Pixel perfect keeps every game pixel the same size, at the cost of\n" \
                            "larger black bars when the window is not a whole multiple of 640x480.", \
                            "像素完美会保持每个游戏像素尺寸完全一致，但在窗口不是\n" \
                            "640x480 整数倍时会留出更多黑边。") \
    X(filter_label,         "Filter###filter",                                  "缩放滤镜###filter") \
    X(filter_fixed_fmt,     "%s (fixed scale)",                                 "%s（固定倍率）") \
    X(filter_tip,           "Any .hlsl file in the shaders folder next to the game appears here.\n" \
                            "A filter that fails to compile is reported in touhou_hfr.log.", \
                            "游戏目录旁 shaders 文件夹中的任意 .hlsl 滤镜都会自动出现在此处。\n" \
                            "若某个滤镜编译失败，原因会记录在 touhou_hfr.log 中。") \
    X(sharpen_label,        "Sharpen###sharpen",                                "锐化###sharpen") \
    X(off_label,            "Off",                                              "关闭") \
    X(sharpen_tip,          "A sharpening pass over the upscaled picture, after the filter, at the\n" \
                            "window's resolution. cas is AMD's Contrast Adaptive Sharpening: it adds\n" \
                            "contrast where there is room for it and leaves hard edges alone, so it\n" \
                            "rarely rings. unsharp-mask is the plain operator, on luma only, with a\n" \
                            "cap on how far a pixel can be pushed. A .hlsl file in the shaders folder\n" \
                            "marked //! post appears here too.", \
                            "在缩放滤镜与重采样之后，按窗口分辨率对最终画面进行一次锐化。\n" \
                            "cas 为 AMD 对比度自适应锐化，仅在合适区域增强对比度，较少产生振铃；\n" \
                            "unsharp-mask 为经典亮度钝化蒙版并带幅度限制。shaders 文件夹中\n" \
                            "带有 //! post 标记的 .hlsl 也会自动显示在此处。") \
    X(sharpen_str_label,    "Sharpen strength###sharpen_str",                   "锐化强度###sharpen_str") \
    X(sharpen_str_tip,      "0% is off; 100% is as strong as the pass goes. Around 40-60% suits\n" \
                            "sharp-bilinear at non-integer sizes; the xBR family needs less.", \
                            "0% 为关闭；100% 为最强。非整数倍率配合 sharp-bilinear 时\n" \
                            "建议设为 40-60%；xBR 系列滤镜通常只需较低强度。") \
    X(win_size_label,       "Window size###win_size",                           "窗口尺寸###win_size") \
    X(win_size_default,     "As the game made it",                              "保持游戏默认") \
    X(win_size_1x,          "1x  (640 x 480)",                                  "1x  (640 x 480)") \
    X(win_size_15x,         "1.5x  (960 x 720)",                                "1.5x  (960 x 720)") \
    X(win_size_2x,          "2x  (1280 x 960)",                                 "2x  (1280 x 960)") \
    X(win_size_25x,         "2.5x  (1600 x 1200)",                              "2.5x  (1600 x 1200)") \
    X(win_size_3x,          "3x  (1920 x 1440)",                                "3x  (1920 x 1440)") \
    X(win_size_max_int,     "Largest whole multiple that fits",                 "适应屏幕的最大整数倍") \
    X(win_size_custom_fmt,  "%d%% (from the INI)",                              "%d%%（来自 INI）") \
    X(win_size_tip,         "Applied now, and at every start once saved. The window can still be\n" \
                            "dragged to any size afterwards; this only sets where it begins.\n" \
                            "F10 steps through 1x, 1.5x, 2x and borderless fullscreen.", \
                            "立即生效，保存后每次启动都会应用。之后仍可手动拖动窗口调整为任意大小，\n" \
                            "此项仅设定初始尺寸。\n" \
                            "按 F10 可在 1x、1.5x、2x 与无边框全屏之间循环切换。") \
    X(resizable_label,      "Resizable window###resizable",                     "允许调整窗口大小###resizable") \
    X(snap_aspect_label,    "Snap to 4:3 while dragging###snap_aspect",         "拖动时吸附 4:3 比例###snap_aspect") \
    X(borderless_label,     "Borderless fullscreen###fullscreen_mode",          "无边框全屏###fullscreen_mode") \
    X(borderless_tip,       "On: the game's fullscreen becomes a borderless window covering the\n" \
                            "monitor at its own resolution, instead of a 640x480 mode change.", \
                            "开启后，游戏的“全屏”模式将转为覆盖整个显示器的原生分辨率\n" \
                            "无边框窗口，而不再切换为 640x480 独占模式。") \
    X(cursor_label,         "Mouse pointer in fullscreen###cursor",             "全屏鼠标指针###cursor") \
    X(cursor_hidden,        "Hidden, as the game does",                         "按游戏默认隐藏") \
    X(cursor_visible,       "Visible",                                          "始终显示") \
    X(cursor_moving,        "Visible while moving",                             "移动时显示") \
    X(cursor_tip,           "The game hides the pointer whenever it believes it is fullscreen, which\n" \
                            "in borderless fullscreen means it vanishes over a window like any other.\n" \
                            "This decides what happens instead. While this menu is open the pointer is\n" \
                            "always shown, whatever is chosen here.", \
                            "游戏认为处于全屏时会隐藏鼠标指针，在无边框全屏下可能导致指针\n" \
                            "消失。此选项可自定义指针行为；打开本设置菜单期间指针始终显示。") \
    X(dim_unavailable,      "This game's draw order is not described by the patch yet; dimming is inert.", \
                            "本补丁尚未收录此游戏的绘制顺序，淡化功能暂未生效。") \
    X(dim_bg_label,         "Dim background###dim_bg",                          "背景淡化###dim_bg") \
    X(dim_bg_tip,           "Fades the stage background towards black so bullets stand out.\n" \
                            "Enemies, bullets, items, the player and the interface are untouched.", \
                            "将关卡背景向黑色淡化，使弹幕更加清晰易辨。\n" \
                            "敌机、弹幕、道具、自机与界面元素均不受影响。") \
    X(dim_items_label,      "Fade items###dim_items",                           "道具淡化###dim_items") \
    X(dim_items_tip,        "Fades the P, point and other pickups towards transparent so they are\n" \
                            "not mistaken for bullets. 100% hides them entirely.", \
                            "将 P 点、蓝点等掉落道具向透明淡化，避免与弹幕混淆。\n" \
                            "设为 100% 可完全隐藏道具。") \
    X(dim_fx_label,         "Fade effects###dim_fx",                            "特效淡化###dim_fx") \
    X(dim_fx_tip,           "Fades the cosmetic effects: explosions, hit sparks, bullet cancels,\n" \
                            "particles. Bullets and lasers are never touched.", \
                            "淡化爆炸、击中火花、消弹、粒子等装饰性特效。\n" \
                            "不会影响敌机弹幕与激光的可见度。") \
    X(dim_shots_label,      "Fade player shots###dim_shots",                    "自机子弹淡化###dim_shots") \
    X(dim_shots_tip,        "Fades your own shots (and options) so the enemy's are what you see.", \
                            "淡化自机发射的子弹与子机，让敌方弹幕更加突出。") \
    X(dim_special_fmt,      "Fade %s###dim_special",                            "淡化%s###dim_special") \
    X(dim_special_tip,      "This game's own extra class of thing that competes with bullets.", \
                            "淡化本作特有的易与弹幕混淆的额外视觉元素。") \
    X(dim_unknown_tip,      "This game's patch does not know which draws belong to this class yet.", \
                            "本补丁尚未识别此游戏中对应类别的绘制调用。") \
    X(key_none,             "(none)",                                           "（无）") \
    X(key_hex_fmt,          "key 0x%02x",                                       "按键 0x%02x") \
    X(speed_label,          "Game speed###game_speed",                          "游戏速度###game_speed") \
    X(speed_tip,            "Plays the game slower or faster, for practising a section or watching a\n" \
                            "replay. Drag, or Ctrl+click to type a value from 10% to 1600% and\n" \
                            "press Enter. Typing in the menu is kept from the game.\n" \
                            "Only how many game frames run per second changes: every frame is the\n" \
                            "same, so replays stay in sync at any speed, and one recorded while\n" \
                            "practising plays back normally (it is marked as practice in its data).\n" \
                            "The music keeps its own speed. Fast forward runs as fast as the computer\n" \
                            "allows. Not saved: every start is at 100%.", \
                            "减慢或加快游戏运行速度，便于练习关卡难点或观看录像。\n" \
                            "拖动滑块，或按住 Ctrl 单击（或双击）输入 10% 到 1600% 的数值后按回车。\n" \
                            "在菜单中输入数字不会传递给游戏。\n" \
                            "此项仅改变每秒运行的游戏帧数，每帧逻辑完全不变，因此录像始终保持同步；\n" \
                            "练习时录制的录像也能正常回放（录像数据中会标记为练习）。\n" \
                            "音乐保持原速；加速上限取决于电脑性能。此项不会保存，每次启动均为 100%。") \
    X(speed_keys_fmt,       "Speed keys: %s slower, %s faster, %s normal###speed_keys", \
                            "速度快捷键：%s 减速，%s 加速，%s 恢复原速###speed_keys") \
    X(speed_keys_tip,       "Off: those keys do nothing here, for keyboards where they sit next to the\n" \
                            "arrows and get pressed by accident. The keys themselves can be changed\n" \
                            "in touhou_hfr.ini. Saved with the other settings.", \
                            "关闭后这些快捷键在此处不生效，避免键盘布局靠近方向键时误触。\n" \
                            "具体按键可在 touhou_hfr.ini 中修改，此开关会随设置一并保存。") \
    X(sim_unpatched_1,      "This game's simulation is not described by the patch yet, so the", \
                            "本补丁尚未适配此游戏的逻辑循环，下方的帧率与补帧设置暂不生效。") \
    X(sim_unpatched_2,      "frame rate and sub-stepping settings below cannot take effect.", \
                            "画面缩放、滤镜、窗口调整与本菜单不受此限制。") \
    X(sim_unpatched_3,      "Scaling, filters, resizing and this menu do not depend on it.", "") \
    X(sim_locked_1,         "Locked while a stage is running: these change the simulation,", \
                            "关卡进行中或录像播放期间已锁定：修改这些选项会改变模拟方式，") \
    X(sim_locked_2,         "and the replay being recorded describes the settings it started with.", \
                            "而正在录制的录像会记录开局时的设置。") \
    X(rate_auto,            "Auto (display rate)",                              "自动（跟随显示器刷新率）") \
    X(rate_custom_fmt,      "%d (from the INI)",                                "%d（来自 INI）") \
    X(rate_present_label,   "Presentation rate###fps",                          "呈现帧率###fps") \
    X(rate_tick_label,      "Tick rate###fps",                                  "逻辑帧率###fps") \
    X(rate_present_tip,     "How often a picture is drawn. Enemies, bullets and scripts still run at 60 Hz.", \
                            "画面每秒绘制的次数。敌机、弹幕与脚本依然按 60 Hz 运行。") \
    X(rate_tick_tip,        "How often the game's logic runs. Auto follows the display, which is\n" \
                            "what you want unless you are comparing against stock 60 Hz.", \
                            "游戏逻辑每秒运行的次数。“自动”跟随显示器刷新率，\n" \
                            "除非要与原版 60 Hz 对比，否则建议保持自动。") \
    X(fps_readout_note,     "The game's own fps readout counts presented frames too now, so it should agree with the first number above.", \
                            "游戏自带的 FPS 显示现在也会统计呈现帧数，因此应与上方第一个数字一致。") \
    X(fixed_subtick_label,  "Sub-tick player movement###subtick",               "子帧自机移动###subtick") \
    X(fixed_subtick_desc,   "Polls your input and moves the player once per drawn frame instead of once per 60 Hz frame, so a " \
                            "direction change takes effect within the frame you make it. Holding one direction still travels " \
                            "exactly the stock distance per 60 Hz frame. Everything else -- collision, shooting, scripts, " \
                            "enemies and bullets -- still runs at 60 Hz, and sprites are predicted forward instead of " \
                            "interpolated back so they line up with where the player really is.", \
                            "改为在每个绘制帧轮询输入并移动自机，而非每 60 Hz 帧一次，使方向切换在当帧即可响应。持续按住同一方向时，" \
                            "每 60 Hz 帧的移动距离仍与原版完全一致。其余逻辑（判定、射击、脚本、敌机与弹幕）仍按 60 Hz 运行，" \
                            "且精灵会向前预测而非向后插值，以与自机真实位置对齐。") \
    X(fixed_subtick_safe,   "This changes where the player is when bullets are tested, as on the other games. Replays " \
                            "record it, with the rate and every step's input, and play back the same.", \
                            "与其它作品一样，这会改变弹幕判定时的自机位置；录像会同时记录帧率与每步输入，回放结果一致。") \
    X(fixed_subtick_unsafe, "This changes where the player is at each 60 Hz boundary, so a replay recorded with it on will " \
                            "not play back faithfully. Turn it off before watching a replay, and for score " \
                            "runs and anything you intend to submit.", \
                            "这会改变每个 60 Hz 边界上的自机位置，开启时录制的录像无法原样回放。观看录像、打分或提交成绩前请关闭此项。") \
    X(fixed_substep_safe_l, "Sub-step projectiles###substep",                   "子弹与激光子步进###substep") \
    X(fixed_substep_exp_l,  "Sub-step projectiles (experimental)###substep",    "子弹与激光子步进（实验性）###substep") \
    X(fixed_substep_desc,   "Advances enemy bullets and lasers a fraction of a frame at a time instead of a whole frame " \
                            "at once, and runs their culling, grazing and collision at each step. A projectile that would " \
                            "have jumped past you between two 60 Hz frames can now hit you, so this makes the game harder, " \
                            "not just smoother. They are still where the stock game would put them at every 60 Hz boundary. " \
                            "Enemies, your own shots and items still run at 60 Hz: their effects are applied once per 60 Hz " \
                            "frame, so sub-stepping them could not change an outcome.", \
                            "将敌机弹幕与激光按分数帧逐步推进，并在每个子步执行出界清除、擦弹与碰撞判定。原本会在两个 60 Hz 帧之间" \
                            "跨过自机的弹幕现在可能命中，因此不仅更流畅，也更严格；但在每个 60 Hz 边界上其位置仍与原版一致。" \
                            "敌机、自机子弹与道具仍按 60 Hz 运行。") \
    X(fixed_substep_safe,   "This changes when bullets hit, which is the point. Replays record it and play back the same.", \
                            "这会改变弹幕命中的时机（这正是本选项的目的）；录像会完整记录并一致回放。") \
    X(fixed_substep_unsafe, "This changes when bullets hit, so a replay recorded with it on will not play back faithfully. " \
                            "Turn it off before watching a replay, and for score runs.", \
                            "这会改变弹幕命中时机，开启时录制的录像无法原样回放。观看录像与打分前请关闭此项。") \
    X(predict_label,        "Show the playfield in the present###predict",      "实时显示当前帧（预测）###predict") \
    X(predict_desc,         "Smoothing can show the past or the present. Off, everything is drawn between its last " \
                            "two 60 Hz positions: exact, and up to one frame late -- input lag the stock game does " \
                            "not have. On, the playfield is carried forward along its last step instead, and the " \
                            "player is drawn where the keys held right now will put her at the next 60 Hz tick, so " \
                            "she answers within the frame you press. A sprite that turns sharply is wrong for one " \
                            "frame. Nothing in the game changes either way: positions, collisions and replays are " \
                            "the stock game's. Menus and the interface are always interpolated.", \
                            "平滑补帧可选择显示“过去”或“现在”。关闭时在最近两帧 60 Hz 位置之间插值：完全准确，但会有最多 1 帧视觉延迟。" \
                            "开启时按上一步运动趋势向前预测，并结合当前按键预测自机位置，操作响应更快；急转弯的精灵会有 1 帧轻微预测偏差。" \
                            "无论开关，游戏内部位置、判定与录像均与原版完全一致；菜单与界面始终使用插值。") \
    X(fixed_interp_label,   "Interpolate sprite positions###interp",            "精灵位置插值###interp") \
    X(fixed_interp_subtick, "Sub-tick movement supplies the smoothing while it is on.", \
                            "开启子帧移动时，平滑效果由子帧移动提供。") \
    X(fixed_interp_desc,    "Smooths sprite position, rotation and scale between native frames, at up to one 60 Hz frame of " \
                            "visual delay. This is what makes menus and HUD animations look smooth as well as the game. " \
                            "Animation frame changes and colour fades follow the native update rate.", \
                            "在原生 60 Hz 帧之间平滑插值精灵的位置、旋转与缩放（最多 1 帧视觉延迟），使关卡画面、菜单与界面动画都同样顺滑。" \
                            "贴图切帧与颜色渐变仍跟随原生刷新率。") \
    X(substep_label,        "Sub-step gameplay###substep",                      "启用子步进补帧###substep") \
    X(substep_tip_ok,       "Off: stock 60 Hz logic, presented at the display rate. On: bullets,\n" \
                            "the player, lasers, items and sprites advance a fraction of a frame\n" \
                            "at a time, which is what makes motion smooth at high refresh rates.", \
                            "关闭：保持原版 60 Hz 逻辑并按显示器刷新率呈现。\n" \
                            "开启：弹幕、自机、激光、道具与精灵按分数帧推进，\n" \
                            "使高刷显示器上的运动真正顺滑。") \
    X(substep_tip_na,       "This game's systems are not classified yet, so there is nothing to\n" \
                            "sub-step. The frame rate above still applies.", \
                            "本补丁尚未对该游戏的子系统完成分类，暂无可子步进的系统。\n" \
                            "上方的帧率设置依然生效。") \
    X(subtick_label,        "Sub-tick input###subtick",                         "子帧输入采样###subtick") \
    X(subtick_tip_ok,       "Poll movement and focus every tick instead of once per frame.\n" \
                            "Recorded into replays and reproduced on playback.", \
                            "在每个子步轮询移动与低速键，而非每 60 Hz 帧一次。\n" \
                            "会记录进录像并在回放时精确复现。") \
    X(subtick_tip_na,       "This game's input path is not described yet.", \
                            "本补丁尚未适配该游戏的输入路径。") \
    X(interp_label,         "Interpolate sprites###interp",                     "敌机与精灵插值###interp") \
    X(interp_tip,           "Enemy scripts run at 60 Hz, and so do a few other things that cannot\n" \
                            "be sub-stepped without changing them; this draws their sprites between\n" \
                            "those positions so they move as smoothly as everything else.", \
                            "敌机脚本等少数无法子步进的逻辑仍以 60 Hz 运行；\n" \
                            "开启此项可在相邻位置之间平滑绘制它们的精灵，与弹幕同样流畅。") \
    X(subsystems_tree,      "Sub-stepped subsystems###subsystems",              "子步进子系统###subsystems") \
    X(subsystems_note,      "For narrowing down a problem; the defaults are what has been tested.", \
                            "用于排查异常问题；默认勾选均为已完整测试的组合。") \
    X(vsync_label,          "Vertical sync###vsync",                            "垂直同步 (VSync)###vsync") \
    X(vsync_tip,            "Rebuilds the presentation chain, which takes effect on the next frame.", \
                            "会重建呈现交换链，于下一帧生效。") \
    X(d3d11_present_note,   "D3D11 presentation. VSync can cap the actual frame rate at the monitor rate; turn it off to measure the software limiter. The frame queue uses the game's own settings.", \
                            "D3D11 呈现后端。开启垂直同步会将实际帧率限制在显示器刷新率；如需测试软件限帧器请关闭此项。帧队列沿用游戏自身设置。") \
    X(latency_label,        "Frame queue###latency",                            "帧队列上限###latency") \
    X(latency_default,      "(driver default)",                                 "（驱动默认）") \
    X(latency_frames,       "frame(s)",                                         "帧") \
    X(latency_tip,          "How many frames the driver may queue before it makes the game wait.\n" \
                            "1 is the lowest display latency. Needs Direct3D 9Ex.", \
                            "显卡驱动在阻塞游戏前最多可排队的帧数。\n" \
                            "设为 1 可获得最低显示延迟（需启用 Direct3D 9Ex）。") \
    X(d3d9ex_fmt,           "Direct3D 9Ex: %s",                                 "Direct3D 9Ex：%s") \
    X(in_use,               "in use",                                           "已启用") \
    X(not_in_use,           "not in use",                                       "未启用") \
    X(present_path_fmt,     "Presenting through %s",                            "当前呈现路径：%s") \
    X(restart_only_note,    "Both are decided when the device is created; change them in the INI.", \
                            "以上两项仅在创建图形设备时决定，需修改 INI 并重启游戏生效。") \
    X(debug_label,          "Verbose log###debug",                              "详细调试日志###debug") \
    X(debug_tip,            "Writes periodic engine state into touhou_hfr.log. For bug reports.", \
                            "定期将引擎状态写入 touhou_hfr.log，用于提交问题反馈。") \
    X(menu_key_fmt,         "This menu opens with virtual key 0x%02x%s",        "本菜单的开关热键为虚拟键码 0x%02x%s") \
    X(menu_key_ini_note,    "Change it with video.menu_key in touhou_hfr.ini.", \
                            "可在 touhou_hfr.ini 的 [video] menu_key 中修改。")

struct UiStrings {
#define X(field, en, zh) const char* field;
    UI_STRING_LIST(X)
#undef X
};

const UiStrings STR_EN = {
#define X(field, en, zh) en,
    UI_STRING_LIST(X)
#undef X
};

const UiStrings STR_ZH = {
#define X(field, en, zh) zh,
    UI_STRING_LIST(X)
#undef X
};

const char* const ZH_CATALOG[] = {
#define X(field, en, zh) zh,
    UI_STRING_LIST(X)
#undef X
};

struct StrPair { const char* en; const char* zh; };

const StrPair DIM_SPECIAL_ZH[] = {
    { "spirits",      "神灵" },
    { "season items", "季节道具" },
    { "UFOs",         "UFO" },
};

const StrPair TOGGLE_LABEL_ZH[] = {
    { "Graze effect: bullets tint and shake", "擦弹特效：弹幕变色与抖动" },
    { "Graze effect: glow around the player", "擦弹特效：自机周围光晕" },
};

const StrPair TOGGLE_TIP_ZH[] = {
    { "Legacy of Lunatic Kingdom tints the bullets you are grazing and shakes their sprites.\n"
      "Off: they are drawn still, in their own colours. Their hitboxes never moved.",
      "绀珠传会对正在擦弹的子弹染色并抖动其精灵。\n"
      "关闭后子弹将以原色静止绘制，判定箱完全不受影响。" },
    { "The large translucent glow around the player while bullets are within graze range.\n"
      "Grazing, its score and the item slow-down are unchanged either way.",
      "子弹进入擦弹范围时自机周围的大范围半透明光晕。\n"
      "无论开关，擦弹判定、得分与道具减速效果均保持不变。" },
    { "Fossilized Wonders tints the bullets close to you and shakes their sprites.\n"
      "Off: they are drawn still, in their own colours. Their hitboxes never moved.",
      "锦上京会对靠近自机的子弹染色并抖动其精灵。\n"
      "关闭后子弹将以原色静止绘制，判定箱完全不受影响。" },
};

const StrPair SUBSYSTEM_ZH[] = {
    { "BulletManager",   "弹幕 (BulletManager)" },
    { "Bullet",          "弹幕 (Bullet)" },
    { "LaserManager",    "激光 (LaserManager)" },
    { "Laser",           "激光 (Laser)" },
    { "Player",          "自机 (Player)" },
    { "player",          "自机 (player)" },
    { "ItemManager",     "道具 (ItemManager)" },
    { "Item",            "道具 (Item)" },
    { "Stage",           "背景舞台 (Stage)" },
    { "AnmManagerWorld", "场景精灵 (AnmManagerWorld)" },
    { "AnmManagerUI",    "界面精灵 (AnmManagerUI)" },
    { "AnmSpritesEarly", "前层精灵 (AnmSpritesEarly)" },
    { "SpritesEarly",    "前层精灵 (SpritesEarly)" },
    { "AnmSpritesLate",  "后层精灵 (AnmSpritesLate)" },
    { "SpritesLate",     "后层精灵 (SpritesLate)" },
    { "projectiles",     "弹幕与激光 (projectiles)" },
};

/* Characters produced dynamically by overlay.c / overlay_fixed.c, full-width punctuation,
   and common Touhou titles so runtime status lines never produce missing glyphs. */
const char EXTRA_ZH_GLYPHS[] =
    "未识别游戏窗口逻辑呈现刻秒游戏画面缩放黑边铺满独立交换链自身目标绘制守卫失败测量中模拟原生子帧自机移动位置插值不可用"
    "东方红魔乡妖妖梦永夜抄风神录地灵殿星莲船神灵庙辉针城绀珠传天空章虹龙洞锦上京新版经典补丁设置仅限重启生效慢放加速"
    "，。、；：？！（）【】《》“”‘’—…·％×";

const UiStrings& ui_tr(void) { return g_frame_zh ? STR_ZH : STR_EN; }

const char* lookup_zh(const char* src, const StrPair* table, size_t count) {
    if (!g_frame_zh || !src) return src;
    for (size_t i = 0; i < count; ++i)
        if (std::strcmp(src, table[i].en) == 0) return table[i].zh;
    return src;
}

void collect_zh_glyphs(ImFontGlyphRangesBuilder& b, ImFontAtlas* atlas) {
    b.AddRanges(atlas->GetGlyphRangesDefault());
    for (size_t i = 0; i < IM_ARRAYSIZE(ZH_CATALOG); ++i) b.AddText(ZH_CATALOG[i]);
    for (size_t i = 0; i < IM_ARRAYSIZE(DIM_SPECIAL_ZH); ++i) b.AddText(DIM_SPECIAL_ZH[i].zh);
    for (size_t i = 0; i < IM_ARRAYSIZE(TOGGLE_LABEL_ZH); ++i) b.AddText(TOGGLE_LABEL_ZH[i].zh);
    for (size_t i = 0; i < IM_ARRAYSIZE(TOGGLE_TIP_ZH); ++i) b.AddText(TOGGLE_TIP_ZH[i].zh);
    for (size_t i = 0; i < IM_ARRAYSIZE(SUBSYSTEM_ZH); ++i) b.AddText(SUBSYSTEM_ZH[i].zh);
    b.AddText(EXTRA_ZH_GLYPHS);
}

void* read_file_imalloc(const wchar_t* path, int* out_size) {
    *out_size = 0;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return nullptr;
    LARGE_INTEGER li;
    if (!GetFileSizeEx(f, &li) || li.QuadPart <= 0 || li.QuadPart > 64LL * 1024 * 1024) {
        CloseHandle(f);
        return nullptr;
    }
    int size = (int)li.QuadPart;
    void* buf = IM_ALLOC((size_t)size);
    if (!buf) { CloseHandle(f); return nullptr; }
    int total = 0;
    while (total < size) {
        DWORD got = 0;
        if (!ReadFile(f, (unsigned char*)buf + total, (DWORD)(size - total), &got, nullptr) || got == 0) {
            IM_FREE(buf);
            CloseHandle(f);
            return nullptr;
        }
        total += (int)got;
    }
    CloseHandle(f);
    *out_size = size;
    return buf;
}

bool load_zh_font(void) {
    g_font_zh_tried = true;
    ImGuiIO& io = ImGui::GetIO();
    wchar_t win_dir[MAX_PATH];
    UINT n = GetWindowsDirectoryW(win_dir, MAX_PATH);
    if (!n || n >= MAX_PATH - 32) return false;

    static const struct { const wchar_t* file; int index; } candidates[] = {
        { L"msyh.ttc",   0 },
        { L"msyh.ttf",   0 },
        { L"simhei.ttf", 0 },
        { L"simsun.ttc", 0 },
    };

    void* font_data = nullptr;
    int font_size = 0;
    int font_no = 0;
    for (size_t i = 0; i < IM_ARRAYSIZE(candidates); ++i) {
        wchar_t path[MAX_PATH];
        std::swprintf(path, MAX_PATH, L"%ls\\Fonts\\%ls", win_dir, candidates[i].file);
        font_data = read_file_imalloc(path, &font_size);
        if (font_data) { font_no = candidates[i].index; break; }
    }
    if (!font_data) return false;

    g_zh_ranges.clear();
    ImFontGlyphRangesBuilder builder;
    collect_zh_glyphs(builder, io.Fonts);
    builder.BuildRanges(&g_zh_ranges);

    io.Fonts->Clear();
    g_font_en = io.Fonts->AddFontDefault();

    ImFontConfig fc;
    fc.FontNo = font_no;
    fc.OversampleH = 2;
    fc.OversampleV = 2;
    fc.PixelSnapH = true;
    fc.FontDataOwnedByAtlas = true;
    g_font_zh = io.Fonts->AddFontFromMemoryTTF(font_data, font_size, 16.0f, &fc, g_zh_ranges.Data);

    unsigned char* pixels = nullptr;
    int tw = 0, th = 0;
    if (g_font_zh) io.Fonts->GetTexDataAsRGBA32(&pixels, &tw, &th);
    if (!g_font_zh || !pixels || !g_font_zh->IsLoaded()) {
        io.Fonts->Clear();
        g_font_en = io.Fonts->AddFontDefault();
        g_font_zh = nullptr;
        return false;
    }
    /* Free the multi-megabyte TTF/TTC raw buffer now that RGBA32 atlas pixels are built. */
    io.Fonts->ClearInputData();
    return true;
}

void style_for(float height) {
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    ImGui::StyleColorsDark();
    s.WindowRounding = 4.0f; s.FrameRounding = 3.0f; s.GrabRounding = 3.0f;
    s.WindowBorderSize = 1.0f; s.WindowPadding = ImVec2(10, 10);
    s.Colors[ImGuiCol_WindowBg].w = 0.92f;
    /* one logical size at 720p, scaled up so the menu stays legible on a 4K display */
    float scale = height / 720.0f;
    if (scale < 1.0f) scale = 1.0f;
    if (scale > 3.0f) scale = 3.0f;
    s.ScaleAllSizes(scale);
    ImGui::GetIO().FontGlobalScale = scale;
}
} // namespace

extern "C" int hfr_menu_init(void* dev, HWND hwnd) {
    if (g_ready) return 1;
    if (!dev || !hwnd) return 0;
    IMGUI_CHECKVERSION();
    g_ctx = ImGui::CreateContext();
    if (!g_ctx) return 0;
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;                 /* the game's INI is the only settings file */
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;   /* the game owns the cursor */
    g_font_en = io.Fonts->AddFontDefault();
    g_font_zh = nullptr;
    g_font_zh_tried = false;
    bool want_zh = hfr_ui_get(UI_EFFECTIVE_ZH) != 0;
    if (want_zh && load_zh_font()) {
        g_frame_zh = true;
        io.FontDefault = g_font_zh;
    } else {
        g_frame_zh = false;
        io.FontDefault = g_font_en;
    }
    if (!ImGui_ImplWin32_Init(hwnd)) {
        ImGui::DestroyContext(g_ctx); g_ctx = nullptr;
        g_font_en = g_font_zh = nullptr; g_font_zh_tried = false; g_frame_zh = false; g_zh_ranges.clear();
        return 0;
    }
    if (!hfr_menu_renderer_init(dev)) {
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext(g_ctx); g_ctx = nullptr;
        g_font_en = g_font_zh = nullptr; g_font_zh_tried = false; g_frame_zh = false; g_zh_ranges.clear();
        return 0;
    }
    style_for(720.0f);
    g_ready = true; g_objects = true;
    g_hint_frames = 600;     /* the features are invisible until someone opens the menu */
    return 1;
}
extern "C" void hfr_menu_shutdown(void) {
    if (!g_ready) return;
    hfr_menu_renderer_shutdown(); ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext(g_ctx); g_ctx = nullptr;
    g_font_en = g_font_zh = nullptr;
    g_font_zh_tried = false;
    g_frame_zh = false;
    g_zh_ranges.clear();
    g_ready = false; g_objects = false;
    g_typing = false;
    g_last_display = ImVec2(0, 0);
    g_last_width = g_last_height = 0;
    g_last_mouse_sx = g_last_mouse_sy = 1.0f;
    g_place_next = true;
}
/* Device objects live in the default pool, so they go before a reset and come back after. */
extern "C" void hfr_menu_invalidate(void) {
    if (g_ready && g_objects) { hfr_menu_renderer_invalidate(); g_objects = false; }
}
extern "C" void hfr_menu_toggle(void) {
    if (!g_ready) return;
    g_visible = !g_visible;
    g_hint_frames = 0;
    if (g_visible) g_place_next = true;      /* opening always puts it somewhere visible */
    else g_typing = false;
}
extern "C" int  hfr_menu_visible(void) { return g_ready && g_visible; }
extern "C" int  hfr_menu_ready(void) { return g_ready; }
/* Whether a text field had the keyboard when the menu was last drawn: the runtimes then keep
   the keys from the game (typing_block.h). A closed menu types nothing. */
extern "C" int  hfr_menu_typing(void) { return g_ready && g_visible && g_typing; }
extern "C" int  hfr_menu_wants_draw(void) {
    return g_ready && !g_menu_failed && (g_visible || g_hint_frames > 0 || hfr_ui_get(UI_GAME_SPEED) != 100);
}

extern "C" int hfr_menu_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, LRESULT* result) {
    if (!g_ready) return 0;
    /* Report whether the key is *down*, never that it was pressed: the runtime also watches
       the key directly, and two sources reporting the same press as two events is what used
       to toggle the menu twice and leave it looking dead. Two sources reporting a level
       cannot disagree about how many presses happened. Swallow the key either way. */
    if (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN || msg == WM_KEYUP || msg == WM_SYSKEYUP) {
        if ((int)wp == hfr_ui_menu_key()) {
            hfr_menu_key_down(msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN);
            if (result) *result = 0;
            return 1;
        }
    }
    /* A key held as the window loses focus never gets its KEYUP here. */
    if (msg == WM_KILLFOCUS) hfr_menu_key_down(0);
    if (!g_visible) return 0;
    /* While the menu is up the cursor must be visible even though the game hides it. */
    if (msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT) {
        ::SetCursor(::LoadCursorA(nullptr, IDC_ARROW));
        if (result) *result = TRUE;
        return 1;
    }
    LRESULT handled = ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp);
    ImGuiIO& io = ImGui::GetIO();
    /* Swallow only what the menu is actually using, so the game keeps its own input. */
    bool mouse = msg == WM_MOUSEMOVE || msg == WM_MOUSEWHEEL || msg == WM_MOUSEHWHEEL ||
                 (msg >= WM_LBUTTONDOWN && msg <= WM_MBUTTONDBLCLK) ||
                 msg == WM_XBUTTONDOWN || msg == WM_XBUTTONUP || msg == WM_XBUTTONDBLCLK;
    if (handled || (mouse && io.WantCaptureMouse)) { if (result) *result = 0; return 1; }
    return 0;
}

namespace {
void help(const char* text) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text);
}
bool toggle(const char* label, int id) {
    bool v = hfr_ui_get(id) != 0;
    if (ImGui::Checkbox(label, &v)) { hfr_ui_set(id, v); return true; }
    return false;
}

void draw_hint(void) {
    const UiStrings& tr = ui_tr();
    ImGuiIO& io = ImGui::GetIO();
    float a = g_hint_frames > 90 ? 1.0f : (float)g_hint_frames / 90.0f;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y - 24.0f * io.FontGlobalScale),
                            ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.65f * a);
    if (ImGui::Begin("##hfr_hint", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs)) {
        int key = hfr_ui_menu_key();
        const char* name = key == VK_F11 ? "F11" : (key == VK_INSERT ? "Insert" : tr.menu_key_fallback);
        ImGui::TextColored(ImVec4(1, 1, 1, a), tr.hint_fmt, name);
    }
    ImGui::End();
}

void draw_language_control(void) {
    const UiStrings& tr = ui_tr();
    const char* langs[] = { tr.lang_auto, tr.lang_en, tr.lang_zh };
    int lang = hfr_ui_get(UI_LANGUAGE);
    if (lang < 0 || lang > 2) lang = 0;
    if (ImGui::Combo(tr.lang_label, &lang, langs, IM_ARRAYSIZE(langs))) hfr_ui_set(UI_LANGUAGE, lang);
    help(tr.lang_tip);
}

/* Readability: fade what competes with the bullets. Applied immediately, in-stage only.
   Separate from the rest of Display because it does not go through the scaler: it changes
   the colours the game itself draws with, so a backend with no scaler of its own can still
   have it. The x64 backend is exactly that case. */
static void draw_dimming_controls(void) {
    const UiStrings& tr = ui_tr();
    bool dim_ok = hfr_ui_get(UI_DIM_AVAILABLE) != 0;
    if (!dim_ok) ImGui::TextDisabled("%s", tr.dim_unavailable);
    ImGui::BeginDisabled(!dim_ok);
    const char* special = lookup_zh(hfr_ui_dim_special_name(), DIM_SPECIAL_ZH, IM_ARRAYSIZE(DIM_SPECIAL_ZH));
    struct { int id; const char* label; const char* tip; } dims[] = {
        { UI_DIM_BACKGROUND,   tr.dim_bg_label,    tr.dim_bg_tip },
        { UI_DIM_ITEMS,        tr.dim_items_label, tr.dim_items_tip },
        { UI_DIM_EFFECTS,      tr.dim_fx_label,    tr.dim_fx_tip },
        { UI_DIM_PLAYER_SHOTS, tr.dim_shots_label, tr.dim_shots_tip },
        { UI_DIM_SPECIAL,      special,            tr.dim_special_tip },
    };
    /* A game may know how to fade only some of these. Showing a slider that cannot do
       anything is worse than not showing it, so the ones this game has no rule for are
       disabled and say so. */
    int classes = hfr_ui_get(UI_DIM_CLASSES);
    for (auto& d : dims) {
        if (!d.label) continue;
        bool known = (classes & (1 << (d.id - UI_DIM_BACKGROUND))) != 0;
        int v = hfr_ui_get(d.id);
        char label[96];
        if (d.id == UI_DIM_SPECIAL) snprintf(label, sizeof label, tr.dim_special_fmt, d.label);
        else snprintf(label, sizeof label, "%s", d.label);
        ImGui::BeginDisabled(!known);
        if (ImGui::SliderInt(label, &v, 0, 100, "%d%%")) hfr_ui_set(d.id, v);
        ImGui::EndDisabled();
        help(known ? d.tip : tr.dim_unknown_tip);
    }
    ImGui::EndDisabled();
    /* This game's own visual options. They are not dimming and do not need the draw order. */
    for (int i = 0, n = hfr_ui_toggle_count(); i < n; ++i) {
        bool on = hfr_ui_toggle_get(i) != 0;
        const char* tlabel = lookup_zh(hfr_ui_toggle_label(i), TOGGLE_LABEL_ZH, IM_ARRAYSIZE(TOGGLE_LABEL_ZH));
        const char* ttip = lookup_zh(hfr_ui_toggle_tip(i), TOGGLE_TIP_ZH, IM_ARRAYSIZE(TOGGLE_TIP_ZH));
        ImGui::PushID(i);
        if (ImGui::Checkbox(tlabel, &on)) hfr_ui_toggle_set(i, on);
        ImGui::PopID();
        help(ttip);
    }
}

void draw_display_section(void) {
    const UiStrings& tr = ui_tr();
    draw_language_control();
    ImGui::Separator();

    if (!hfr_ui_get(UI_VIDEO_AVAILABLE)) {
        ImGui::TextWrapped("%s", tr.no_video_backend);
        ImGui::Separator();
        draw_dimming_controls();
        return;
    }
    /* A d3d9 wrapper such as PivotDX9 presents the game itself, so it -- not this patch --
       decides how the image reaches the window. The filters still work, because they run
       before that point, but placing the image inside the window no longer does. Say so and
       disable the two controls rather than leaving them to be adjusted with no effect. */
    bool own = hfr_ui_get(UI_OWN_PRESENT) != 0;
    if (!own) {
        ImGui::TextDisabled("%s", tr.wrapper_note_1);
        ImGui::TextDisabled("%s", tr.wrapper_note_2);
        ImGui::TextDisabled("%s", tr.wrapper_note_3);
        if (tr.wrapper_note_4[0]) ImGui::TextDisabled("%s", tr.wrapper_note_4);
        ImGui::Separator();
    }
    const char* modes[] = { tr.scale_stretch, tr.scale_aspect, tr.scale_integer };
    int scaling = hfr_ui_get(UI_SCALING);
    if (scaling < 0 || scaling > 2) scaling = 1;
    ImGui::BeginDisabled(!own);
    if (ImGui::Combo(tr.scaling_label, &scaling, modes, IM_ARRAYSIZE(modes))) hfr_ui_set(UI_SCALING, scaling);
    ImGui::EndDisabled();
    help(tr.scaling_tip);

    int count = hfr_ui_filter_count();
    int filter = hfr_ui_get(UI_FILTER);
    if (filter < 0 || filter >= count) filter = 0;
    if (ImGui::BeginCombo(tr.filter_label, hfr_ui_filter_name(filter))) {
        for (int i = 0; i < count; ++i) {
            bool sel = i == filter;
            char label[96];
            if (hfr_ui_filter_is_fixed_scale(i)) snprintf(label, sizeof label, tr.filter_fixed_fmt, hfr_ui_filter_name(i));
            else snprintf(label, sizeof label, "%s", hfr_ui_filter_name(i));
            if (ImGui::Selectable(label, sel)) hfr_ui_set(UI_FILTER, i);
            if (sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    help(tr.filter_tip);

    /* Sharpening runs over the finished, window-sized image, after the filter and the
       resample, so it is chosen and strengthened on its own. */
    {
        int pn = hfr_ui_post_count();
        int post = hfr_ui_get(UI_SHARPEN);
        if (post < -1 || post >= pn) post = -1;
        if (ImGui::BeginCombo(tr.sharpen_label, post < 0 ? tr.off_label : hfr_ui_post_name(post))) {
            if (ImGui::Selectable(tr.off_label, post < 0)) hfr_ui_set(UI_SHARPEN, -1);
            for (int i = 0; i < pn; ++i) {
                bool sel = i == post;
                if (ImGui::Selectable(hfr_ui_post_name(i), sel)) hfr_ui_set(UI_SHARPEN, i);
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        help(tr.sharpen_tip);
        int strength = hfr_ui_get(UI_SHARPEN_STRENGTH);
        ImGui::BeginDisabled(post < 0);
        if (ImGui::SliderInt(tr.sharpen_str_label, &strength, 0, 100, "%d%%")) hfr_ui_set(UI_SHARPEN_STRENGTH, strength);
        ImGui::EndDisabled();
        help(tr.sharpen_str_tip);
    }

    /* The window's size is what gives the scaler and the filters something to do: at the
       game's own 640x480 every mode and every filter is the same 1:1 picture. TH10's dialog
       offers nothing larger, so this is the one place a user of it can ask for more. */
    {
        static const int pct[] = { 0, 100, 150, 200, 250, 300, -1 };
        const char* names[] = { tr.win_size_default, tr.win_size_1x, tr.win_size_15x,
                                tr.win_size_2x, tr.win_size_25x, tr.win_size_3x, tr.win_size_max_int };
        bool fullscreen_active = hfr_ui_get(UI_BORDERLESS_ACTIVE) != 0;
        int cur = hfr_ui_get(UI_WINDOW_SCALE), idx = -1;
        for (int i = 0; i < IM_ARRAYSIZE(pct); ++i) if (pct[i] == cur) idx = i;
        char custom[48]; snprintf(custom, sizeof custom, tr.win_size_custom_fmt, cur);
        ImGui::BeginDisabled(!own || fullscreen_active);
        if (ImGui::BeginCombo(tr.win_size_label, idx >= 0 ? names[idx] : custom)) {
            for (int i = 0; i < IM_ARRAYSIZE(pct); ++i) {
                bool sel = i == idx;
                if (ImGui::Selectable(names[i], sel)) hfr_ui_set(UI_WINDOW_SCALE, pct[i]);
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        help(tr.win_size_tip);
    }
    toggle(tr.resizable_label, UI_RESIZABLE);
    ImGui::SameLine();
    toggle(tr.snap_aspect_label, UI_SNAP_ASPECT);
    ImGui::BeginDisabled(!own);
    toggle(tr.borderless_label, UI_FULLSCREEN_MODE);
    ImGui::EndDisabled();
    help(tr.borderless_tip);
    {
        const char* cursors[] = { tr.cursor_hidden, tr.cursor_visible, tr.cursor_moving };
        int cur = hfr_ui_get(UI_CURSOR);
        if (cur < 0 || cur > 2) cur = 2;
        if (ImGui::Combo(tr.cursor_label, &cur, cursors, IM_ARRAYSIZE(cursors))) hfr_ui_set(UI_CURSOR, cur);
        help(tr.cursor_tip);
    }

    ImGui::Separator();
    draw_dimming_controls();
}

/* A virtual-key code as the keyboard shows it. */
const char* key_name(int vk, char* buf, int n) {
    const UiStrings& tr = ui_tr();
    if (vk <= 0) { snprintf(buf, n, "%s", tr.key_none); return buf; }
    UINT sc = MapVirtualKeyA((UINT)vk, 0 /* MAPVK_VK_TO_VSC */);
    LONG lp = (LONG)(sc << 16);
    switch (vk) {   /* the extended keys print as their numpad twins without this bit */
    case VK_PRIOR: case VK_NEXT: case VK_END: case VK_HOME: case VK_INSERT: case VK_DELETE:
    case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: lp |= 1 << 24; break;
    }
    if (!sc || !GetKeyNameTextA(lp, buf, n)) snprintf(buf, n, tr.key_hex_fmt, vk);
    return buf;
}

/* Game speed: an independent control on top of the timing settings, and deliberately a
   change to how fast the game plays. It changes how many ticks run per second of real time
   and nothing else, so it is not locked during a stage: what is being recorded is the same
   simulation at any speed. */
void draw_speed_controls(void) {
    const UiStrings& tr = ui_tr();
    int cur = hfr_ui_get(UI_GAME_SPEED);
    /* Any value from 10% to 1600%: dragged on a logarithmic scale, so 50% and 200% sit
       equally far from 100%, or typed after Ctrl+click (double-click works too). */
    /* A dragged value applies as it moves; a typed one only once it is confirmed (Enter or
       clicking away), so typing "150" does not run the game at 1% and 15% on the way there. */
    static int typed = 100;
    const ImGuiID id = ImGui::GetID(tr.speed_label);
    const bool typing = ImGui::TempInputIsActive(id);
    int v = typing ? typed : cur;
    bool moved = ImGui::SliderInt(tr.speed_label, &v, 10, 1600, "%d%%", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::TempInputIsActive(id)) typed = v;                  /* still typing: hold the value */
    else if (typing || moved) { if (v != cur) hfr_ui_set(UI_GAME_SPEED, v); }
    help(tr.speed_tip);
    /* the presets, one click each */
    for (int i = 0; i < HFR_SPEED_PRESET_COUNT; ++i) {
        int p = hfr_speed_presets[i];
        char name[16]; snprintf(name, sizeof name, "%d%%", p);
        if (i) ImGui::SameLine(0.0f, 4.0f);
        if (p == cur) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        if (ImGui::SmallButton(name)) hfr_ui_set(UI_GAME_SPEED, p);
        if (p == cur) ImGui::PopStyleColor();
    }
    char a[40], b[40], c[40], label[192];
    snprintf(label, sizeof label, tr.speed_keys_fmt,
             key_name(hfr_ui_get(UI_SPEED_KEY_SLOWER), a, sizeof a),
             key_name(hfr_ui_get(UI_SPEED_KEY_FASTER), b, sizeof b),
             key_name(hfr_ui_get(UI_SPEED_KEY_RESET), c, sizeof c));
    toggle(label, UI_SPEED_KEYS);
    help(tr.speed_keys_tip);
}

/* A small note in a corner while the game is not at normal speed, so it is never forgotten. */
void draw_speed_note(void) {
    const UiStrings& tr = ui_tr();
    int cur = hfr_ui_get(UI_GAME_SPEED);
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 8.0f * io.FontGlobalScale, 8.0f * io.FontGlobalScale),
                            ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.55f);
    if (ImGui::Begin("##hfr_speed", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs))
        ImGui::Text(tr.speed_badge_fmt, cur);
    ImGui::End();
}

void draw_timing_section(void) {
    const UiStrings& tr = ui_tr();
    draw_speed_controls();
    ImGui::Separator();
    if (!hfr_ui_simulation_patched()) {
        ImGui::TextDisabled("%s", tr.sim_unpatched_1);
        ImGui::TextDisabled("%s", tr.sim_unpatched_2);
        if (tr.sim_unpatched_3[0]) ImGui::TextDisabled("%s", tr.sim_unpatched_3);
        ImGui::Separator();
        ImGui::BeginDisabled(true);
    }
    bool locked = hfr_ui_simulation_locked() != 0;
    if (locked) {
        ImGui::TextDisabled("%s", tr.sim_locked_1);
        ImGui::TextDisabled("%s", tr.sim_locked_2);
    }
    ImGui::BeginDisabled(locked);

    static const int rates[] = { 0, 60, 120, 144, 165, 240, 360, 480 };
    const char* rate_names[] = { tr.rate_auto, "60", "120", "144", "165", "240", "360", "480" };
    int fps = hfr_ui_get(UI_FPS), index = -1;
    for (int i = 0; i < IM_ARRAYSIZE(rates); ++i) if (rates[i] == fps) index = i;
    char current[48];
    if (index < 0) snprintf(current, sizeof current, tr.rate_custom_fmt, fps);
    if (ImGui::BeginCombo(hfr_ui_get(UI_FIXED_LOGIC) ? tr.rate_present_label : tr.rate_tick_label,
                          index < 0 ? current : rate_names[index])) {
        for (int i = 0; i < IM_ARRAYSIZE(rates); ++i)
            if (ImGui::Selectable(rate_names[i], i == index)) hfr_ui_set(UI_FPS, rates[i]);
        ImGui::EndCombo();
    }
    if (hfr_ui_get(UI_FIXED_LOGIC)) {
        bool subtick = hfr_ui_get(UI_SUBTICK_INPUT) != 0;
        help(tr.rate_present_tip);
        char rates_line[128];
        hfr_ui_rate_info(rates_line, sizeof rates_line);
        ImGui::TextUnformatted(rates_line);
        ImGui::TextWrapped("%s", tr.fps_readout_note);
        ImGui::Spacing();
        if (hfr_ui_get(UI_SUBTICK_AVAILABLE)) {
            toggle(tr.fixed_subtick_label, UI_SUBTICK_INPUT);
            ImGui::TextWrapped("%s", tr.fixed_subtick_desc);
            ImGui::TextWrapped("%s", hfr_ui_get(UI_REPLAY_SAFE) ? tr.fixed_subtick_safe : tr.fixed_subtick_unsafe);
            ImGui::Spacing();
        }
        if (hfr_ui_get(UI_SUBSTEP_AVAILABLE)) {
            toggle(hfr_ui_get(UI_REPLAY_SAFE) ? tr.fixed_substep_safe_l : tr.fixed_substep_exp_l, UI_SUBSTEP);
            ImGui::TextWrapped("%s", tr.fixed_substep_desc);
            ImGui::TextWrapped("%s", hfr_ui_get(UI_REPLAY_SAFE) ? tr.fixed_substep_safe : tr.fixed_substep_unsafe);
            ImGui::Spacing();
        }
        if (hfr_ui_get(UI_PREDICT_AVAILABLE)) {
            ImGui::BeginDisabled(!hfr_ui_get(UI_ENEMY_INTERP) && !subtick);
            toggle(tr.predict_label, UI_PREDICT);
            ImGui::EndDisabled();
            ImGui::TextWrapped("%s", tr.predict_desc);
            ImGui::Spacing();
        }
        ImGui::BeginDisabled(subtick);
        toggle(tr.fixed_interp_label, UI_ENEMY_INTERP);
        ImGui::EndDisabled();
        ImGui::TextWrapped("%s", subtick ? tr.fixed_interp_subtick : tr.fixed_interp_desc);
        ImGui::EndDisabled();
        if (!hfr_ui_simulation_patched()) ImGui::EndDisabled();
        return;
    }
    help(tr.rate_tick_tip);

    bool can_substep = hfr_ui_get(UI_SUBSTEP_AVAILABLE) != 0;
    ImGui::BeginDisabled(!can_substep);
    toggle(tr.substep_label, UI_SUBSTEP);
    ImGui::EndDisabled();
    help(can_substep ? tr.substep_tip_ok : tr.substep_tip_na);
    bool can_subtick = hfr_ui_get(UI_SUBTICK_AVAILABLE) != 0;
    ImGui::BeginDisabled(!can_subtick);
    toggle(tr.subtick_label, UI_SUBTICK_INPUT);
    ImGui::EndDisabled();
    help(can_subtick ? tr.subtick_tip_ok : tr.subtick_tip_na);
    toggle(tr.interp_label, UI_ENEMY_INTERP);
    help(tr.interp_tip);

    if (ImGui::TreeNode(tr.subsystems_tree)) {
        ImGui::TextDisabled("%s", tr.subsystems_note);
        int n = hfr_ui_system_count();
        for (int i = 0; i < n; ++i) {
            bool v = hfr_ui_system_get(i) != 0;
            const char* sname = lookup_zh(hfr_ui_system_name(i), SUBSYSTEM_ZH, IM_ARRAYSIZE(SUBSYSTEM_ZH));
            ImGui::PushID(i);
            if (ImGui::Checkbox(sname, &v)) hfr_ui_system_set(i, v);
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    ImGui::EndDisabled();
    if (!hfr_ui_simulation_patched()) ImGui::EndDisabled();
}

void draw_presentation_section(void) {
    const UiStrings& tr = ui_tr();
    bool vsync = hfr_ui_get(UI_VSYNC) != 0;
    if (ImGui::Checkbox(tr.vsync_label, &vsync)) hfr_ui_set(UI_VSYNC, vsync);
    help(tr.vsync_tip);

    if (!hfr_ui_get(UI_VIDEO_AVAILABLE)) {
        ImGui::TextWrapped("%s", tr.d3d11_present_note);
        return;
    }
    int latency = hfr_ui_get(UI_MAX_FRAME_LATENCY);
    if (ImGui::SliderInt(tr.latency_label, &latency, 0, 3, "%d")) hfr_ui_set(UI_MAX_FRAME_LATENCY, latency);
    ImGui::SameLine();
    ImGui::TextDisabled("%s", latency == 0 ? tr.latency_default : tr.latency_frames);
    help(tr.latency_tip);

    ImGui::Spacing();
    ImGui::TextDisabled(tr.d3d9ex_fmt, hfr_ui_get(UI_D3D9EX) ? tr.in_use : tr.not_in_use);
    ImGui::TextDisabled(tr.present_path_fmt, hfr_ui_present_path());
    ImGui::TextDisabled("%s", tr.restart_only_note);
}

void draw_diagnostics_section(void) {
    const UiStrings& tr = ui_tr();
    toggle(tr.debug_label, UI_DEBUG);
    help(tr.debug_tip);
    int key = hfr_ui_menu_key();
    ImGui::TextDisabled(tr.menu_key_fmt, key, key == VK_F11 ? " (F11)" : "");
    ImGui::TextDisabled("%s", tr.menu_key_ini_note);
}

void draw_window(void) {
    const UiStrings& tr = ui_tr();
    ImGuiIO& io = ImGui::GetIO();
    float k = io.FontGlobalScale;
    bool display_changed = io.DisplaySize.x != g_last_display.x || io.DisplaySize.y != g_last_display.y;
    g_last_display = io.DisplaySize;
    /* A fixed, resizable window rather than one that fits its contents: with a tab bar,
       auto-fitting would change the window's size every time you changed tab. Opening it
       always centres it, so it is always somewhere visible, and it stays draggable after. */
    if (g_place_next) {
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
                                ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        float base_w = g_frame_zh ? 660.0f : 620.0f;
        float base_h = g_frame_zh ? 460.0f : 420.0f;
        ImGui::SetNextWindowSize(ImVec2(base_w * k, base_h * k), ImGuiCond_FirstUseEver);
        g_place_next = false;
    }
    float min_w = 400.0f * k, min_h = 240.0f * k;
    if (io.DisplaySize.x > 0.0f && min_w > io.DisplaySize.x) min_w = io.DisplaySize.x;
    if (io.DisplaySize.y > 0.0f && min_h > io.DisplaySize.y) min_h = io.DisplaySize.y;
    ImGui::SetNextWindowSizeConstraints(ImVec2(min_w, min_h), io.DisplaySize);
    /* No close button: the menu key is the only way in and out, so the menu can never be
       left in a state where that key looks like it has stopped working. */
    /* The title carries the version so a screenshot identifies the build; "###hfr" keeps the
       window's identity stable across releases, so a version bump does not reset its
       position and size. */
    if (ImGui::Begin(tr.win_title, nullptr, ImGuiWindowFlags_NoCollapse)) {
        /* ImGui's own clamping only keeps a window's title bar on screen, which still leaves
           almost all of it outside a viewport that has just shrunk a long way. Put the whole
           window back inside. */
        if (display_changed) {
            ImVec2 pos = ImGui::GetWindowPos(), size = ImGui::GetWindowSize(), want = pos;
            if (want.x + size.x > io.DisplaySize.x) want.x = io.DisplaySize.x - size.x;
            if (want.y + size.y > io.DisplaySize.y) want.y = io.DisplaySize.y - size.y;
            if (want.x < 0.0f) want.x = 0.0f;
            if (want.y < 0.0f) want.y = 0.0f;
            if (want.x != pos.x || want.y != pos.y) ImGui::SetWindowPos(want);
        }
        char line[256];
        hfr_ui_status(line, sizeof line);
        ImGui::TextUnformatted(line);
        hfr_ui_scale_info(line, sizeof line);
        ImGui::TextDisabled("%s", line);

        /* The tabs scroll inside the window; the save row stays pinned to the bottom. */
        float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
        ImGui::BeginChild("##hfr_body", ImVec2(0, -footer));
        ImGui::PushItemWidth((g_frame_zh ? 250.0f : 240.0f) * k);   /* leave the labels room instead of filling the row */
        if (ImGui::BeginTabBar("##hfr_tabs")) {
            if (ImGui::BeginTabItem(tr.tab_display)) { ImGui::Spacing(); draw_display_section();      ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem(tr.tab_timing))  { ImGui::Spacing(); draw_timing_section();       ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem(tr.tab_present)) { ImGui::Spacing(); draw_presentation_section(); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem(tr.tab_diag))    { ImGui::Spacing(); draw_diagnostics_section();  ImGui::EndTabItem(); }
            ImGui::EndTabBar();
        }
        ImGui::PopItemWidth();
        ImGui::EndChild();

        ImGui::Separator();
        if (ImGui::Button(tr.save_btn)) hfr_ui_save();
        ImGui::SameLine();
        ImGui::TextDisabled("%s", tr.save_note);
    }
    ImGui::End();
}

void check_utf8_glyphs(ImFont* font, const char* s, int* total, int* missing) {
    if (!font || !s) return;
    const char* p = s;
    const char* end = s + std::strlen(s);
    while (p < end) {
        unsigned int cp = 0;
        int len = ImTextCharFromUtf8(&cp, p, end);
        if (len <= 0) break;
        p += len;
        if (cp < 0x20 || cp == '\n' || cp == '\r' || cp == '\t') continue;
        ++(*total);
        if (!font->FindGlyphNoFallback((ImWchar)cp)) ++(*missing);
    }
}
} // namespace

/* Draws every section into whatever ImGui frame is current, with no device and no window.
   The sections live in an anonymous namespace, and they should: this is the only thing that
   reaches them, and it exists so a headless test can check what a section actually offers
   rather than only that the menu draws without crashing. `draw_display_section` shipped for
   several builds returning before the dimming controls whenever the video backend was
   absent -- which is exactly the case where dimming is the only thing it has left to offer. */
extern "C" void hfr_menu_draw_sections_for_test(void) {
    g_frame_zh = hfr_ui_get(UI_EFFECTIVE_ZH) != 0;
    draw_display_section();
    draw_timing_section();
    draw_presentation_section();
    draw_diagnostics_section();
}

/* Verifies that every UTF-8 glyph across all Simplified Chinese UI tables is present in the
   loaded CJK ImFont without falling back to '?'. Used by test_menu.c and test_menu_logic.cpp. */
extern "C" int hfr_menu_verify_zh_glyphs_for_test(int* out_total, int* out_missing) {
    int total = 0, missing = 0;
    if (!g_font_zh && !g_font_zh_tried) load_zh_font();
    if (!g_font_zh) {
        if (out_total) *out_total = 0;
        if (out_missing) *out_missing = -1;
        return 0;
    }
    for (size_t i = 0; i < IM_ARRAYSIZE(ZH_CATALOG); ++i) check_utf8_glyphs(g_font_zh, ZH_CATALOG[i], &total, &missing);
    for (size_t i = 0; i < IM_ARRAYSIZE(DIM_SPECIAL_ZH); ++i) check_utf8_glyphs(g_font_zh, DIM_SPECIAL_ZH[i].zh, &total, &missing);
    for (size_t i = 0; i < IM_ARRAYSIZE(TOGGLE_LABEL_ZH); ++i) check_utf8_glyphs(g_font_zh, TOGGLE_LABEL_ZH[i].zh, &total, &missing);
    for (size_t i = 0; i < IM_ARRAYSIZE(TOGGLE_TIP_ZH); ++i) check_utf8_glyphs(g_font_zh, TOGGLE_TIP_ZH[i].zh, &total, &missing);
    for (size_t i = 0; i < IM_ARRAYSIZE(SUBSYSTEM_ZH); ++i) check_utf8_glyphs(g_font_zh, SUBSYSTEM_ZH[i].zh, &total, &missing);
    check_utf8_glyphs(g_font_zh, EXTRA_ZH_GLYPHS, &total, &missing);
    if (out_total) *out_total = total;
    if (out_missing) *out_missing = missing;
    return total > 200 && missing == 0;
}

extern "C" void hfr_menu_render(void* dev, int width, int height) {
    bool speed_note = hfr_ui_get(UI_GAME_SPEED) != 100;
    if (!g_ready || g_menu_failed || (!g_visible && g_hint_frames <= 0 && !speed_note)) return;
    /* Load CJK font and rebuild atlas BEFORE NewFrame/renderer_create when Chinese becomes active. */
    bool want_zh = hfr_ui_get(UI_EFFECTIVE_ZH) != 0;
    if (want_zh && !g_font_zh && !g_font_zh_tried) {
        if (g_objects) { hfr_menu_renderer_invalidate(); g_objects = false; }
        load_zh_font();
    }
    {
        ImGuiIO& io_pre = ImGui::GetIO();
        g_frame_zh = want_zh && (g_font_zh != nullptr);
        io_pre.FontDefault = g_frame_zh ? g_font_zh : (g_font_en ? g_font_en : io_pre.FontDefault);
    }
    if (!g_objects) {
        if (!hfr_menu_renderer_create()) {
            static bool told = false;
            if (!told) { told = true; hfr_ui_report("menu: the overlay's device objects could not be built; it cannot draw"); }
            return;
        }
        g_objects = true;
    }
    if (width != g_last_width || height != g_last_height) {
        /* A window that just shrank -- from the Window size control, say -- would otherwise
           leave the menu hanging off its edge until the next open. */
        if (g_last_height) g_place_next = true;
        g_last_width = width; g_last_height = height; style_for((float)height);
    }
    hfr_menu_renderer_new_frame();
    ImGui_ImplWin32_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    const float cw = io.DisplaySize.x, ch = io.DisplaySize.y;
    io.DisplaySize = ImVec2((float)width, (float)height);   /* the swap chain, not the game */
    if (cw > 0.0f && ch > 0.0f && width > 0 && height > 0) {
        const float sx = (float)width / cw, sy = (float)height / ch;
        bool had_mouse_event = false;
        ImGuiContext& g = *GImGui;
        for (int i = 0; i < g.InputEventsQueue.Size; ++i) {
            ImGuiInputEvent& ev = g.InputEventsQueue[i];
            if (ev.Type == ImGuiInputEventType_MousePos) {
                had_mouse_event = true;
                if ((sx != 1.0f || sy != 1.0f) &&
                    ev.MousePos.PosX > -FLT_MAX && ev.MousePos.PosY > -FLT_MAX) {
                    ev.MousePos.PosX *= sx;
                    ev.MousePos.PosY *= sy;
                }
            }
        }
        if (!had_mouse_event && (sx != g_last_mouse_sx || sy != g_last_mouse_sy) &&
            io.MousePos.x > -FLT_MAX && io.MousePos.y > -FLT_MAX) {
            io.MousePos.x *= sx / g_last_mouse_sx;
            io.MousePos.y *= sy / g_last_mouse_sy;
        }
        g_last_mouse_sx = sx;
        g_last_mouse_sy = sy;
    }
    io.MouseDrawCursor = g_visible && hfr_ui_get(UI_SOFTWARE_CURSOR);
    ImGui::NewFrame();
    if (g_visible) draw_window();
    else if (g_hint_frames > 0) { draw_hint(); --g_hint_frames; }
    if (speed_note) draw_speed_note();
    ImGui::EndFrame();
    { ImGuiContext& g = *GImGui; g_typing = g_visible && g.ActiveId != 0 && g.InputTextState.ID == g.ActiveId; }
    ImGui::Render();
    if (!g_menu_failed) hfr_menu_renderer_draw(ImGui::GetDrawData());
    (void)dev;
}
