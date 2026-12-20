#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#include <dlfcn.h>
#include <cassert>
#include "Sound.hpp"
using namespace brackish;
using U=UInt32;
#define CHECK(f) do{OSStatus x=(f);if(x){fprintf(stderr,"Line %d: %s returned %d\n",__LINE__,#f,x);exit(1);}}while(0)
static float source[2][4096];
static OSStatus pull(void*,U*,const AudioTimeStamp*,U,U n,AudioBufferList* io){
    for(U j=0;j<io->mNumberBuffers;j++)memcpy(io->mBuffers[j].mData,source[j],n*sizeof(float));return 0;
}
@interface NSObject (BrackishTest)
-(NSView*)uiViewForAudioUnit:(AudioUnit)au withSize:(NSSize)size;
@end
int main(int argc,char** argv){@autoreleasepool{
    setbuf(stdout,nullptr);
    NSString* path=[NSFileManager.defaultManager.currentDirectoryPath stringByAppendingPathComponent:@"../Brackish-II.component"];
    NSBundle* bundle=[NSBundle bundleWithPath:path];assert([bundle load]);
    auto factory=(AudioComponentFactoryFunction)dlsym(dlopen(bundle.executablePath.fileSystemRepresentation,RTLD_NOW),"BrackishIIFactory");
    assert(factory);
    AudioComponentDescription desc={'aufx','Brk2','SeBu',kAudioComponentFlag_SandboxSafe,0};
    auto unit=factory(&desc);assert(unit);
    AudioUnit au=(AudioUnit)unit;
    CHECK(unit->Open(unit,au));
#define CALL(name,...) ((AudioUnit##name##Proc)unit->Lookup(kAudioUnit##name##Select))(__VA_ARGS__)
#define AudioUnitSetProperty(...) CALL(SetProperty,__VA_ARGS__)
#define AudioUnitGetProperty(...) CALL(GetProperty,__VA_ARGS__)
#define AudioUnitSetParameter(...) CALL(SetParameter,__VA_ARGS__)
#define AudioUnitGetParameter(...) CALL(GetParameter,__VA_ARGS__)
#define AudioUnitInitialize(...) CALL(Initialize,__VA_ARGS__)
#define AudioUnitUninitialize(...) CALL(Uninitialize,__VA_ARGS__)
#define AudioUnitReset(...) CALL(Reset,__VA_ARGS__)
#define AudioUnitRender(...) CALL(Render,__VA_ARGS__)
    auto set=[&](U id,auto xval,U s=0){CHECK(AudioUnitSetProperty(au,id,s,0,&xval,sizeof xval));};
    auto get=[&](U id,auto& v,U e=0){U sz=sizeof(v);CHECK(AudioUnitGetProperty(au,id,0,e,&v,&sz));assert(sz==sizeof(v));};
    U list[N];get(kAudioUnitProperty_ParameterList,list);
    for(U i=0;i<N;i++){AudioUnitParameterInfo a;get(kAudioUnitProperty_ParameterInfo,a,i);assert(a.defaultValue==bank[0].v[i]);}
    double reported;get(kAudioUnitProperty_Latency,reported);assert(std::abs(reported*44100-latency)<.00001);
    CFArrayRef programs;get(kAudioUnitProperty_FactoryPresets,programs);assert(CFArrayGetCount(programs)==count);
    auto select=[&](int idx){set(kAudioUnitProperty_PresentPreset,*((const AUPreset*)CFArrayGetValueAtIndex(programs,idx)));};
    select(3);CHECK(AudioUnitSetParameter(au,Chew,0,0,67.5f,0));
    CFPropertyListRef save;get(kAudioUnitProperty_ClassInfo,save);
    assert(CFPropertyListIsValid(save,kCFPropertyListBinaryFormat_v1_0));
    select(1);set(kAudioUnitProperty_ClassInfo,save);CFRelease(save);
    float val;CHECK(AudioUnitGetParameter(au,Chew,0,0,&val));assert(val==67.5f);
    puts("Loaded AU, presets, parameter info, state round trip passed");
    if(argc>1 && !strcmp(argv[1],"panel")){
        [NSApplication sharedApplication];
        AudioUnitCocoaViewInfo ui;get(kAudioUnitProperty_CocoaUI,ui);
        NSBundle* b=[NSBundle bundleWithURL:(__bridge NSURL*)ui.mCocoaAUViewBundleLocation];assert([b load]);
        id creator=[[NSClassFromString((__bridge NSString*)ui.mCocoaAUViewClass[0]) alloc]init];assert(creator);
        select(0);
        NSView* view=[creator uiViewForAudioUnit:nullptr withSize:NSZeroSize];assert(view);
        NSBitmapImageRep* bmp=[view bitmapImageRepForCachingDisplayInRect:view.bounds];
        [view cacheDisplayInRect:view.bounds toBitmapImageRep:bmp];
        assert([[bmp representationUsingType:NSBitmapImageFileTypePNG properties:@{}]writeToFile:@(argv[2]) atomically:YES]);
        CFRelease(ui.mCocoaAUViewBundleLocation);CFRelease(ui.mCocoaAUViewClass[0]);puts("Panel rendered");return 0;
    }
    AURenderCallbackStruct cb{pull,nullptr};set(kAudioUnitProperty_SetRenderCallback,cb,1);
    auto prepare=[&](double sr,U in,U out){
        for(U s:{1u,2u}){
            AudioStreamBasicDescription fmt{sr,kAudioFormatLinearPCM,kAudioFormatFlagsNativeFloatPacked|kAudioFormatFlagIsNonInterleaved,4,1,4,s==1?in:out,32,0};
            set(kAudioUnitProperty_StreamFormat,fmt,s);
        }
        CHECK(AudioUnitInitialize(au));
    };
    AudioTimeStamp ts{};ts.mFlags=kAudioTimeStampSampleTimeValid;
    struct Pair{U n;AudioBuffer b[2];} io;
    auto run=[&](U num,U out){
        io={out,{{1,0,nullptr},{1,0,nullptr}}};U flags=0;
        CHECK(AudioUnitRender(au,&flags,&ts,0,num,(AudioBufferList*)&io));
        ts.mSampleTime+=num;
    };
    if(argc>1&&!strcmp(argv[1],"demo")){
        FILE* f=fopen(argv[2],"rb");assert(f);FILE* dest=fopen(argv[3],"wb");assert(dest);
        for(int k=-1;k<count;k++){
            rewind(f);select(std::max(k,0));set(kAudioUnitProperty_BypassEffect,U(k<0));
            prepare(48000,1,2);
            while(U n=fread(source[0],4,256,f)){
                run(n,2);for(U i=0;i<n;i++)for(int j=0;j<2;j++)fwrite((float*)io.b[j].mData+i,4,1,dest);
            }
            CHECK(AudioUnitUninitialize(au));
        }
        fclose(f);fclose(dest);
    }else{
        for(double sr:{44100.,48000.,88200.,96000.,192000.})for(U in:{1u,2u})for(U out=in;out<=2;out++){
            prepare(sr,in,out);
            for(int k=0;k<count;k++){
                select(k);CHECK(AudioUnitReset(au,0,0));
                get(kAudioUnitProperty_Latency,reported);assert(std::abs(reported*sr-latency)<.00001);
                get(kAudioUnitProperty_TailTime,reported);assert(reported>0&&reported<60);
                for(int j=0;j<N;j++){
                    CHECK(AudioUnitGetParameter(au,j,0,0,&val));assert(val==bank[k].v[j]);
                }
                double energy=0;
                for(U n:{1,17,64,128,513,4096}){
                    for(U i=0;i<n;i++){
                        source[0][i]=.15f*sin(777.f*i/sr);source[1][i]=-.21f*cos(1213.f*i/sr);
                    }
                    run(n,out);
                    for(U j=0;j<out;j++)for(U i=0;i<n;i++){
                        float y=((float*)io.b[j].mData)[i];assert(std::isfinite(y)&&fabs(y)<1);energy+=y*y;
                    }
                }
                assert(energy>0.1);
            }
            set(kAudioUnitProperty_BypassEffect,U(1));run(64+latency,out);
            for(U j=0;j<out;j++)assert(!memcmp((float*)io.b[j].mData+latency,source[j%in],64*4));
            set(kAudioUnitProperty_BypassEffect,U(0));CHECK(AudioUnitUninitialize(au));
        }
        set(kAudioUnitProperty_InPlaceProcessing,U(1));select(5);prepare(48000,2,2);
        float stereo[2][128];
        io={2,{{1,512,stereo[0]},{1,512,stereo[1]}}};
        U flags=0;
        for(int b=0;b<15000;b++){
            if(b==100)memset(source,0,sizeof(source));
            if(b<100)for(U i=0;i<N;i++)CHECK(AudioUnitSetParameter(au,i,0,0,(b%2)?high(i):low(i),0));
            CHECK(AudioUnitRender(au,&flags,&ts,0,128,(AudioBufferList*)&io));ts.mSampleTime+=128;
            for(auto& side:stereo)for(float sample:side){
                assert(std::isfinite(sample)&&fabs(sample)<=1.f);if(b>14500)assert(fabs(sample)<.00001);
            }
        }
        CHECK(AudioUnitUninitialize(au));puts("In-place buffers, automation stress and tail decay passed");
        puts("All 180 rate / layout / patch combinations and latency-compensated bypass passed");
    }
    CFRelease(programs);CHECK(unit->Close(unit));puts("Released AU");
}}
