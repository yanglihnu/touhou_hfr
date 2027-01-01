/* TH07 1.00b: keep the native 60 Hz Chain and replay format, and smooth the
 * extra presentations through the D3D8 bridge. See docs/games/TH07_DEVNOTES.md. */
#include "../backends/fixed_quad.h"

#define TH07_WINDOW     ((uint8_t*)0x575c20)
#define TH07_CHAIN      ((void*)0x626218)
#define TH07_SOUND      ((void*)0x4ba0d8)
#define TH07_STAGE      ((uint8_t*)0x1347b00)
#define TH07_VIEWPORT   ((D3DVIEWPORT9*)0x575a18)
#define TH07_PLAYER     ((const uint8_t*)0x4bdad8)
#define TH07_ANM        (*(void**)0x4b9e44)
#define TH07_REPLAY     (*(const uint8_t* const*)0x4b9e48)

#define TH07_RENDER     0x4346e0
#define TH07_CALC_CHAIN 0x42fd60
#define TH07_DRAW_CHAIN 0x42fe20
#define TH07_AUDIO      0x44c9c0
#define TH07_PUSH_QUAD  0x44f690
#define TH07_FLUSH      0x44f5c0
#define TH07_STAGE_FIRST 0x4069d0
#define TH07_STAGE_LAST  0x406de0
#define TH07_SNAPSHOT   0x4395fb
#define TH07_POLL_INPUT 0x430b50
#define TH07_FOCUS_EFFECT_UPDATE 0x41abe0
#define TH07_EFFECTS    ((uintptr_t)0x12fe26c)
#define TH07_BULLETS    ((const uint8_t*)0x62f958 + 16 * 0xb8c)

#define TH07_STAGE_DATA   (*(const void* const*)(TH07_STAGE + 0x49c))
#define TH07_STAGE_FRAME  (*(const int*)(TH07_STAGE + 0x4c4))
#define TH07_STAGE_NUMBER (*(const unsigned*)(TH07_STAGE + 0x4c8))
#define TH07_STAGE_SCROLL ((float*)(TH07_STAGE + 0x4cc))
#define TH07_CLEAR_BG     (*(uint32_t*)(TH07_STAGE + 0x51c))
#define TH07_STAGE_TINT   (*(uint32_t*)(TH07_STAGE + 0x52ac))
#define TH07_STAGE_DARK   (*(uint32_t*)(TH07_STAGE + 0x52b0))

enum {
    TH07_ANM_SIZE = 0x24c,
    TH07_ANM_AGE = 0x38,
    TH07_ANM_SCRIPT = 0x1dc,
    TH07_ANM_CURRENT_TEXTURE = 0x2e4cc,
    TH07_EFFECT_SIZE = 0x2d8,
    TH07_EFFECT_COUNT = 408,
    TH07_BULLET_SIZE = 0xd68,
    TH07_BULLET_COUNT = 1024,
    TH07_WORLD_FIRST = 3,
    TH07_WORLD_LAST = 10,
    TH07_HISTORY_COUNT = 8192
};

typedef int (__attribute__((fastcall)) *Th07ChainCallback)(void*);
struct Th07DrawNode {
    int16_t priority;
    uint16_t flags;
    Th07ChainCallback callback;
};
struct Th07Vertex {
    float position[3], rhw;
    uint32_t color;
    float u, v;
};
_Static_assert(sizeof(struct Th07Vertex) == 0x1c, "TH07 textured vertex stride");
#define TH07_QUAD_VERTICES ((struct Th07Vertex*)0x4b9fa8)

static struct FixedQuadHistory* th07_history;
static uint64_t th07_frame;
static int th07_draw_priority = -1, th07_drawing_background;
static uint8_t* th07_stage_backup;
static size_t th07_stage_backup_size;
static D3DVIEWPORT9 th07_viewport_before_draw;
static float th07_alpha, th07_player_delta[2];
static float th07_last_player[2], th07_player_step[2];
static int th07_smooth_playfield;
static unsigned th07_smoothed, th07_moved_cameras, th07_draws;
static FILE* th07_trace_file;

