/* No game process: exercise the actual runtime against a private synthetic image. */
#define HFR_NO_UI
#include "../src/hfr64.c"
#include <assert.h>
void hfr_d3d11_overlay(void* p) {(void)p;}
static void test_clock(void) {
    const int rates[]={60,120,144,165,240,360,480,1000};
    for (unsigned r=0;r<sizeof rates/sizeof *rates;++r) {
        struct FixedClock c={0};unsigned updates=0;
        for (int i=0;i<rates[r]*10;++i) {
            double alpha;
            updates+=fixed_clock_step(&c,1000.0+i*60000000.0/rates[r],60000000.0,rates[r],&alpha);
            assert(alpha>=0 && alpha<=1);
        }
        assert(updates==600);
    }
    struct FixedClock c={0};unsigned updates=0;double alpha;
    /* A 360 FPS request blocked to 60 FPS by VSync still gets 60 updates/sec. */
    for (int i=0;i<600;++i) updates+=fixed_clock_step(&c,1000.0+i*1000000.0,60000000.0,360,&alpha);
    assert(updates==600);
    assert(fixed_clock_step(&c,1e12,60000000.0,360,&alpha));
    assert(!fixed_clock_step(&c,1e12+1,60000000.0,360,&alpha));
    /* Game speed: over ten seconds at 360 FPS, 50% makes 300 native updates and 25% 150; 200%
       makes 1200, and 800% is capped at one update per presentation (3600). At 60 FPS and
       50% half the presentations are presentation-only. */
    const int speeds[]={25,50,200,800};const unsigned want[]={150,300,1200,3600};
    for (unsigned k=0;k<4;++k) {
        struct FixedClock s={0};unsigned n=0;
        for (int i=0;i<3600;++i) n+=fixed_clock_step_at(&s,1000.0+i*60000000.0/360,60000000.0,360,speeds[k],&alpha);
        assert(n>=want[k]-1 && n<=want[k]+1);
    }
    { struct FixedClock s={0};unsigned n=0;
      for (int i=0;i<600;++i) n+=fixed_clock_step_at(&s,1000.0+i*1000000.0,60000000.0,60,50,&alpha);
      assert(n>=299 && n<=301); }
    /* Increasing speed from slow (25%) to normal (100%) must not stall for multiple frames. */
    { struct FixedClock s={0};
      assert(fixed_clock_step_at(&s,1000.0,60000000.0,360,25,&alpha)==1);
      /* s.next is now 1000 + 4M (4/60 s). Switching to 100% (1M step) clamps next <= now + 1M. */
      assert(fixed_clock_step_at(&s,1100000.0,60000000.0,360,100,&alpha)==0);
      assert(fixed_clock_step_at(&s,2100000.0,60000000.0,360,100,&alpha)==1); }
    /* At native 60 Hz / 100%, clock->next stays anchored to now + step instead of drifting. */
    { struct FixedClock s={0};
      for (int i=0;i<120;++i) assert(fixed_clock_step_at(&s,1000.0+i*900000.0,60000000.0,60,100,&alpha)==1);
      assert(s.next <= 1000.0 + 119*900000.0 + 1000000.0 + 1.0); }
    puts("PASS: fixed clock 60..1000 FPS, VSync blocking, phase bounds and long stalls, game speed");
}
static void test_history(void) {
    struct FixedPose h={0};float p[3]={10,20,0},out[3];
    assert(!fixed_pose(&h,1,2,1,1,p,0,0,out)); /* birth */
    p[0]=20;
    assert(fixed_pose(&h,1,2,2,2,p,.5,0,out) && out[0]==15);
    assert(fixed_pose(&h,1,2,2,2,p,.75,0,out) && out[0]==17.5f); /* no accumulation */
    assert(p[0]==20);
    p[0]=500;
    assert(!fixed_pose(&h,1,2,3,3,p,.5,0,out)); /* teleport */
    p[0]=501;
    assert(!fixed_pose(&h,1,3,4,0,p,.5,0,out)); /* script replacement */
    assert(!fixed_pose(&h,1,3,7,3,p,.5,0,out)); /* absent frames */
    p[0]=502;assert(fixed_pose(&h,1,3,8,4,p,.5,0,out));
    p[0]=503;assert(!fixed_pose(&h,1,3,8,4,p,.5,0,out)); /* reused VM during draw */
    p[0]=NAN;assert(!fixed_pose(&h,1,3,9,5,p,.5,0,out));
    /* Prediction continues past the current position instead of approaching it. */
    struct FixedPose g={0};float q[3]={0,0,0},o[3];
    assert(!fixed_pose(&g,9,9,1,1,q,0,1,o));
    q[0]=10;assert(fixed_pose(&g,9,9,2,2,q,.5,0,o) && o[0]==5);
    assert(fixed_pose(&g,9,9,2,2,q,.5,1,o) && o[0]==15);
    assert(fixed_pose(&g,9,9,2,2,q,0,1,o)==0); /* at phase 0 prediction is the native position */
    /* Rotation and scale ride on the same history. A sprite that is not rotating must come
       back exactly unchanged: a stray non-zero angle would push it onto the game's rotated
       draw path, which tests the angle against zero. */
    struct FixedPose r={0};float rp[3]={0,0,0},sp[2]={1,1},ro[3],so[2],still[3]={0,0,0};
    assert(!fixed_pose(&r,7,7,1,1,still,0,0,ro));
    assert(!fixed_pose_extra(&r,rp,sp,0.5,0,ro,so));
    assert(fixed_pose(&r,7,7,2,2,still,.5,0,ro)==0);   /* no movement: nothing to blend */
    assert(!fixed_pose_extra(&r,rp,sp,0.5,0,ro,so));
    assert(ro[0]==0 && ro[1]==0 && ro[2]==0 && so[0]==1 && so[1]==1);
    /* A rotating, growing sprite is blended; the angle takes the short way over the wrap. */
    struct FixedPose w={0};float pos0[3]={0,0,0},o3[3];
    float a0[3]={6.2f,0,0},a1[3]={0.1f,0,0},s0[2]={1,1},s1[2]={2,3};
    assert(!fixed_pose(&w,8,8,1,1,pos0,0,0,o3));
    fixed_pose_extra(&w,a0,s0,0,0,ro,so);
    float moved[3]={1,0,0};
    assert(fixed_pose(&w,8,8,2,2,moved,.5,0,o3));
    assert(fixed_pose_extra(&w,a1,s1,0.5,0,ro,so));
    /* 6.2 -> 0.1 is +0.183 the short way, not -6.1 the long way */
    assert(ro[0]>6.2f && ro[0]<6.4f);
    assert(so[0]==1.5f && so[1]==2.0f);
    /* predicting continues past the current angle instead of approaching it */
    assert(fixed_pose_extra(&w,a1,s1,0.5,1,ro,so));
    assert(so[0]==2.5f && so[1]==4.0f);
    /* Non-finite or huge rotations never loop infinitely; shrinking scale prediction never flips sign. */
    assert(isfinite(fixed_turn(0.0f,1e30f,0.5,0)));
    assert(fixed_turn(INFINITY,1.25f,0.5,0)==1.25f);
    { struct FixedPose sh={0}; float p0[3]={0,0,0},p1[3]={1,0,0},so2[2],ro2[3],o4[3];
      float z[3]={0,0,0},sz0[2]={1.0f,-1.0f},sz1[2]={0.2f,-0.2f};
      fixed_pose(&sh,11,11,1,1,p0,0,0,o4); fixed_pose_extra(&sh,z,sz0,0,0,ro2,so2);
      fixed_pose(&sh,11,11,2,2,p1,0.5,1,o4); fixed_pose_extra(&sh,z,sz1,0.5,1,ro2,so2);
      assert(so2[0]==0.0f && so2[1]==0.0f); }
    /* A VM reused within a single tick stays unsmoothed across subsequent ticks (shared_tick). */
    { struct FixedPose sh={0}; float a[3]={10,10,0},b[3]={20,10,0},c[3]={12,10,0},o4[3];
      assert(!fixed_pose(&sh,55,5,10,1,a,0.5,0,o4));
      assert(!fixed_pose(&sh,55,5,10,1,b,0.5,0,o4)); /* reused same tick */
      assert(!fixed_pose(&sh,55,5,11,2,c,0.5,0,o4)); /* suppressed on next tick too */ }
    ticks=20;
    struct FixedPose* slot=history_slot(1234,1);slot->key=1234;slot->valid=1;slot->tick=ticks;
    reset_vm((void*)1234);assert(!slot->key && !slot->valid);
    puts("PASS: pose history, births, teleports, gaps, repeated draws, VM reuse, nonfinite positions, rotation wrap and scale");
}
static void hex(FILE* f,const unsigned char* p,size_t n) {for(size_t i=0;i<n;++i)fprintf(f,"%02x",p[i]);}
static void test_patches(const char* output) {
    base=(uintptr_t)VirtualAlloc(NULL,game->image_size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);assert(base);
    for (size_t i=0;i<game->signature_count;++i) {
        const struct FixedSignature* s=&game->signatures[i];memcpy((void*)(base+s->rva),s->bytes,s->size);
    }
    /* Fail a late preflight: not even the earlier queued patches may commit. */
    unsigned char* bad=(void*)(base+game->post_update);bad[0]^=1;
    assert(!prepare_patches());assert(!patch_commit());
    assert(!memcmp((void*)(base+game->update_calls[0]),site_expected(base+game->update_calls[0],5),5));
    bad[0]^=1;
    VirtualFree(relay_page,0,MEM_RELEASE);relay_page=NULL;relay_used=0;
    /* The count is written down so that adding a hook is a deliberate act: a new patch site
       has to be added here too, and whoever does it has to say which one it is. 18 = the four
       queued calls (two updates, draw, present), the wait site, the post-update, the player's
       one, the eight projectile relays (five gates, bullet motion, laser growth, laser graze),
       the item call, the bullet sprite VM call and the draw dispatch. */
    assert(prepare_patches());assert(g_patch_count==18);
    for (size_t i=0;i<g_patch_count;++i) assert(!memcmp((void*)g_patches[i].addr,g_patches[i].before,g_patches[i].size));
    assert(patch_commit());
    for (size_t i=0;i<g_patch_count;++i) assert(!memcmp((void*)g_patches[i].addr,g_patches[i].after,g_patches[i].size));
    assert(*(const unsigned char*)(base+game->motion[0].proj_laser_graze)==0xe9);
    /* The emitted code must end up read-only and executable, but the two words the runtime
       and the relocated site write every frame must stay writable. Getting this wrong
       faults on the first native tick, so check the protections that were actually applied. */
    MEMORY_BASIC_INFORMATION code={0},data={0};
    assert(VirtualQuery(relay_page,&code,sizeof code)==sizeof code);
    assert(code.Protect==PAGE_EXECUTE_READ);
    assert(player_factor && player_ran[0]);
    assert(VirtualQuery((void*)player_factor,&data,sizeof data)==sizeof data);
    assert(data.Protect==PAGE_READWRITE);
    assert(player_ran[0]>=(unsigned char*)data.BaseAddress &&
           player_ran[0]<(unsigned char*)data.BaseAddress+data.RegionSize);
    *player_factor=0.0f;*player_ran[0]=1;      /* what update_first and the relay do */
    assert(*player_factor==0.0f && *player_ran[0]==1);
    *player_factor=1.0f;*player_ran[0]=0;
    /* The two calls that are redirected rather than gated -- the item pool's update and the
       per-bullet sprite VM step -- each have to land on their own C function, and each has to
       stand aside on a sub-step pass. Twice now a call reached on a minor pass has been the
       bug (sections 22 and 24), so the wiring is checked rather than assumed. The redirected
       site is `call rel32`; the relay it reaches is `jmp [rip+0]` with the target behind it. */
    const struct {uint32_t site;void* fn;} redirected[]={
        {game->motion[0].item_call,item_update},{game->motion[0].proj_sprite_call,sprite_vm_step},
    };
    for (size_t i=0;i<sizeof redirected/sizeof *redirected;++i) {
        const unsigned char* at=(const void*)(base+redirected[i].site);
        assert(at[0]==0xe8);
        const unsigned char* to=at+5+*(const int32_t*)(at+1);
        assert(to[0]==0xff && to[1]==0x25 && !*(const int32_t*)(to+2));
        assert(*(void* const*)(to+6)==redirected[i].fn);
    }
    unsigned char minor=1;unsigned char* real_minor=proj_minor;proj_minor=&minor;
    uint64_t held=items_skipped, stepped=sprite_steps_held;
    assert(item_update(NULL)==0 && items_skipped==held+1);
    assert(sprite_vm_step(NULL,NULL)==1 && sprite_steps_held==stepped+1);
    /* A major pass calls through, which the fixture cannot host: it holds signature bytes on
       a page that is not executable. The emitted call site is checked instead, above. Put the
       runtime's own flag back -- the plan written below records where it lives. */
    proj_minor=real_minor;
    FILE* f=fopen(output,"w");assert(f);
    fprintf(f,"{\"base\":%llu,\"relay\":%llu,\"factor\":%llu,\"ran\":%llu,"
              "\"proj_minor\":%llu,\"proj_dt\":%llu,\"proj_ran\":%llu,\"draw_node\":%llu,\"relay_hex\":\"",
        (unsigned long long)base,(unsigned long long)(uintptr_t)relay_page,
        (unsigned long long)(uintptr_t)player_factor,(unsigned long long)(uintptr_t)player_ran[0],
        (unsigned long long)(uintptr_t)proj_minor,(unsigned long long)(uintptr_t)proj_dt,
        (unsigned long long)(uintptr_t)proj_ran[0],(unsigned long long)(uintptr_t)draw_node);
    hex(f,relay_page,relay_used);fprintf(f,"\",\"patches\":[");
    for(size_t i=0;i<g_patch_count;++i) {
        fprintf(f,"%s{\"rva\":%llu,\"hex\":\"",i?",":"",(unsigned long long)(g_patches[i].addr-base));
        hex(f,g_patches[i].after,g_patches[i].size);fprintf(f,"\"}");
    }
    fprintf(f,"]}");fclose(f);
    VirtualFree(relay_page,0,MEM_RELEASE);VirtualFree((void*)base,0,MEM_RELEASE);
    puts("PASS: actual x64 patch transaction, failed preflight leaves code intact, relays emitted");
}

