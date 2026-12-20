#pragma once
#include "Controls.hpp"
namespace brackish {
// Rolling squared differences spread the YIN work across the block, not a burst on each hop.
struct Pitch {
    float buf[512]{},curve[162]{},f1=0,f2=0,f3=0;
    double diff[162]{},energy=0;
    int pos=0,divisor=1,next=0,window=0,maxLag=0,minLag=0,hop=0;
    float k=0,rate=8000,freq=110,confidence=0;
    void init(float sr){
        *this={};divisor=std::max(1,int(std::round(sr/8000)));rate=sr/divisor;
        k=pole(1400,sr);maxLag=std::min(160,int(rate/53));minLag=std::max(3,int(rate/990));
        window=int(.021*rate);
    }
    void put(float x){
        x=follow(f3,follow(f2,follow(f1,x,k),k),k);
        if(++next<divisor)return;
        next=0;
        float old=buf[(pos-window)&511];
        energy+=double(x)*x-double(old)*old;
        for(int j=1;j<=maxLag;j++){
            float a=x-buf[(pos-j)&511],b=old-buf[(pos-window-j)&511];
            diff[j]+=double(a)*a-double(b)*b;
        }
        buf[pos]=x;pos=(pos+1)&511;
        if(++hop<32)return;
        hop=0;confidence=0;
        if(energy<window*1.e-7)return;
        double total=0;
        for(int i=1;i<=maxLag;i++){
            double v=std::max(0.,diff[i]);total+=v;
            curve[i]=float(i*v/(total+1.e-18));
        }
        for(int i=minLag;i<maxLag;i++){
            float a=curve[i-1],b=curve[i],c=curve[i+1];
            if(b<.19f&&b<a&&b<=c){
                // Refine the chosen trough on the unnormalized difference to avoid a short-lag bias.
                double left=diff[i-1],right=diff[i+1];
                float offset=float(.5*(left-right)/std::max(1.e-14,left-2*diff[i]+right));
                freq=rate/(i+clamp(offset,-.5f,.5f));
                confidence=clamp((.19f-b)*7.6f,0.f,1.f);break;
            }
        }
    }
};
}
