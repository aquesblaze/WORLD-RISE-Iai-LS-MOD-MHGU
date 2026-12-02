#include "moveset.h"
#if ML_WORLD_COMBAT
#include "world_core.h"
#endif
typedef uint32_t u32;
typedef uintptr_t uptr;
typedef u32 (*NativeCall)(void *,u32,u32,u32);
typedef uptr (__attribute__((pcs("aapcs-vfp"))) *NativeLayer)(void *,u32,u32,u32,float,float,float);
typedef struct {void *address;u32 length;const void *bytes,*original;unsigned char enabled,pad[3];} PublicPatch;
typedef struct {void *target,*detour,*original,*context;void **cell;unsigned char has_context;} PublicHook;
_Static_assert(sizeof(PublicPatch)==20,"Forge ARM32 Patch ABI");
_Static_assert(sizeof(PublicHook)==24,"Forge ARM32 Hook ABI");
extern PublicPatch forge_patch_create(void *,const void *,u32,u32);
extern void forge_patch_enable(PublicPatch *);
extern void forge_patch_disable(PublicPatch *);
extern void forge_patch_destroy(PublicPatch *);
extern PublicHook forge_hook_create(void *,void *,void **);

enum {VT=0x174cf64,STATE=0x2506,ACTION=0x250a,HEADING=0xfec,TARGET=0x14a0,
      FRAME=0x500,MOTION=0x4b4,AREA=0x1054,HP=0x13d6,DRAWN=0x2749,AIR=0x2514};
static uptr main_base;
static NativeCall original_weapon,original_common1,original_common2,original_request,virtual_request;
static NativeLayer original_layer;
#if ML_WORLD_ART_SHEATHE_BUFFER && ML_WORLD_INPUT_VM
static NativeCall original_common_art;
static PublicPatch patches[7];
#elif ML_ANIMATION_PREVIEW || ML_WORLD_COMBAT
static PublicPatch patches[6];
#else
static PublicPatch patches[4];
#endif
#if ML_ANIMATION_PREVIEW || ML_WORLD_COMBAT
static NativeCall original_equipment;
#endif
static u32 patch_count,installed,submitting,update_depth,held,sample_sequence,pad_valid;
static u32 bind_generation;static void *bind_actor;
static MLState controller;
static u32 logs,seen_actor;
static u32 seen_native=0xffffffffu,seen_motion=0xffffffffu;
static uint16_t u16(const void *p,u32 off){return *(const uint16_t *)((uptr)p+off);}
static u32 word(const void *p,u32 off){return *(const u32 *)((uptr)p+off);}
static float real(const void *p,u32 off){return *(const float *)((uptr)p+off);}
static void put(void *p,u32 off,u32 v){*(u32 *)((uptr)p+off)=v;}
static unsigned byte(const void *p,u32 off){return *(const unsigned char *)((uptr)p+off);}

static void log_event(const char *name,u32 a,u32 x,u32 y,u32 z)
{
    if(logs>=12000)return;
    ++logs;
    char b[160];u32 n=0;const char *prefix="ML_REBUILD: ",*hex="0123456789ABCDEF";
    for(u32 i=0;prefix[i];++i)b[n++]=prefix[i];
    for(u32 i=0;name[i]&&n<100;++i)b[n++]=name[i];
    u32 values[]={a,x,y,z};
    for(u32 j=0;j<4;++j){b[n++]=' ';for(int bit=28;bit>=0;bit-=4)b[n++]=hex[(values[j]>>bit)&15];}
    b[n++]='\n';
    register const char *r0 __asm__("r0")=b;register u32 r1 __asm__("r1")=n;
    __asm__ volatile("svc #0x27":"+r"(r0),"+r"(r1)::"memory","cc");
}
static void ml_pad_read(void)
{
    if(!installed)return;
    held=0;pad_valid=0;
    uptr pad=*(uptr *)(main_base+0x2126888);if(!pad||(pad&3))return;
    int index=*(int *)(pad+0x6b60);if(index<0||index>8)return;
    u32 raw=*(u32 *)(pad+(u32)index*0xb50+0x1d0);
    /* Default binding: every World move hangs off ZR (raw0x800) so GU's
     * native R (sprint / hunter-art shoulder) stays untouched. With
     * ML_WORLD_R_COMBOS the binding is swapped: physical R (raw0x200) drives
     * every World chord and physical ZR only fills the cancel-guard slot. */
#if ML_WORLD_R_COMBOS
    held=((raw&0x1000)?ML_X:0)|((raw&0x2000)?ML_A:0)|((raw&0x200)?ML_R:0)|
         ((raw&0x4000)?ML_B:0)|((raw&0x8000)?ML_Y:0)|((raw&0x800)?ML_ZR:0);
#else
    held=((raw&0x1000)?ML_X:0)|((raw&0x2000)?ML_A:0)|((raw&0x800)?ML_R:0)|
         ((raw&0x4000)?ML_B:0)|((raw&0x8000)?ML_Y:0)|((raw&0x200)?ML_ZR:0);
#endif
    pad_valid=1;
}
void ml_pad_refresh(void){++sample_sequence;ml_pad_read();}
/* Hunting style ids reported by native268818:0 Guild,1 Striker,2 Aerial,
 * 3 Adept,4 Valor,5 Alchemy. The World controller used to be Guild only; the
 * move set itself (private actions240..250 plus the appended motion bank) is
 * style-agnostic, so every style passes here. Out-of-range ids still fail
 * closed instead of trusting a stale style value. */
static int ls_style(void *a)
{
    if(!a||word(a,0)!=main_base+VT||!(word(a,0x13cc)&1))return -1;
    return ((int (*)(void *))(main_base+0x268818))(a);
}
#if ML_WORLD_COMBAT && ML_WORLD_INPUT_VM
/* Valor State flag. The bit lives on the hunter actor and is set only while
 * the V-Gauge is lit, so it avoids depending on the style-id enumeration. */
static unsigned ml_valor_active(void *a)
{
    return a&&(word(a,10056)&0x400000u)!=0;
}
#endif
static unsigned local_ls(void *a)
{
    int style=ls_style(a);
    return style>=0&&style<=5;
}
#if ML_ANIMATION_PREVIEW || ML_WORLD_COMBAT
#if ML_ATTACHMENT_PREVIEW || ML_WORLD_COMBAT
#include "attachment_data.h"
static NativeCall original_placement,original_equipment_motion;
/* Native3078b8 only rewrites the local pose when its placement-table pointer
 * changes, and writes nothing when that pointer is null. Preserve its input
 * state across our temporary source attachment, including the cache pointer.
 * Otherwise source312 frame34 reparents the last hand offset onto the back. */
static struct {u32 object,owner,active,pose[12],previous,joint,kind,cache;} attachment_native[2];
static float att_sqrt(float v);
#if ML_WORLD_QUICK_SHEATHE_RISE
/* Iai stance reference pose: slot238 frame100 set1, rotated 180 degrees about
 * local X. The object origin is the hilt. */
