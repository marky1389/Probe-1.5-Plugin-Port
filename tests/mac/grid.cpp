// Compare the exact same timestamped input at multiple block sizes, using the unmodified engine.
#include "src/engine/synth.h"
#include "plugin/FactoryData.h"
#include <vector>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <cassert>
using namespace probe;
static constexpr int N=65536;
static std::vector<float> play(const Patch& p,int fs,int block,bool ahead) {
    Synth s(fs);
    s.setLookahead(ahead); s.setDcBlock(true); s.setArpHost(true);
    s.setDelayGlide(true); s.setOutputClip(true); s.loadPatch(p);
    std::vector<float> data(N*2);
    for (int i=0;i<N;i+=block) {
        if(i==16384)s.queueMidi(i,0x90,60,111);
        if(i==32768)s.queueMidi(i,0xe0,80,67);
        if(i==49152)s.queueMidi(i,0x80,60,0);
        s.render(data.data()+i,data.data()+N+i,block);
    }
    return data;
}
static double delta(const std::vector<float>&a,const std::vector<float>&b) {
    double mx=0;
    for(int i=0;i<N*2;i++) {
        assert(std::isfinite(a[i]) && std::isfinite(b[i]));
        mx=std::max(mx,std::abs((double)a[i]-b[i]));
    }
    return mx;
}
int main() {
    for(int fs:{44100,48000}){
        int diff=0,large=0,lookahead=0,arp=0;
        for(int i=0;i<factorySoundCount();i++){
            auto f=factorySound(i); Patch patch;
            assert(patch.loadPSF(f.data,f.size,nullptr));
            auto a=play(patch,fs,256,false);
            auto b=play(patch,fs,512,false);
            auto c=play(patch,fs,256,true);
            auto d=play(patch,fs,512,true);
            double mx=delta(a,b), ahead=delta(c,d);
            diff+=mx>0; large+=mx>0.0001; lookahead+=ahead>0;
            arp+=(mx>0 && patch[F::ARP_PLAY]);
            if(mx>0 || ahead>0)printf("%d %02d %-22s arp=%d max delta %.8g lookahead %.8g\n",fs,i+1,f.name,patch[F::ARP_PLAY],mx,ahead);
        }
        assert(lookahead==0 && diff==(fs==44100?51:68));
        printf("Summary %d 256 vs 512, %d sounds, nonzero difference %d (with ARP %d), above 0.0001 %d, nonzero with lookahead %d\n",fs,factorySoundCount(),diff,arp,large,lookahead);
    }
}
