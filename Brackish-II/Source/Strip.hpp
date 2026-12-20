#pragma once
#include "Controls.hpp"
namespace brackish {
constexpr int latency=32;
// Linear phase low-pass at the original Nyquist frequency. Two 64/4 sample delays.
struct Kernel{
    alignas(16) float coeff[4][32]{};
    Kernel(){
        for(int phase=0;phase<4;phase++){
            double sum=0;
            for(int t=0;t<32;t++){
                int n=4*t+phase-64;double x=3.141592653589793*n/4.;
                double h=(n==0?1.:(phase?std::sin(x)/x:0.))*(.42+.5*std::cos(x/16)+.08*std::cos(x/8));
                coeff[phase][t]=float(h);sum+=h;
            }
            for(float& v:coeff[phase])v/=float(sum);
        }
    }
};
struct FIR {
    float z[64]{};int index=0;
    void push(float x){index=(index-1)&31;z[index]=z[index+32]=x;}
    float dot(const float* h)const{
        float a=0,b=0,c=0,d=0;const float* v=z+index;
        for(int i=0;i<32;i+=4){a+=v[i]*h[i];b+=v[i+1]*h[i+1];c+=v[i+2]*h[i+2];d+=v[i+3]*h[i+3];}
        return a+b+c+d;
    }
};
struct Oversample{
    FIR input,output[4];
    template<class F> float run(float x,const Kernel& kernel,F transfer){
        input.push(x);float sum=0;
        for(int j=0;j<4;j++){
            float u=j?input.dot(kernel.coeff[j]):input.z[input.index+16];
            float y=transfer(u);
            if(!j)output[0].push(y);
            sum+=j?output[j].dot(kernel.coeff[4-j]):output[0].z[output[0].index+16];
            if(j)output[j].push(y);
        }
        return .25f*sum;
    }
};
// TPT one-pole shelves. A is the square root of the endpoint gain.
struct Shelf {
    float gain=0,k=0;
    void set(float decibels,float g,bool hi){
        float a=db(.5f*decibels);gain=a*a-1;
        float b=hi?g*a:g/a;k=b/(1+b);
    }
    float tick(float x,float& z,bool hi)const{
        float v=k*(x-z),y=v+z;z=y+v;
        return x+gain*(hi?x-y:y);
    }
};
struct StripSettings{
    float gain=0,fader=0,makeup=0,loG=0,hiG=0,feedbackLP=0,ac=0;
    Shelf low,high;
    void init(float sr){
        loG=std::tan(.5f*tau*100/(4*sr));
        hiG=std::tan(.5f*tau*10000/(4*sr));
        feedbackLP=pole(1.f/(tau*470000*100e-12f),4*sr);ac=pole(18,4*sr);
    }
    void update(const Patch& p){
        gain=db(p[Trim]);fader=db(p[Channel]);
        low.set(p[Bass],loG,false);high.set(p[Treble],hiG,true);
        makeup=.145f+.61f/std::sqrt(gain*std::max(1.f,fader));
    }
};
struct Strip {
    Oversample os;
    float bandwidth=0,dc1=0,dc2=0,dc3=0,bass=0,treble=0,memory=0;
    float run(float x,const Kernel& kernel,const StripSettings& s,float touch,float chew,float pick){
        const float amount=chew*chew*(2.7f+3.8f*pick);
        const float starve=std::max(0.f,chew-.5f)*.42f;
        return os.run(x,kernel,[&](float y){
            // Frequency-dependent gain from a 470k / 100pF feedback branch.
            float drive=y+(s.gain-1)*follow(bandwidth,y,s.feedbackLP);
            float a=sat(drive+.074f)-sat(.074f);
            a-=follow(dc1,a,s.ac);
            float eq=s.high.tick(s.low.tick(a,bass,false),treble,true);
            float channel=s.fader*eq;
            float b=sat(channel-.046f)-sat(-.046f);
            float spit=sat(8.f*s.gain*y+.34f)-sat(.34f);
            b=lerp(b,spit*.89f,touch);
            b-=follow(dc2,b,s.ac);
            float h=follow(memory,b,s.feedbackLP*.18f);
            float bend=b+amount*(b-.42f*h);
            float fold=1-std::abs(std::remainder(bend-1.f,4.f));
            float broken=std::copysign(std::max(0.f,std::abs(fold)-starve),fold);
            float u=lerp(b,broken,chew);
            u-=follow(dc3,u,s.ac);
            return u;
        })*s.makeup*(1+.43f*chew);
    }
};
// Derive additional harmonics separately in each frequency region so chords
// do not all enter the same rectifier. Band residuals sum back to the input.
struct BowVoice{
    float split[4]{},avg[5]{},slow=0,dc=0,smooth=0;
    float run(float x,const float* cross,float envelope,float onset,float swell,float hp,float bright){
        float last=0,sum=0;
        for(int j=0;j<5;j++){
            float lp=j==4?x:follow(split[j],x,cross[j]);
            float band=lp-last;last=lp;
            float mag=follow(avg[j],std::abs(band),hp);
            float z=band/(.012f+mag*1.8f);
            float h=sat(z*2.1f);
            sum+=(.44f*h+.61f*(std::abs(h)-.55f)+.27f*h*h*h)*mag;
        }
        float env=follow(slow,envelope,swell);
        float rise=clamp(env/(.001f+envelope),0.f,1.f)*(1-.85f*onset);
        sum-=follow(dc,sum,hp);
        float voice=follow(smooth,sum,bright*(.54f+.46f*onset));
        return 1.1f*rise*sat(voice*4.6f/std::sqrt(.055f+env));
    }
};
}
