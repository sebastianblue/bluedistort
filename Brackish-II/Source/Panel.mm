#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#include "Sound.hpp"
using namespace brackish;
#if __has_include(<AudioUnit/AUCocoaUIView.h>)
#import <AudioUnit/AUCocoaUIView.h>
#else
@protocol AUCocoaUIBase <NSObject>
-(unsigned)interfaceVersion;
-(NSView*)uiViewForAudioUnit:(AudioUnit)unit withSize:(NSSize)size;
@end
#endif
namespace {
using Color=unsigned;
constexpr Color green=0x173d35,dark=0x182720,cream=0xf3edd9,paper=0xe2ddc8,mint=0xbcd3af,red=0xc44a26,orange=0xff8750;
NSColor* ink(Color c){return [NSColor colorWithSRGBRed:(c>>16)/255. green:((c>>8)&255)/255. blue:(c&255)/255. alpha:1];}
void box(NSRect r,Color c,double radius=0){
    [ink(c)setFill];[[NSBezierPath bezierPathWithRoundedRect:r xRadius:radius yRadius:radius]fill];
}
void dot(double x,double y,double r,Color c){
    [ink(c)setFill];[[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x-r,y-r,2*r,2*r)]fill];
}
void line(double x,double y,double X,double Y,Color c,double w=1){
    auto l=[NSBezierPath bezierPath];[l moveToPoint:NSMakePoint(x,y)];[l lineToPoint:NSMakePoint(X,Y)];
    [ink(c)setStroke];l.lineWidth=w;l.lineCapStyle=NSLineCapStyleRound;[l stroke];
}
void label(NSString* text,double x,double y,double size,Color color,NSString* font=@"Menlo-Bold",double tracking=0,bool center=true){
    auto f=[NSFont fontWithName:font size:size]?:[NSFont boldSystemFontOfSize:size];
    NSDictionary* a=@{NSFontAttributeName:f,NSForegroundColorAttributeName:ink(color),NSKernAttributeName:@(tracking)};
    auto sz=[text sizeWithAttributes:a];
    [text drawAtPoint:NSMakePoint(round(x-(center?sz.width/2:0)),round(y-sz.height/2)) withAttributes:a];
}
NSPoint centerFor(int i){return NSMakePoint(84+124*(i%6),195+119*(i/6));}
NSRect tab(int i){return NSMakeRect(24+(i%6)*124,61+(i/6)*31,119,27);}
}
@interface BrackishSurfaceV2 : NSView
-(instancetype)initWithUnit:(AudioUnit)u;
@end
@implementation BrackishSurfaceV2 {
    AudioUnit _au;Patch _v;int _current,_active,_hot;float _original;CGFloat _y;float _meter[2];
    NSTimer* _clock;NSTrackingArea* _area;
}
-(BOOL)isFlipped{return YES;}
-(BOOL)isOpaque{return YES;}
-(instancetype)initWithUnit:(AudioUnit)u{
    if((self=[super initWithFrame:NSMakeRect(0,0,788,648)])){
        _au=u;_active=_hot=-1;_v=bank[0].v;[self syncValues];
    }return self;
}
-(void)viewDidMoveToWindow{
    [super viewDidMoveToWindow];[_clock invalidate];_clock=nil;
    if(self.window && _au){
        __weak BrackishSurfaceV2* weak=self;
        _clock=[NSTimer scheduledTimerWithTimeInterval:1./24 repeats:YES block:^(NSTimer* timer){[weak syncValues];}];
    }
}
-(void)dealloc{[_clock invalidate];}
-(void)syncValues{
    if(!_au)return;
    float meter[2]{};UInt32 size=sizeof(meter);
    if(!AudioUnitGetProperty(_au,78110,0,0,meter,&size)&&size==sizeof(meter)&&(_meter[0]!=meter[0]||_meter[1]!=meter[1])){
        _meter[0]=meter[0];_meter[1]=meter[1];[self setNeedsDisplayInRect:NSMakeRect(254,0,342,60)];
    }
    Patch old=_v;int prev=_current;
    for(int i=0;i<N;i++)if(_active!=i)AudioUnitGetParameter(_au,i,0,0,&_v[i]);
    AUPreset a{};UInt32 len=sizeof(a);
    if(!AudioUnitGetProperty(_au,kAudioUnitProperty_PresentPreset,0,0,&a,&len)){
        if(a.presetName)CFRelease(a.presetName);
        if(a.presetNumber>=0&&a.presetNumber<count)_current=a.presetNumber;
    }
    if(prev!=_current||old!=_v)self.needsDisplay=YES;
}
-(void)drawRect:(NSRect)rect{
    box(self.bounds,paper);box(NSMakeRect(0,0,788,131),green);
    for(int q=0;q<4;q++){
        auto l=[NSBezierPath bezierPath];
        for(int j=0;j<=53;j++){
            auto pt=NSMakePoint(24+j,24+6*q+5*sin(j*.133+q*.24));
            if(j==0)[l moveToPoint:pt];else [l lineToPoint:pt];
        }
        [ink(q==0?orange:mint)setStroke];l.lineWidth=2.5;[l stroke];
    }
    label(@"Brackish II",89,31,32,cream,@"AvenirNext-HeavyItalic",-1.6,false);
    label(@"SEBASTIAN BLUE",691,24,14,mint,@"AvenirNext-Bold",1);
    label(@"GUITAR FX    /    02",691,42,10,cream);
    box(NSMakeRect(285,13,268,35),dark,5);
    label(@"IN",307,31,11,mint);
    float reading=20*std::log10(std::max(_meter[0],.00001f));
    for(int i=0;i<16;i++)box(NSMakeRect(324+i*8,25,5,12),reading>=(-48+3*i)?(i>=13?orange:mint):0x35463d,1);
    label(_meter[1]>0?[NSString stringWithFormat:@"%.0f Hz",_meter[1]]:@"— Hz",505,31,12,cream);
    for(int i=0;i<count;i++){
        bool lit=i==_current;
        box(tab(i),lit?orange:0x265348,4);
        NSString* name=@(bank[i].name);
        if(lit&&_v!=bank[i].v)name=[name stringByAppendingString:@" *"];
        label(name,NSMidX(tab(i)),NSMidY(tab(i)),13,lit?dark:cream,@"AvenirNext-DemiBold");
    }
    for(int i=1;i<4;i++)line(23,136+119*i,765,136+119*i,0xb3b29d);
    for(int i : {2,4})line(20+124*i,268,20+124*i,361,0xb3b29d);
    line(268,388,268,478,0xb3b29d);line(516,507,516,597,0xb3b29d);
    for(int i=0;i<N;i++){
        auto pt=centerFor(i);double x=pt.x,y=pt.y;
        Color tint=i==Chew||i==Punch||i==Alias||i==Root||i==Codec||i==Burn||i==Gate?red:green;
        label([@(names[i]) uppercaseString],x,y-44,12,tint,@"AvenirNext-Heavy",1.6);
        auto polar=[&](double q,double r){double a=(q-.5)*4.71;return NSMakePoint(x+r*sin(a),y-r*cos(a));};
        double ratio=(_v[i]-low(i))/(high(i)-low(i));
        for(int j=0;j<=30;j++){
            auto p=polar(j/30.,j%5?31:29),b=polar(j/30.,33);
            line(p.x,p.y,b.x,b.y,j<=ratio*30?tint:0xa6a993,j%5?1.3:2.3);
        }
        dot(x,y+3,26,0xb4b3a1);dot(x,y,26,(_active==i||_hot==i)?red:dark);
        for(int j=0;j<48;j++){
            auto p=polar(j/36.,23),b=polar(j/36.,25);
            line(p.x,p.y,b.x,b.y,0x657165,.7);
        }
        dot(x,y,22,0x465247);dot(x,y+1,21,0x23332d);
        auto p=polar(ratio,8),b=polar(ratio,21);
        line(p.x,p.y,b.x,b.y,tint==red?orange:cream,3.5);
        float z=_v[i];
        NSString* value=[NSString stringWithFormat:@"%.0f%%",z];
        if(i==Trim||i==Channel||i==Bass||i==Treble||i==Out)value=[NSString stringWithFormat:@"%+.1f dB",z];
        if(i==Bloom||i==Time)value=[NSString stringWithFormat:@"%.0f ms",z];
        if(i==Shift||i==Interval)value=[NSString stringWithFormat:@"%+.0f st",z];
        if(i==Decay)value=[NSString stringWithFormat:@"%.2f s",z];
        if(i==Codec)value=std::abs(z)<.5?@"Off":[NSString stringWithFormat:@"%@ %.0f%%",z<0?@"A":@"µ",std::abs(z)];
        if(i==Root){
            NSArray* tones=@[@"C",@"C♯",@"D",@"D♯",@"E",@"F",@"F♯",@"G",@"G♯",@"A",@"A♯",@"B"];
            value=[NSString stringWithFormat:@"%@%d",tones[int(z)%12],int(z)/12-1];
        }
        label(value,x,y+40,12,tint);
    }
    box(NSMakeRect(0,613,788,35),dark);
    int help=_active>=0?_active:_hot;
    label(help<0?@"Drag to adjust    /    Shift for fine control    /    Double-click for preset value":@(tips[help]),394,631,12,cream,@"Menlo");
}
-(void)updateTrackingAreas{
    [super updateTrackingAreas];if(_area)[self removeTrackingArea:_area];
    _area=[[NSTrackingArea alloc]initWithRect:self.bounds options:NSTrackingMouseMoved|NSTrackingMouseEnteredAndExited|NSTrackingActiveInKeyWindow|NSTrackingInVisibleRect owner:self userInfo:nil];
    [self addTrackingArea:_area];
}
-(int)indexAt:(NSPoint)p{
    for(int i=0;i<N;i++){auto c=centerFor(i);if(fabs(c.x-p.x)<61&&fabs(c.y-p.y)<57)return i;}return -1;
}
-(void)mouseMoved:(NSEvent*)e{
    int j=[self indexAt:[self convertPoint:e.locationInWindow fromView:nil]];
    if(j!=_hot){_hot=j;self.needsDisplay=YES;}
}
-(void)mouseExited:(NSEvent*)e{_hot=-1;self.needsDisplay=YES;}
-(void)gesture:(AudioUnitEventType)type{
    if(!_au||_active<0)return;
    AudioUnitEvent ev{};ev.mEventType=type;ev.mArgument.mParameter={_au,(UInt32)_active,0,0};
    AUEventListenerNotify(nullptr,nullptr,&ev);
}
-(void)adjust:(float)v{
    if(_active<0||!_au)return;
    _v[_active]=valid(_active,v);
    AudioUnitParameter ap{_au,(UInt32)_active,0,0};AUParameterSet(nullptr,nullptr,&ap,_v[_active],0);
    self.needsDisplay=YES;
}
-(void)mouseDown:(NSEvent*)e{
    if(!_au)return;
    auto p=[self convertPoint:e.locationInWindow fromView:nil];
    for(int i=0;i<count;i++)if(NSPointInRect(p,tab(i))){
        AUPreset pr{i,(__bridge CFStringRef)@(bank[i].name)};
        if(!AudioUnitSetProperty(_au,kAudioUnitProperty_PresentPreset,0,0,&pr,sizeof(pr))){
            AudioUnitParameter all{_au,kAUParameterListener_AnyParameter,0,0};
            AUParameterListenerNotify(nullptr,nullptr,&all);[self syncValues];
        }return;
    }
    _active=[self indexAt:p];if(_active<0)return;
    _original=_v[_active];_y=p.y;[self gesture:kAudioUnitEvent_BeginParameterChangeGesture];
    if(e.clickCount>1){[self adjust:bank[_current].v[_active]];[self mouseUp:e];}
}
-(void)mouseDragged:(NSEvent*)e{
    if(_active<0)return;
    auto p=[self convertPoint:e.locationInWindow fromView:nil];
    float scale=(e.modifierFlags&NSEventModifierFlagShift)?1200.f:170.f;
    _original=clamp(_original+float(_y-p.y)*(high(_active)-low(_active))/scale,low(_active),high(_active));
    [self adjust:_original];_y=p.y;
}
-(void)mouseUp:(NSEvent*)e{
    [self gesture:kAudioUnitEvent_EndParameterChangeGesture];_active=-1;self.needsDisplay=YES;
}
@end
__attribute__((visibility("default")))
@interface BrackishFactoryViewV2 : NSObject<AUCocoaUIBase>
@end
@implementation BrackishFactoryViewV2
-(unsigned)interfaceVersion{return 0;}
-(NSString*)description{return @"Brackish";}
-(NSView*)uiViewForAudioUnit:(AudioUnit)unit withSize:(NSSize)size{return [[BrackishSurfaceV2 alloc]initWithUnit:unit];}
@end
