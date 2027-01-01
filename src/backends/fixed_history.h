#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
/* Renderer-independent pose history. A gap, script restart, or teleport snaps. */
struct FixedPose {
    uintptr_t key, script;
    uint64_t tick, shared_tick;
    int age, valid, rolled;   /* rolled: this call advanced the history to a new tick */
    int extra_valid, extra_seen;
    unsigned char turn_live, size_live;          /* per-axis bitmask of live mid-tick updates */
    float previous[3], current[3];
    float turn_previous[3], turn_current[3];     /* rotation, radians */
    float size_previous[2], size_current[2];     /* scale multipliers */
};
/* Rotation has to take the short way round, or a sprite crossing the wrap point spins
   backwards through a whole turn in one frame. Scale is an ordinary lerp. */
static float fixed_turn(float from, float to, double alpha, int predict) {
    if (!isfinite(from) || !isfinite(to)) return to;
    const float turn = 6.2831853071795864f;
    float delta = remainderf(to - from, turn);
    if (!isfinite(delta)) return to;
    return (predict ? to : from) + delta * (float)alpha;
}
/* alpha runs from the previous native position to the current one. `predict` continues past
   the current one instead, which is what the sub-tick/sub-step passes need: once the player
   or projectiles are advancing between native ticks, everything drawn beside them has to be
   where it is now, not where it was a frame ago, or the two disagree by a frame of travel
   exactly when that matters. When `pos_live` is non-zero the entity's position is already
   being updated between native ticks (e.g. sub-stepped state-1 bullets, lasers, or sub-tick
   player), so position stays native while `extra_valid` preserves rotation/scale smoothing
   instead of marking the VM reused. */
static int fixed_pose_ex(struct FixedPose* h, uintptr_t key, uintptr_t script,
                         uint64_t tick, int age, const float pos[3], double alpha,
                         int predict, int pos_live, float out[3]) {
    h->rolled=0;
    int finite=1;
    for (int i=0;i<3;++i) finite &= isfinite(pos[i]);
    if (!finite) {h->valid=0;h->extra_valid=0;return 0;}
    if (h->key!=key || h->script!=script || tick>h->tick+1 || tick<h->tick || age<h->age) {
        if (h->key!=key) h->shared_tick=0;
        h->key=key; h->script=script; h->tick=tick; h->age=age;
        h->valid=0; h->extra_valid=0; h->extra_seen=0; h->turn_live=0; h->size_live=0;
        memcpy(h->current,pos,sizeof h->current);
        memcpy(h->previous,pos,sizeof h->previous);
    } else if (tick!=h->tick) {
        h->rolled=1;
        float distance=0;
        for (int i=0;i<3;++i) {float d=pos[i]-h->current[i];distance+=d*d;}
        memcpy(h->previous,h->current,sizeof h->previous);
        memcpy(h->current,pos,sizeof h->current);
        h->tick=tick; h->age=age;
        int ok = distance<64.0f*64.0f &&
                 !(h->shared_tick && tick>=h->shared_tick && tick-h->shared_tick<120);
        h->extra_valid = ok;
        h->valid = ok && !pos_live;
    } else if (memcmp(h->current,pos,sizeof h->current)) {
        if (pos_live) {
            /* Sub-stepped entity moved legitimately within this native tick: keep position
               native without flagging the VM as reused or invalidating rotation/scale. */
            h->valid=0;
            memcpy(h->current,pos,sizeof h->current);
        } else {
            /* One VM reused for multiple sprites, or positions changed by a draw callback. */
            h->valid=0;
            h->extra_valid=0;
            h->shared_tick=tick?tick:1;
            memcpy(h->current,pos,sizeof h->current);
        }
    }
    if (!h->valid) return 0;
    const float* from=predict?h->current:h->previous;
    for (int i=0;i<3;++i) out[i]=from[i]+(h->current[i]-h->previous[i])*(float)alpha;
    return memcmp(out,pos,sizeof h->current)!=0;
}
static int fixed_pose(struct FixedPose* h, uintptr_t key, uintptr_t script,
                      uint64_t tick, int age, const float pos[3], double alpha, int predict,
                      float out[3]) {
    return fixed_pose_ex(h, key, script, tick, age, pos, alpha, predict, 0, out);
}
/* Rotation and scale, smoothed on the decision fixed_pose_ex has already made for this VM.
   Menus and HUDs animate by spinning and scaling at least as much as by moving, so
   position alone leaves them looking like the 60 Hz they are. Call straight after
   fixed_pose/fixed_pose_ex, which records in the history whether this call advanced a tick.
   Axes that change mid-tick (such as a growing laser's live-updated length scale) are
   marked live and left at their native values so they are never double-predicted. */
static int fixed_pose_extra(struct FixedPose* h, const float turn[3], const float size[2],
                            double alpha, int predict, float out_turn[3], float out_size[2]) {
    int finite=1;
    for (int i=0;i<3;++i) finite &= isfinite(turn[i]);
    for (int i=0;i<2;++i) finite &= isfinite(size[i]);
    if (!finite) {h->rolled=0;return 0;}
    if (!h->extra_seen) {
        h->extra_seen=1;
        h->rolled=0;
        memcpy(h->turn_previous,turn,sizeof h->turn_previous);
        memcpy(h->turn_current,turn,sizeof h->turn_current);
        memcpy(h->size_previous,size,sizeof h->size_previous);
        memcpy(h->size_current,size,sizeof h->size_current);
        return 0;
    }
    if (h->rolled) {   /* consume it, so calling twice for one tick cannot roll twice */
        h->rolled=0;
        memcpy(h->turn_previous,h->turn_current,sizeof h->turn_previous);
        memcpy(h->size_previous,h->size_current,sizeof h->size_previous);
        memcpy(h->turn_current,turn,sizeof h->turn_current);
        memcpy(h->size_current,size,sizeof h->size_current);
    } else {
        for (int i=0;i<3;++i) {
            if (memcmp(&h->turn_current[i],&turn[i],sizeof turn[i])) {
                h->turn_live |= (unsigned char)(1u<<i);
                h->turn_current[i]=turn[i];
            }
        }
        for (int i=0;i<2;++i) {
            if (memcmp(&h->size_current[i],&size[i],sizeof size[i])) {
                h->size_live |= (unsigned char)(1u<<i);
                h->size_current[i]=size[i];
            }
        }
    }
    if (!h->extra_valid) return 0;
    for (int i=0;i<3;++i) {
        out_turn[i]=(h->turn_live & (1u<<i)) ? turn[i]
            : fixed_turn(h->turn_previous[i],h->turn_current[i],alpha,predict);
    }
    for (int i=0;i<2;++i) {
        if (h->size_live & (1u<<i)) {
            out_size[i]=size[i];
        } else {
            const float from=predict?h->size_current[i]:h->size_previous[i];
            float v=from+(h->size_current[i]-h->size_previous[i])*(float)alpha;
            if (predict) {
                if (h->size_current[i]>0.0f && v<0.0f) v=0.0f;
                else if (h->size_current[i]<0.0f && v>0.0f) v=0.0f;
            }
            out_size[i]=v;
        }
    }
    return memcmp(out_turn,turn,sizeof h->turn_current)!=0 ||
           memcmp(out_size,size,sizeof h->size_current)!=0;
}
