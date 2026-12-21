// Offline host-side FX checks. Build in the Mac build tree with
// clang++ -std=gnu++17 -O2 -I. -Iplugin -Idpf/distrho/src /path/to/paramchecks.cpp build/PROBE/FactoryData.cpp.o -o out/tools/paramchecks
// Run from the same tree. Only a private output directory is used for settings.
#define main probe_reference_vst_main
#include "tools/mac/host_vst2.cpp"
#undef main
#define main probe_reference_clap_main
#include "tools/mac/host_clap.cpp"
#undef main
#ifndef __cdecl
#define __cdecl
#endif
#include "xaymar-vst2/vst.h"
#include <unistd.h>
#include <cassert>
#include <filesystem>
#include <spawn.h>
#include <sys/wait.h>
#ifdef NDEBUG
#error The regression tests require active assertions. Compile without -DNDEBUG.
#endif

struct Param {
    int id, lo, hi, def;
    const char *name, *abbr, *unit;
    const char **labels = nullptr;
    int count() const {return hi - lo + 1;}
    double normalized(int n) const {return double(n - lo) / (hi - lo);}
    std::string expected(int n) const {return labels ? labels[n - lo] : std::to_string(n);}
};
static const char* delay[]={"Off","Long + Feedback","Long","Short + Feedback","Short"};
static const char* reverb[]={"Off","On"};
static const char* dist[]={"Off","Algorithm 1","Algorithm 2"};
static const Param fx[]={
    {60,0,4,0,"Delay Type","Dly Typ","",delay},
    {61,1,999,200,"Delay Time","Dly Tim",""},
    {62,0,100,65,"Delay Level","Dly Lvl","%"},
    {63,0,100,0,"Delay Mod Level","Dly MLv","%"},
    {64,1,999,40,"Delay Mod Frequency","Dly MFq","bpm"},
    {65,0,1,0,"Reverb","Rev On","",reverb},
    {66,1,500,150,"Reverb Time","Rev Tim","ms"},
    {67,0,100,20,"Reverb Balance","Rev Bal","%"},
    {68,0,2,0,"Distortion","Dist","",dist},
    {69,-20,20,10,"Distortion Pos Level","Dist +",""},
    {70,-20,20,10,"Distortion Neg Level","Dist -",""}
};
using Bytes=std::vector<uint8_t>;
static constexpr int block=64;
static const clap_plugin_entry_t* entry;
static const clap_plugin_factory_t* factory;
static const clap_plugin_descriptor_t* desc;

static void* requireLibrary(const char* file){
    void* lib=dlopen(bundleBinary(file).c_str(), RTLD_NOW | RTLD_LOCAL);
    if(!lib){std::fprintf(stderr,"%s\n",dlerror());std::exit(2);}
    return lib;
}

