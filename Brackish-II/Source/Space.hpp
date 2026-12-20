#pragma once
#include "Controls.hpp"
namespace brackish {
struct Ambience{
    Delay lines[8];float damp[8]{},atten[8]{},seconds[8]{},filter=0;
    void init(float sr){
        constexpr float length[8]={.02243f,.02783f,.03059f,.03421f,.03889f,.04117f,.04747f,.05357f};
        for(int i=0;i<8;i++){
            int n=int(sr*length[i])|1;lines[i].size(n);seconds[i]=n/sr;
        }
        filter=pole(4150,sr);
    }
    void update(float rt){for(int i=0;i<8;i++)atten[i]=std::exp(-6.9077553f*seconds[i]/rt);}
    void clear(){for(int i=0;i<8;i++){lines[i].clear();damp[i]=0;}}
    void run(float* v,float room,float burn,float gate){
        float a[8],wet[2]{};
        for(int i=0;i<8;i++){
            float y=lines[i].b[lines[i].w];
            wet[i%2]+=((i==0||i==3||i==5||i==6)?.5f:-.5f)*y;
            a[i]=atten[i]*follow(damp[i],y,filter);
        }
        // Normalized 8-point Hadamard scatter, gains tied to delay lengths.
        for(int stride=1;stride<8;stride*=2)for(int j=0;j<8;j+=2*stride)for(int k=j;k<j+stride;k++){
            float x=a[k],y=a[k+stride];a[k]=x+y;a[k+stride]=x-y;
        }
        for(int j=0;j<8;j++)lines[j].push(.35355339f*a[j]+(j<4?.36f:-.36f)*v[j%2]);
        for(int j=0;j<2;j++){
            float w=lerp(wet[j],.166f*sat(wet[j]*(6+38*burn)),burn);
            v[j]=v[j]*(1-.22f*room)+room*w*gate;
        }
    }
};
struct EchoLine{
    Delay history[2],doublet[2];
    float lp[2]{},hp[2]{},phase=0,flut=0,wow=0,slow=0,hi,lo,sr;
    void init(float rate){
        sr=rate;hi=pole(4100,sr);lo=pole(72,sr);
        for(auto& d:history)d.size(int(.79f*sr)+32);
        for(auto& d:doublet)d.size(int(.05f*sr)+32);
    }
    void clear(){
        for(auto& d:history)d.clear();
        for(auto& d:doublet)d.clear();
        phase=flut=wow=slow=0;lp[0]=lp[1]=hp[0]=hp[1]=0;
    }
    void run(float* v,float time,float semis,float amount,float regen,float drift){
        constexpr float grain=.064f;
        phase=wrap(phase+(1-std::exp2(semis/12))/(sr*grain));
        wow=wrap(wow+(.26f+.34f*drift)/sr);slow=wrap(slow+.127f/sr);flut=wrap(flut+5.4f/sr);
        float wave=std::sin(tau*wow)+.37f*std::sin(tau*slow)+.034f*std::sin(tau*flut);
        float cross=.5f-.5f*std::cos(tau*phase),pitchMix=std::min(1.f,2*std::abs(semis));
        float echo[2];
        for(int j=0;j<2;j++){
            float distance=sr*((j?.0169f:.0112f)+drift*(.0046f*wave+(j?-.0022f:.0022f)*std::cos(tau*wow)));
            float d=doublet[j].read(distance);doublet[j].push(v[j]);
            v[j]=lerp(v[j],d,.9f*drift);
            float base=sr*time*.001f*(j?1.067f:1.f);
            auto& line=history[j];
            float y=line.read(base);
            if(pitchMix>0){
                float a=line.read(base+sr*grain*phase),b=line.read(base+sr*grain*wrap(phase+.5f));
                y=lerp(y,lerp(b,a,cross),pitchMix);
            }
            y=follow(lp[j],y,hi);
            echo[j]=y-follow(hp[j],y,lo);
        }
        for(int j=0;j<2;j++){
            float send=v[j]+regen*lerp(echo[j],echo[1-j],.76f);
            history[j].push(.64f*sat(send/.64f));
            v[j]=v[j]*(1-.32f*amount)+amount*echo[j];
        }
    }
};
}
