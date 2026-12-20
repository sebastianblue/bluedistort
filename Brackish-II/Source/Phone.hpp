#pragma once
#include "Controls.hpp"
namespace brackish {
// PCM16 to 14-bit (mu) or 13-bit (A) uniform input, then sign, segment, mantissa.
// Keep the two codebooks independent of the musical input and output filters.
inline uint8_t encode(int v,bool mu){
    int m=v<0?(-1-v):v;
    m=mu?std::min(8159,((m+(v<0?4:0))>>2)+33):(m>>3);
    int e=0,top=mu?64:32;
    while(e<7 && m>=top){top*=2;++e;}
    int q=(m>>(mu?e+1:std::max(1,e)))&15;
    return uint8_t((16*e+q)^(v<0?0:128)^(mu?127:85));
}
inline int decode(uint8_t byte,bool mu){
    int code=byte^(mu?127:85),e=(code>>4)&7,m=code&15;
    int value=mu?(((8*m+132)<<e)-132):((16*m+8+(e?256:0))<<std::max(0,e-1));
    return (code&128)?value:-value;
}
struct Lowpass {
    float z1=0,z2=0;
    float run(float v,float g,float k){
        float bp=(z1+g*(v-z2))/(1+g*(g+k)),lp=z2+g*bp;
        z1=2*bp-z1;z2=2*lp-z2;return lp;
    }
};
struct Phone {
    Lowpass pre[4],post[4];double tick=0;
    float prev=0,sample=0,held=0,dc=0;
    static float filter(float v,Lowpass* filters,float g){
        for(int i=0;i<4;i++){
            constexpr float damping[]={1.96157056f,1.66293922f,1.11114047f,.39018064f};
            v=filters[i].run(v,g,damping[i]);
        }return v;
    }
    float run(float x,float amount,float g,double step,float hp){
        float v=filter(x,pre,g);tick+=step;
        if(tick>=1){
            tick-=1;sample=held;
            float when=1-float(tick/step);
            int pcm=clamp(int(std::round(lerp(prev,v,when)*32768)),-32768,32767);
            bool mu=amount>=0;
            held=pcm==0?0.f:decode(encode(pcm,mu),mu)/32768.f;
        }
        prev=v;
        float y=filter(lerp(sample,held,float(tick)),post,g);
        y-=follow(dc,y,hp);
        return lerp(x,y*1.11f,std::abs(amount));
    }
};
}
