// Exercise the port's public Fx and FxChain interfaces. Link original build objects unchanged.
#include "src/engine/synth.h"
#include <cmath>
#include <cassert>
#include <vector>
#include <algorithm>
#include <cstdio>
using namespace probe;
static int ref(int fs) { return int(std::lround(fs*512./44100)); }
static bool near(double a,double b,double e=1e-7){return std::isfinite(a)&&std::abs(a-b)<e;}
static double actualDistance(const Fx& f){
    double z=f.delay.w-f.delay.r-f.delay.frac;
    if(z<=0) z+=f.delay.len;
    return z;
}
// Enable with modulation off, run one block of silence, then measure the centroid of the first echo.
// At the nominally shortest setting, the next echo can touch the first. Use single-tap types in full sweeps.
static double impulse(Fx& f, int mode, int time, int n) {
    f.setDelay(0,0,time,0,60,0,n,ref(f.fs));
    f.setDelay(mode,50,time,0,60,0,n,ref(f.fs));
    for(int i=0;i<n;i++) f.process(0);
    const double dist=actualDistance(f);
    double y=0,weighted=0;
    assert(near(f.process(.5),.5));
    for(int i=1;i<=int(std::ceil(dist))+1;i++){
        const auto z=f.process(0);
        y+=z;weighted+=z*i;
    }
    assert(near(y,.25));
    assert(near(weighted/y,dist));
    return weighted/y;
}
static void delayCases(int fs) {
    auto tables=Tables::get(fs);
    Fx fx; fx.init(tables.get(),0);
    int checks=0;
    for(int type:{2,4}) {
        double scale=type==2?1:.1;
        int n=256;
        for(int time=1;time<=999;time++){
            double measured=impulse(fx,type,time,n);
            assert(near(measured,fs*time*scale*.001*(n-1)/n));
            checks++;
        }
        for(int block:{1,16,32,64,127,128,256,512,1024,4096}) {
            n=std::min(block,ref(fs));
            double m=impulse(fx,type,250,n);
            printf("Echo fs=%d type=%d time=250 host=%d firstSegment=%d nominal=%.1f ms measured=%.9f ms (%.6f samples)\n",
                   fs,type,block,n,250*scale,m*1000/fs,m);
        }
    }
    printf("Impulse sweep fs=%d %d/1998 Long and Short delay times with 256-frame initial ramp match observed (N-1)/N rule\n",fs,checks);
    // Check 60 cycles per minute, with an integer-ms clock. Inspect the peak of a 1 second sinusoid.
    for(int time:{500,999}) {
        fx.init(tables.get(),0);
        int n=256;
        double minMs=1e6,maxMs=-1,peak=0,nominal=0;
        int wrapped=0;
        for(int i=0;i<=1000;i++){
            fx.setDelay(2,50,time,100,60,i,n,ref(fs));
            for(int k=0;k<n;k++) assert(std::isfinite(fx.process(k==0?.1:0)));
            double d=fx.dOld*1000/fs;
            minMs=std::min(d,minMs);maxMs=std::max(d,maxMs);
            if(fx.dOld>fx.delay.len) wrapped++;
            if(i==250){peak=actualDistance(fx)*1000/fs;nominal=d;}
        }
        printf("Modulation phase scan fs=%d time=%d depth=100 freq=60 min=%.4f max=%.4f line=%.4f ms over-capacity phases=%d/1001 quarter-cycle request=%.4f actual=%.4f ms\n",
               fs,time,minMs,maxMs,(fs+5000)*1000./fs,wrapped,nominal,peak);
    }
}
static void controls(){
    const int fs=48000,n=256;
    auto tables=Tables::get(fs);
    Fx f; f.init(tables.get(),0);
    for(int type=0;type<=2;type++){
        int checked=0;
        for(int pos=-20;pos<=20;pos++)for(int neg=-20;neg<=20;neg++){
            f.setDistortion(type,pos,neg);
            double v=type==2?.3:.2;
            assert(near(f.process(.2),type==0?.2:v*pos/10));
            assert(near(f.process(-.2),type==0?-.2:-v*neg/10));
            assert(near(f.process(0),0));
            for(double x:{-1.5,-1.1,-.999,.999,1.1,1.5}) assert(std::isfinite(f.process(x)));
            checked++;
        }
        printf("Distortion type=%d passed %d positive/negative level pairs, bipolar and overrange finite\n",type,checked);
    }
    f.init(tables.get(),0);
    for(int type=0;type<=4;type++){
        const int period=type<=2?7650:765; // 160 or 16 ms times 255/256 at 48 kHz
        for(int level=0;level<=100;level++) {
            f.setDelay(0,0,160,0,60,0,n,557);
            f.setDelay(type,level,160,0,60,0,n,557);
            for(int i=0;i<n;i++)f.process(0);
            for(int i=0;i<=period*3;i++){
                double x=f.process(i==0?.25:0);
                double goal=i==0?.25:0;
                if(i>0 && type && i%period==0 && (type%2 || i==period)) goal=.25*std::pow(level*.01,i/period);
                assert(near(x,goal));
            }
        }
        printf("Delay type=%d 101 levels passed at Time=160, impulse & first 3 repeats verified, interval=%d samples (Off has no echo)\n",type,period);
    }
    for(int freq=1;freq<=999;freq++)for(int depth=0;depth<=100;depth++){
        f.setDelay(2,50,250,depth,freq,137,n,557);
        assert(std::isfinite(f.process(.1)));
        const double phase=std::fmod(137*freq/60000.,1.);
        const double expected=250*(1+.00375*depth*std::sin(phase*2*3.141592653589793));
        // 4096-entry table, phase rounded down by at most a table entry.
        assert(near(f.dOld*1000./fs,expected,.145));
    }
    puts("Delay mod depth x frequency: 100899/100899 targets within 0.145 ms of a sine at t=137 ms for Time=250 (4096 phase steps)");
    for(int time=1;time<=500;time++) {
        f.init(tables.get(),0);
        f.setReverb(1,100,time);
        double first=f.process(.5);
        assert(near(first,.25));
        int firstMain=0,firstAlt=0;
        for(int i=1;i<=time*48+3;i++){
            auto m=f.process(0); assert(std::isfinite(m)&&std::isfinite(f.alt));
            if(!firstMain && std::abs(m)>1e-10)firstMain=i;
            if(!firstAlt && std::abs(f.alt)>1e-10)firstAlt=i;
        }
        assert(firstMain==int(time*48*.830484) && firstAlt==time*48);
        f.setReverb(0,100,time);
        assert(f.process(.5)==.5 && f.process(0)==0);
        f.setReverb(1,100,time);
        for(int i=0;i<=time*48+3;i++)assert(f.process(0)==0);
    }
    for(int bal=0;bal<=100;bal++){
        f.init(tables.get(),0); f.setReverb(1,bal,150);
        assert(near(f.process(.5),.5*(1-.005*bal)));
        double wet=0;
        for(int i=1;i<=7200;i++){double m=f.process(0);if(i==int(7200*.830484))wet=m;}
        assert(near(wet,.5*.49*.005*bal*.5));
    }
    puts("Reverb: all 500 Time values, both on/off states and all 101 balances passed. 100 balance retains 50% dry. 150 ms first main return 5979 samples and alt 7200 at 48k.");
}
static void glideTests(int fs){
    auto tab=Tables::get(fs);
    const int r=ref(fs);
    for(int type:{2,4})for(bool glide:{false,true})for(int block:{32,64,127,128,256,512,1024}){
        Patch p; p[F::DLY_TYPE]=type; p[F::DLY_MODLEV]=0; p[F::DLY_TIME]=100;
        FxChain c; c.init(tab.get(),0);
        std::vector<double> z(block);std::vector<float> l(block),rr(block);
        auto render=[&](int t,int n){
            c.setup(p,(uint32_t)(t*1000LL/fs),n,r,glide,false);
            c.process(z.data(),nullptr,n,l.data(),rr.data(),false,true);
        };
        render(0,std::min(r,block));
        p[F::DLY_TIME]=500;
        int left=block,t=0,segments=0;
        do{
            const int n=std::min(left,r);
            render(t,n);t+=n;left-=n;if(!left)left=block;segments++;
            assert(t<fs*5);
        }while(glide && c.glideTime!=500);
        printf("Glide fs=%d type=%d glide=%d 100->500 host=%d segments=%d end=%.4f ms final tap=%.8f ms\n",
               fs,type,glide,block,segments,t*1000./fs,actualDistance(c.fx)*1000./fs);
    }
}
int main(){
    controls();
    for(int fs:{22050,44100,48000,96000,192000})delayCases(fs);
    for(int fs:{44100,48000,96000,192000})glideTests(fs);
}
