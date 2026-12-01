/* Source Iai trigger31 requests an absolute camera turn twice (20/37).
 * World camera150/340 telemetry proves positive pitch raises its eye, while
 * GU camera9d8 lowers it; target pitch therefore maps to -3degrees here.
 * GU yaw describes look->eye rather than eye->look, hence the half turn.
 * Source nearest-main-bone selection currently uses GU posed bones: a rig
 * adaptation, pending per-monster semantic main-bone mapping.
 */
static void (*world_original_camera)(void *);
static unsigned world_camera_actor,world_camera_epoch,world_camera_seen;
static unsigned world_camera_sample,world_camera_active,world_camera_object;
static unsigned world_camera_origin[2];
static int world_camera_delta[2];
static float world_camera_age,world_camera_duration;

/* Special-move camera pull-backs: widen the lens for an ISS counter (until
 * its native roundslash effect is gone) and for a landed Spirit Thrust Helm
 * Breaker (until the dive lands), then ease back to the resting FOV. The lens
 * is the only camera field GU preserves after its own update. */
#define ML_WORLD_CAMERA_ZOOM_DEG 14.0f
static unsigned world_lens_iss_active,world_lens_iss_spawned;
static unsigned world_lens_iss_actor,world_lens_iss_epoch;
static float world_lens_iss_last_live,world_lens_iss_deadline;
static unsigned world_lens_helm_active,world_lens_helm_actor,world_lens_helm_epoch;
static float world_lens_helm_deadline;
static float world_lens_zoom,world_lens_tick;
static unsigned world_lens_prev_move;
#if ML_WORLD_ART_SHEATHE_BUFFER && ML_WORLD_INPUT_VM
/* Sakura Slash carries a native lens pull-back that cannot finish when the
 * art is cancelled early into Special Sheathe, leaving the camera zoomed out.
 * Pin the resting FOV for the whole art instead; this is opt-in with the art
 * sheathe buffer so the normal and ZR/R builds keep their stock lens. */
static unsigned world_camera_sakura(unsigned state,unsigned action,unsigned motion)
{
    if(state!=16)return 0;
    return action==W_ART_SAKURA_SLASH||action==W_ART_SAKURA_SWEEP||
        action==W_ART_SAKURA_FINISH||(action>=55&&action<=57)||
        (motion>=0x701&&motion<=0x703);
}
#endif
static void world_lens_iss_start(void *a)
{
    world_lens_iss_active=1;world_lens_iss_spawned=0;
    world_lens_iss_actor=(u32)(uptr)a;world_lens_iss_epoch=byte(a,AREA);
    world_lens_iss_last_live=world_elapsed;
    world_lens_iss_deadline=world_elapsed+4.0f;
    log_event("world_iss_zoom_start",(u32)(uptr)a,0,0,0);
}
static void world_lens_iss_spawn(void)
{
    world_lens_iss_spawned=1;
    /* Fallback if the particle hook cannot observe the effect. */
    world_lens_iss_deadline=world_elapsed+1.8f;
    log_event("world_iss_zoom_spawn",(u32)world_lens_iss_actor,0,0,0);
}
static void world_lens_iss_alive(void){world_lens_iss_last_live=world_elapsed;}
static void world_lens_helm_start(void *a)
{
    world_lens_helm_active=1;
    world_lens_helm_actor=(u32)(uptr)a;world_lens_helm_epoch=byte(a,AREA);
    world_lens_helm_deadline=world_elapsed+10.0f;
    log_event("world_helm_zoom_start",(u32)(uptr)a,0,0,0);
}