static unsigned quick_iai_pose(float *p,float *q,u32 role)
{
    const MLAttachmentClip *iai=0;
    for(u32 i=0;i<sizeof(ml_attachment_clips)/sizeof(*iai);++i)
        if(ml_attachment_clips[i].slot==238u){iai=&ml_attachment_clips[i];break;}
    if(!iai)return 0;
    u32 n=100;if(n>=iai->frames)n=iai->frames-1;
    const float *s=ml_attachment_samples[iai->offset+n];
    for(u32 i=0;i<3;++i)p[i]=s[i];
    for(u32 i=0;i<4;++i)q[i]=s[3+i];
    float x=q[0],y=q[1],z=q[2],w=q[3];
    q[0]=w;q[1]=z;q[2]=-y;q[3]=-x;
    (void)role;
    return 1;
}
/* Keep the sword's authored insertion angle relative to the scabbard, then
 * ride the animated scabbard so the two cannot drift. slot230:
 * samples+0 = sword (joint 8), samples+7 = scabbard (joint 12). */
static struct {void *owner;u32 epoch;unsigned ready;float t[16];} quick_sync;
/* Exact translation handed to the scabbard object. The sword copies this
 * value instead of resampling the clip, so it cannot land on a different
 * frame/owner than the scabbard actually uses. */
static struct {void *owner;u32 epoch;unsigned valid;float p[3],q[4];} quick_scabbard;
static const float *quick_bone(void *a,u32 id)
{
    return ((const float *(*)(void *,u32))(*(uptr **)a)[0xd0/4])(a,id);
}
static void quick_rot(const float *q,float *r)
{
    float x=q[0],y=q[1],z=q[2],w=q[3];
    float xx=x*x,yy=y*y,zz=z*z,xy=x*y,xz=x*z,yz=y*z,wx=w*x,wy=w*y,wz=w*z;
    r[0]=1-2*(yy+zz);r[1]=2*(xy+wz);r[2]=2*(xz-wy);
    r[4]=2*(xy-wz);r[5]=1-2*(xx+zz);r[6]=2*(yz+wx);
    r[8]=2*(xz+wy);r[9]=2*(yz-wx);r[10]=1-2*(xx+yy);
    r[3]=r[7]=r[11]=0;r[12]=r[13]=r[14]=0;r[15]=1;
}
static void quick_local(const float *p,const float *q,float *m)
{
    quick_rot(q,m);for(u32 i=0;i<3;++i)m[12+i]=p[i];
}
static void quick_mul(const float *m,const float *n,float *o)
{
    for(u32 c=0;c<4;++c)for(u32 r=0;r<4;++r){
        float s=0;for(u32 k=0;k<4;++k)s+=m[k*4+r]*n[c*4+k];
        o[c*4+r]=s;
    }
}
static unsigned quick_inv(const float *m,float *o)
{
    float r[9];
    for(u32 c=0;c<3;++c){
        float x=m[c*4],y=m[c*4+1],z=m[c*4+2];
        float nn=x*x+y*y+z*z;if(!(nn>.0001f))return 0;
        float k;__asm__("vsqrt.f32 %0, %1":"=t"(k):"t"(nn));k=1/k;
        r[c*3]=x*k;r[c*3+1]=y*k;r[c*3+2]=z*k;
    }
    for(u32 c=0;c<3;++c)for(u32 row=0;row<3;++row)o[c*4+row]=r[row*3+c];
    o[3]=o[7]=o[11]=0;o[15]=1;
    for(u32 row=0;row<3;++row){
        float s=0;for(u32 k=0;k<3;++k)s+=o[k*4+row]*m[12+k];
        o[12+row]=-s;
    }
    return 1;
}
/* selected: 1=sword (samples+0), 2=scabbard (samples+7). */
static void quick_sample(const MLAttachmentClip *clip,u32 n,u32 next,float frac,unsigned selected,float *p,float *q)
{
    const float *x=ml_attachment_samples[clip->offset+n]+(selected-1)*7;
    const float *y=ml_attachment_samples[clip->offset+next]+(selected-1)*7;
    float dot=0,nn=0,len;
    for(u32 i=0;i<3;++i)p[i]=x[i]+(y[i]-x[i])*frac;
    for(u32 i=3;i<7;++i)dot+=x[i]*y[i];
    float sign=dot<0?-1:1;
    for(u32 i=3;i<7;++i){q[i-3]=x[i]+(sign*y[i]-x[i])*frac;nn+=q[i-3]*q[i-3];}
    __asm__("vsqrt.f32 %0, %1":"=t"(len):"t"(nn));
    if(len>.00001f)for(u32 i=0;i<4;++i)q[i]/=len;
    else{q[0]=q[1]=q[2]=0;q[3]=1;}
}
/* Logging only: rest-local equipment points on the same parent bones. */
static const float qs_tip_local[3]={23.18f,-1.98f,60.31f};
static const float qs_mouth_local[3]={-7.84f,-4.57f,-4.46f};
static void qs_point(const float *m,const float *local,float *out)
{
    for(u32 k=0;k<3;++k)
        out[k]=m[12+k]+m[k]*local[0]+m[4+k]*local[1]+m[8+k]*local[2];
}
#endif
static unsigned attachment_pose(void *a,u32 role,float *out,u32 *joint,u32 *closed)
{
    u32 motion=u16(a,MOTION);float frame=W_ATTACH_FRAME(motion,real(a,FRAME));
    if((motion>>8)!=5||!(frame>=0&&frame<10000))return 0;
    const MLAttachmentClip *clip=0;
    for(u32 i=0;i<sizeof(ml_attachment_clips)/sizeof(*clip);++i)
        if(ml_attachment_clips[i].slot==W_ATTACH_SLOT(motion)){clip=&ml_attachment_clips[i];break;}
    if(!clip)return 0;
    u32 n=(u32)frame;if(n>=clip->frames)n=clip->frames-1;
    *closed=ml_attachment_weapon_motion[clip->offset+n]==0;
    u32 selected=ml_attachment_selection[clip->offset+n][role-9];
#if ML_WORLD_ART_SHEATHE_BUFFER
    /* Special Sheathe timeout hands back to GU's native sheathe clip 0x5f6
     * with the blade already seated. Follow the sheath's authored mount;
     * sampling the sword's own wrist selector pulls the closed pair apart. */
    if(motion==0x5f6&&*closed){
        role=10;
        selected=ml_attachment_selection[clip->offset+n][1];
        if(!selected)selected=2;
    }
#endif
    if(!selected)return 0;
    u32 next=n+1<clip->frames?n+1:n;
    const float *x=ml_attachment_samples[clip->offset+n]+(selected-1)*7;
    const float *y=ml_attachment_samples[clip->offset+next]+(selected-1)*7;
    float frac=frame-(float)n;if(frac>1)frac=1;
    for(u32 i=0;i<3;++i)out[i]=x[i]+(y[i]-x[i])*frac;
    out[3]=0;float dot=0;
    for(u32 i=3;i<7;++i)dot+=x[i]*y[i];
    float sign=dot<0?-1:1,len2=0,len;
    for(u32 i=3;i<7;++i){out[i+1]=x[i]+(sign*y[i]-x[i])*frac;len2+=out[i+1]*out[i+1];}
    __asm__("vsqrt.f32 %0, %1":"=t"(len):"t"(len2));
    if(!(len>0.00001f))return 0;
    for(u32 i=4;i<8;++i)out[i]/=len;
    out[8]=out[9]=out[10]=1;out[11]=0;*joint=selected==1?8:12;
#if ML_WORLD_QUICK_SHEATHE_RISE
    /* Remember the pose the scabbard itself is about to receive. */
    if(motion==0x5fbu&&role==9){
        quick_scabbard.owner=a;quick_scabbard.epoch=byte(a,AREA);
        for(u32 i=0;i<3;++i)quick_scabbard.p[i]=out[i];
        for(u32 i=0;i<4;++i)quick_scabbard.q[i]=out[4+i];
        quick_scabbard.valid=1;
    }
    /* After insertion the sword copies the scabbard's full pose: same joint
     * 12, translation and rotation, so the blade sits inside the sheath.
     * slot230: samples+7 = scabbard (joint 12), samples+0 = sword (joint 8). */
    if(motion==0x5fbu&&role==10){
        float now=real(a,FRAME);
        if(now<W_QUICK_SYNC_AT){
            if(quick_sync.owner==a&&quick_sync.epoch==byte(a,AREA))quick_sync.ready=0;
        }else{
            float ps[3],qs[4],pw[3],qw[4];
            quick_sample(clip,n,next,frac,2,ps,qs);   /* scabbard, joint 12 */
            quick_sample(clip,n,next,frac,1,pw,qw);   /* sword,    joint 8  */
            const float *b8=quick_bone(a,8),*b12=quick_bone(a,12);
            if(b8&&b12){
                float B8[16],B12[16],Lw[16],Ls[16],B12i[16],X[16],P[16],Lsi[16];
                for(u32 i=0;i<16;++i){B8[i]=b8[i];B12[i]=b12[i];}
                quick_local(pw,qw,Lw);
                quick_local(ps,qs,Ls);
                if(quick_sync.owner!=a||quick_sync.epoch!=byte(a,AREA)){
                    quick_sync.owner=a;quick_sync.epoch=byte(a,AREA);quick_sync.ready=0;
                }
                if(!quick_sync.ready&&quick_inv(B12,B12i)){
                    quick_mul(B12i,B8,X);   /* bone8 -> bone12 space */
                    quick_mul(X,Lw,P);      /* sword pose in bone12 space */
                    if(quick_inv(Ls,Lsi)){
                        quick_mul(Lsi,P,quick_sync.t);  /* sword offset from scabbard */
                        quick_sync.ready=1;
                    }
                }
                if(quick_sync.ready){
                    /* Copy the scabbard's real pose: translation and rotation,
                     * so the sword cannot differ from it in any axis. */
                    if(quick_scabbard.valid&&quick_scabbard.owner==a&&
                       quick_scabbard.epoch==byte(a,AREA)){
                        for(u32 i=0;i<3;++i)out[i]=quick_scabbard.p[i];
                        for(u32 i=0;i<4;++i)out[4+i]=quick_scabbard.q[i];
                    }else{
                        for(u32 i=0;i<3;++i)out[i]=ps[i];
                        for(u32 i=0;i<4;++i)out[4+i]=qs[i];
                    }
                    *joint=12;*closed=1;
                }
            }
        }
    }
#endif
    return 1;
}
/* During 312 the authored hand selector disappears at frame 34. Preserve
 * the evaluated equipment transform when crossing to the native back joint.
 * Work in the new joint's local space so turning cannot leave the sword behind. */