struct Host {
    bool clap;
    AEffect* e=nullptr;
    const clap_plugin_t* p=nullptr;
    const clap_plugin_params_t* params=nullptr;
    const clap_plugin_state_t* state=nullptr;
    clap_input_events_t input{&gIn,inSize,inGet};
    clap_output_events_t output{nullptr,outPush};
    int64_t frame=0;
    explicit Host(bool isClap):clap(isClap){
        if(clap) {
            p=factory->create_plugin(factory,&gHost,desc->id);
            assert(p && p->init(p));
            params=(const clap_plugin_params_t*)p->get_extension(p,CLAP_EXT_PARAMS);
            state=(const clap_plugin_state_t*)p->get_extension(p,CLAP_EXT_STATE);
            assert(params && state && params->count(p)>=135);
            assert(p->activate(p,48000,1,block) && p->start_processing(p));
        } else {
            e=openInstance();
            assert(e && e->numParams>=135);
        }
    }
    ~Host(){
        if(clap){p->stop_processing(p);p->deactivate(p);p->destroy(p);}
        else closeInstance(e);
    }
    void set(int id,double value){
        if(!clap){e->setParameter(e,id,float(value));return;}
        clap_event_param_value_t ev{};
        ev.header.size=sizeof(ev);
        ev.header.type=CLAP_EVENT_PARAM_VALUE;
        ev.header.space_id=CLAP_CORE_EVENT_SPACE_ID;
        ev.param_id=id;
        ev.note_id=ev.port_index=ev.channel=ev.key=-1;
        ev.value=value;
        gIn.add(&ev,sizeof(ev));
    }
    void set(const Param& a,int n){set(a.id,clap ? n : a.normalized(n));}
    double get(int id) const{
        if(!clap)return e->getParameter(e,id);
        double d=0; assert(params->get_value(p,id,&d));return d;
    }
    bool matches(const Param& a,int n) const{
        return clap ? get(a.id)==n : std::abs(get(a.id)-a.normalized(n))<1.e-7;
    }
    std::string vstText(int opcode,int id) const{
        char text[128]={};
        assert(e->dispatcher(e,opcode,id,0,text,0.f));
        return text;
    }
    bool metadata(const Param& a) const{
        if(clap){
            clap_param_info_t info{};
            uint32_t bits=CLAP_PARAM_IS_STEPPED|CLAP_PARAM_IS_AUTOMATABLE;
            return params->get_info(p,a.id,&info) && info.id==a.id && (info.flags & bits)==bits &&
                !(info.flags&CLAP_PARAM_IS_READONLY) && !std::strcmp(info.name,a.name) &&
                info.min_value==a.lo && info.max_value==a.hi && info.default_value==a.def;
        }
        vst_parameter_properties props{};
        return e->dispatcher(e,56,a.id,0,&props,0.f) && e->dispatcher(e,26,a.id,0,nullptr,0.f) &&
            !std::strcmp(props.name,a.name) && props.min_value_i32==a.lo && props.max_value_i32==a.hi &&
            vstText(effGetParamName,a.id)==a.abbr && vstText(effGetParamLabel,a.id)==a.unit;
    }
    bool display(const Param& a,int n) const{
        if(!clap)return vstText(effGetParamDisplay,a.id)==a.expected(n);
        char text[128]={}; double value=-999;
        return params->value_to_text(p,a.id,n,text,sizeof text) && a.expected(n)==text &&
               params->text_to_value(p,a.id,text,&value) && value==n;
    }
    void flush(){
        params->flush(p,&input,&output);
        gIn.evs.clear();
    }
    void process(){
        float l[block]={},r[block]={},*ch[]={l,r};
        if(clap){
            clap_audio_buffer_t out{};out.data32=ch;out.channel_count=2;
            clap_process_t pr{};pr.steady_time=frame;pr.frames_count=block;
            pr.audio_outputs=&out;pr.audio_outputs_count=1;
            pr.in_events=&input;pr.out_events=&output;
            assert(p->process(p,&pr)!=CLAP_PROCESS_ERROR);
            gIn.evs.clear();
        }else{
            gFrame=frame;
            e->processReplacing(e,nullptr,ch,block);
        }
        frame+=block;
    }
    Bytes save(){
        if(clap){
            Buf b;clap_ostream_t os={&b,ostreamWrite};
            assert(state->save(p,&os));return b.d;
        }
        void* ptr=nullptr;
        auto size=e->dispatcher(e,effGetChunk,0,0,&ptr,0.f);
        assert(ptr && size>0);
        return Bytes((const uint8_t*)ptr,(const uint8_t*)ptr+size);
    }
    void load(Bytes data){
        if(clap){
            Buf b{std::move(data)}; clap_istream_t is={&b,istreamRead}; assert(state->load(p,&is));
        }else e->dispatcher(e,effSetChunk,0,data.size(),data.data(),0.f);
    }
};