static int th07_replay_playing(void) {
    const uint8_t* replay = TH07_REPLAY;
    return replay && *(const int*)(replay + 0x44) == 1;
}

static int th07_playfield_running(void) {
    return TH07_STAGE_DATA && (*(const uint32_t*)0x62f648 & 4) && !*(const uint8_t*)0x62627c;
}

/* Stage geometry uses the same camera for projection, culling and fog.
   Give the entire background callback one interpolated pose on extra draws. */
struct Th07View {
    float scroll[3];
    float camera[16];    /* eye, look-at direction, up, normalized direction, right, FOV */
};
enum { TH07_CAMERA_DIRECTION = 9, TH07_CAMERA_RIGHT = 12, TH07_CAMERA_FOV = 15 };
static struct Th07View th07_view_previous, th07_view_current;
static int th07_view_valid;

static void th07_read_view(struct Th07View* view) {
    memcpy(view->scroll, TH07_STAGE_SCROLL, sizeof view->scroll);
    memcpy(view->camera, TH07_STAGE + 0x51f8, sizeof view->camera);
}

static void th07_write_view(const struct Th07View* view) {
    memcpy(TH07_STAGE_SCROLL, view->scroll, sizeof view->scroll);
    memcpy(TH07_STAGE + 0x51f8, view->camera, sizeof view->camera);
}

static void th07_capture_view(int continuous) {
    th07_view_previous = th07_view_current;
    th07_read_view(&th07_view_current);
    th07_view_valid = 0;
    if (!continuous) return;
    for (int i = 0; i < 3; ++i)
        if (!(fabsf(th07_view_current.scroll[i] - th07_view_previous.scroll[i]) <= 64.0f)) return;
    for (int i = 0; i < TH07_CAMERA_RIGHT; ++i) {
        float limit = i < 3 ? 64.0f : 0.35f;
        if (!(fabsf(th07_view_current.camera[i] - th07_view_previous.camera[i]) <= limit)) return;
    }
    if (!(fabsf(th07_view_current.camera[TH07_CAMERA_FOV] -
                th07_view_previous.camera[TH07_CAMERA_FOV]) <= 0.08f)) return;
    th07_view_valid = 1;
}

