/* Enemies and some options advance at 60 Hz. Track their motion after updating and
 * translate their native ANM positions only while the renderer consumes them. ECL
 * instructions and subsequent ANM updates can read the same positions. */
#define G_ENEMY_MANAGER   (*(uint8_t**)g_game->addr.enemy_manager)
#define G_ANM_MANAGER     (*(uint8_t**)g_game->addr.anm_manager)

static float* anm_get_vm(uint8_t* mgr, int id) {
    float* r; uint8_t* m = mgr;
    if (g_game->anm_get_vm_ecx)
        __asm__ volatile ("push %2\n\t" "call *%3\n\t" : "=a"(r), "+c"(m) : "r"(id), "r"(g_game->addr.anm_get_vm) : "edx", "memory", "cc");
    else
        __asm__ volatile ("push %2\n\t" "call *%3\n\t" : "=a"(r), "+d"(m) : "r"(id), "r"(g_game->addr.anm_get_vm) : "ecx", "memory", "cc");
    return r;
}

struct SpriteOffset {
    const uint8_t* vm;
    float* position;
    float delta[3];
    unsigned generation;
    int applied;
};
#define SPRITE_OFFSETS 4096
static struct SpriteOffset g_sprite_offsets[SPRITE_OFFSETS];
static unsigned g_sprite_offset_generation, g_sprite_offset_count;

static void clear_sprite_offsets(void) {
    if (++g_sprite_offset_generation == 0) {
        memset(g_sprite_offsets, 0, sizeof g_sprite_offsets);
        g_sprite_offset_generation = 1;
    }
    g_sprite_offset_count = 0;
}

static struct SpriteOffset* find_sprite_offset(const uint8_t* vm) {
    unsigned first = ((uintptr_t)vm >> 4) & (SPRITE_OFFSETS - 1);
    for (unsigned i = 0; i < 32; ++i) {
        struct SpriteOffset* entry = &g_sprite_offsets[(first + i) & (SPRITE_OFFSETS - 1)];
        if (entry->generation != g_sprite_offset_generation || entry->vm == vm) return entry;
    }
    return NULL;
}

static void queue_sprite_offset(uint8_t* vm, size_t position_offset, const float delta[3]) {
    if (!vm) return;
    struct SpriteOffset* entry = find_sprite_offset(vm);
    if (!entry) return;
    float* position = (float*)(vm + position_offset);
    if (entry->generation == g_sprite_offset_generation) {
        /* If two owners assign different motion to one VM, keep its native draw position. */
        if (entry->position != position || memcmp(entry->delta, delta, sizeof entry->delta))
            entry->position = NULL;
        return;
    }
    entry->vm = vm;
    entry->position = position;
    memcpy(entry->delta, delta, sizeof entry->delta);
    entry->generation = g_sprite_offset_generation;
    entry->applied = 0;
    ++g_sprite_offset_count;
}

static void queue_anm_sprites(uint8_t* am, const int* ids, size_t count, size_t position_offset,
                              const float delta[3]) {
    for (size_t i = 0; i < count; ++i) {
        if (ids[i]) queue_sprite_offset((uint8_t*)anm_get_vm(am, ids[i]), position_offset, delta);
    }
}

struct SpritePositionOverride {
    struct SpriteOffset* entry;
    float native[3];
};

static struct SpriteOffset* sprite_offset_for_vm(const uint8_t* vm) {
    struct SpriteOffset* entry = find_sprite_offset(vm);
    if (entry && entry->generation == g_sprite_offset_generation)
        return entry->position ? entry : NULL;
    uint32_t parent_off = g_game->draw.vm_parent_off;
    if (!parent_off) return NULL;
    uint32_t flags_off = g_game->draw.vm_parent_flags_off;
    uint32_t ignore_mask = g_game->draw.vm_ignore_parent_pos_mask;
    const uint8_t* cur = vm;
    for (int depth = 0; depth < 8; ++depth) {
        if (ignore_mask && (*(const uint32_t*)(cur + flags_off) & ignore_mask)) return NULL;
        const uint8_t* parent = *(const uint8_t* const*)(cur + parent_off);
        if ((uintptr_t)parent < 0x10000 || parent == cur || parent == vm) return NULL;
        entry = find_sprite_offset(parent);
        if (entry && entry->generation == g_sprite_offset_generation)
            return entry->position ? entry : NULL;
        cur = parent;
    }
    return NULL;
}

static void sprite_position_begin(const uint8_t* vm, struct SpritePositionOverride* pose) {
    pose->entry = NULL;
    if (!g_sprite_offset_count || !vm) return;
    struct SpriteOffset* entry = sprite_offset_for_vm(vm);
    if (!entry || entry->applied) return;
    pose->entry = entry;
    entry->applied = 1;
    memcpy(pose->native, entry->position, sizeof pose->native);
    for (int axis = 0; axis < 3; ++axis) entry->position[axis] += entry->delta[axis];
}

