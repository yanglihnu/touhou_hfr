#pragma once

/* The active option has fixed-point XY at +0x5c and two VM ids at +0xb0. */
struct Th14OptionState {
    int32_t last[2], prev[2];
    uint64_t seen;
};

static void th14_family_queue_options(uint32_t base, uint32_t stride, int count, size_t vm_pos,
                                      struct Th14OptionState* states, uint8_t* am, float alpha, int capture) {
    uint8_t* player = g_game->addr.player ? *(uint8_t**)g_game->addr.player : NULL;
    if (!player) return;
    for (int i = 0; i < count; ++i) {
        const uint8_t* option = player + base + i * stride;
        struct Th14OptionState* state = &states[i];
        if (!*(const uint32_t*)option) { state->seen = 0; continue; }
        if (capture || state->seen != g_sprite_frame) {
            const int32_t* position = (const int32_t*)(option + 0x5c);
            int continuous = capture && state->seen && state->seen == g_sprite_frame - 1;
            memcpy(state->prev, continuous ? state->last : position, sizeof state->prev);
            memcpy(state->last, position, sizeof state->last);
            state->seen = g_sprite_frame;
        }

        if (fabsf(alpha - 1.0f) < 1e-6f) continue;
        float dx = (float)((int64_t)state->last[0] - state->prev[0]);
        float dy = (float)((int64_t)state->last[1] - state->prev[1]);
        if ((dx == 0.0f && dy == 0.0f) || fabsf(dx) > 6144.0f || fabsf(dy) > 6144.0f) continue;
        float scale = (alpha - 1.0f) / 128.0f;
        const float delta[3] = { dx * scale, dy * scale, 0.0f };
        queue_anm_sprites(am, (const int*)(option + 0xb0), 2, vm_pos, delta);
    }
}