static int th07_place_view(struct Th07View* stock) {
    if (!th07_view_valid || !cfg.enemy_interp || (g_refresh <= 60 && g_speed_pct >= 100) ||
        !th07_playfield_running()) return 0;

    th07_read_view(stock);
    if (memcmp(stock, &th07_view_current, sizeof *stock) ||
        !memcmp(stock, &th07_view_previous, sizeof *stock)) return 0;

    /* Match the 2D sprite timeline (`th07_alpha` + `cfg.predict`) on every slot,
       including the native draw slot, so 3D stage geometry stays phase-locked with
       playfield sprites and advances uniformly at non-60-multiple rates. */
    float scale = cfg.predict ? th07_alpha : th07_alpha - 1.0f;
    if (scale == 0.0f) return 0;
    struct Th07View view = *stock;
    for (int i = 0; i < 3; ++i)
        view.scroll[i] += scale * (stock->scroll[i] - th07_view_previous.scroll[i]);
    for (int i = 0; i < TH07_CAMERA_RIGHT; ++i)
        view.camera[i] += scale * (stock->camera[i] - th07_view_previous.camera[i]);
    view.camera[TH07_CAMERA_FOV] += scale *
        (stock->camera[TH07_CAMERA_FOV] - th07_view_previous.camera[TH07_CAMERA_FOV]);

    /* Re-derive unit direction from look_dir (+0x5204) to match stock 0x406524, falling
       back to normalizing the interpolated direction (+0x521c), then recompute the
       orthogonal right vector (+0x5228 = normalize(cross(direction, up))) as at 0x4083ae. */
    float* look = view.camera + 3;
    float* direction = view.camera + TH07_CAMERA_DIRECTION;
    float look_len = sqrtf(look[0] * look[0] + look[1] * look[1] + look[2] * look[2]);
    if (look_len > 1e-6f) {
        for (int i = 0; i < 3; ++i) direction[i] = look[i] / look_len;
    } else {
        float length = sqrtf(direction[0] * direction[0] + direction[1] * direction[1] +
                             direction[2] * direction[2]);
        if (!(length > 1e-6f)) return 0;
        for (int i = 0; i < 3; ++i) direction[i] /= length;
    }
    const float* up = view.camera + 6;
    float right[3] = {
        direction[1] * up[2] - direction[2] * up[1],
        direction[2] * up[0] - direction[0] * up[2],
        direction[0] * up[1] - direction[1] * up[0],
    };
    float rlen = sqrtf(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
    if (rlen > 1e-6f) {
        for (int i = 0; i < 3; ++i) view.camera[TH07_CAMERA_RIGHT + i] = right[i] / rlen;
    }
    th07_write_view(&view);
    ++th07_moved_cameras;
    return 1;
}

/* The native draw precedes its update. Sample the start of the
   presentation slot so motion stays evenly spaced at rates such as 160 Hz. */
static float th07_motion_fraction(void) {
    double step = (double)g_logic_rate * g_speed_pct / (100.0 * g_refresh);
    double phase = schedule_fraction() - step + !g_skip_update;
    if (phase <= 0.0) return 0.0f;
    return phase < 1.0 ? (float)phase : 1.0f;
}

static int th07_live_bullet_quad(const uint8_t* vm) {
    uintptr_t byte = (uintptr_t)vm - (uintptr_t)TH07_BULLETS;
    return byte < TH07_BULLET_COUNT * TH07_BULLET_SIZE && byte % TH07_BULLET_SIZE == 0;
}

static int th07_player_quad(const uint8_t* vm) {
    if ((uintptr_t)vm - (uintptr_t)TH07_PLAYER < 4 * TH07_ANM_SIZE) return 1;
    /* The focus marker is the effect whose update copies g_Player.pos. Check
       the live effect and its callback, since its pool slot can be reused. */
    uintptr_t byte = (uintptr_t)vm - TH07_EFFECTS;
    return byte < TH07_EFFECT_COUNT * TH07_EFFECT_SIZE && byte % TH07_EFFECT_SIZE == 0 &&
           vm[0x2cc] && *(const uintptr_t*)(vm + 0x2c8) == TH07_FOCUS_EFFECT_UPDATE;
}

/* Both of the native 2D draw paths supply full-precision vertices here.
   Apply the same half-pixel alignment to our sprites, before native clipping. */
static int __attribute__((fastcall, force_align_arg_pointer)) th07_subpixel_quad(const uint8_t* vm) {
    if (!th07_smooth_playfield || th07_drawing_background ||
        (!th07_player_quad(vm) && !th07_live_bullet_quad(vm))) return 0;
    for (int i = 0; i < 4; ++i) {
        TH07_QUAD_VERTICES[i].position[0] -= 0.5f;
        TH07_QUAD_VERTICES[i].position[1] -= 0.5f;
    }
    return 1;
}

static void th07_capture_player(int continuous) {
    const float* pos = (const float*)(TH07_PLAYER + 0x930);
    float dx = pos[0] - th07_last_player[0], dy = pos[1] - th07_last_player[1];
    int moving = continuous && dx * dx + dy * dy < 64.0f * 64.0f;
    th07_player_step[0] = moving ? dx : 0.0f;
    th07_player_step[1] = moving ? dy : 0.0f;
    memcpy(th07_last_player, pos, sizeof th07_last_player);
}

/* Player, options and focus marker share this draw-only translation. Use
   native positions for playback and the held controls for live prediction. */
static void th07_sample_player(void) {
    if (!th07_smooth_playfield) return;
    unsigned state = TH07_PLAYER[0x2408];
    int predict = cfg.predict && state != 1 && state != 2;
    float fraction = predict ? th07_alpha : th07_alpha - 1.0f;
    for (int i = 0; i < 2; ++i) th07_player_delta[i] = th07_player_step[i] * fraction;
    if (!predict || th07_replay_playing()) return;

    const uint8_t* shot = *(const uint8_t* const*)(TH07_PLAYER + 0xb7e70);
    if (!shot) return;
    unsigned input = ((uint16_t (__cdecl*)(void))TH07_POLL_INPUT)();
    int x = (input & 0x80) ? 1 : (input & 0x40) ? -1 : 0;
    int y = (input & 0x10) ? -1 : (input & 0x20) ? 1 : 0;
    unsigned speed_offset = 0x24 + (x && y ? 8 : 0) + (input & 4 ? 4 : 0);
    float speed = *(const float*)(shot + speed_offset) * *(const float*)0x575ac8 * th07_alpha;
    const float* multiplier = (const float*)(TH07_PLAYER + 0x23f0);
    const float* pos = (const float*)(TH07_PLAYER + 0x930);
    const float* bounds = (const float*)0x62f874;
    float step[2] = { x * speed * multiplier[0], y * speed * multiplier[1] };
    for (int i = 0; i < 2; ++i) {
        float next = pos[i] + step[i];
        if (next < bounds[i]) next = bounds[i];
        if (next > bounds[i] + bounds[i + 2]) next = bounds[i] + bounds[i + 2];
        th07_player_delta[i] = next - pos[i];
    }
}

static int th07_translate_quad(struct Th07Vertex quad[4], float x, float y) {
    if (x == 0.0f && y == 0.0f) return 0;
    for (int i = 0; i < 4; ++i) {
        quad[i].position[0] += x;
        quad[i].position[1] += y;
    }
    return 1;
}

static struct FixedQuadHistory* th07_quad_slot(uintptr_t key) {
    size_t first = ((key >> 2) * 2654435761u) & (TH07_HISTORY_COUNT - 1);
    struct FixedQuadHistory* free_slot = NULL;
    for (size_t i = 0; i < 16; ++i) {
        struct FixedQuadHistory* h = &th07_history[(first + i) & (TH07_HISTORY_COUNT - 1)];
        if (h->key == key) return h;
        if (!free_slot && (!h->key || h->tick + 2 < th07_frame)) free_slot = h;
    }
    return free_slot;
}

static int th07_dim_class(uintptr_t vm) {
    if (vm >= 0x575c70 && vm < 0x575c70 + 714108) return DIM_ITEMS;
    if (vm >= 0x12fe250 && vm < 0x12fe250 + 300712) return DIM_EFFECTS;
    uintptr_t shots = (uintptr_t)TH07_PLAYER + 0x2444;
    if (vm >= shots && vm < shots + 96 * 0x364) return DIM_PLAYER_SHOTS;
    return DIM_NONE;
}

static int __attribute__((fastcall, force_align_arg_pointer))
th07_quad(void* manager, const uint8_t* vm, const struct Th07Vertex* vertices) {
    uintptr_t key = (uintptr_t)vm;
    int dim = th07_dim_class(key);
    int fade = dim == DIM_NONE ? 0 : cfg.dim[dim];
    int field = TH07_STAGE_DATA && th07_draw_priority >= TH07_WORLD_FIRST &&
                th07_draw_priority <= TH07_WORLD_LAST;
    int smoothing = !th07_drawing_background && cfg.enemy_interp && (g_refresh > 60 || g_speed_pct < 100) &&
                    (!field || th07_smooth_playfield);
    if (!smoothing && !fade)
        return call_this1(TH07_PUSH_QUAD, manager, (void*)vertices);

    /* PushSprite copies the quad into its buffer. Give it a temporary quad;
       the VM and the engine's scratch vertices stay exactly as built. */
    struct Th07Vertex quad[4];
    memcpy(quad, vertices, sizeof quad);
    int moved = 0;
    if (smoothing && th07_smooth_playfield && th07_player_quad(vm)) {
        moved = th07_translate_quad(quad, th07_player_delta[0], th07_player_delta[1]);
    } else if (smoothing && th07_history) {
        struct FixedQuadHistory* history = th07_quad_slot(key);
        float pose[4][3], out[4][3];
        for (int i = 0; i < 4; ++i) memcpy(pose[i], vertices[i].position, sizeof pose[i]);
        uintptr_t script = *(const uintptr_t*)(vm + TH07_ANM_SCRIPT);
        int age = *(const int*)(vm + TH07_ANM_AGE);
        int predict = field && cfg.predict;
        if (history && fixed_quad_sample(history, key, script, th07_frame, age, pose)) {
            if (th07_live_bullet_quad(vm)) {
                /* A live bullet moves as a rigid sprite. Blending or
                   extrapolating its four corners can change its visible size. */
                float dx = 0.0f, dy = 0.0f;
                for (int i = 0; i < 4; ++i) {
                    dx += history->current[i][0] - history->previous[i][0];
                    dy += history->current[i][1] - history->previous[i][1];
                }
                float fraction = 0.25f * (predict ? th07_alpha : th07_alpha - 1.0f);
                moved = th07_translate_quad(quad, dx * fraction, dy * fraction);
            } else {
                fixed_quad_shape(history, th07_alpha, predict, out);
                moved = memcmp(out, pose, sizeof pose) != 0;
                if (moved) for (int i = 0; i < 4; ++i) memcpy(quad[i].position, out[i], sizeof out[i]);
            }
        }
    }
    if (fade > 0) {
        unsigned keep = 100u - (unsigned)(fade > 100 ? 100 : fade);
        for (int i = 0; i < 4; ++i) {
            uint32_t color = quad[i].color;
            quad[i].color = (color & 0xffffffu) | ((((color >> 24) * keep) / 100) << 24);
        }
    }
    th07_smoothed += moved;
    return call_this1(TH07_PUSH_QUAD, manager, moved || fade > 0 ? quad : (void*)vertices);
}

static int __attribute__((fastcall, force_align_arg_pointer))
th07_draw_node(void* arg, const struct Th07DrawNode* node) {
    int previous = th07_draw_priority, previous_background = th07_drawing_background;
    th07_draw_priority = node->priority;
    Th07ChainCallback callback = node->callback;
    uintptr_t address = (uintptr_t)callback;
    th07_drawing_background = address == TH07_STAGE_FIRST || address == TH07_STAGE_LAST;
    struct Th07View stock;
    int placed = th07_drawing_background && th07_place_view(&stock);
    int result = callback(arg);
    if (placed) th07_write_view(&stock);
    if (address == TH07_STAGE_LAST && cfg.dim[DIM_BACKGROUND] > 0) {
        call_this0(TH07_FLUSH, TH07_ANM);
        dim_background_rect(32, 16, 384, 448);
    }
    th07_draw_priority = previous;
    th07_drawing_background = previous_background;
    return result;
}

static int __attribute__((fastcall, force_align_arg_pointer)) th07_draw(void* chain) {
    th07_alpha = th07_motion_fraction();
    th07_smooth_playfield = cfg.enemy_interp && (g_refresh > 60 || g_speed_pct < 100) && th07_playfield_running();
    th07_sample_player();
    th07_viewport_before_draw = *TH07_VIEWPORT;
    /* Stage::RenderObjects stores screen-space positions and scales back
       into its VMs. Each extra draw starts from the same simulation pose. */
    uint8_t* stage_vms = NULL;
    size_t vm_bytes = 0;
    if (g_skip_update && TH07_STAGE_DATA) {
        stage_vms = *(uint8_t**)TH07_STAGE;
        size_t count = *(const unsigned*)(TH07_STAGE + 0x4a0);
        if (stage_vms && count) {
            if (count > SIZE_MAX / TH07_ANM_SIZE) return 1;
            vm_bytes = count * TH07_ANM_SIZE;
            if (vm_bytes > th07_stage_backup_size) {
                uint8_t* backup = realloc(th07_stage_backup, vm_bytes);
                if (!backup) {
                    static int warned;
                    if (!warned) {
                        warned = 1;
                        LOG("TH07: could not save the stage VMs for an extra draw");
                    }
                    return 1;
                }
                th07_stage_backup = backup;
                th07_stage_backup_size = vm_bytes;
            }
            memcpy(th07_stage_backup, stage_vms, vm_bytes);
        }
    }
    uint32_t clear = TH07_CLEAR_BG, tint = TH07_STAGE_TINT, dark = TH07_STAGE_DARK;
    int result = call_this0(TH07_DRAW_CHAIN, chain);
    if (g_skip_update) {
        if (vm_bytes) memcpy(stage_vms, th07_stage_backup, vm_bytes);
        /* The stage callbacks consume these draw latches once per game frame. */
        TH07_CLEAR_BG = clear;
        TH07_STAGE_TINT = tint;
        TH07_STAGE_DARK = dark;
    }
    ++th07_draws;
    return result;
}

static uint32_t th07_hash_bytes(uint32_t hash, const void* data, size_t n) {
    const uint8_t* bytes = data;
    for (size_t i = 0; i < n; ++i) hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

static uint32_t th07_entity_trace(void) {
    const uint8_t* bullets = TH07_BULLETS;
    const uint8_t* lasers = bullets + (TH07_BULLET_COUNT + 1) * TH07_BULLET_SIZE;
    const uint8_t* items = (const uint8_t*)0x575c70;
    uint32_t hash = 2166136261u;
    for (uint32_t i = 0; i < TH07_BULLET_COUNT; ++i) {
        const uint8_t* bullet = bullets + i * TH07_BULLET_SIZE;
        if (!*(const uint16_t*)(bullet + 0xbfc)) continue;
        hash = th07_hash_bytes(hash, &i, sizeof i);
        hash = th07_hash_bytes(hash, bullet + 0xb8c, 6 * sizeof(float));
        hash = th07_hash_bytes(hash, bullet + 0xbfc, 6);
    }
    for (uint32_t i = 0; i < 64; ++i) {
        const uint8_t* laser = lasers + i * 0x4ec;
        if (!*(const uint32_t*)(laser + 0x4d4)) continue;
        hash = th07_hash_bytes(hash, &i, sizeof i);
        hash = th07_hash_bytes(hash, laser + 0x498, 10 * sizeof(float));
        hash = th07_hash_bytes(hash, laser + 0x4e0, 10);
    }
    for (uint32_t i = 0; i < 1100; ++i) {
        const uint8_t* item = items + i * 0x288;
        if (!item[0x27d]) continue;
        hash = th07_hash_bytes(hash, &i, sizeof i);
        hash = th07_hash_bytes(hash, item + 0x24c, 6 * sizeof(float));
        hash = th07_hash_bytes(hash, item + 0x27c, 5);
    }
    return hash;
}

static void th07_after_update(void) {
    static const void* last_stage;
    static int last_age;
    static int last_replay_frame = -1;
    const void* stage = TH07_STAGE_DATA;
    int age = TH07_STAGE_FRAME;
    int continuous = stage && stage == last_stage && age >= last_age;
    ++th07_frame;
    th07_capture_view(continuous);
    th07_capture_player(continuous && th07_playfield_running());
    if (stage && !continuous) {
        if (th07_history) memset(th07_history, 0, TH07_HISTORY_COUNT * sizeof *th07_history);
        LOG("stage %u first frame (%s): TH07, logic 60 Hz",
            TH07_STAGE_NUMBER, th07_replay_playing() ? "playback" : "recording");
        last_replay_frame = -1;
    }
    last_stage = stage;
    last_age = age;

    /* A compact fingerprint for comparing replays at different display rates. */
    const uint8_t* replay = TH07_REPLAY;
    if (!cfg.debug || !cfg.replay_trace || !stage || !replay || !th07_playfield_running()) return;
    int replay_frame = *(const int*)replay;
    if (replay_frame == last_replay_frame) return;
    last_replay_frame = replay_frame;
    if (!th07_trace_file) th07_trace_file = fopen("th07_trace.txt", "w");
    if (!th07_trace_file) return;
    const float* player = (const float*)(TH07_PLAYER + 0x930);
    fprintf(th07_trace_file, "stage=%u frame=%d age=%d rng=%04x/%u player=%.4f,%.4f state=%u entities=%08x\n",
            TH07_STAGE_NUMBER, replay_frame, age, (unsigned)*(const uint16_t*)0x49fe20,
            (unsigned)*(const uint32_t*)0x49fe24, player[0], player[1], (unsigned)TH07_PLAYER[0x2408],
            (unsigned)th07_entity_trace());
    if (!(replay_frame & 63)) fflush(th07_trace_file);
}

static int th07_calc(void* chain) {
    int result = call_this0(TH07_CALC_CHAIN, chain);
    th07_after_update();
    ++g_stat_frame_calls;
    return result;
}

static int __attribute__((fastcall, force_align_arg_pointer)) th07_update(void* chain) {
    if (!g_skip_update) return th07_calc(chain);
    /* Render resets the native viewport to the full window before RunCalcChain.
       GameManager normally selects the playfield again in that chain. With no
       update, leave the next draw the same viewport the current draw started with. */
    *TH07_VIEWPORT = th07_viewport_before_draw;
    /* Render also unbinds texture zero after drawing. Supervisor's update
       normally clears the ANM texture cache to match the device. */
    uint8_t* anm = TH07_ANM;
    if (anm) *(void**)(anm + TH07_ANM_CURRENT_TEXTURE) = NULL;
    return 1;
}

static void __attribute__((fastcall, force_align_arg_pointer)) th07_audio(void* sound) {
    if (!g_skip_update) call_this0(TH07_AUDIO, sound);
}

static int th07_update_only(void) {
    int result = th07_calc(TH07_CHAIN);
    call_this0(TH07_AUDIO, TH07_SOUND);
    return result == 0 ? 1 : result == -1 ? 2 : 0;
}

static void __attribute__((fastcall, force_align_arg_pointer))
th07_snapshot(void* supervisor, void* unused, const char* path) {
    (void)unused;
    if (g_skip_update) return;
    g_in_screenshot = 1;
    call_this1(TH07_SNAPSHOT, supervisor, (void*)path);
    g_in_screenshot = 0;
}

static int th07_frame_original(void* window) {
    /* The scheduler owns frame skipping. The native field starts at -30 and
       then gates draw/update work according to the old limiter. */
    ((uint8_t*)window)[0x10] = 0;
    int result = call_this0(TH07_RENDER, window);
    static double reported;
    double now = now_s();
    if (now - reported >= 5.0) {
        LOG("TH07: %u native ticks total, %u draws, %u smoothed quads, %u smoothed camera draws",
            (unsigned)th07_frame, th07_draws, th07_smoothed, th07_moved_cameras);
        th07_draws = th07_smoothed = th07_moved_cameras = 0;
        reported = now;
    }
    return result;
}

static int __attribute__((fastcall)) th07_frame_entry(void* window) {
    if (!*(const int*)((const uint8_t*)window + 8)) {
        g_t0 = g_next = 0;
        g_lacc = 0;
        Sleep(1);
        return 0;
    }
    return hfr_frame_ecx(window);
}

static void th07_install_presentation(void) {
    cfg.enemy_interp = GetPrivateProfileIntA("fixed60", "interpolate", 1, g_ini_path) != 0;
    cfg.predict = GetPrivateProfileIntA("fixed60", "predict", 1, g_ini_path) != 0;
    cfg.substep = cfg.subtick_input = cfg.fixed_substep = 0;
    th07_history = calloc(TH07_HISTORY_COUNT, sizeof *th07_history);
    if (!th07_history) LOG("TH07: pose history allocation failed; sprite smoothing unavailable");

    site_call(0x4341f7, th07_frame_entry);
    site_call(0x434752, th07_draw);
    site_call(0x4347df, th07_update);
    site_call(0x4347ec, th07_audio);
    site_call(0x4346bb, th07_snapshot);
    static const uint8_t nops[2] = {0x90, 0x90};
    patch_bytes(0x434718, nops, sizeof nops, site_expected(0x434718, sizeof nops));

    STUB_BEGIN();
    EJMP(0x434a18); /* bypass the native limiter, still use GameWindow::Present */
    stub_end();
    site_hook(0x434820, 7);

    STUB_BEGIN();
    ECOPY(0x42fe48, 9); /* EDX = node, ECX = argument */
    ECALL((uintptr_t)th07_draw_node);
    EJMP(0x42fe54);
    stub_end();
    site_hook(0x42fe48, 12);

    STUB_BEGIN();
    ECOPY(0x44f049, 8); /* load/test drawFlags & 1 */
    E(0x75, 0x05);
    EJMP(0x44f0bb); /* unrounded quad (e.g. rotated bullet): skip rounding and half-pixel shift */
    E(0x8b, 0x4d, 0x08); /* DrawInner's VM argument */
    ECALL((uintptr_t)th07_subpixel_quad);
    E(0x85, 0xc0, 0x74, 0x05); /* custom position applied: skip native rounding */
    EJMP(0x44f0bb);
    EJMP(0x44f053); /* not handled: run native frndint - 0.5 */
    stub_end();
    site_hook(0x44f049, 10);

    uint8_t* quad = g_p;
    E(0x8b, 0x55, 0x08); /* DrawInner's VM argument, forwarded in EDX */
    EJMP((uintptr_t)th07_quad);
    stub_end();
    site_call(0x44f56c, quad);

    /* Keep the displayed FPS, but write a 60 Hz sample into the native replay.
       The high bit of its FPS byte is reserved for the game's timing flag. */
    STUB_BEGIN();
    E(0x66, 0xc7, 0x05); E32(0x575ad8); E(0x3c, 0x00);
    EJMP(0x43927a);
    stub_end();
    site_hook(0x439274, 6);

    g_frame_hook_installed = 1;
    g_dim_available = 1;
    LOG("TH07 presentation: interpolate=%d predict=%d, native 60 Hz simulation", cfg.enemy_interp, cfg.predict);
}

static const uintptr_t th07_sprite_round_sites[4] = { 0x44f059, 0x44f067, 0x44f075, 0x44f083 };
static const struct DimRule th07_dim_rules[] = {
    {99, 99, NULL, -1, -1, -1, -1, DIM_ITEMS},
    {99, 99, NULL, -1, -1, -1, -1, DIM_EFFECTS},
    {99, 99, NULL, -1, -1, -1, -1, DIM_PLAYER_SHOTS},
};
static const struct GameProfile th07_profile = {
    .identity = &game_identities[GI_TH07],
    .d3d8 = 1,
    .install_presentation = th07_install_presentation,
    .frame_original = th07_frame_original,
    .update_only = th07_update_only,
    .replay_playing = th07_replay_playing,
    .layout = { .focus_mask = 4 },
    .sprite_round_sites = th07_sprite_round_sites, .sprite_round_count = 4,
    .draw = {
        .world_prio = TH07_WORLD_FIRST,
        .rules = th07_dim_rules,
        .rule_count = sizeof th07_dim_rules / sizeof *th07_dim_rules
    },
    .d3dx = "d3dx8.dll"
};