static void sprite_position_end(struct SpritePositionOverride* pose) {
    if (!pose->entry) return;
    memcpy(pose->entry->position, pose->native, sizeof pose->native);
    pose->entry->applied = 0;
    pose->entry = NULL;
}

struct EnemyTrack {
    uint8_t* enemy;
    float last[3], prev[3];
    uint64_t seen;
};
#define TRACK_N 2048
static struct EnemyTrack g_tracks[TRACK_N];
static uint64_t g_sprite_frame;
static uint8_t* g_interp_anm;
static uint8_t* g_interp_enemies;
static unsigned g_interp_tick;
static int g_interp_rate;
static float g_interp_last_alpha = 1.0f;

static void reset_enemy_interp(void) {
    /* Leave a gap so that enemies and options both discard poses from the previous scene. */
    g_sprite_frame += 2;
    g_sprite_offset_count = 0;
    g_interp_anm = g_interp_enemies = NULL;
    g_interp_last_alpha = 1.0f;
}

static struct EnemyTrack* track_find(uint8_t* e) {
    unsigned first = ((uintptr_t)e >> 4) & (TRACK_N - 1);
    struct EnemyTrack* stale = NULL;
    for (unsigned i = 0; i < 64; ++i) {
        struct EnemyTrack* track = &g_tracks[(first + i) & (TRACK_N - 1)];
        if (track->enemy == e) return track;
        if (!stale && (!track->enemy || g_sprite_frame - track->seen > 1)) stale = track;
    }
    if (stale) stale->enemy = NULL;
    return stale;
}

static void enemy_interp(double phase) {
    if (!g_game->queue_enemy_sprites && !g_game->queue_option_sprites) return;
    if (!cfg.enemy_interp || !ticks_sliced() || !g_game->addr.anm_manager || !G_ANM_MANAGER) {
        if (g_interp_anm) reset_enemy_interp();
        return;
    }

    uint8_t* am = G_ANM_MANAGER;
    uint8_t* em = g_game->addr.enemy_manager ? G_ENEMY_MANAGER : NULL;
    if (am != g_interp_anm || em != g_interp_enemies || g_tick < g_interp_tick || g_logic_rate != g_interp_rate) {
        reset_enemy_interp();
        g_interp_anm = am;
        g_interp_enemies = em;
        g_interp_rate = g_logic_rate;
    }
    g_interp_tick = g_tick;
    clear_sprite_offsets();

    int paused = g_pass_cut != 0;
    int capture = g_major && !g_skip_update && !paused;
    if (capture) ++g_sprite_frame;
    /* Hold the last active alpha while the update list is cut (paused mid-frame) so
       enemies and options freeze at the exact sub-pixel where gameplay stopped. Allow
       end-of-tick phase > 1.0 on boundary-straddling ticks at non-60-multiple rates
       (144/165 Hz) so motion stays uniform without clamping plateaus. */
    float alpha = paused ? g_interp_last_alpha : (float)phase;
    if (alpha < 0.0f) alpha = 0.0f;
    if (alpha > 2.0f) alpha = 2.0f;
    if (!paused) g_interp_last_alpha = alpha;
    if (g_game->queue_option_sprites) g_game->queue_option_sprites(am, alpha, capture);
    if (!em || !g_game->queue_enemy_sprites) return;

    uint32_t list = g_game->layout.enemy_list ? g_game->layout.enemy_list : 0x68;
    for (uint32_t* node = *(uint32_t**)(em + list); node; node = (uint32_t*)node[1]) {
        uint8_t* enemy = (uint8_t*)node[0];
        if (!enemy) continue;
        uint32_t flags = *(const uint32_t*)(enemy + g_game->layout.enemy_flags);
        if (flags & g_game->layout.enemy_skip_mask) continue;
        struct EnemyTrack* track = track_find(enemy);
        if (!track) continue;
        if (capture || track->enemy != enemy || track->seen != g_sprite_frame) {
            const float* position = (const float*)(enemy + g_game->layout.enemy_position);
            int continuous = capture && track->enemy == enemy && track->seen == g_sprite_frame - 1;
            memcpy(track->prev, continuous ? track->last : position, sizeof track->prev);
            memcpy(track->last, position, sizeof track->last);
            track->enemy = enemy;
            track->seen = g_sprite_frame;
        }
        if (fabsf(alpha - 1.0f) < 1e-6f) continue;
        float dx = track->last[0] - track->prev[0];
        float dy = track->last[1] - track->prev[1];
        float dz = track->last[2] - track->prev[2];
        if (!isfinite(dx) || !isfinite(dy) || !isfinite(dz) || fabsf(dx) > 48.0f || fabsf(dy) > 48.0f) continue;
        if (dx == 0.0f && dy == 0.0f && dz == 0.0f) continue;
        const float delta[3] = { dx * (alpha - 1.0f), dy * (alpha - 1.0f), dz * (alpha - 1.0f) };
        g_game->queue_enemy_sprites(enemy, am, delta);
    }
}