static struct {void *object,*owner;u32 epoch;float pose[7],last;} holster[2];
static float att_sqrt(float v){float x;__asm__("vsqrt.f32 %0, %1":"=t"(x):"t"(v));return x;}
/* Each equipment role keeps the model's actual back placement while the
 * weapon is drawn. The private timeout has no GU placement-table row of its
 * own, so it must land on the same socket the game uses when sheathed. */
static struct {void *owner;unsigned epoch,model;float pose[12];} back_rest[2];
/* Scabbardless sword: shrink it to 0.8 during iai stance and the Special
 * Sheathe timeout clip. Only pose scale is touched; no damage, camera or
 * other motion is affected. */
#define SS_SCALE 0.8f
#if ML_WORLD_ART_SHEATHE_BUFFER
static float ss_sheath_scale[3]={1,1,1};
#endif
static unsigned holster_pose(void *a,void *o,unsigned ix,unsigned prior,float *out,u32 *joint,u32 *closed)
{
    float f=real(a,FRAME);
    if(u16(a,MOTION)!=0x5f6||!(f>=34&&f<90)){holster[ix].object=0;return 0;}
    *joint=word(o,0x13cc);*closed=1;
    if(*joint>=255)return 0;
    if(!holster[ix].object && prior && f<38){
        const float *p=((const float *(*)(void *,u32))(*(uptr **)a)[0x54/4])(a,*joint);
        const float *m=(const float *)((uptr)o+0xb0);
        if(!p)return 0;
        float rot[9],*v=holster[ix].pose;
        for(unsigned i=0;i<3;++i){
            float x=p[i*4],y=p[i*4+1],z=p[i*4+2],nn=x*x+y*y+z*z;
            if(!(nn>.01f&&nn<100))return 0;
            v[i]=(x*(m[12]-p[12])+y*(m[13]-p[13])+z*(m[14]-p[14]))/nn;
            for(unsigned j=0;j<3;++j)rot[i*3+j]=(x*m[j*4]+y*m[j*4+1]+z*m[j*4+2])/nn;
        }
        float *q=v+3,diag=rot[0]+rot[4]+rot[8];
        if(diag>0){float t=2*att_sqrt(1+diag);q[3]=t*.25f;q[0]=(rot[7]-rot[5])/t;q[1]=(rot[2]-rot[6])/t;q[2]=(rot[3]-rot[1])/t;}
        else {unsigned i=rot[0]>rot[4]?0:1;if(rot[8]>rot[i*3+i])i=2;unsigned j=(i+1)%3,k=(i+2)%3;
            float t=2*att_sqrt(1+rot[3*i+i]-rot[3*j+j]-rot[3*k+k]);if(!(t>.01f))return 0;
            q[i]=t*.25f;q[j]=(rot[3*i+j]+rot[3*j+i])/t;q[k]=(rot[3*i+k]+rot[3*k+i])/t;q[3]=(rot[3*k+j]-rot[3*j+k])/t;}
        holster[ix].object=o;holster[ix].owner=a;holster[ix].epoch=byte(a,AREA);holster[ix].last=f;
    }
    if(holster[ix].object!=o||holster[ix].owner!=a||holster[ix].epoch!=byte(a,AREA)||holster[ix].last>f)return 0;
    holster[ix].last=f;
    float t=(f-34)/34;if(t>1)t=1;t=t*t*(3-2*t);float *v=holster[ix].pose;
    unsigned rest=back_rest[ix].owner==a&&back_rest[ix].epoch==byte(a,AREA)&&
                 back_rest[ix].model==(u32)(uptr)o;
    for(unsigned i=0;i<12;++i)out[i]=rest?back_rest[ix].pose[i]:real(o,0x40+i*4);
    for(unsigned i=0;i<3;++i)out[i]=v[i]+t*(out[i]-v[i]);
    float dot=0,n=0;for(unsigned i=0;i<4;++i)dot+=v[3+i]*out[4+i];
    for(unsigned i=0;i<4;++i){out[4+i]=v[3+i]*(1-t)+(dot<0?-t:t)*out[4+i];n+=out[4+i]*out[4+i];}
    if(!(n>.001f))return 0;n=att_sqrt(n);for(unsigned i=0;i<4;++i)out[4+i]/=n;
    return 1;
}
static u32 preview_placement(void *object,u32 owner,u32 role,u32 flags)
{
    unsigned ix=role==10?1:0;
    unsigned prior=attachment_native[ix].active&&attachment_native[ix].object==(u32)(uptr)object&&attachment_native[ix].owner==owner;
    if((role==9||role==10)&&attachment_native[ix].active){
        if(attachment_native[ix].object==(u32)(uptr)object&&attachment_native[ix].owner==owner){
            for(unsigned i=0;i<12;++i)put(object,0x40+4*i,attachment_native[ix].pose[i]);
            put(object,0x13c8,attachment_native[ix].previous);
            put(object,0x13cc,attachment_native[ix].joint);
            put(object,0x13d4,attachment_native[ix].kind);
            put(object,0x1408,attachment_native[ix].cache);
        }
        attachment_native[ix].active=0;
    }
    u32 result=original_placement(object,owner,role,flags);
    void *a=(void *)(uptr)owner;float pose[12];u32 joint,closed;
    if((role!=9&&role!=10)||!local_ls(a))return result;
#if ML_WORLD_ART_SHEATHE_BUFFER
    float native_scale[3]={real(object,0x60),real(object,0x64),real(object,0x68)};
#endif
    if((role==9||role==10)&&word(object,0x13cc)==2&&word(object,0x13d4)==2&&word(object,0x1408)&&
       (u16(a,MOTION)>>8!=5||u16(a,MOTION)<0x5e0)){
        back_rest[ix].owner=a;back_rest[ix].epoch=byte(a,AREA);back_rest[ix].model=(u32)(uptr)object;
        for(unsigned i=0;i<12;++i)back_rest[ix].pose[i]=real(object,0x40+4*i);
    }
    if(attachment_pose(a,role,pose,&joint,&closed))holster[ix].object=0;
    else if(!holster_pose(a,object,ix,prior,pose,&joint,&closed))return result;
#if ML_WORLD_ART_SHEATHE_BUFFER
    /* The timeout clip drops its authored socket at frame 34. Snap to this
     * model's real rested back pose instead of the baked reference socket,
     * which is what left scabbardless blades floating off the hunter. */
    if(u16(a,MOTION)==0x5f6&&closed&&real(a,FRAME)>=34.0f&&
       back_rest[ix].owner==a&&back_rest[ix].epoch==byte(a,AREA)&&
       back_rest[ix].model==(u32)(uptr)object){
        for(unsigned i=0;i<12;++i)pose[i]=back_rest[ix].pose[i];
        joint=2;
    }
#endif
#if ML_WORLD_ART_SHEATHE_BUFFER
    /* Only the native timeout clip 0x5f6 inherits the scabbard's native scale
     * so the seated pair stays aligned. The Rise quick sheathe clip 0x5fb
     * keeps the scale authored by its attachment rows; borrowing the scabbard
     * scale there made the drawn sword visibly change size. */
    {
        u32 motion=u16(a,MOTION);
        if(motion==0x5f6){
            if(role==10){
                ss_sheath_scale[0]=native_scale[0];
                ss_sheath_scale[1]=native_scale[1];
                ss_sheath_scale[2]=native_scale[2];
                pose[8]=native_scale[0];pose[9]=native_scale[1];pose[10]=native_scale[2];
            }else if(closed&&role==9){
                pose[8]=ss_sheath_scale[0];pose[9]=ss_sheath_scale[1];pose[10]=ss_sheath_scale[2];
            }
        }
    }
#endif
#if ML_WORLD_QUICK_SHEATHE_RISE
    /* Role9 = pedang (pemetaan visual user). Roll 180 degrees about its own
     * local X: pose quaternion q becomes q * (1,0,0,0). Translation, joint,
     * sync, and role10 (sarung) are untouched. Swing only. */
    if(u16(a,MOTION)==0x5fbu&&role==9){
        float f=real(a,FRAME);
        if(f>=0.0f&&f<W_QUICK_SYNC_AT){
            float x=pose[4],y=pose[5],z=pose[6],w=pose[7];
            pose[4]=w;pose[5]=z;pose[6]=-y;pose[7]=-x;
        }
    }
    /* Iai stance: use the slot238 frame100 pose and parent it to the right
     * palm. The in-game reference shows the hilt sitting at joint 12, so the
     * hilt (object origin) is placed on that joint. */
    {
        u32 motion=u16(a,MOTION);
        int iai=(motion==0x5fbu&&real(a,FRAME)>=W_QUICK_SYNC_AT)||
                (motion==0x5eeu&&u16(a,ACTION)!=0xf7u);
        if(iai&&quick_iai_pose(pose,pose+4,role)){
            /* Shift the pivot 6 units to the left (local -X) of the palm. */
            pose[0]=-6.0f;pose[1]=0.0f;pose[2]=0.0f;
            /* Yaw the sword and scabbard 160 degrees about the palm. The
             * object origin is the hilt, so the pivot stays on the palm. */
            const float s=0.984807753f,c=0.173648178f;
            float x=pose[4],y=pose[5],z=pose[6],w=pose[7];
            pose[4]=c*x+s*z;pose[5]=c*y+s*w;
            pose[6]=c*z-s*x;pose[7]=c*w-s*y;
            /* Roll 90 degrees about the blade's long axis (local Z). The tip
             * stays on the same line; only the edge orientation turns. */
            const float r=0.707106781f;
            x=pose[4];y=pose[5];z=pose[6];w=pose[7];
            pose[4]=r*(x+y);pose[5]=r*(y-x);
            pose[6]=r*(w+z);pose[7]=r*(w-z);
            /* Tilt 15 degrees about local X. */
            const float sx=0.130526192f,cx=0.991444861f;
            x=pose[4];y=pose[5];z=pose[6];w=pose[7];
            pose[4]=cx*x+sx*w;pose[5]=cx*y+sx*z;
            pose[6]=cx*z-sx*y;pose[7]=cx*w-sx*x;
            /* Tilt 2 degrees downward about local Y. */
            const float sy=0.017452406f,cy=0.999847695f;
            x=pose[4];y=pose[5];z=pose[6];w=pose[7];
            pose[4]=cy*x+sy*z;pose[5]=cy*y+sy*w;
            pose[6]=cy*z-sy*x;pose[7]=cy*w-sy*y;
            joint=12;
        }
    }
#endif
    attachment_native[ix].object=(u32)(uptr)object;attachment_native[ix].owner=owner;
    for(unsigned i=0;i<12;++i)attachment_native[ix].pose[i]=word(object,0x40+4*i);
    attachment_native[ix].previous=word(object,0x13c8);
    attachment_native[ix].joint=word(object,0x13cc);
    attachment_native[ix].kind=word(object,0x13d4);
    attachment_native[ix].cache=word(object,0x1408);attachment_native[ix].active=1;
#if ML_WORLD_ART_SHEATHE_BUFFER
    /* Scabbardless sword 0.8: set pose scale before the engine recomputes
       the attachment matrix from object+0x40..; post-call reaffirms it. */
    {
        u32 ss_motion=u16(a,MOTION);
        int ss=ss_motion==0x5f6;
#if ML_WORLD_QUICK_SHEATHE_RISE
        float ss_f=real(a,FRAME);
        if((ss_motion==0x5fbu&&ss_f>=W_QUICK_SYNC_AT)||
           (ss_motion==0x5eeu&&u16(a,ACTION)!=0xf7u))ss=1;
#endif
        if(ss){pose[8]=SS_SCALE;pose[9]=SS_SCALE;pose[10]=SS_SCALE;}
    }
#endif
    for(u32 i=0;i<12;++i)*(float *)((uptr)object+0x40+4*i)=pose[i];
    put(object,0x13c8,word(object,0x13cc));put(object,0x13cc,joint);
    put(object,0x13d4,role==10||closed?2:1);put(object,0x1408,0);
    ((void (*)(void *,void *,u32))(*(uptr **)object)[0x48/4])(object,a,joint);
#if ML_WORLD_ART_SHEATHE_BUFFER
    {
        u32 motion=u16(a,MOTION);
        if(motion==0x5f6){
            if(role==10){
                ss_sheath_scale[0]=real(object,0x60);
                ss_sheath_scale[1]=real(object,0x64);
                ss_sheath_scale[2]=real(object,0x68);
            }else if(closed&&role==9){
                pose[8]=ss_sheath_scale[0];pose[9]=ss_sheath_scale[1];pose[10]=ss_sheath_scale[2];
                *(float *)((uptr)object+0x60)=pose[8];
                *(float *)((uptr)object+0x64)=pose[9];
                *(float *)((uptr)object+0x68)=pose[10];
            }
        }
    }
#endif
#if ML_WORLD_ART_SHEATHE_BUFFER
    /* Scabbardless sword scale 0.8, applied last so nothing above overrides it.
     * Native sheathe timeout 0x5f6, plus iai stance (0x5fb after sync / 0x5ee).
     * Only pose scale is touched; position, joint and orientation are kept. */
    {
        u32 motion=u16(a,MOTION);
        int ss=motion==0x5f6;
#if ML_WORLD_QUICK_SHEATHE_RISE
        float f=real(a,FRAME);
        if((motion==0x5fbu&&f>=W_QUICK_SYNC_AT)||
           (motion==0x5eeu&&u16(a,ACTION)!=0xf7u))ss=1;
#endif
        if(ss){
            pose[8]=SS_SCALE;pose[9]=SS_SCALE;pose[10]=SS_SCALE;
            *(float *)((uptr)object+0x60)=SS_SCALE;
            *(float *)((uptr)object+0x64)=SS_SCALE;
            *(float *)((uptr)object+0x68)=SS_SCALE;
        }
    }
#endif
#if ML_WORLD_QUICK_SHEATHE_RISE
    /* Placement telemetry for 0x5FB: role 9 = scabbard, 10 = sword.
     * One sample per frame per role; logging only, no pose changes. */
    if(u16(a,MOTION)==0x5fbu){
        static u32 qs_bucket[2];
        u32 frame=(u32)real(a,FRAME);
        if(frame!=qs_bucket[ix]){
            const float *m=(const float *)((uptr)object+0xb0);
            u32 bone=role==10?8:12;
            qs_bucket[ix]=frame;
            log_event("qs_state",(u32)(uptr)object,role,frame,(joint<<16)|closed);
            for(u32 i=0;i<3;++i){
                log_event("qs_world",(u32)(uptr)object,role+i*3,
                          *(u32 *)&m[12+i],word(object,0x13d0));
                log_event("qs_local",(u32)(uptr)object,role+i*3,
                          *(u32 *)&pose[i],0);
                log_event("qs_quat",(u32)(uptr)object,role+i*3,
                          *(u32 *)&pose[4+i],0);
            }
            log_event("qs_quat",(u32)(uptr)object,role+9,*(u32 *)&pose[7],0);
            const float *b=quick_bone(a,bone);
            if(b)for(u32 i=0;i<3;++i)
                log_event("qs_bone",(u32)(uptr)a,bone+i*3,
                          *(u32 *)&b[12+i],frame);
            if(role==10){
                const float *m8=quick_bone(a,8),*m12=quick_bone(a,12);
                if(m8&&m12){
                    float tip[3],mouth[3],delta[3];
                    qs_point(m8,qs_tip_local,tip);
                    qs_point(m12,qs_mouth_local,mouth);
                    for(u32 i=0;i<3;++i){
                        log_event("qs_tip",(u32)(uptr)a,i,*(u32 *)&tip[i],frame);
                        log_event("qs_mouth",(u32)(uptr)a,i,*(u32 *)&mouth[i],frame);
                        delta[i]=tip[i]-mouth[i];
                    }
                    float distance=att_sqrt(delta[0]*delta[0]+delta[1]*delta[1]+delta[2]*delta[2]);
                    log_event("qs_pair",(u32)(uptr)a,*(u32 *)&distance,frame,0);
                }
            }
        }
    }
    /* Iai stance telemetry: palms, sword hilt and blade tip.
     * x=20..22 bone8 (other arm), 23..25 bone12 (right palm holding the
     * hilt), 26..28 role9 object origin (hilt), 29..31 blade tip
     * (role9 object world * qs_tip_local). z=frame. Logging only. */
    {
        u32 motion=u16(a,MOTION),frame=(u32)real(a,FRAME);
        int stance=motion==0x5fbu?frame>=W_QUICK_SYNC_AT:
                   motion==0x5eeu&&u16(a,ACTION)!=0xf7u;
        static u32 qs_stance_bucket;
        u32 key=(motion<<16)|(frame&0xffffu);
        if(stance&&role==9&&key!=qs_stance_bucket){
            const float *m8=quick_bone(a,8),*m12=quick_bone(a,12);
            if(m8&&m12){
                const float *ow=(const float *)((uptr)object+0xb0);
                float tip[3];qs_point(ow,qs_tip_local,tip);
                qs_stance_bucket=key;
                for(u32 i=0;i<3;++i){
                    log_event("qs_world",(u32)(uptr)a,20+i,*(u32 *)&m8[12+i],frame);
                    log_event("qs_world",(u32)(uptr)a,23+i,*(u32 *)&m12[12+i],frame);
                    log_event("qs_world",(u32)(uptr)a,26+i,*(u32 *)&ow[12+i],frame);
                    log_event("qs_world",(u32)(uptr)a,29+i,*(u32 *)&tip[i],frame);
                }
            }
        }
    }
#endif
    /* The outer native update still owns weapon animation, visibility,
     * matrix evaluation and its base update. Never run those twice. */
    return result;
}
static u32 preview_equipment_motion(void *object,u32 owner,u32 c,u32 d)
{
    void *a=(void *)(uptr)owner;
#if ML_WORLD_QUICK_SHEATHE_RISE
    /* Keep the native weapon clip for the Rise quick clip. The slot230
     * weapon-motion row changes the blade during insertion; the pushed
     * attachment pose logic below still supplies sword/sheath placement. */
    if(u16(a,MOTION)==0x5fbu)return original_equipment_motion(object,owner,c,d);
#endif
    if(word(object,0x13d0)==9&&local_ls(a)){
        unsigned motion=u16(a,MOTION);float frame=W_ATTACH_FRAME(motion,real(a,FRAME));
        if((motion>>8)==5&&frame>=0&&frame<10000)
        for(unsigned i=0;i<sizeof(ml_attachment_clips)/sizeof(*ml_attachment_clips);++i){
            const MLAttachmentClip *clip=ml_attachment_clips+i;
            if(clip->slot!=W_ATTACH_SLOT(motion))continue;
            unsigned n=(unsigned)frame;if(n>=clip->frames)n=clip->frames-1;
            int source=ml_attachment_weapon_motion[clip->offset+n];
            if(source<0||source>3)break;
            unsigned target=source<2?(unsigned)source:220u+(unsigned)source-2u;
            if(!((u32 (*)(void *,u32))(main_base+0x953b10))(object,target))break;
            /* Native fallback keeps a second layer101 (drawn pose). Leaving
             * it active overrides our blade scale even when layer0 advances.
             * Match native308d10's missing-secondary handling for private clips;
             * ordinary body motion will restore its own secondary layer. */
            if(u16(object,0x5f4)!=0xffffu)
                ((NativeLayer)(main_base+0x954640))(object,1,0xffffu,0,0,0,1);
            unsigned body=5000u+clip->slot;
            if(source>=2||u16(object,MOTION)!=target||word(object,0x13c4)!=body){
                float age=source<2?0:(float)ml_attachment_weapon_age[clip->offset+n]+frame-(float)n;
                if(age>10)age=10;
                if(u16(object,MOTION)!=target||word(object,0x13c4)!=body)
                    ((NativeLayer)(main_base+0x954640))(object,0,target,0,0,age,1);
                /* Native308bf4 synchronizes a weapon by writing requested
                 * frame4fc and setting4bc bit4, retaining normal rate1.
                 * Source306[73,80) and307..311[0,8) have body/weapon rate1. */
                if(source>=2){
                    *(float *)((uptr)object+0x4fc)=age;
                    put(object,0x4bc,word(object,0x4bc)|0x10u);
                }
            }
            put(object,0x13c4,body);
            return 0;
        }
    }
    return original_equipment_motion(object,owner,c,d);
}
#endif
static u32 preview_equipment(void *object,u32 b,u32 c,u32 d)
{
    void *a=(void *)(uptr)word(object,0x30);u32 role=word(object,0x13d0);
    if((role!=9&&role!=10)||!local_ls(a))return original_equipment(object,b,c,d);
    u32 result=original_equipment(object,b,c,d);
#if ML_WORLD_COMBAT
    return result; /* Combat builds do not need per-bone preview telemetry. */
#else
    static void *objects[2];static u32 motions[2],bins[2];
    u32 ix=role-9,motion=u16(a,MOTION);float frame=real(a,FRAME);
    if((motion>>8)!=5||!(frame>=0&&frame<10000))return result;
    if(motion==0x501&&frame>=1)return result;
    u32 bin=(u32)frame/32;
    if(objects[ix]==object&&motions[ix]==motion&&bins[ix]==bin)return result;
    objects[ix]=object;motions[ix]=motion;bins[ix]=bin;
    log_event("equip_state",(u32)(uptr)object,role,motion,word(object,0x13cc));
    log_event("equip_clock",(u32)(uptr)object,word(a,FRAME),word(object,0x13d4),(u32)(uptr)a);
    log_event("equip_motion",(u32)(uptr)object,word(object,0x4b4),word(object,0x500),word(object,0x110));
    for(u32 i=0;i<4;++i)
        log_event("equip_pose",(u32)(uptr)object,word(object,0x40+i*12),word(object,0x44+i*12),word(object,0x48+i*12));
    if(motion==0x5e6&&bin==3){
        const void *parent=((const void *(*)(void *,u32))(*(uptr **)a)[0x54/4])(a,word(object,0x13cc));
        if(parent)for(u32 i=0;i<4;++i)
            log_event("equip_parent",(u32)(uptr)object,word(parent,i*16),word(parent,i*16+4),word(parent,i*16+8));
        log_event("equip_actor",(u32)(uptr)object,word(a,0x40),word(a,0x44),word(a,0x48));
    }
    return result;
#endif
}
#endif
static MLObservation observe(void *a,unsigned direction)
{
    MLObservation o={0};o.actor=(u32)(uptr)a;
    o.epoch=byte(a,AREA);o.sample_sequence=sample_sequence;
    o.bind_generation=a==bind_actor?bind_generation:0;
    o.native_action=u16(a,ACTION);o.motion=u16(a,MOTION);o.phase=byte(a,5);
    o.held=held;o.gauge=word(a,0x2780);o.heading=u16(a,HEADING);o.input_heading=o.heading;
    o.animation_frame=real(a,FRAME);o.simulation_delta=real(a,0x1c);
    /* Native thrust f_139a5fc calls f_b50bcc(actor+0x4b0): byte6 bit2. */
    o.motion_finished=(byte(a,0x4b6)>>2)&1;
    o.magnitude=(unsigned)(int)(int16_t)u16(a,0x1410);
    if(o.magnitude>128)o.magnitude=0;
    o.eligible=pad_valid&&u16(a,STATE)==16&&(byte(a,DRAWN)&1)&&
        (int16_t)u16(a,HP)>0&&!(word(a,AIR)&0x400);
    if(direction&&o.magnitude>=50){
        u32 target=word(a,TARGET);
        ((void (*)(void *))(main_base+0x27f678))(a);
        o.input_heading=u16(a,TARGET);put(a,TARGET,target);
    }
    return o;
}
#if ML_WORLD_COMBAT
#include "world_adapter.inc"
#endif
static u32 request_hook(void *a,u32 state,u32 action,u32 flags)
{
    if(submitting||!local_ls(a))return original_request(a,state,action,flags);
    /* Requests can precede the post-poll hook. Refresh bits without adding
     * another simulation sample or advancing any buffered-key timer. */
    ml_pad_read();
#if ML_WORLD_COMBAT
#if ML_WORLD_ART_SHEATHE_BUFFER && ML_WORLD_INPUT_VM
    if(world_art_reserve_b(a,state,action,flags))return 0;
#endif
    if(world_request(a,state,action,flags))return 0;
    /* Native roll requests outside a World decision also need the back-roll
     * facing arm; plugin-driven rolls are armed in world_pay() instead. */
    if(state==1&&(action==6||action==13||action==14)&&u16(a,STATE)==16&&
       (held&ML_B)&&!(held&ML_R)){
        MLObservation roll=observe(a,1);
        if(roll.eligible&&world_attack_back(&roll))world_back_roll_arm(a,roll.heading);
    }
#if ML_WORLD_INPUT_VM
    return original_request(a,state,action,flags);
#endif
#endif
    MLObservation o=observe(a,0);
    if(o.eligible&&o.native_action==4&&o.motion==0x569&&state==16&&
       ((action>=8&&action<=14)||action==28||action==29))
        log_event("native_fade_offer",o.actor,action,(u32)o.animation_frame,word(a,0x2514));
    if(ml_should_filter(&controller,&o,state,action))return 0;
    /* No decisions, input consumption or delayed native requests here. */
    ml_reset(&controller);
    return original_request(a,state,action,flags);
}
static uptr __attribute__((pcs("aapcs-vfp"))) layer_hook(void *a,u32 layer,u32 motion,u32 flags,float blend,float start,float speed)
{
#if ML_ANIMATION_PREVIEW
    /* Disposable visual experiment only. Never enabled in the normal build.
     * The native thrust handler is used as a playback host, not a combat
     * implementation. Only use with the matching event-free preview ARC. */
    static u32 preview_index;
    static const u32 preview_slots[]={224,225,226,227,228,229,230,238,239,240,241,242,243,244,245};
    if(layer==0&&motion!=0xffffu&&local_ls(a)){
        log_event("preview_layer_input",(u32)(uptr)a,motion,u16(a,ACTION),flags);
        if(motion==5105u&&u16(a,ACTION)==4){
            u32 slot=preview_slots[preview_index%15];
            void *resource=(void *)(uptr)word(a,0xf04+5*4);
            u32 bank=resource?word(resource,0x64):0;
            if(bank&&word((void *)(uptr)bank,0)==0x00544d4c&&
               u16((void *)(uptr)bank,6)>slot&&word((void *)(uptr)bank,8+4*slot)){
                motion=5000u+slot;++preview_index;blend=0;
                log_event("preview_bind",(u32)(uptr)a,slot,preview_index,motion);
            }
        }
    }
#endif
#if ML_WORLD_COMBAT
    if(!layer && world_idle_actor==a && motion!=0xffffu){
        world_idle_actor=0;
        if(world_idle_epoch==byte(a,AREA)&&u16(a,MOTION)==world_idle_motion){
            log_event("world_idle_bind",(u32)(uptr)a,motion,flags,(u32)blend);
            if(motion==5001u && blend<8){flags|=0x81u;blend=8;}
        }
    }
    if(layer==0&&motion!=0xffffu&&motion!=5000u+WORLD_BACK_ROLL_SLOT)
        world_back_roll_end(a);
    if(layer==0&&local_ls(a)){
        unsigned roll=world_back_roll_bind(a,motion);
        if(roll)motion=roll;
    }
#endif
    uptr result=original_layer(a,layer,motion,flags,blend,start,speed);
    if(layer==0&&motion!=0xffffu&&local_ls(a)){
        if(bind_actor!=a){bind_actor=a;bind_generation=0;}
        ++bind_generation;
    }
    return result;
}
static u32 update(void *a,u32 b,u32 c,u32 d,NativeCall original)
{
    if(update_depth)return original(a,b,c,d);
    if(!local_ls(a)){
        if(controller.actor==(u32)(uptr)a)ml_reset(&controller);
#if ML_WORLD_COMBAT
#if ML_WORLD_ART_SHEATHE_BUFFER && ML_WORLD_INPUT_VM
        if(world_art_sheathe.actor==(u32)(uptr)a)world_art_sheathe=(WorldArtSheathe){0};
#endif
        if(world.actor==(u32)(uptr)a){
            world_physics_end(a);world_cleanup(a);world_follow_clear();
            world_normal_gauge_tenths=0;
            world_regen=world_helm_regen=world_regen_fraction=world_armor=0;w_reset(&world);
        }
#endif
        return original(a,b,c,d);
    }
    ++update_depth;
    MLObservation o=observe(a,1);
    if(seen_actor!=(u32)(uptr)a){seen_actor=(u32)(uptr)a;
        seen_native=seen_motion=0xffffffffu;
        log_event("local_actor",o.actor,o.native_action,o.motion,o.epoch);}
    if(o.eligible&&(o.native_action!=seen_native||o.motion!=seen_motion)){
        seen_native=o.native_action;seen_motion=o.motion;
        log_event("native_state",o.actor,o.native_action,o.motion,o.bind_generation);
    }
#if ML_WORLD_COMBAT
#if ML_WORLD_ART_SHEATHE_BUFFER && ML_WORLD_INPUT_VM
    world_art_sheathe_input(a,&o);
    if(world_art_sheathe_complete(a)){--update_depth;return 0;}
#endif
    if(world_update(a,&o)){--update_depth;return 0;}
#if ML_WORLD_INPUT_VM
    /* The source input VM owns ground requests. Keep unowned native
     * actions updating without also running the legacy GU queue layer. */
#if ML_WORLD_ART_SHEATHE_BUFFER
    --update_depth;return world_art_update(a,&o,b,c,d,original);
#else
    --update_depth;return original(a,b,c,d);
#endif
#endif
#endif
    MLCommand command=ml_step(&controller,&o);
    if(command.kind==ML_COMMIT){
        log_event("commit",o.actor,command.semantic,command.native_action,command.transaction);
        log_event("direction_snapshot",o.actor,command.heading,command.input_heading,command.magnitude);
        log_event("source_clock",o.actor,o.motion,(u32)o.animation_frame,o.bind_generation);
        put(a,HEADING,command.heading);put(a,TARGET,command.heading);
        ++submitting;virtual_request(a,16,command.native_action,command.native_action>=16?0x8000u:0);--submitting;
    }else if(command.kind==ML_BIND_TIMEOUT)log_event("bind_timeout_released",o.actor,o.native_action,o.motion,o.bind_generation);
    unsigned pending_fade=controller.actor==(u32)(uptr)a&&
        ((controller.queued>=ML_FADE_BACK&&controller.queued<=ML_FADE_RIGHT)||
         (controller.phase==ML_WAIT_BIND&&controller.target>=ML_FADE_BACK&&controller.target<=ML_FADE_RIGHT));
    u32 anchor=command.kind==ML_COMMIT?command.heading:controller.queued_heading;
    if(pending_fade){put(a,HEADING,anchor);put(a,TARGET,anchor);}
    u32 value=original(a,b,c,d);
#if ML_WORLD_COMBAT
    world_loop_heading(a);
#endif
    if(pending_fade&&local_ls(a)&&u16(a,STATE)==16&&
       (u16(a,ACTION)==4||u16(a,ACTION)==8||u16(a,ACTION)==28||u16(a,ACTION)==29)){
        log_event("pending_heading",(u32)(uptr)a,anchor,u16(a,HEADING),u16(a,ACTION));
        put(a,HEADING,anchor);put(a,TARGET,anchor);
    }
    if(local_ls(a)){
        unsigned before=controller.phase;MLObservation after=observe(a,0);
        ml_observe(&controller,&after);
        if(before==ML_WAIT_BIND&&controller.phase==ML_PLAYING)
            log_event("binding_ack",after.actor,controller.current,after.motion,after.bind_generation);
    }
    --update_depth;return value;
}
static u32 weapon(void *a,u32 b,u32 c,u32 d){return update(a,b,c,d,original_weapon);}
static u32 common1(void *a,u32 b,u32 c,u32 d){return update(a,b,c,d,original_common1);}
static u32 common2(void *a,u32 b,u32 c,u32 d){return update(a,b,c,d,original_common2);}
#if ML_WORLD_ART_SHEATHE_BUFFER && ML_WORLD_INPUT_VM
static u32 common_art(void *a,u32 b,u32 c,u32 d){return update(a,b,c,d,original_common_art);}
#endif
static void restore(void)
{
    for(u32 i=patch_count;i>0;--i){forge_patch_disable(&patches[i-1]);forge_patch_destroy(&patches[i-1]);}
    patch_count=0;
}
u32 ml_install(u32 base)
{
    if(installed)return 1;
    main_base=base;if(!base||(base&0xfff))return 0;
    volatile uptr *vt=(volatile uptr *)(main_base+VT);
    const u32 offsets[]={0x324,0x318,0x31c,0xc4,0x2f8};
    const u32 expected[]={0x11998b0,0x2cbfcc,0x2e5810,0x2a1d8c,0x119f7a0};
    for(u32 i=0;i<5;++i)if(vt[offsets[i]/4]!=main_base+expected[i]){
        log_event("foreign_vtable_refused",0,offsets[i],vt[offsets[i]/4],main_base+expected[i]);return 0;}
    if(*(u32 *)(main_base+0x2ab670)!=0xe92d47f0u||*(u32 *)(main_base+0x2ab674)!=0xe24dd018u)return 0;
#if ML_ATTACHMENT_PREVIEW || ML_WORLD_COMBAT
    if(*(u32 *)(main_base+0x3078b8)!=0xe92d4bf0u||*(u32 *)(main_base+0x3078bc)!=0xe28db018u)return 0;
    if(*(u32 *)(main_base+0x308b3c)!=0xe92d47f0u||*(u32 *)(main_base+0x308b40)!=0xed2d8b02u)return 0;
#endif
    original_weapon=(NativeCall)vt[0x324/4];original_common1=(NativeCall)vt[0x318/4];
    original_common2=(NativeCall)vt[0x31c/4];original_layer=(NativeLayer)vt[0xc4/4];virtual_request=(NativeCall)vt[0x2f8/4];
    uptr detours[]={(uptr)weapon,(uptr)common1,(uptr)common2,(uptr)layer_hook};
    for(u32 i=0;i<4;++i){
        patches[i]=forge_patch_create((void *)(vt+offsets[i]/4),&detours[i],4,0);patch_count=i+1;
        if(patches[i].address)forge_patch_enable(&patches[i]);
        if(!patches[i].enabled||vt[offsets[i]/4]!=detours[i]){restore();return 0;}
    }
#if ML_ANIMATION_PREVIEW || ML_WORLD_COMBAT
    volatile uptr *equipment_vt=(volatile uptr *)(main_base+0x1752088);
    if(equipment_vt[0x28/4]!=main_base+0x3077f0){restore();return 0;}
    original_equipment=(NativeCall)equipment_vt[0x28/4];
    uptr equipment_detour=(uptr)preview_equipment;
    patches[4]=forge_patch_create((void *)(equipment_vt+0x28/4),&equipment_detour,4,0);patch_count=5;
    if(patches[4].address)forge_patch_enable(&patches[4]);
    if(!patches[4].enabled){restore();return 0;}
#endif
#if ML_WORLD_COMBAT && ML_WORLD_PRESENTATION
    volatile uptr *poly=(volatile uptr *)(main_base+0x1790c84+96);
    if(*poly!=main_base+0xab7f2c){restore();return 0;}
    world_original_poly=(int (*)(void *))*poly;
    uptr poly_update=(uptr)world_poly_update;
    patches[5]=forge_patch_create((void *)poly,&poly_update,4,0);patch_count=6;
    if(patches[5].address)forge_patch_enable(&patches[5]);
    if(!patches[5].enabled){restore();return 0;}
#endif
#if ML_WORLD_ART_SHEATHE_BUFFER && ML_WORLD_INPUT_VM
    /* Native f_482da8 dispatches the shared Hunter Art state 0x4000 here. */
    volatile uptr *art_slot=vt+0x348/4;
    if(*art_slot!=main_base+0x2e3528){restore();return 0;}
    original_common_art=(NativeCall)*art_slot;
    uptr art_detour=(uptr)common_art;
    PublicPatch *art_patch=patches+patch_count++;
    *art_patch=forge_patch_create((void *)art_slot,&art_detour,4,0);
    if(art_patch->address)forge_patch_enable(art_patch);
    if(!art_patch->enabled||*art_slot!=art_detour){restore();return 0;}
#endif
    forge_hook_create((void *)(main_base+0x2ab670),(void *)request_hook,(void **)&original_request);
    if(!original_request){restore();return 0;}
#if ML_ATTACHMENT_PREVIEW || ML_WORLD_COMBAT
    forge_hook_create((void *)(main_base+0x3078b8),(void *)preview_placement,(void **)&original_placement);
    if(!original_placement){restore();return 0;}
    forge_hook_create((void *)(main_base+0x308b3c),(void *)preview_equipment_motion,(void **)&original_equipment_motion);
    if(!original_equipment_motion){restore();return 0;}
#endif
#if ML_WORLD_COMBAT
    if(!world_install()){restore();log_event("world_combat_guard_refused",0,0,0,0);return 0;}
#endif
    installed=1;log_event("clean_backend_installed",0,4,0x2ab670,8);return 1;
}

/* Freestanding C helpers; no allocator and no resource ownership. */
void *memset(void *p,int v,unsigned n){unsigned char *d=p;for(unsigned i=0;i<n;++i)d[i]=(unsigned char)v;return p;}
void *memcpy(void *p,const void *q,unsigned n){unsigned char *d=p;const unsigned char *s=q;for(unsigned i=0;i<n;++i)d[i]=s[i];return p;}