static unsigned world_direction(float x,float z)
{
    float ax=x<0?-x:x,az=z<0?-z:z;
    unsigned lo=0,hi=16384;
    while(hi-lo>1){
        unsigned mid=(lo+hi)/2;
        if(world_sin(mid)*az<world_sin(mid+16384)*ax)lo=mid;else hi=mid;
    }
    unsigned n=(lo+hi)/2;
    if(z<0)n=32768-n;
    return (x<0?65536-n:n)&65535;
}
static void world_camera_begin(void *a)
{
    world_camera_actor=(u32)(uptr)a;world_camera_epoch=byte(a,AREA);
    world_camera_seen=world_camera_active=0;
}
static unsigned world_camera_target(void *a,unsigned *yaw)
{
    WFollow *job=world_follow+7;
    if(!job->target||job->area!=byte(a,AREA))return 0;
    void *target=world_monster(job->uid);
    if((u32)(uptr)target!=job->target||byte(target,AREA)!=job->area)return 0;
    const float *hit=job->bone<0?0:world_raw_bone(target,(unsigned)job->bone);
    if(!hit)return 0;
    int bone=world_nearest_bone(target,a);
    const float *near=bone<0?0:world_raw_bone(target,(unsigned)bone);
    float v[3],distance=0;
    for(unsigned k=0;k<3;++k){
        float p=near?near[12+k]:real(target,0x40+4*k);
        v[k]=(p+hit[12+k]+job->point[k])*.5f-real(a,0x40+4*k);
        distance+=v[k]*v[k];
    }
    if(!(distance>2500)||!(v[0]*v[0]+v[2]*v[2]>.000001f))return 0;
    unsigned direction=world_direction(v[0],v[2]);
    if(!ml_heading_delta(direction,word(a,HEADING)))return 0;
    *yaw=(direction+32768)&65535;return 1;
}
static void world_camera(void *camera)
{
    void *a=(void *)(uptr)word(camera,0x85c);
    unsigned is_ls=local_ls(a);
    unsigned valid=is_ls&&world_camera_actor==(u32)(uptr)a&&
        world_camera_epoch==byte(a,AREA)&&(int16_t)u16(a,HP)>0;
    if(!valid)world_camera_active=0;
    else {
        if(world_camera_object!=(u32)(uptr)camera){
            world_camera_object=(u32)(uptr)camera;world_camera_active=0;
            log_event("world_camera_owner",(u32)(uptr)a,(u32)(uptr)camera,word(camera,0x9e0),word(camera,0x9e4));
        }
        unsigned fresh=world_camera_sample!=sample_sequence;float step=0;
        if(fresh){
            world_camera_sample=sample_sequence;
            float dt=real(a,0x1c)/60;
            if(dt>0&&dt<.5f){
                step=dt;
                if(world.move==W_BIG&&u16(a,STATE)==16&&u16(a,ACTION)==w_action(W_BIG)&&
                   u16(a,MOTION)==0x500+world.slot){
                    float frame=real(a,FRAME);
                    for(unsigned i=0;i<2;++i)if(!(world_camera_seen&(1u<<i))&&frame>=(i?37:20)){
                        world_camera_seen|=1u<<i;
                        unsigned yaw;
                        if(world_camera_target(a,&yaw)){
                            world_camera_origin[0]=word(camera,0x9e0)&65535;
                            world_camera_origin[1]=word(camera,0x9e4)&65535;
                            world_camera_delta[0]=ml_heading_delta((65536-546),world_camera_origin[0]);
                            world_camera_delta[1]=ml_heading_delta(yaw,world_camera_origin[1]);
                            /* Source TIML float keys0:.7 and37:.4, linear.
                             * Sample at the consumed frame, not at nominal20. */
                            world_camera_duration=w_float(world.source,W_FLOAT_CAMERA,frame);
                            world_camera_age=0;world_camera_active=1;
                            log_event("world_camera_request",(u32)(uptr)a,i,yaw,(u32)(world_camera_duration*1000000));
                        }
                    }
                }
            }
        }
        if(world_camera_active){
            float t=world_camera_age/world_camera_duration;if(t>1)t=1;
            float q=1-t;q*=q;float ease=1-q*q;
            for(unsigned k=0;k<2;++k){
                unsigned angle=(world_camera_origin[k]+(int)(world_camera_delta[k]*ease))&65535;
                put(camera,0x9e8+4*k,angle);put(camera,0x9e0+4*k,angle);put(camera,0x9d8+4*k,angle);
            }
            if(t>=1){world_camera_active=0;log_event("world_camera_done",(u32)(uptr)a,word(camera,0x9e0),word(camera,0x9e4),0);}
            /* Original samples the current clock, then advances it. The
             * read-only training trace agrees with a one-frame clock lag. */
            world_camera_age+=step;
        }
    }
    /* Keep GU's floor/obstruction constraints and eye-position calculation. */
    world_original_camera(camera);
    /* GU owns the lens: near/far/aspect/fov sit at 0x34/0x30/0x38/0x3c.
     * The Spirit Roundslash (GU motion 0x57F, source109) carries a ~104-frame
     * native camera work: fov 50 -> 44.8 at F19 -> 65.5 at F33 -> 50 at F104.
     * GU restarts that work from the current value on action changes, so it
     * both replays inside the World moves and leaves a jump at every hand-off.
     * The player wants it gone, so the lens is pinned to the resting FOV during
     * the whole spirit-combo action (0x1E, which contains 0x57F), every World
     * private action, and 110 frames after the last of them (one full work).
     * Pinning during the native action too removes the jump instead of only
     * hiding the curve inside the World moves.
     *
     * The resting FOV is only learned from a genuinely flat lens: the work moves
     * at least ~0.04deg per frame even near its 65.5deg peak, so a 0.02deg gate
     * never captures a zoom value. The pin snaps rather than eases because the
     * easing itself was a visible zoom. Cutscenes and non-LS actors are never
     * touched (is_ls), and the tail expires so they are not affected later. */
    unsigned lens_state=is_ls?u16(a,STATE):0,lens_action=is_ls?u16(a,ACTION):0;
    int lens_own=is_ls&&(w_private(lens_state,lens_action)||lens_action==30||
        (world.move&&world_bound&&world_bound_actor==(u32)(uptr)a&&lens_action==w_action(world.move)));
#if ML_WORLD_ART_SHEATHE_BUFFER && ML_WORLD_INPUT_VM
    if(is_ls&&world_camera_sakura(lens_state,lens_action,u16(a,MOTION)))lens_own=1;
#endif
    static float lens_rest=50.0f,lens_last;
    static unsigned lens_stable,lens_tail;
    float lens_fov=real(camera,0x3c);
    /* Only the player actor that started a special move owns the zoom. */
    unsigned iss_owner=world_lens_iss_active&&is_ls&&
        world_lens_iss_actor==(u32)(uptr)a&&world_lens_iss_epoch==byte(a,AREA);
    if(world_lens_iss_active&&!iss_owner)world_lens_iss_active=0;
    if(iss_owner){
        if(world_lens_iss_spawned){
            if(world_elapsed-world_lens_iss_last_live>0.10f)world_lens_iss_active=0;
        }else if(world_elapsed>world_lens_iss_deadline)world_lens_iss_active=0;
        if(world_elapsed>world_lens_iss_deadline+2.0f)world_lens_iss_active=0;
    }
    unsigned helm_owner=world_lens_helm_active&&is_ls&&
        world_lens_helm_actor==(u32)(uptr)a&&world_lens_helm_epoch==byte(a,AREA);
    if(world_lens_helm_active&&!helm_owner)world_lens_helm_active=0;
    if(helm_owner){
        /* Hold from the Spirit Thrust hit through rise, air and dive, then
         * release when the Helm Breaker lands. */
        if(world.move!=W_THRUST&&world.move!=W_RISE&&world.move!=W_AIR&&world.move!=W_DOWN)
            world_lens_helm_active=0;
        if(world_elapsed>world_lens_helm_deadline)world_lens_helm_active=0;
    }
    /* Advance the ease once per simulation frame even if the camera hook is
     * called more than once. */
    if(world_lens_tick!=world_elapsed){
        world_lens_tick=world_elapsed;
        float dt=real(a,0x1c)/60;
        if(!(dt>0&&dt<.5f))dt=1.0f/60;
        float target=(world_lens_iss_active&&iss_owner)||
            (world_lens_helm_active&&helm_owner)?1.0f:0.0f;
        if(target>world_lens_zoom){
            world_lens_zoom+=dt/0.50f;
            if(world_lens_zoom>target)world_lens_zoom=target;
        }else{
            world_lens_zoom-=dt/0.80f;
            if(world_lens_zoom<target)world_lens_zoom=target;
        }
    }
    unsigned lens_zoom=world_lens_zoom>0.0005f;
    if(lens_own)lens_tail=110;
    else if(lens_tail)--lens_tail;
    if(lens_zoom){
        set_real(camera,0x3c,lens_rest+ML_WORLD_CAMERA_ZOOM_DEG*world_lens_zoom);
    }else if(lens_own||lens_tail){
        set_real(camera,0x3c,lens_rest);
    }else if(lens_fov>20&&lens_fov<100){
        float d=lens_fov-lens_last;if(d<0)d=-d;
        if(d<.02f){if(++lens_stable>=12)lens_rest=lens_fov;}
        else lens_stable=0;
        lens_last=lens_fov;
    }
#ifndef ML_WORLD_LENS_PROBE
#define ML_WORLD_LENS_PROBE 1
#endif
#if ML_WORLD_LENS_PROBE
    /* Change-gated trace of the final lens so the next log proves the pin. */
    if(lens_own){
        static float lens_far,lens_near,lens_aspect,lens_fov_seen;
        static unsigned lens_move=~0u,lens_lines;
        float far=real(camera,0x30),near=real(camera,0x34);
        float aspect=real(camera,0x38),fov=real(camera,0x3c);
        unsigned changed=0;
        if(lens_move!=world.move){lens_move=world.move;lens_lines=0;changed=1;}
        else {
            float d;
            d=fov-lens_fov_seen;if(d<0)d=-d;if(d>.25f)changed=1;
            d=near-lens_near;if(d<0)d=-d;if(d>near*.01f+.001f)changed=1;
            d=far-lens_far;if(d<0)d=-d;if(d>far*.01f+.001f)changed=1;
            d=aspect-lens_aspect;if(d<0)d=-d;if(d>.0005f)changed=1;
        }
        if(changed&&lens_lines<16){
            ++lens_lines;
            lens_far=far;lens_near=near;lens_aspect=aspect;lens_fov_seen=fov;
            log_event("world_lens",world.move,word(camera,0x3c),word(camera,0x34),word(camera,0x38));
            log_event("world_lens_at",(u32)real(a,FRAME),u16(a,ACTION),u16(a,MOTION),byte(a,DRAWN));
        }
    }
    /* Leak detector: a FOV away from the resting value while the pin is off.
     * Edge-triggered per episode and capped, so cutscene zooms are visible in
     * the log without flooding it. */
    else if(is_ls&&lens_fov>20&&lens_fov<100){
        static unsigned leak_armed=1,leak_lines;
        float d=lens_fov-lens_rest;if(d<0)d=-d;
        if(d<=.5f)leak_armed=1;
        else if(leak_armed&&leak_lines<64){
            leak_armed=0;++leak_lines;
            log_event("world_lens_leak",word(camera,0x3c),u16(a,ACTION),u16(a,MOTION),byte(a,DRAWN));
        }
    }
#endif
}
