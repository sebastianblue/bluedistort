#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#include "Sound.hpp"
#include <atomic>
#include <cstring>
#include <mutex>
#include <dlfcn.h>
using namespace brackish;
using U=UInt32;
using ID=AudioUnitPropertyID;
using Scope=AudioUnitScope;
constexpr OSStatus bad=kAudioUnitErr_InvalidPropertyValue;
constexpr U global=kAudioUnitScope_Global,input=kAudioUnitScope_Input,output=kAudioUnitScope_Output;
constexpr U presetID=kAudioUnitProperty_PresentPreset;
static AUChannelInfo layouts[]={{1,1},{1,2},{2,2}};
static AUPreset programs[count];
static dispatch_once_t once;
static AudioStreamBasicDescription format(double rate=44100,U channels=2){
    return {rate,kAudioFormatLinearPCM,kAudioFormatFlagsNativeFloatPacked|kAudioFormatFlagIsNonInterleaved,4,1,4,channels,32,0};
}
struct Listener { ID id; AudioUnitPropertyListenerProc fn;void* obj; };
struct Unit {
    AudioComponentPlugInInterface api;
    AudioUnit self=nullptr;
    AudioStreamBasicDescription in=format(),out=format();
    AudioUnitConnection link{};
    AURenderCallbackStruct cb{};
    std::array<AURenderCallbackStruct,16> hooks{};
    std::vector<Listener> listeners;
    std::recursive_mutex lock;
    Engine engine;
    std::vector<float> mem[4];
    U frames=4096,allocate[3]={1,1,1},inPlace=0;
    bool ready=false;
    std::atomic<U> bypass{0};
    std::atomic<int> scene{0},error{0};
    std::atomic<float> meter{0},note{0};
    std::atomic<float> parameters[N];
    void changed(ID id,Scope s=0,U e=0){
        std::lock_guard<std::recursive_mutex> g(lock);
        auto copy=listeners;
        for(auto l:copy)if(l.id==id)l.fn(l.obj,self,id,s,e);
    }
    Patch values(){
        Patch v;for(int i=0;i<N;i++)v[i]=parameters[i].load(std::memory_order_relaxed);return v;
    }
    void load(int index,Patch v){
        scene=index;for(int i=0;i<N;i++)parameters[i]=v[i];
    }
};
static OSStatus start(Unit* u,AudioUnit au){u->self=au;return 0;}
static OSStatus stop(Unit* u){delete u;return 0;}
static OSStatus init(Unit* u){
    if(u->ready)return 0;
    if(u->in.mSampleRate!=u->out.mSampleRate||u->in.mChannelsPerFrame>u->out.mChannelsPerFrame)
        return kAudioUnitErr_FormatNotSupported;
    try{
        for(auto& v:u->mem)v.assign(u->frames,0);
        u->engine.prepare(u->out.mSampleRate,u->values());
        u->ready=true;
    }catch(...){return kAudioUnitErr_FailedInitialization;}
    return 0;
}
static OSStatus uninit(Unit* u){u->ready=false;return 0;}
static OSStatus reset(Unit* u,Scope,U){if(u->ready)u->engine.reset(u->values());return 0;}
static OSStatus info(Unit*,ID id,Scope s,U e,U* bytes,Boolean* write){
    U n=0;bool w=false;
    if(s>output)return kAudioUnitErr_InvalidScope;
    if(e && id!=kAudioUnitProperty_ParameterInfo)return kAudioUnitErr_InvalidElement;
    if(s!=global && id!=kAudioUnitProperty_StreamFormat && id!=kAudioUnitProperty_SampleRate &&
       id!=kAudioUnitProperty_ElementCount && id!=kAudioUnitProperty_ParameterList &&
       id!=kAudioUnitProperty_SetRenderCallback && id!=kAudioUnitProperty_MakeConnection &&
       id!=kAudioUnitProperty_ShouldAllocateBuffer)return kAudioUnitErr_InvalidScope;
    switch(id){
        case 78110:n=2*sizeof(float);break;
        case kAudioUnitProperty_ParameterInfo:if(e>=N)return kAudioUnitErr_InvalidParameter;n=sizeof(AudioUnitParameterInfo);break;
        case kAudioUnitProperty_ParameterList:n=s==global?N*sizeof(U):0;break;
        case kAudioUnitProperty_StreamFormat:n=sizeof(AudioStreamBasicDescription);w=true;break;
        case kAudioUnitProperty_SampleRate:n=sizeof(double);w=true;break;
        case kAudioUnitProperty_Latency:case kAudioUnitProperty_TailTime:n=sizeof(double);break;
        case kAudioUnitProperty_SupportedNumChannels:n=sizeof(layouts);break;
        case kAudioUnitProperty_MaximumFramesPerSlice:case kAudioUnitProperty_BypassEffect:w=true;n=sizeof(U);break;
        case kAudioUnitProperty_ElementCount:case kAudioUnitProperty_LastRenderError:n=sizeof(U);break;
        case kAudioUnitProperty_ShouldAllocateBuffer:case kAudioUnitProperty_InPlaceProcessing:w=true;n=sizeof(U);break;
        case kAudioUnitProperty_SetRenderCallback:if(s==output)return kAudioUnitErr_InvalidScope;n=sizeof(AURenderCallbackStruct);w=true;break;
        case kAudioUnitProperty_MakeConnection:if(s==output)return kAudioUnitErr_InvalidScope;n=sizeof(AudioUnitConnection);w=true;break;
        case kAudioUnitProperty_ClassInfo:n=sizeof(CFPropertyListRef);w=true;break;
        case kAudioUnitProperty_FactoryPresets:n=sizeof(CFArrayRef);break;
        case presetID:n=sizeof(AUPreset);w=true;break;
        case kAudioUnitProperty_CocoaUI:n=sizeof(AudioUnitCocoaViewInfo);break;
        default:return kAudioUnitErr_InvalidProperty;
    }
    if(bytes)*bytes=n;if(write)*write=w;return 0;
}
static OSStatus get(Unit* u,ID id,Scope s,U e,void* dst,U* bytes){
    U n;OSStatus status=info(u,id,s,e,&n,nullptr);if(status)return status;
    if(!bytes)return paramErr;if(!dst){*bytes=n;return 0;}
    if(!n){*bytes=0;return 0;}
    if(*bytes<n)return paramErr;*bytes=n;
    auto emit=[&](auto x){std::memcpy(dst,&x,sizeof x);};
    switch(id){
        case 78110:emit(std::array<float,2>{u->meter.load(),u->note.load()});break;
        case kAudioUnitProperty_ParameterInfo:{
            AudioUnitParameterInfo a{};
            strlcpy(a.name,names[e],sizeof a.name);
            a.unit=kAudioUnitParameterUnit_Percent;
            if(e==Trim||e==Channel||e==Out||e==Bass||e==Treble)a.unit=kAudioUnitParameterUnit_Decibels;
            if(e==Time||e==Bloom)a.unit=kAudioUnitParameterUnit_Milliseconds;
            if(e==Decay)a.unit=kAudioUnitParameterUnit_Seconds;
            if(e==Interval||e==Shift)a.unit=kAudioUnitParameterUnit_RelativeSemiTones;
            if(e==Root)a.unit=kAudioUnitParameterUnit_MIDINoteNumber;
            a.minValue=low(e);a.maxValue=high(e);a.defaultValue=bank[0].v[e];
            a.flags=kAudioUnitParameterFlag_IsReadable|kAudioUnitParameterFlag_IsWritable;
            emit(a);break;
        }
        case kAudioUnitProperty_ParameterList:for(U i=0;i<N;i++)((U*)dst)[i]=i;break;
        case kAudioUnitProperty_StreamFormat:emit(s==input?u->in:u->out);break;
        case kAudioUnitProperty_SampleRate:emit((s==input?u->in:u->out).mSampleRate);break;
        case kAudioUnitProperty_Latency:emit(double(latency)/u->out.mSampleRate);break;
        case kAudioUnitProperty_TailTime:{
            Patch v=u->values();
            double tail=.18;
            if(v[Echo]>.01){
                double repeats=1+std::log(.001)/std::log(std::max(.001f,v[Regen]*.01f));
                tail+=repeats*(.001067*v[Time]+(v[Shift]==0?0:.064));
            }
            if(v[Space]>.01)tail+=1.1*v[Decay];
            emit(tail);break;
        }
        case kAudioUnitProperty_SupportedNumChannels:memcpy(dst,layouts,n);break;
        case kAudioUnitProperty_MaximumFramesPerSlice:emit(u->frames);break;
        case kAudioUnitProperty_BypassEffect:emit(u->bypass.load());break;
        case kAudioUnitProperty_ElementCount:emit(U(1));break;
        case kAudioUnitProperty_ShouldAllocateBuffer:emit(u->allocate[s]);break;
        case kAudioUnitProperty_InPlaceProcessing:emit(u->inPlace);break;
        case kAudioUnitProperty_LastRenderError:emit(u->error.exchange(0));break;
        case kAudioUnitProperty_SetRenderCallback:emit(u->cb);break;
        case kAudioUnitProperty_MakeConnection:emit(u->link);break;
        case kAudioUnitProperty_FactoryPresets:{
            const void* list[count];for(int i=0;i<count;i++)list[i]=&programs[i];
            emit(CFArrayCreate(nullptr,list,count,nullptr));break;
        }
        case presetID:{auto a=programs[u->scene.load()];CFRetain(a.presetName);emit(a);break;}
        case kAudioUnitProperty_ClassInfo:{@autoreleasepool{
            int index=u->scene.load();Patch v=u->values();
            NSDictionary* state=@{@"version":@0,@"type":@(int('aufx')),@"subtype":@(int('Brk2')),@"manufacturer":@(int('SeBu')),
                @"preset-number":@(index),@"name":(__bridge NSString*)programs[index].presetName,
                @"data":[NSData dataWithBytes:v.data() length:sizeof(v)]};
            emit((__bridge_retained CFPropertyListRef)state);
        }break;}
        case kAudioUnitProperty_CocoaUI:{@autoreleasepool{
            Dl_info where{};if(!dladdr((void*)get,&where))return kAudioUnitErr_InvalidProperty;
            NSURL* url=[NSURL fileURLWithPath:@(where.dli_fname)];
            for(int i=0;i<3;i++)url=url.URLByDeletingLastPathComponent;
            AudioUnitCocoaViewInfo view{(__bridge_retained CFURLRef)url,{CFSTR("BrackishFactoryViewV2")}};emit(view);
        }break;}
        default:return kAudioUnitErr_InvalidProperty;
    }return 0;
}
static OSStatus set(Unit* u,ID id,Scope s,U e,const void* src,U bytes){
    U n;Boolean w;OSStatus status=info(u,id,s,e,&n,&w);if(status)return status;
    if(!w)return kAudioUnitErr_PropertyNotWritable;
    if((!src||!bytes)&&(id==kAudioUnitProperty_SetRenderCallback||id==kAudioUnitProperty_MakeConnection)){
        u->cb={};u->link={};u->changed(id,s,e);return 0;
    }
    if(!src||bytes!=n)return paramErr;
    switch(id){
        case kAudioUnitProperty_StreamFormat:case kAudioUnitProperty_SampleRate:{
            auto& dest=s==input?u->in:u->out;
            auto f=dest;
            if(id==kAudioUnitProperty_StreamFormat)f=*(const AudioStreamBasicDescription*)src;
            else f.mSampleRate=*(const double*)src;
            if(!(f.mSampleRate>=8000 && f.mSampleRate<=384000)||f.mChannelsPerFrame<1||f.mChannelsPerFrame>2||
                f.mFormatID!=kAudioFormatLinearPCM||f.mBitsPerChannel!=32||f.mBytesPerFrame!=4||f.mFramesPerPacket!=1||
                !(f.mFormatFlags&kAudioFormatFlagIsFloat)||(f.mChannelsPerFrame==2&&!(f.mFormatFlags&kAudioFormatFlagIsNonInterleaved)))
                return kAudioUnitErr_FormatNotSupported;
            if(u->ready && (dest.mSampleRate!=f.mSampleRate||dest.mChannelsPerFrame!=f.mChannelsPerFrame))return kAudioUnitErr_Initialized;
            dest=f;if(s==global)u->in=f;break;
        }
        case kAudioUnitProperty_MaximumFramesPerSlice:{
            U v=*(const U*)src;if(!v||v>1048576)return bad;
            if(u->ready&&v>u->mem[0].size())return kAudioUnitErr_Initialized;u->frames=v;break;
        }
        case kAudioUnitProperty_ShouldAllocateBuffer:
            if(u->ready)return kAudioUnitErr_Initialized;
            u->allocate[s]=!!*(const U*)src;break;
        case kAudioUnitProperty_InPlaceProcessing:
            if(u->ready)return kAudioUnitErr_Initialized;
            u->inPlace=!!*(const U*)src;break;
        case kAudioUnitProperty_BypassEffect:u->bypass=!!*(const U*)src;break;
        case kAudioUnitProperty_SetRenderCallback:u->cb=*(const AURenderCallbackStruct*)src;u->link={};break;
        case kAudioUnitProperty_MakeConnection:{
            auto l=*(const AudioUnitConnection*)src;
            if(l.destInputNumber)return kAudioUnitErr_InvalidElement;
            if(l.sourceAudioUnit){
                AudioStreamBasicDescription f{};U size=sizeof(f);
                auto err=AudioUnitGetProperty(l.sourceAudioUnit,kAudioUnitProperty_StreamFormat,output,l.sourceOutputNumber,&f,&size);
                if(err)return err;err=set(u,kAudioUnitProperty_StreamFormat,input,0,&f,size);if(err)return err;
            }
            u->link=l;u->cb={};break;
        }
        case presetID:{
            int i=((const AUPreset*)src)->presetNumber;
            if(i<0||i>=count)return bad;
            u->load(i,bank[i].v);break;
        }
        case kAudioUnitProperty_ClassInfo:{@autoreleasepool{
            NSDictionary* state=(__bridge NSDictionary*)*(CFPropertyListRef const*)src;
            if(![state isKindOfClass:NSDictionary.class]||![state[@"type"] isEqual:@(int('aufx'))]||
               ![state[@"manufacturer"] isEqual:@(int('SeBu'))]||![state[@"subtype"] isEqual:@(int('Brk2'))])return bad;
            NSData* raw=state[@"data"];Patch v;
            if(![raw isKindOfClass:NSData.class]||raw.length!=sizeof v)return bad;
            [raw getBytes:v.data() length:sizeof v];
            for(int i=0;i<N;i++)if(!std::isfinite(v[i])||v[i]<low(i)||v[i]>high(i))return bad;
            int idx=[state[@"preset-number"] isKindOfClass:NSNumber.class]?[state[@"preset-number"] intValue]:0;
            u->load(clamp(idx,0,count-1),v);u->changed(presetID);
        }break;}
        default:return kAudioUnitErr_InvalidProperty;
    }
    u->changed(id,s,e);
    if(id==presetID||id==kAudioUnitProperty_ClassInfo)u->changed(kAudioUnitProperty_TailTime);
    return 0;
}
static OSStatus readParam(Unit* u,U id,Scope s,U e,float* v){
    if(s||e||id>=N||!v)return kAudioUnitErr_InvalidParameter;*v=u->parameters[id];return 0;
}
static OSStatus writeParam(Unit* u,U id,Scope s,U e,float v,U){
    if(s||e||id>=N||!std::isfinite(v))return kAudioUnitErr_InvalidParameter;
    u->parameters[id].store(valid(id,v),std::memory_order_relaxed);return 0;
}
static OSStatus schedule(Unit* u,const AudioUnitParameterEvent* events,U num){
    if(num&&!events)return paramErr;
    for(U i=0;i<num;i++){
        auto& a=events[i];if(a.eventType!=kParameterEvent_Immediate)return kAudioUnitErr_InvalidParameter;
        auto err=writeParam(u,a.parameter,a.scope,a.element,a.eventValues.immediate.value,0);if(err)return err;
    }return 0;
}
static OSStatus addListener(Unit* u,ID id,AudioUnitPropertyListenerProc fn,void* obj){
    if(!fn)return paramErr;std::lock_guard<std::recursive_mutex> g(u->lock);
    u->listeners.push_back({id,fn,obj});return 0;
}
static OSStatus removeListener(Unit* u,ID id,AudioUnitPropertyListenerProc fn,void* obj,bool all){
    std::lock_guard<std::recursive_mutex> g(u->lock);
    auto& a=u->listeners;
    a.erase(std::remove_if(a.begin(),a.end(),[&](auto l){return l.id==id&&l.fn==fn&&(all||l.obj==obj);}),a.end());return 0;
}
static OSStatus unlisten(Unit* u,ID id,AudioUnitPropertyListenerProc fn){return removeListener(u,id,fn,nullptr,true);}
static OSStatus unlistenObj(Unit* u,ID id,AudioUnitPropertyListenerProc fn,void* obj){return removeListener(u,id,fn,obj,false);}
static OSStatus hook(Unit* u,AURenderCallback f,void* obj){
    for(auto& h:u->hooks)if(!h.inputProc){h={f,obj};return 0;}return paramErr;
}
static OSStatus unhook(Unit* u,AURenderCallback f,void* obj){
    for(auto& h:u->hooks)if(h.inputProc==f&&h.inputProcRefCon==obj)h={};return 0;
}
static OSStatus render(Unit* u,AudioUnitRenderActionFlags* flags,const AudioTimeStamp* time,U bus,U n,AudioBufferList* io){
    if(!u->ready)return kAudioUnitErr_Uninitialized;
    if(bus)return kAudioUnitErr_InvalidElement;
    if(n>u->frames)return kAudioUnitErr_TooManyFramesToProcess;
    U ni=u->in.mChannelsPerFrame,no=u->out.mChannelsPerFrame;
    if(!io||!time||io->mNumberBuffers!=no)return paramErr;
    if(!n)return 0;
    U size=n*4;U fl=flags?*flags:0;
    for(auto h:u->hooks)if(h.inputProc){U f=fl|kAudioUnitRenderAction_PreRender;h.inputProc(h.inputProcRefCon,&f,time,0,n,io);}
    struct Pair{U count;AudioBuffer b[2];} buf{ni,{}};
    for(U j=0;j<ni;j++){
        void* ptr=u->allocate[input]?u->mem[j].data():nullptr;
        if(u->inPlace&&ni==no&&io->mBuffers[j].mData&&io->mBuffers[j].mDataByteSize>=size)ptr=io->mBuffers[j].mData;
        buf.b[j]={1,size,ptr};
    }
    auto abl=(AudioBufferList*)&buf;
    OSStatus err=kAudioUnitErr_NoConnection;
    if(u->cb.inputProc)err=u->cb.inputProc(u->cb.inputProcRefCon,&fl,time,0,n,abl);
    else if(u->link.sourceAudioUnit)err=AudioUnitRender(u->link.sourceAudioUnit,&fl,time,u->link.sourceOutputNumber,n,abl);
    if(err){u->error=err;return err;}
    float* in[2];float* out[2]{};
    for(U j=0;j<ni;j++){
        if(fl&kAudioUnitRenderAction_OutputIsSilence){in[j]=u->mem[j].data();memset(in[j],0,size);}
        else {if(!buf.b[j].mData||buf.b[j].mDataByteSize<size)return paramErr;in[j]=(float*)buf.b[j].mData;}
    }
    if(ni==1)in[1]=in[0];
    for(U j=0;j<no;j++){
        auto& b=io->mBuffers[j];
        if(!b.mData){if(!u->allocate[output])return paramErr;b.mData=u->mem[2+j].data();}else if(b.mDataByteSize<size)return paramErr;
        b.mDataByteSize=size;b.mNumberChannels=1;out[j]=(float*)b.mData;
    }
    fl&=~kAudioUnitRenderAction_OutputIsSilence;
    u->engine.process(in[0],in[1],out[0],out[1],n,u->values(),u->bypass.load()!=0);
    u->meter=u->engine.env;u->note=u->engine.link>.6f?u->engine.hz:0.f;
    if(flags)*flags=fl;
    for(auto h:u->hooks)if(h.inputProc){U f=fl|kAudioUnitRenderAction_PostRender;h.inputProc(h.inputProcRefCon,&f,time,0,n,io);}
    return 0;
}
static AudioComponentMethod lookup(SInt16 code){
#define ENTRY(selector,fn) case kAudioUnit##selector##Select:return (AudioComponentMethod)fn
    switch(code){
        ENTRY(Initialize,init);ENTRY(Uninitialize,uninit);ENTRY(Reset,reset);
        ENTRY(GetPropertyInfo,info);ENTRY(GetProperty,get);ENTRY(SetProperty,set);
        ENTRY(GetParameter,readParam);ENTRY(SetParameter,writeParam);ENTRY(ScheduleParameters,schedule);
        ENTRY(AddPropertyListener,addListener);ENTRY(RemovePropertyListener,unlisten);
        ENTRY(RemovePropertyListenerWithUserData,unlistenObj);ENTRY(AddRenderNotify,hook);
        ENTRY(RemoveRenderNotify,unhook);ENTRY(Render,render);
        default:return nullptr;
    }
}
extern "C" __attribute__((visibility("default"))) AudioComponentPlugInInterface* BrackishIIFactory(const AudioComponentDescription*){
    dispatch_once(&once,^{for(int i=0;i<count;i++)programs[i]={i,CFStringCreateWithCString(nullptr,bank[i].name,kCFStringEncodingUTF8)};});
    Unit* u=new Unit();
    u->api={(decltype(u->api.Open))start,(decltype(u->api.Close))stop,lookup,nullptr};
    u->load(0,bank[0].v);return &u->api;
}
