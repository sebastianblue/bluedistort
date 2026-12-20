#pragma once
#include "Controls.hpp"
#include "Phone.hpp"
#include "Pitch.hpp"
#include "Strip.hpp"
#include "Space.hpp"
namespace brackish {
struct Voice {
    Strip strip;BowVoice bow;Phone phone;
    float dry[latency]{},pad[latency]{};
    float hold=0,prev=0,clockDC=0;
};
struct Engine{
    Kernel kernel;StripSettings settings;
    Pitch pitch;Voice voice[2];Ambience room;EchoLine echo;
    float sr=48000,fast,release,slow,smooth,link,env,body,onset,hz,phase,clock,gate,touch;
    float band[4],ringHP,shineLP,phoneG,phoneHP,tickHP;
    int index=0;Patch p{};
    void prepare(float rate,const Patch& v){
        sr=rate;settings.init(sr);room.init(sr);echo.init(sr);
        fast=pole(172,sr);release=pole(8,sr);slow=pole(2.8f,sr);smooth=pole(11,sr);
        for(int j=0;j<4;j++)band[j]=pole(135<<j,sr);
        ringHP=pole(35,sr);shineLP=pole(3700,sr);
        phoneG=std::tan(tau*.5f*3090/sr);phoneHP=pole(190,sr);tickHP=pole(27,sr);
        reset(v);
    }
    void reset(const Patch& v){
        for(auto& a:voice)a={};
        pitch.init(sr);room.clear();echo.clear();index=0;
        link=env=body=onset=phase=clock=gate=touch=0;hz=110;p=v;
        settings.update(p);room.update(p[Decay]);
    }
    void process(const float* l,const float* r,float* ol,float* oright,int n,const Patch& target,bool bypass=false){
        for(int i=0;i<n;i++){
            for(int j=0;j<N;j++)follow(p[j],target[j],smooth);
            if(!(index&7)){settings.update(p);room.update(p[Decay]);}
            float input[2]={l[i],r[i]};
            for(float& x:input)if(!std::isfinite(x))x=0;
            float a=clamp(input[0],-6.f,6.f),b=clamp(input[1],-6.f,6.f);
            float peak=std::max(std::abs(a),std::abs(b));
            follow(env,peak,peak>env?fast:release);follow(body,env,slow);
            onset=clamp((env-body)/(.011f+body),0.f,1.f);
            follow(touch,clamp((env-.06f)/.108f,0.f,1.f),env>.12f?fast:release);
            pitch.put(.5f*(a+b));follow(link,pitch.confidence,pole(21,sr));follow(hz,pitch.freq,pole(36,sr));
            phase=wrap(phase+hz*std::exp2(p[Interval]/12)/sr);
            float sine=std::sin(tau*phase)*link*env*p[Shadow]*.0095f;
            float step=(440.f*16/sr)*std::exp2((p[Root]-69)/12);
            clock+=step;bool sample=clock>=1.f;if(sample)clock-=1;
            float swell=1-std::exp(-1000/(p[Bloom]*sr));
            float dry[2],v[2];
            for(int j=0;j<2;j++){
                Voice& q=voice[j];
                dry[j]=q.dry[index];q.dry[index]=input[j];
                float x=j?b:a;
                float pad=q.pad[index];
                q.pad[index]=q.bow.run(x,band,env,onset,swell,ringHP,shineLP);
                float pre=q.strip.run(x+sine,kernel,settings,p[Punch]*.01f*touch,p[Chew]*.01f,onset);
                float y=lerp(pre,.43f*pad,.0086f*p[Bow]);
                if(sample)q.hold=lerp(q.prev,y,clamp(1-clock/step,0.f,1.f));
                q.prev=y;
                float stepped=q.hold-follow(q.clockDC,q.hold,tickHP);
                y=lerp(y,stepped,p[Alias]*.01f);
                v[j]=q.phone.run(y,p[Codec]*.01f,phoneG,8000./sr,phoneHP);
            }
            echo.run(v,p[Time],p[Shift],p[Echo]*.01f,p[Regen]*.01f,p[Drift]*.01f);
            float threshold=.00045f*db(p[Gate]*.39f);
            float open=(p[Gate]<.01f||env>threshold*(gate>.5f?.64f:1.f))?1.f:0.f;
            follow(gate,open,open?fast:pole(58,sr));
            room.run(v,p[Space]*.01f,p[Burn]*.01f,gate);
            float gain=db(p[Out]),mix=.01f*p[Mix];
            for(int j=0;j<2;j++){
                float z=gain*lerp(dry[j],v[j],mix);
                if(std::abs(z)>.82f&&mix>0)z=std::copysign(.82f+.17f*sat((std::abs(z)-.82f)/.17f),z);
                v[j]=bypass?dry[j]:z;
            }
            ol[i]=oright?v[0]:.5f*(v[0]+v[1]);if(oright)oright[i]=v[1];
            index=(index+1)%latency;
        }
    }
};
}
