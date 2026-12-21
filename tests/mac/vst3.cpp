// Minimal single-threaded offline VST3 probe, using the same public C ABI headers as DPF.
#include "travesty/factory.h"
#include "travesty/component.h"
#include "travesty/audio_processor.h"
#include "travesty/edit_controller.h"
#include <dlfcn.h>
#include <cassert>
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <vector>
#include <string>
#include <cstring>
#include <fstream>
static v3_param_id id;
static double value;
static int offset;
static v3_param_value_queue_cpp queue{};
static auto qp = (v3_param_value_queue*)&queue;
static v3_param_changes_cpp params{};
static auto pp = (v3_param_changes*)&params;
static v3_param_changes_cpp outputs{};
static auto op = (v3_param_changes*)&outputs;
static v3_param_value_queue_cpp sink{};
static auto sp = (v3_param_value_queue*)&sink;
static v3_event_list_cpp notes{};
static auto ep = (v3_event_list*)&notes;
static std::vector<v3_event> events;
static v3_plugin_factory** fac;
static v3_class_info info;
constexpr int block=256;
static std::vector<float> scenario(double bend, int pressure=-1, int flush=-1, bool release=false,
                                   const char* song=nullptr) {
    v3_component** c=nullptr;
    assert(!v3_cpp_obj(fac)->create_instance(fac,info.class_id,v3_component_iid,(void**)&c));
    assert(!v3_cpp_obj_initialize(c,nullptr));
    v3_midi_mapping** mapping=nullptr;
    assert(!v3_cpp_obj_query_interface(c,v3_midi_mapping_iid,&mapping));
    v3_param_id pitch;
    assert(!v3_cpp_obj(mapping)->get_midi_controller_assignment(mapping,0,0,129,&pitch));
    v3_cpp_obj_unref(mapping);
    v3_audio_processor** p=nullptr;
    assert(!v3_cpp_obj_query_interface(c,v3_audio_processor_iid,&p));
    auto proc=v3_cpp_obj(p);
    auto comp=v3_cpp_obj(c);
    v3_process_setup setup{V3_REALTIME,V3_SAMPLE_32,block,48000};
    assert(!proc->setup_processing(p,&setup));
    assert(!comp->activate_bus(c,V3_AUDIO,V3_OUTPUT,0,1));
    assert(!comp->activate_bus(c,V3_EVENT,V3_INPUT,0,1));
    v3_process_context ctx{};
    if(song) {
        std::ifstream in(song);
        std::string b64;in>>b64;assert(!b64.empty());
        static std::string data;data.clear();
        for(auto s:{"__dpf_state_begin__","sequence",b64.c_str(),"__dpf_state_end__"}) {
            data+=s;data.push_back(0);
        }
        data.push_back((char)0xfe);data.push_back(0);
        static size_t cursor;cursor=0;
        v3_bstream_cpp stream{};
        auto ptr=(v3_bstream*)&stream;
        stream.stream.read=[](void*,void* buf,int n,int* got) {
            *got=(int)std::min((size_t)n,data.size()-cursor);
            std::memcpy(buf,data.data()+cursor,*got);cursor+=*got;return 0;
        };
        assert(!comp->set_state(c,&ptr));
        ctx.state=V3_PROCESS_CTX_PLAYING | V3_PROCESS_CTX_PROJECT_TIME_VALID |
                  V3_PROCESS_CTX_TEMPO_VALID | V3_PROCESS_CTX_TIME_SIG_VALID;
        ctx.sample_rate=48000;ctx.bpm=120;ctx.time_sig_numerator=ctx.time_sig_denom=4;
    }
    assert(!comp->set_active(c,1));
    assert(!proc->set_processing(p,1));
    std::vector<float> out;
    float l[block],r[block],*channels[]={l,r};
    v3_audio_bus_buffers bus{}; bus.num_channels=2;bus.channel_buffers_32=channels;
    v3_process_data d{}; d.output_params=&op;
    const v3_param_id start=pitch-129+130*16; // DPF internal parameter layout, direct-access configuration
    if(flush==0) {
        id=start+59; value=1; offset=0; d.input_params=&pp; // Mute
        assert(!proc->process(p,&d));
    }
    d.nframes=block;d.outputs=&bus;d.num_output_buses=1;d.input_events=&ep;
    for(int b=0;b<512;b++) {
        events.clear(); d.input_params=nullptr;
        if(song) {
            d.ctx=&ctx;ctx.project_time_in_samples=b*block;
            ctx.project_time_quarters=b*block/24000.0;
        }
        if(!song && b==0) {
            v3_event ev{};ev.type=V3_EVENT_NOTE_ON;ev.note_on.pitch=60;ev.note_on.velocity=100.f/127;ev.note_on.note_id=-1;
            events.push_back(ev);
            if(flush>0) {id=start+59; value=1;offset=0;d.input_params=&pp;}
            if(release) {id=start+47; value=0.5;offset=0;d.input_params=&pp;}
        }
        if(!song && b==48) {
            if(pressure>=0 || release){
                for(int i=0;i<pressure;i++){
                    v3_event ev{};ev.type=V3_EVENT_POLY_PRESSURE;ev.poly_pressure.pitch=65;ev.poly_pressure.note_id=-1;ev.sample_offset=i/3;
                    events.push_back(ev);
                }
                v3_event ev{};ev.type=V3_EVENT_NOTE_OFF;ev.note_off.pitch=60;ev.note_off.note_id=-1;ev.sample_offset=201;events.push_back(ev);
            } else if(flush<0) {id=pitch;value=bend;offset=0;d.input_params=&pp;}
        }
        assert(!proc->process(p,&d));
        for(auto ch:channels) for(int i=0;i<block;i++) assert(std::isfinite(ch[i]) && std::abs(ch[i])<=1.f);
        out.insert(out.end(),l,l+block);
    }
    if(release)assert(proc->get_tail_samples(p)==UINT32_MAX);
    if(release)printf("VST3 reported tail = %u samples\n",proc->get_tail_samples(p));
    assert(!proc->set_processing(p,0));
    assert(!comp->set_active(c,0));
    v3_cpp_obj_unref(p);
    assert(!v3_cpp_obj_terminate(c)); v3_cpp_obj_unref(c);
    return out;
}
static float peak(const std::vector<float>& x,int from,int count) {
    float mx=0;
    for(int i=from;i<from+count;i++) {assert(std::isfinite(x.at(i)));mx=std::max(mx,std::abs(x[i]));}
    return mx;
}
#include "vst3fx.hpp"
int main(){
    const char* path=std::getenv("PROBE_VST3_BINARY");
    auto lib=dlopen(path?path:"bin/PROBE.vst3/Contents/MacOS/PROBE",RTLD_NOW|RTLD_LOCAL);
    if (!lib) {fprintf(stderr,"%s\n",dlerror());return 1;}
    assert(((bool(*)(void*))dlsym(lib,"bundleEntry"))(nullptr));
    fac=((v3_plugin_factory**(*)())dlsym(lib,"GetPluginFactory"))();
    assert(fac && !v3_cpp_obj(fac)->get_class_info(fac,0,&info));
    printf("Testing %s, %s\n",info.name,info.category);
    notes.list.get_event_count=[](void*){return (uint32_t)events.size();};
    notes.list.get_event=[](void*,int i,v3_event* e){*e=events.at(i);return 0;};
    queue.queue.get_param_id=[](void*){return id;};
    queue.queue.get_point_count=[](void*){return 1;};
    queue.queue.get_point=[](void*,int,int* ofs,double* val){*ofs=offset;*val=value;return 0;};
    params.changes.get_param_count=[](void*){return 1;};
    params.changes.get_param_data=[](void*,int){return &qp;};
    outputs.changes.add_param_data=[](void*,const v3_param_id*,int* i){*i=0;return &sp;};
    sink.queue.add_point=[](void*,int,double,int* i){*i=0;return 0;};
    vst3effects();
    auto down=scenario(0);
    for(double bend:{0.,0.5,0.9999,1.}){
        auto x=scenario(bend);
        int count=0;
        for(int i=30000;i<126000;i++) if(x[i]<=0 && x[i+1]>0) count++;
        assert(count==(bend==0. ? 467 : bend==.5 ? 523 : 587));
        if(bend>0.)assert(x!=down);
        printf("Bend %.4f positive-going zero crossings over 2s = %d, peak %.8f, identical to full down = %s\n",
               bend,count,peak(x,30000,96000),x==down?"yes":"no");
    }
    for(int n:{0,511,512,765}) {
        auto x=scenario(.5,n);
        assert(peak(x,0,block*48)>0 && peak(x,512*block-24000,24000)==0);
        printf("Pressure events before note-off %d, final 500ms peak %.8f\n",n,peak(x,512*block-24000,24000));
    }
    for(int frames:{0,256}) {
        auto x=scenario(.5,-1,frames);
        assert(peak(x,0,512*block)==0);
        printf("Mute via %d-frame block, peak %.8f\n",frames,peak(x,0,512*block));
    }
    auto tail=scenario(.5,0,-1,true);
    assert(peak(tail,48*block+201+4800,4800)>0);
    printf("Release 50%%, peak 100-200 ms after key up %.8f\n",peak(tail,48*block+201+4800,4800));
    auto p4=scenario(.5,-1,-1,false,"out/p4.b64");
    assert(peak(p4,0,4800)>.25f && p4==scenario(.5,-1,-1,false,"out/p1.b64"));
    printf("Host-synced P4 equals P1 control, first 100 ms peak %.8f\n",peak(p4,0,4800));
    v3_cpp_obj_unref(fac);
    ((bool(*)())dlsym(lib,"bundleExit"))();
}
