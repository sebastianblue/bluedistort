#include "Sound.hpp"
#include <cassert>
#include <chrono>
#include <cstdio>
using namespace brackish;
int main(int argc,char** argv){
    if(argc>1){
        FILE* f=fopen(argv[1],"wb");assert(f);
        for(bool mu:{false,true}){
            for(int j=-32768;j<32768;j++)fputc(encode(j,mu),f);
            for(int j=0;j<256;j++){int16_t v=decode(j,mu);fwrite(&v,2,1,f);}
        }
        fclose(f);
    }
    Kernel k;Oversample test;
    float peak=0;int peakIndex=0;
    for(int i=0;i<128;i++){
        float y=test.run(i==0?1.f:0.f,k,[](float a){return a;});
        if(y>peak){peak=y;peakIndex=i;}
    }
    printf("FIR impulse peak at %d samples\n",peakIndex);assert(peakIndex==latency);
    int rate=48000;
    for(int i:{0,1}){
        double f=i?10000:100;
        Shelf s;s.set(10,std::tan(.5*tau*f/(4*rate)),i);float z=0;double xx=0,yy=0;
        for(int j=0;j<rate*4;j++){
            float x=std::sin(6.283185307179586*j*f/(4*rate));
            float y=s.tick(x,z,i);if(j>=rate){xx+=x*x;yy+=y*y;}
        }
        double db=10*std::log10(yy/xx);printf("%.0f Hz midpoint %+.4f dB at +10 dB setting\n",f,db);assert(std::abs(db-5)<.01);
    }
    for(float sr:{44100,48000,88200,96000,192000}){
        double worst=0;int found=0;
        for(int note=35;note<=79;note++){
            Pitch tracker;tracker.init(sr);double f=440*std::exp2((note-69)/12.);
            for(int j=0;j<int(sr*.21f);j++){
                double phase=6.283185307179586*j*f/sr;
                tracker.put(.12f*(std::sin(phase)+.4*std::sin(2*phase)+.18*std::sin(3*phase)));
            }
            double error=1200*std::abs(std::log2(tracker.freq/f));
            if(tracker.confidence>.55f&&error<25)found++;
            worst=std::max(worst,error);
        }
        printf("%.0f Hz, synthetic sustained notes within 25 cents %d/45, worst %.2f cents\n",sr,found,worst);
    }
    // Coherent tone with many odd harmonics crossing Nyquist. Preserve only bin 5171 and its third.
    for(int over=0;over<2;over++){
        Oversample os;double energy=0,c1=0,s1=0,c3=0,s3=0;
        for(int i=-1024;i<rate;i++){
            double phase=6.283185307179586*5171*i/rate;
            float x=4*std::sin(phase);float y=over?os.run(x,k,sat):sat(x);
            if(i>=0){energy+=y*y;c1+=y*cos(phase);s1+=y*sin(phase);c3+=y*cos(3*phase);s3+=y*sin(3*phase);}
        }
        printf("%dx clipping test residual %.2f dB relative to output\n",over?4:1,10*log10(1-2*(c1*c1+s1*s1+c3*c3+s3*s3)/(rate*energy)));
    }
    Engine e;Patch p=bank[count-1].v;e.prepare(48000,p);
    alignas(16) float x[128],y[128],z[128];for(int i=0;i<128;i++)x[i]=.14f*std::sin(.057f*i);
    auto start=std::chrono::steady_clock::now();double sum=0;
    for(int i=0;i<3750;i++){e.process(x,x,y,z,128,p);sum+=y[i%128];}
    auto end=std::chrono::steady_clock::now();
    printf("10 s stereo DSP, 128 frames, 48 kHz, Dead Air: %.3f s elapsed, checksum %.5f\n",std::chrono::duration<double>(end-start).count(),sum);
    for(auto& scene:bank)for(int i=0;i<N;i++)assert(scene.v[i]==valid(i,scene.v[i]));
}
