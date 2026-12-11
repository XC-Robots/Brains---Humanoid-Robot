// Formula counterpart of VirtualBrains/motions.js; cross-checked on the board.
#include "procedural_motion.h"
#include <math.h>
#include <string.h>
#define PI 3.14159265358979323846f
enum {WAIST,HY,HP,JAW,LSY,LSP,LE,RSY,RSP,RE,LHR,LHP,LK,LAP,LAR,RHR,RHP,RK,RAP,RAR};
const char *const motion_names[MOTION_COUNT]={"neutral","nervous","excited","wave","idle","listen","curious","thinking","nod","shake","shrug"};
static float cap(float x,float a,float b){return fminf(b,fmaxf(a,x));}
static float ease(float x){x=cap(x,0,1);return x*x*x*(x*(x*6-15)+10);}
static float ramp(float t,float a,float b){return ease((t-a)/(b-a));}
static float noise_value(uint32_t seed,int channel,int index){
    uint32_t x=seed ^ ((uint32_t)channel*0x9e3779b9u) ^ ((uint32_t)index*0x85ebca6bu);
    x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;
    return (x&65535)/32767.5f-1;
}
static float noise(motion_request_t r,int channel,float t){
    int i=(int)floorf(t);float s=ease(t-i);
    return noise_value(r.seed,channel,i)*(1-s)+noise_value(r.seed,channel,i+1)*s;
}
static float variation(motion_request_t r){return r.styled?r.variation/100.0f:0;}
static float tempo(motion_request_t r){return r.styled?r.tempo/100.0f:1;}
static float speed(int l){return l==1?.8f:l==2?1:1.3f;}
static int sweeps(int l){return l==1?2:l==2?3:5;}
bool procedural_valid(motion_request_t r){return r.kind>=0&&r.kind<MOTION_COUNT&&r.level>=1&&r.level<=3&&(r.arm==ARM_LEFT||r.arm==ARM_RIGHT)&&(!r.styled||(r.variation>=0&&r.variation<=100&&r.tempo>=50&&r.tempo<=150&&r.gaze>=-10&&r.gaze<=10&&r.seed<=65535));}
bool procedural_loop(motion_request_t r){return r.kind==MOTION_NERVOUS||(r.kind>=MOTION_IDLE&&r.kind<=MOTION_THINKING);}
static float duration(motion_request_t r){
    if(r.kind==MOTION_NEUTRAL)return 1.8f/speed(r.level);
    if(r.kind==MOTION_NERVOUS)return 13.6f;
    if(r.kind==MOTION_WAVE)return (5.6f+1.4f*sweeps(r.level))/speed(r.level);
    if(r.kind==MOTION_EXCITED)return (2.4f+(r.level+2)*1.25f)/speed(r.level);
    if(procedural_loop(r))return 16;
    return (r.kind==MOTION_SHRUG?4.2f:3.6f)/speed(r.level);
}
float procedural_duration(motion_request_t r){return duration(r)/tempo(r);}
float procedural_blend(motion_request_t r){float b=r.kind==MOTION_NERVOUS?1.8f:r.kind==MOTION_NEUTRAL?duration(r):r.kind==MOTION_WAVE?1.5f/speed(r.level):1.2f/speed(r.level);return b/tempo(r);}
static void neutral(float *a){
    memset(a,0,20*sizeof(float));a[HP]=-2;
    for(int s=0;s<2;s++){int arm=LSY+3*s,leg=LHR+5*s;float sign=s?-1:1;
        a[arm]=-sign*3;a[arm+1]=-3;a[arm+2]=-32;a[leg+1]=-13.5f;a[leg+2]=20;a[leg+3]=-10;}
}
static void gaze(float t,float *yaw,float *pitch){
    static const float g[][3]={{0,0,0},{.7,-17,-1},{2.1,-17,-1},{2.65,8,2},{3.9,8,2},{4.65,-6,0},{5.6,-6,0},{6.3,-21,-2},{7.5,-21,-2},{8.15,10,1},{9.8,10,1},{10.65,-10,0},{12,-10,0},{13.6,0,0}};
    t=fmodf(fmodf(t,13.6f)+13.6f,13.6f);*yaw=*pitch=0;
    for(int i=1;i<14;i++)if(t<=g[i][0]){float k=ease((t-g[i-1][0])/(g[i][0]-g[i-1][0]));*yaw=g[i-1][1]+(g[i][1]-g[i-1][1])*k;*pitch=g[i-1][2]+(g[i][2]-g[i-1][2])*k;return;}
}
void procedural_sample(motion_request_t r,float seconds,float *a){
    neutral(a);float t=fmaxf(0,seconds)*tempo(r),l=r.level,v=variation(r),d=duration(r);
    if(!procedural_loop(r))t=fminf(t,d);
    if(r.kind==MOTION_NERVOUS){
        float gy,gp,fy,fp;gaze(t,&gy,&gp);gaze(t-.38f,&fy,&fp);
        float knee=12+10*l,lean=2+2*l,glance=.65f+.2f*(l-1)-.05f*fmaxf(0,l-2);
        float breath=sinf(t*2*PI/(13.6f/3)),fidget=sinf(t*2*PI/6.8f+.6f);
        a[WAIST]=fy*.3f*glance;a[HY]=gy*glance;a[HP]=-3+gp*glance+breath*.35f;a[JAW]=1.2f+breath*.7f;
        for(int s=0;s<2;s++){int arm=LSY+3*s,leg=LHR+5*s;float sign=s?-1:1;
            a[leg+1]=-knee/2-lean;a[leg+2]=knee;a[leg+3]=-knee/2;
            a[arm]=-sign*(2+3*l+fidget*.6f);a[arm+1]=-4-breath*.5f;a[arm+2]=-(52+4*l)+sign*1.5f+breath*.7f;}
        // Crossfade the scripted gaze into slow, aperiodic glances with delayed waist follow.
        a[HY]=a[HY]*(1-v)+(-6+14*noise(r,1,t/2.7f))*v*glance;
        a[WAIST]=a[WAIST]*(1-v)+(-6+14*noise(r,1,(t-.38f)/2.7f))*.3f*v*glance;
    }else if(r.kind==MOTION_WAVE){
        float u=t*speed(l),end=2.8f+1.4f*sweeps(l),ex=l*.5f;
        float open=ramp(u,0,1.4f)*(1-ramp(u,end+1.4f,end+2.8f)),lift=ramp(u,1.4f,2.8f)*(1-ramp(u,end,end+1.4f));
        float sweep=u<2.8f||u>end?0:(1-cosf((u-2.8f)/1.4f*2*PI))/2;
        int arm=r.arm==ARM_LEFT?LSY:RSY;float sign=r.arm==ARM_LEFT?1:-1;
        float shoulder=l==1?34:44,lifting=l==1?85:95,waist=l==1?7:l==2?10:12;
        a[arm]=(-3+(shoulder+3)*open)*sign;a[arm+1]=-3+(-lifting+3)*lift;
        a[arm+2]=-32+(-(50+20*ex)+32)*lift+40*ex*sweep;
        a[WAIST]=-sign*waist*open;a[HY]=sign*waist*open;
    }else if(r.kind==MOTION_EXCITED){
        float u=t*speed(l),end=1.2f+(l+2)*1.25f,envelope=ease(u/1.2f)*(1-ease((u-end)/1.2f));
        float phase=cap(u-1.2f,0,end-1.2f)/1.25f*2*PI,gain=ease((u-1.2f)/.3f)*(1-ease((u-(end-.3f))/.3f));
        float beat=sinf(phase)*gain,bob=(1-cosf(2*phase))/2*gain,lean=3.5f+1.5f*envelope,pump=l==1?5:l==2?8:12,elbow=l==1?8:l==2?12:18;
        for(int s=0;s<2;s++){int arm=LSY+3*s,leg=LHR+5*s;float sign=s?-1:1,up=fmaxf(0,sign*beat),knee=20+envelope*((1+2*l)*bob+(2+6*l)*up*up*up);
            a[leg+1]=-knee/2-lean;a[leg+2]=knee;a[leg+3]=-knee/2;a[arm]=sign*(-3+envelope*(10+3*sign*beat));
            a[arm+1]=-3+envelope*(-17-sign*pump*beat);a[arm+2]=-32+envelope*(-30+sign*elbow*sinf(phase-.3f)*gain);}
        a[WAIST]=envelope*(1+3*l)*sinf(phase-.2f)*gain;a[HY]=-a[WAIST]*.45f;a[HP]=-2+envelope*(-1+1.5f*bob);a[JAW]=envelope*(2+2*bob);
    }else if(r.kind>=MOTION_IDLE){
        float breathe=sinf(t*2*PI/4.7f),g=noise(r,11,t/3.9f);
        if(procedural_loop(r)){
            a[HP]+=.4f*breathe;a[LSP]-=.3f*breathe;a[RSP]-=.3f*breathe;
            if(r.kind==MOTION_IDLE){a[HY]=g*(1+l);a[WAIST]=noise(r,11,(t-.5f)/3.9f)*.6f*l;}
            if(r.kind==MOTION_LISTEN){a[HP]=-3-l+.3f*breathe;a[HY]=g*l;a[LE]-=2*l;a[RE]-=2*l;}
            if(r.kind==MOTION_CURIOUS){a[HY]=g*(4+2*l);a[HP]=-4-2*l+noise(r,12,t/4.1f)*l;a[WAIST]=noise(r,11,(t-.5f)/3.9f)*2*l;a[LE]=-38-3*l;a[RE]=-32;}
            if(r.kind==MOTION_THINKING){a[HY]=-4+g*2*l;a[HP]=-5-2*l+noise(r,12,t/4.1f);a[RE]=-48-6*l;a[RSP]=-10-3*l;}
        }else{
            float u=t*speed(l),dur=d*speed(l),envelope=ease(u/.7f)*(1-ease((u-(dur-.7f))/.7f)),osc=sinf(2*PI*u/(1.3f-.1f*l));
            if(r.kind==MOTION_NOD)a[HP]-=envelope*(2+l)*(1-cosf(2*PI*u/(1.3f-.1f*l)))/2;
            if(r.kind==MOTION_SHAKE)a[HY]=envelope*(3+2*l)*osc;
            if(r.kind==MOTION_SHRUG){a[LSP]-=envelope*(8+4*l);a[RSP]-=envelope*(8+4*l);a[LE]-=envelope*(5+5*l);a[RE]-=envelope*(5+5*l);a[HP]-=envelope*2;}
        }
    }
    // Add small continuous upper-body variation, never random foot placement.
    float envelope=procedural_loop(r)?ease(t/.8f):ease(t/.8f)*(1-ease((t-(d-.8f))/.8f));
    if(r.kind!=MOTION_NEUTRAL){
        a[HY]+=envelope*(v*2*noise(r,21,t/3.1f)+(r.styled?r.gaze:0));
        a[HP]+=envelope*v*.6f*noise(r,22,t/2.3f);
        a[LSP]+=envelope*v*.7f*noise(r,23,t/3.3f);a[RSP]+=envelope*v*.7f*noise(r,24,t/3.7f);
        a[LE]+=envelope*v*1.4f*noise(r,25,t/2.9f);a[RE]+=envelope*v*1.4f*noise(r,26,t/3.2f);
    }
}