static void test(bool clap,const std::filesystem::path& dir){
    auto cfg=dir/"Library/Application Support/PROBE/PROBE-ui.cfg";
    auto prefs=[&](int v){
        std::ofstream f(cfg);
        f<<"hostbuf="<<v<<";clip="<<v<<";glide="<<v<<";dcblock="<<v<<"\n";
        assert(f.good());
    };
    prefs(1);
    const char* format=clap?"CLAP":"VST2";
    printf("\n%s, %s. Defaults, host metadata, readback and text checks.\n",format,clap?"plain values":"normalized values");
    Host src(clap);
    int meta=0,def=0,nvals=0,read=0,text=0,flush=0,sideEffects=0;
    for(auto& a:fx){
        bool m=src.metadata(a),d=src.matches(a,a.def);
        meta+=m;def+=d;
        int r=0,t=0,f=0;
        for(int n=a.lo;n<=a.hi;n++){
            src.set(a,n);src.process();
            r+=src.matches(a,n);t+=src.display(a,n);
            for(auto& other:fx) if(a.id!=other.id && !src.matches(other,other.def)) sideEffects++;
        }
        if(clap){
            for(int n=a.hi;n>=a.lo;n--){
                src.set(a,n);src.flush();f+=src.matches(a,n);
            }
        }
        src.set(a,a.def);src.process();
        nvals+=a.count();read+=r;text+=t;flush+=f;
        printf("  %d  %-21s %3d..%-3d default=%3d %s metadata=%s read=%d/%d text=%d/%d",a.id,a.name,a.lo,a.hi,a.def,d?"ok":"FAIL",m?"ok":"FAIL",r,a.count(),t,a.count());
        if(clap)printf(" flush=%d/%d",f,a.count());
        printf("\n");
    }
    printf("%s totals: metadata=%d/11 defaults=%d/11 read=%d/%d text=%d/%d unintended FX changes=%d",format,meta,def,read,nvals,text,nvals,sideEffects);
    if(clap)printf(" flush=%d/%d",flush,nvals);
    printf("\n");
    fflush(stdout);

    assert(meta==11 && def==11 && read==2893 && text==2893 && !sideEffects && (!clap || flush==2893));
    auto intact=src.save();
    for(size_t cut:{size_t(2),intact.size()/2,intact.size()-2}) {
        Bytes shortState(intact.begin(),intact.begin()+cut);
        if(clap) {
            Buf b{shortState};clap_istream_t is={&b,istreamRead};
            assert(!src.state->load(src.p,&is));
        } else assert(!src.e->dispatcher(src.e,effSetChunk,0,cut,shortState.data(),0.f));
        assert(src.save()==intact);
    }
    // One new receiver per snapshot. Coprime steps cycle through every native value
    // independently so swapping two identically ranged fields would not pass.
    constexpr int stride[]={1,2,3,5,7,1,9,11,2,13,17};
    int before=0,after=0,equal=0,restored[11]={};
    for(int s=0;s<999;s++){
        int values[11];
        for(auto& a:fx){
            int i=a.id-60;
            int n=values[i]=a.lo+((s*stride[i]+i)%a.count());
            src.set(a,n);
        }
        src.process();
        auto bytes=src.save();
        Host dst(clap);dst.load(bytes);
        for(auto& a:fx)before+=dst.matches(a,values[a.id-60]);
        dst.process();
        for(auto& a:fx)if(dst.matches(a,values[a.id-60])){after++;restored[a.id-60]++;}
        equal+=bytes==dst.save();
    }
    printf("%s fresh state: 999 mixed snapshots, before process %d/10989, after process %d/10989, byte-equal re-saves %d/999\n",format,before,after,equal);
    printf("  After process by ID (each /999):");
    for(auto& a:fx)printf(" %d=%d",a.id,restored[a.id-60]);
    printf("\n");

    // The VST2 build has no host programs. Use the same "patch" chunk path as tools/mac/host_vst2.cpp.
    int rangeMiss=0,projectDiff=0,checks=0;
    Host bank(clap);
    for(int i=0;i<probe::factorySoundCount();i++){
        const auto& item=probe::factorySound(i);
        Bytes chunk;
        auto put=[&](const std::string& s){chunk.insert(chunk.end(),s.begin(),s.end());chunk.push_back(0);};
        if(clap){
            put("__dpf_program__");put(std::to_string(i+1));chunk.push_back(0xfe);chunk.push_back(0);
        }else{
            put("patch");put(base64(item.data,item.size));chunk.push_back(0);
        }
        bank.load(chunk);bank.process();
        Host fresh(clap);fresh.load(bank.save());fresh.process();
        for(auto& a:fx){
            double native=clap?bank.get(a.id):a.lo+bank.get(a.id)*(a.hi-a.lo);
            double again=clap?fresh.get(a.id):a.lo+fresh.get(a.id)*(a.hi-a.lo);
            const bool bad=native<a.lo-1.e-4||native>a.hi+1.e-4;
            const bool diff=std::abs(native-again)>1.e-4;
            const bool displayChanged=!clap && bank.vstText(effGetParamDisplay,a.id)!=fresh.vstText(effGetParamDisplay,a.id);
            if(bad||diff||displayChanged){
                printf("  Factory '%s', %s (%d), expected %d..%d, native %.5g, after restore %.5g",
                    item.name,a.name,a.id,a.lo,a.hi,native,again);
                if(!clap)printf(", VST2 display %s -> %s",bank.vstText(effGetParamDisplay,a.id).c_str(),fresh.vstText(effGetParamDisplay,a.id).c_str());
                printf("\n");
            }
            rangeMiss+=bad;projectDiff+=diff||displayChanged;checks++;
        }
    }
    printf("%s factory FX: %d checks, %d outside host range, %d changed readback or display on reload\n",format,checks,rangeMiss,projectDiff);

    assert(before==10989 && after==10989 && equal==999 && checks==792 && !rangeMiss && !projectDiff);
    const int global[]={109,110,111,120};
    int prefRead=0,prefWrite=0,prefState=0;
    for(int v:{0,1}){
        prefs(v);Host setting(clap);
        for(int i:global){prefRead+=setting.get(i)==v;setting.set(i,1-v);}
        setting.process();
        for(int i:global)prefWrite+=setting.get(i)==v;
        auto saved=setting.save();prefs(1-v);Host changed(clap);
        changed.load(saved);changed.process();
        for(int i:global)prefState+=changed.get(i)==1-v;
    }
    assert(prefRead==8 && prefWrite==8 && prefState==8);
    printf("%s preferences (host buffer, clip, glide, DC both polarities): start=%d/8 protected from host=%d/8 retained across reload of opposite state=%d/8\n",format,prefRead,prefWrite,prefState);
    if(clap){
        int n=0;
        for(auto& a:fx){
            double value=-999;
            if(src.params->text_to_value(src.p,a.id,"unknown",&value)){n++; if(a.id==61)printf("  CLAP unknown Delay Time text accepted as %g (minimum 1)\n",value);}
        }
        assert(!n);
        printf("  CLAP accepted unknown text on %d/11 FX parameters\n",n);
    }
    fflush(stdout);
}
int main(int argc,char** argv,char** envp){
    // Separate processes avoid simultaneous registration of the two builds' Objective-C UI classes.
    if(argc==1){
        for(const char* t:{"VST2","CLAP"}){
            char* const args[]={argv[0],const_cast<char*>(t),nullptr};
            pid_t pid;
            int status=0;
            assert(posix_spawn(&pid,argv[0],nullptr,nullptr,args,envp)==0);
            assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && WEXITSTATUS(status)==0);
        }
        return 0;
    }
    assert(argc==2);
    const bool isClap=std::string(argv[1])=="CLAP";
    assert(isClap || std::string(argv[1])=="VST2");
    char path[]="out/paramchecks.XXXXXX";
    assert(mkdtemp(path));
    auto dir=std::filesystem::absolute(path);
    std::filesystem::create_directories(dir/"Library/Application Support/PROBE");
    assert(setenv("HOME",dir.c_str(),1)==0);
    gQuiet=gQuietOut=true;gFs=48000;gBlock=block;
    printf("Headless, 48 kHz, 64 samples. Effect IDs 60 to 70. Isolated settings, no GUI.\n");
    if(isClap){
        auto lib=requireLibrary("bin/PROBE.clap");
        entry=(const clap_plugin_entry_t*)dlsym(lib,"clap_entry");
        assert(entry && entry->init("bin/PROBE.clap"));
        factory=(const clap_plugin_factory_t*)entry->get_factory(CLAP_PLUGIN_FACTORY_ID);
        assert(factory && (desc=factory->get_plugin_descriptor(factory,0)));
        test(true,dir);
        entry->deinit();
    }else{
        auto lib=requireLibrary("bin/PROBE.vst");
        gMain=(MainProc)dlsym(lib,"VSTPluginMain");assert(gMain);
        test(false,dir);
    }
    return 0;
}