static void test_december_profile(void) {
    game=&th06nc_1216_game;
    relay_used=0;
    base=(uintptr_t)VirtualAlloc(NULL,game->image_size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(base);
    for (size_t i=0;i<game->signature_count;++i) {
        const struct FixedSignature* signature=&game->signatures[i];
        memcpy((void*)(base+signature->rva),signature->bytes,signature->size);
    }
    assert(prepare_patches() && g_patch_count==29 && patch_commit());
    assert(player_ran[0] && player_ran[1] && player_ran[0]!=player_ran[1]);
    assert(proj_ran[0] && proj_ran[1] && proj_ran[0]!=proj_ran[1]);
    const unsigned char* wait=(const void*)(base+game->wait_site);
    assert(wait[7]==0x0f && wait[8]==0x85);
    int32_t displacement;
    memcpy(&displacement,wait+9,sizeof displacement);
    const unsigned char* restore=wait+13+displacement;
    assert(restore>=relay_page && restore<relay_page+relay_used);
    unsigned size=game->wait_skip_restore_size;
    assert(!memcmp(restore,th06nc_1216_wait_restore,size) && restore[size]==0xe9);
    memcpy(&displacement,restore+size+1,sizeof displacement);
    assert((uintptr_t)(restore+size+5+displacement)==base+game->frame_epilogue);
    for (size_t i=0;i<FIXED_MOTION_VARIANTS;++i) {
        const struct FixedMotion* motion=&game->motion[i];
        assert(*(const unsigned char*)(base+motion->player_motion)==0xe9);
        assert(*(const unsigned char*)(base+motion->proj_states)==0xe9);
        assert(*(const unsigned char*)(base+motion->proj_laser_graze)==0xe9);
        const unsigned char* item=(const void*)(base+motion->item_call);
        assert(item[0]==0xe8);
        memcpy(&displacement,item+1,sizeof displacement);
        const unsigned char* relay_target=item+5+displacement;
        ItemFn target;
        memcpy(&target,relay_target+6,sizeof target);
        assert(target==item_updates[i]);
    }
    VirtualFree(relay_page,0,MEM_RELEASE);
    VirtualFree((void*)base,0,MEM_RELEASE);
    /* Verify 0914 profile carries its locally verified proj_active_count and laser graze site. */
    assert(th06nc_0914_game.pl_state==0x7898 && th06nc_0914_game.pl_vm==0x78c8);
    assert(th06nc_0914_game.motion[0].proj_active_count==0x52bef8);
    assert(th06nc_0914_game.motion[0].proj_laser_graze==0x11fa6);
    puts("PASS: December x64 frame epilogue restores registers and both gameplay modes get their own motion sites");
}
static float captured_pos[3], captured_turn[3], captured_size[2];
static uintptr_t mock_sprite_draw(void* manager, void* vm, uintptr_t flags) {
    (void)manager; (void)flags;
    const unsigned char* p=(const unsigned char*)vm;
    memcpy(captured_pos,p+game->vm_position,sizeof captured_pos);
    memcpy(captured_turn,p+game->vm_rotation,sizeof captured_turn);
    memcpy(captured_size,p+game->vm_scale,sizeof captured_size);
    return 0;
}
/* C5: dying (state 2) and respawning (state 1) players must stop moving immediately on
   sub-tick passes while still advancing moved_to; alive (0) and invuln (3) stay movable. */
static void test_subtick_dying(void) {
    game=&th06nc_game;
    base=(uintptr_t)VirtualAlloc(NULL,game->image_size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(base);
    DWORD old_prot=0;
    assert(VirtualProtect((void*)(base+game->input_poll),16,PAGE_EXECUTE_READWRITE,&old_prot));
    /* Synthetic input_poll: mov eax, SUBTICK_RIGHT (0x80); ret */
    static const unsigned char poll_right[]={0xb8,0x80,0x00,0x00,0x00,0xc3};
    memcpy((void*)(base+game->input_poll),poll_right,sizeof poll_right);
    FlushInstructionCache(GetCurrentProcess(),(void*)(base+game->input_poll),sizeof poll_right);
    unsigned char* player=(unsigned char*)(base+game->motion[0].player);
    float* pos=(float*)(player+game->pl_position);
    float* scale=(float*)(player+game->pl_scale);
    float* straight=(float*)(player+game->pl_speed_straight);
    float* diagonal=(float*)(player+game->pl_speed_diagonal);
    float* bounds=(float*)(base+game->motion[0].bounds);
    pos[0]=100.0f; pos[1]=200.0f; pos[2]=0.0f;
    scale[0]=1.0f; scale[1]=1.0f;
    straight[0]=4.0f; straight[1]=2.0f;
    diagonal[0]=3.0f; diagonal[1]=1.5f;
    bounds[0]=0.0f; bounds[1]=0.0f; bounds[2]=384.0f; bounds[3]=448.0f;
    float pf=0.0f;
    player_factor=&pf; player_variant=0;
    subtick=1; rate=360; guard_failed=0; frequency=10000000.0;
    subtick_player.armed=1; subtick_player.moved_to=10.0;
    uint64_t polls0=subtick_polls, moves0=subtick_moves;
    /* State 0 (alive): moves right by 4.0 * 0.5 = 2.0 */
    player[game->pl_state]=0;
    subtick_move(10.5);
    assert(fabsf(pos[0]-102.0f)<1e-6f && subtick_player.moved_to==10.5);
    assert(subtick_polls==polls0+1 && subtick_moves==moves0+1);
    /* State 2 (dying/deathbomb): stops moving immediately, advances moved_to, skips poll */
    player[game->pl_state]=2;
    subtick_move(10.75);
    assert(fabsf(pos[0]-102.0f)<1e-6f && subtick_player.moved_to==10.75);
    assert(subtick_polls==polls0+1 && subtick_moves==moves0+1);
    /* State 1 (respawning): stays stopped and advances moved_to */
    player[game->pl_state]=1;
    subtick_move(11.0);
    assert(fabsf(pos[0]-102.0f)<1e-6f && subtick_player.moved_to==11.0);
    assert(subtick_polls==polls0+1 && subtick_moves==moves0+1);
    /* State 3 (post-respawn invuln): movable again, moves right by 4.0 * 0.25 = 1.0 */
    player[game->pl_state]=3;
    subtick_move(11.25);
    assert(fabsf(pos[0]-103.0f)<1e-6f && subtick_player.moved_to==11.25);
    assert(subtick_polls==polls0+2 && subtick_moves==moves0+2);
    player_factor=NULL; subtick=0; subtick_player.armed=0;
    VirtualFree((void*)base,0,MEM_RELEASE); base=0;
    puts("PASS: C5 subtick_move halts immediately in dying/respawning states and resumes in invuln");
}
/* R8: substep=1,subtick=0 predicts playfield (not HUD/menus), keeps spinning sub-stepped
   bullet rotation smooth, and avoids double-predicting live-growing laser scale. */
static void test_r8_playfield_and_substep(void) {
    /* 1. Sub-stepped spinning bullet: mid-tick pos moves must NOT poison extra_valid. */
    {
        struct FixedPose h={0};
        float p[3]={100,100,0}, out[3], ro[3], so[2];
        float t0[3]={0,0,0.0f}, t1[3]={0,0,0.2f}, t2[3]={0,0,0.4f}, s[2]={1,1};
        assert(!fixed_pose_ex(&h,101,7,1,1,p,0.0,1,1,out));
        assert(!fixed_pose_extra(&h,t0,s,0.0,1,ro,so));
        p[0]=105; /* live sub-step move within tick 1 */
        assert(!fixed_pose_ex(&h,101,7,1,1,p,0.5,1,1,out));
        assert(!h.shared_tick);
        assert(!fixed_pose_extra(&h,t0,s,0.5,1,ro,so));
        /* Tick 2: rotation steps natively to 0.2 */
        p[0]=110;
        assert(!fixed_pose_ex(&h,101,7,2,2,p,0.0,1,1,out));
        assert(h.extra_valid && !h.valid);
        assert(!fixed_pose_extra(&h,t1,s,0.0,1,ro,so));
        /* Tick 2 minor: pos moves live to 115, rotation still smoothly predicts to 0.3 */
        p[0]=115;
        assert(!fixed_pose_ex(&h,101,7,2,2,p,0.5,1,1,out));
        assert(fixed_pose_extra(&h,t1,s,0.5,1,ro,so));
        assert(fabsf(ro[2]-0.3f)<1e-5f && so[0]==1.0f && so[1]==1.0f);
        /* Tick 3 minor: stays valid across subsequent ticks */
        p[0]=120;
        assert(!fixed_pose_ex(&h,101,7,3,3,p,0.0,1,1,out));
        fixed_pose_extra(&h,t2,s,0.0,1,ro,so);
        p[0]=122.5f;
        assert(!fixed_pose_ex(&h,101,7,3,3,p,0.25,1,1,out));
        assert(fixed_pose_extra(&h,t2,s,0.25,1,ro,so));
        assert(fabsf(ro[2]-0.45f)<1e-5f);
    }
    /* 2. Growing laser: live-updated scale.x is never double-predicted; 60 Hz scale.y smooths. */
    {
        struct FixedPose h={0};
        float p[3]={50,50,0}, out[3], ro[3], so[2];
        float t[3]={0,0,1.5f};
        float s1a[2]={1.0f,1.0f}, s1b[2]={1.5f,1.0f}, s2a[2]={3.0f,2.0f}, s2b[2]={3.5f,2.0f};
        fixed_pose_ex(&h,202,9,1,1,p,0.0,1,1,out);
        fixed_pose_extra(&h,t,s1a,0.0,1,ro,so);
        p[0]=52; /* mid-tick growth updates scale.x */
        fixed_pose_ex(&h,202,9,1,1,p,0.25,1,1,out);
        fixed_pose_extra(&h,t,s1b,0.25,1,ro,so);
        assert(h.size_live==1); /* bit 0 (scale.x) live, bit 1 (scale.y) still 60 Hz */
        p[0]=58;
        fixed_pose_ex(&h,202,9,2,2,p,0.0,1,1,out);
        fixed_pose_extra(&h,t,s2a,0.0,1,ro,so);
        p[0]=60;
        assert(!fixed_pose_ex(&h,202,9,2,2,p,0.5,1,1,out));
        assert(fixed_pose_extra(&h,t,s2b,0.5,1,ro,so));
        assert(so[0]==3.5f);              /* live length kept exact native, not double-predicted */
        assert(fabsf(so[1]-2.5f)<1e-5f);  /* 60 Hz beam width predicted smoothly */
    }
    /* 3. End-to-end sprite(): substep=1,subtick=0 predicts playfield, interpolates HUD/menus,
          keeps state-1 bullet/laser positions native while smoothing bullet rotation. */
    game=&th06nc_game;
    base=(uintptr_t)VirtualAlloc(NULL,game->image_size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(base);
    unsigned char fake_node[0x40]={0};
    const unsigned char* node_ptr=fake_node;
    draw_node=&node_ptr;
    float dt_val=0.25f, pf_val=0.0f;
    unsigned char minor_val=0;
    proj_dt=&dt_val; proj_minor=&minor_val; player_factor=&pf_val;
    substep=1; subtick=0; interpolate=1; rate=360; guard_failed=0; speed_pct=100;
    proj_slice.armed=1; projectile_variant=0; subtick_player.armed=0; player_variant=0;
    memset(history,0,sizeof history);
    /* Helper VMs located at realistic offsets inside the synthetic image */
    unsigned char* enemy_vm=(unsigned char*)(base+0x200000);
    unsigned char* hud_vm=(unsigned char*)(base+0x201000);
    unsigned char* bullet_s1=(unsigned char*)(base+game->motion[0].projectile_arg+8+0x50);
    unsigned char* bullet_s2=(unsigned char*)(base+game->motion[0].projectile_arg+8+0x170);
    unsigned char* laser_vm=(unsigned char*)(base+game->motion[0].projectile_arg+0xf5038);
    unsigned char* player_vm=(unsigned char*)(base+game->motion[0].player+game->pl_vm);
    /* Playfield enemy (prio 10): predicted forward to 25.0 under substep=1, subtick=0 */
    *(short*)(fake_node+game->node_priority)=10;
    uintptr_t scr=0x1234; int age=1;
    float pos1[3]={10,0,0}, pos2[3]={20,0,0}, z3[3]={0,0,0}, one2[2]={1,1};
    memcpy(enemy_vm+game->vm_script,&scr,sizeof scr);
    memcpy(enemy_vm+game->vm_rotation,z3,sizeof z3);
    memcpy(enemy_vm+game->vm_scale,one2,sizeof one2);
    ticks=1; phase=0.0; memcpy(enemy_vm+game->vm_age,&age,sizeof age);
    memcpy(enemy_vm+game->vm_position,pos1,sizeof pos1);
    sprite(mock_sprite_draw,NULL,enemy_vm,0);
    ticks=2; phase=0.5; age=2; memcpy(enemy_vm+game->vm_age,&age,sizeof age);
    memcpy(enemy_vm+game->vm_position,pos2,sizeof pos2);
    sprite(mock_sprite_draw,NULL,enemy_vm,0);
    assert(fabsf(captured_pos[0]-25.0f)<1e-5f);
    assert(fabsf(*(float*)(enemy_vm+game->vm_position)-20.0f)<1e-5f); /* restored */
    /* Non-playfield priorities (0, 3, 13, 15, 18, 19, 20) and NULL node: interpolated (15.0) */
    static const short ui_prios[]={0,3,13,15,18,19,20};
    for (size_t i=0;i<sizeof ui_prios/sizeof *ui_prios;++i) {
        memset(history,0,sizeof history);
        node_ptr=fake_node;
        *(short*)(fake_node+game->node_priority)=ui_prios[i];
        memcpy(hud_vm+game->vm_script,&scr,sizeof scr);
        memcpy(hud_vm+game->vm_rotation,z3,sizeof z3);
        memcpy(hud_vm+game->vm_scale,one2,sizeof one2);
        ticks=1; phase=0.0; age=1; memcpy(hud_vm+game->vm_age,&age,sizeof age);
        memcpy(hud_vm+game->vm_position,pos1,sizeof pos1);
        sprite(mock_sprite_draw,NULL,hud_vm,0);
        ticks=2; phase=0.5; age=2; memcpy(hud_vm+game->vm_age,&age,sizeof age);
        memcpy(hud_vm+game->vm_position,pos2,sizeof pos2);
        sprite(mock_sprite_draw,NULL,hud_vm,0);
        assert(fabsf(captured_pos[0]-15.0f)<1e-5f);
    }
    memset(history,0,sizeof history);
    node_ptr=NULL;
    ticks=1; phase=0.0; age=1; memcpy(hud_vm+game->vm_age,&age,sizeof age);
    memcpy(hud_vm+game->vm_position,pos1,sizeof pos1);
    sprite(mock_sprite_draw,NULL,hud_vm,0);
    ticks=2; phase=0.5; age=2; memcpy(hud_vm+game->vm_age,&age,sizeof age);
    memcpy(hud_vm+game->vm_position,pos2,sizeof pos2);
    sprite(mock_sprite_draw,NULL,hud_vm,0);
    assert(fabsf(captured_pos[0]-15.0f)<1e-5f);
    /* State-1 bullet (prio 14): pos stays native (115), rotation smoothly predicts (0.3) */
    node_ptr=fake_node; *(short*)(fake_node+game->node_priority)=14;
    memset(history,0,sizeof history);
    float b1[3]={100,0,0}, b2[3]={110,0,0}, b2m[3]={115,0,0}, rot0[3]={0,0,0.0f}, rot1[3]={0,0,0.2f};
    memcpy(bullet_s1+game->vm_script,&scr,sizeof scr);
    memcpy(bullet_s1+game->vm_scale,one2,sizeof one2);
    ticks=1; phase=0.0; age=1; memcpy(bullet_s1+game->vm_age,&age,sizeof age);
    memcpy(bullet_s1+game->vm_position,b1,sizeof b1);
    memcpy(bullet_s1+game->vm_rotation,rot0,sizeof rot0);
    sprite(mock_sprite_draw,NULL,bullet_s1,0);
    ticks=2; phase=0.0; age=2; memcpy(bullet_s1+game->vm_age,&age,sizeof age);
    memcpy(bullet_s1+game->vm_position,b2,sizeof b2);
    memcpy(bullet_s1+game->vm_rotation,rot1,sizeof rot1);
    sprite(mock_sprite_draw,NULL,bullet_s1,0);
    phase=0.5; memcpy(bullet_s1+game->vm_position,b2m,sizeof b2m);
    sprite(mock_sprite_draw,NULL,bullet_s1,0);
    assert(fabsf(captured_pos[0]-115.0f)<1e-5f);
    assert(fabsf(captured_turn[2]-0.3f)<1e-5f);
    /* State-2 spawn bullet (prio 14, +0x170): not sub-stepped, so predicted forward (115) */
    memcpy(bullet_s2+game->vm_script,&scr,sizeof scr);
    memcpy(bullet_s2+game->vm_rotation,z3,sizeof z3);
    memcpy(bullet_s2+game->vm_scale,one2,sizeof one2);
    ticks=1; phase=0.0; age=1; memcpy(bullet_s2+game->vm_age,&age,sizeof age);
    memcpy(bullet_s2+game->vm_position,b1,sizeof b1);
    sprite(mock_sprite_draw,NULL,bullet_s2,0);
    ticks=2; phase=0.5; age=2; memcpy(bullet_s2+game->vm_age,&age,sizeof age);
    memcpy(bullet_s2+game->vm_position,b2,sizeof b2);
    sprite(mock_sprite_draw,NULL,bullet_s2,0);
    assert(fabsf(captured_pos[0]-115.0f)<1e-5f);
    /* Laser VM (prio 14): pos and live-growing scale.x both stay exact native */
    float ls1a[2]={1.0f,1.0f}, ls1b[2]={1.5f,1.0f}, ls2a[2]={3.0f,1.0f}, ls2b[2]={3.5f,1.0f};
    memcpy(laser_vm+game->vm_script,&scr,sizeof scr);
    memcpy(laser_vm+game->vm_rotation,z3,sizeof z3);
    ticks=1; phase=0.0; age=1; memcpy(laser_vm+game->vm_age,&age,sizeof age);
    memcpy(laser_vm+game->vm_position,b1,sizeof b1);
    memcpy(laser_vm+game->vm_scale,ls1a,sizeof ls1a);
    sprite(mock_sprite_draw,NULL,laser_vm,0);
    phase=0.5; memcpy(laser_vm+game->vm_scale,ls1b,sizeof ls1b);
    sprite(mock_sprite_draw,NULL,laser_vm,0);
    ticks=2; phase=0.0; age=2; memcpy(laser_vm+game->vm_age,&age,sizeof age);
    memcpy(laser_vm+game->vm_position,b2,sizeof b2);
    memcpy(laser_vm+game->vm_scale,ls2a,sizeof ls2a);
    sprite(mock_sprite_draw,NULL,laser_vm,0);
    phase=0.5; memcpy(laser_vm+game->vm_position,b2m,sizeof b2m);
    memcpy(laser_vm+game->vm_scale,ls2b,sizeof ls2b);
    sprite(mock_sprite_draw,NULL,laser_vm,0);
    assert(fabsf(captured_pos[0]-115.0f)<1e-5f);
    assert(fabsf(captured_size[0]-3.5f)<1e-5f);
    /* Player VM (prio 9) under subtick=1, substep=0: native pos kept (no double-predict) */
    substep=0; proj_slice.armed=0; subtick=1; subtick_player.armed=1;
    *(short*)(fake_node+game->node_priority)=9;
    memset(history,0,sizeof history);
    memcpy(player_vm+game->vm_script,&scr,sizeof scr);
    memcpy(player_vm+game->vm_rotation,z3,sizeof z3);
    memcpy(player_vm+game->vm_scale,one2,sizeof one2);
    ticks=1; phase=0.0; age=1; memcpy(player_vm+game->vm_age,&age,sizeof age);
    memcpy(player_vm+game->vm_position,b1,sizeof b1);
    sprite(mock_sprite_draw,NULL,player_vm,0);
    ticks=2; phase=0.5; age=2; memcpy(player_vm+game->vm_age,&age,sizeof age);
    memcpy(player_vm+game->vm_position,b2,sizeof b2);
    sprite(mock_sprite_draw,NULL,player_vm,0);
    assert(fabsf(captured_pos[0]-110.0f)<1e-5f);
    /* Cleanup runtime globals */
    draw_node=NULL; proj_dt=NULL; proj_minor=NULL; player_factor=NULL;
    substep=0; subtick=0; proj_slice.armed=0; subtick_player.armed=0;
    memset(history,0,sizeof history);
    VirtualFree((void*)base,0,MEM_RELEASE); base=0;
    puts("PASS: R8 playfield prediction under substep=1/subtick=0, HUD no-overshoot, bullet spin and laser scale");
}
/* The sub-tick pass: slices sum to one frame, and it stands aside when it must. */
static void test_subtick(void) {
    struct SubtickPlayer s={0};double total=0;
    for (int i=1;i<=6;++i) total+=subtick_slice(&s,i/6.0,1);
    assert(fabs(total-1.0)<1e-12);
    assert(subtick_slice(&s,1.0,1)==0);        /* time did not advance */
    assert(subtick_slice(&s,1.5,0)==0);        /* not armed: the slice is consumed, not applied */
    assert(subtick_slice(&s,2.0,1)==0.5);      /* and the next one starts from there */
    assert(subtick_slice(&s,90.0,1)==0);       /* a stall belongs to the native tick */
    assert(subtick_slice(&s,90.5,1)==0.5);
    assert(subtick_slice(&s,90.1,1)==0);       /* backwards tau must not rewind moved_to */
    assert(fabs(subtick_slice(&s,90.75,1)-0.25)<1e-12);
    const float straight[2]={4,2},diagonal[2]={3,1.5f};float x,y;
    subtick_direction(0,straight,diagonal,&x,&y);assert(x==0&&y==0);
    subtick_direction(SUBTICK_UP,straight,diagonal,&x,&y);assert(x==0&&y==-4);
    subtick_direction(SUBTICK_DOWN|SUBTICK_FOCUS,straight,diagonal,&x,&y);assert(x==0&&y==2);
    subtick_direction(SUBTICK_LEFT,straight,diagonal,&x,&y);assert(x==-4&&y==0);
    subtick_direction(SUBTICK_LEFT|SUBTICK_RIGHT,straight,diagonal,&x,&y);assert(x==4); /* right wins */
    subtick_direction(SUBTICK_UP|SUBTICK_DOWN,straight,diagonal,&x,&y);assert(y==-4);   /* up wins */
    subtick_direction(SUBTICK_UP|SUBTICK_LEFT,straight,diagonal,&x,&y);assert(x==-3&&y==-3);
    subtick_direction(SUBTICK_DOWN|SUBTICK_RIGHT|SUBTICK_FOCUS,straight,diagonal,&x,&y);assert(x==1.5f&&y==1.5f);
    assert(subtick_clamp(5,10,100)==10);assert(subtick_clamp(200,10,100)==110);assert(subtick_clamp(50,10,100)==50);
    puts("PASS: sub-tick slices sum to one frame, stand aside when unarmed or stalled, direction and clamp");
}
/* The sub-step schedule: exactly 60 frames per second of ticks, every step dyadic, and
   the steps of each frame summing to exactly one frame with no tick straddling a boundary. */
static void test_substep(void) {
    const int rates[]={60,120,144,165,240,360,480,1000};
    for (unsigned r=0;r<sizeof rates/sizeof *rates;++r) {
        struct Substep s; substep_reset(&s);
        unsigned majors=0,ticks=0; double total=0,in_frame=0; int first=1;
        double last_phase=-1;
        for (int i=0;i<rates[r];++i) {
            struct SubstepTick t=substep_advance(&s,rates[r]);
            assert(t.phase>=0 && t.phase<1);
            assert(t.dt>0 && t.dt<=1.0f);
            /* dyadic: a whole number of 1/256 frames, so exact in float32 */
            assert((double)t.dt*256.0==(double)(long)((double)t.dt*256.0));
            if (t.major) {
                ++majors;
                if (!first) assert(in_frame==1.0);   /* the frame just ended exactly */
                first=0; in_frame=0; assert(t.phase==0);
            } else {
                assert(t.phase>last_phase);          /* phase advances inside a frame */
            }
            last_phase=t.phase; in_frame+=t.dt; total+=t.dt; ++ticks;
        }
        assert(in_frame==1.0);         /* the last frame of the second closed too */
        assert(majors==60);            /* 60 frames of logic per second, at every rate */
        assert(ticks==(unsigned)rates[r]);
        assert(total==60.0);           /* and no drift over the whole second */
    }
    /* At 60 the feature is inert: every tick is a boundary and carries a whole frame. */
    struct Substep s; substep_reset(&s);
    for (int i=0;i<10;++i) {
        struct SubstepTick t=substep_advance(&s,60);
        assert(t.major && t.dt==1.0f && t.phase==0);
    }
    /* A rate that is not a multiple of 60 deals uneven tick counts but exact frames. */
    struct Substep u; substep_reset(&u); unsigned seen[4]={0};
    for (int i=0;i<144;++i) {
        struct SubstepTick t=substep_advance(&u,144);
        if (t.major) { unsigned k=u.ticks_left+1; assert(k==2||k==3); seen[k]++; }
    }
    assert(seen[2] && seen[3]);
    puts("PASS: sub-step schedule, 60 frames/s at every rate, dyadic steps, exact frame sums");
}
int main(int argc,char** argv) {
    assert(argc==2);game=fixed_games[0];test_clock();test_history();test_subtick();test_substep();test_patches(argv[1]);
    test_december_profile();test_subtick_dying();test_r8_playfield_and_substep();
    return 0;
}
