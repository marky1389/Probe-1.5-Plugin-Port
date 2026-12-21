// Included by vst3.cpp after initializing the test host. Use the built VST3, including its controller.
static std::string asciitext(const int16_t* s) {
    std::string x; while(*s) x+=(char)*s++; return x;
}
static std::string state;
static size_t cursor;
static v3_bstream_cpp stream{};
static auto bs=(v3_bstream*)&stream;
struct Instrument {
    v3_component** c=nullptr;
    v3_audio_processor** p=nullptr;
    v3_edit_controller** ctrl=nullptr;
    v3_audio_bus_buffers bus{};
    v3_process_data data{};
    float l[512]{},r[512]{},*channels[2]={l,r};
    v3_param_id start=0;
    Instrument() {
        assert(!v3_cpp_obj(fac)->create_instance(fac,info.class_id,v3_component_iid,(void**)&c));
        assert(!v3_cpp_obj_initialize(c,nullptr));
        assert(!v3_cpp_obj_query_interface(c,v3_audio_processor_iid,&p));
        assert(!v3_cpp_obj_query_interface(c,v3_edit_controller_iid,&ctrl));
        v3_midi_mapping** mapping=nullptr;
        assert(!v3_cpp_obj_query_interface(c,v3_midi_mapping_iid,&mapping));
        assert(!v3_cpp_obj(mapping)->get_midi_controller_assignment(mapping,0,0,0,&start));
        start+=130*16;v3_cpp_obj_unref(mapping);
        v3_process_setup setup{V3_REALTIME,V3_SAMPLE_32,512,48000};
        assert(!v3_cpp_obj(p)->setup_processing(p,&setup));
        assert(!v3_cpp_obj(c)->activate_bus(c,V3_AUDIO,V3_OUTPUT,0,1));
        assert(!v3_cpp_obj(c)->activate_bus(c,V3_EVENT,V3_INPUT,0,1));
        assert(!v3_cpp_obj(c)->set_active(c,1));
        assert(!v3_cpp_obj(p)->set_processing(p,1));
        bus.num_channels=2; bus.channel_buffers_32=channels;
        data.outputs=&bus; data.num_output_buses=1;data.output_params=&op;data.input_events=&ep;
    }
    void run(int n, int param=-1, double normalized=0, int at=0){
        data.nframes=n;
        data.input_params=param<0?nullptr:&pp;
        id=start+param;value=normalized;offset=at;
        assert(!v3_cpp_obj(p)->process(p,&data));
        events.clear();
        for(int i=0;i<n;i++)assert(std::isfinite(l[i])&&std::isfinite(r[i])&&std::abs(l[i])<=1.f&&std::abs(r[i])<=1.f);
    }
    void save(){
        state.clear();
        assert(!v3_cpp_obj(c)->get_state(c,&bs));
    }
    void restore(){
        cursor=0;
        assert(!v3_cpp_obj(c)->set_state(c,&bs));
    }
    ~Instrument(){
        v3_cpp_obj(p)->set_processing(p,0);v3_cpp_obj(c)->set_active(c,0);
        v3_cpp_obj_unref(ctrl);v3_cpp_obj_unref(p);
        v3_cpp_obj_terminate(c);v3_cpp_obj_unref(c);
    }
};
static int readSetting(const std::string& key) {
    auto found=state.find(key+'\0');assert(found!=std::string::npos);
    return std::stoi(state.substr(found+key.size()+1));
}
static void note(int when=0){
    v3_event ev{};ev.type=V3_EVENT_NOTE_ON;ev.note_on.pitch=60;
    ev.note_on.velocity=.75;ev.note_on.note_id=-1;ev.sample_offset=when;events.push_back(ev);
}
static void vst3effects(){
    stream.stream.write=[](void*,void* b,int n,int* wrote){
        *wrote=std::min(n,127);state.append((char*)b,*wrote);return 0;
    };
    stream.stream.read=[](void*,void* b,int n,int* got){
        *got=std::min({n,113,int(state.size()-cursor)});
        std::memcpy(b,state.data()+cursor,*got);cursor+=*got;return 0;
    };
    struct Axis{const char* key;int low,high;};
    const Axis settings[]={{"delay_type",0,4},{"delay_time",1,999},{"delay_level",0,100},
      {"delay_mod_level",0,100},{"delay_mod_freq",1,999},{"reverb_on",0,1},{"reverb_time",1,500},
      {"reverb_level",0,100},{"dist_type",0,2},{"dist_pos",-20,20},{"dist_neg",-20,20}};
    Instrument a,b;
    auto api=v3_cpp_obj(a.ctrl);
    int total=0,failures=0;
    for(int j=0;j<11;j++){
        const Axis& axis=settings[j];
        auto pid=a.start+60+j;
        v3_param_info meta{};
        assert(!api->get_parameter_info(a.ctrl,pid,&meta));
        assert(meta.step_count==axis.high-axis.low && meta.param_id==pid && (meta.flags&V3_PARAM_CAN_AUTOMATE));
        int errors=0;
        for(int v=axis.low;v<=axis.high;v++){
            double norm=api->plain_parameter_to_normalised(a.ctrl,pid,v), parsed=-1;
            v3_str_128 text{};
            assert(!api->get_parameter_string_for_value(a.ctrl,pid,norm,text));
            bool ok=!api->get_parameter_value_for_string(a.ctrl,pid,text,&parsed) && std::abs(parsed-norm)<1e-6;
            ok=ok && api->normalised_parameter_to_plain(a.ctrl,pid,norm)==v;
            a.run(64,j+60,norm);a.save();
            ok=ok && readSetting(axis.key)==v;
            b.restore();b.run(64);b.save();
            ok=ok && readSetting(axis.key)==v;
            if(!ok)errors++;
            total++;
        }
        printf("VST3 %d %-20s [%d,%d] %d round trips, %d errors, unit '%s'\n",
                j+60,axis.key,axis.low,axis.high,axis.high-axis.low+1,errors,asciitext(meta.units).c_str());
        failures+=errors;
    }
    printf("VST3 FX total %d integer automation/text/state checks, %d errors (two instances, 127-byte writes, 113-byte reads)\n",total,failures);
    assert(!failures && total==2893);
    a.save();
    const auto saved=state;
    for(auto cut:{size_t(1),saved.size()/2,saved.size()-2}){
        state=saved.substr(0,cut);
        cursor=0;
        assert(v3_cpp_obj(a.c)->set_state(a.c,&bs)!=0);
        a.save();assert(state==saved);
    }
    for(int d=0;d<5;d++)for(int r=0;r<2;r++)for(int s=0;s<3;s++){
        Instrument hot;
        double settings[]={d/4.,1.,1.,1.,1.,double(r),1.,1.,s/2.,1.,0.};
        for(int j=0;j<11;j++)hot.run(64,60+j,settings[j]);
        for(int pitch=36;pitch<84;pitch+=4){note();events.back().note_on.pitch=pitch;events.back().note_on.velocity=1;}
        for(int n=0;n<110;n++)hot.run(512);
    }
    printf("30 VST3 effect combinations with stacked notes and maximum feedback passed\n");
    for(int type:{2,4})for(int first:{1,32,64,127,128,256,512}){
        Instrument dry,wet;
        for(Instrument* i:{&dry,&wet}){
            i->run(256,61,249./998.); // nominal value 250
            i->run(first,60,i==&dry?0:type/4.);
            note();i->run(256);
        }
        int onset=-1,echo=-1;
        for(int k=0;k<216;k++){
            if(k){dry.run(256);wet.run(256);}
            for(int i=0;i<256;i++){
                if(onset<0 && dry.l[i]!=0)onset=k*256+i;
                if(echo<0 && dry.l[i]!=wet.l[i])echo=k*256+i;
            }
        }
        assert(onset>=0 && std::abs(echo-onset-(first==1?53000.:(type==2?12000.:1200.)*(first-1)/first))<=1);
        printf("VST3 type=%d Time=250 activation segment=%d first wet difference minus dry onset=%d frames (%.6f ms)\n",
           type,first,echo-onset,(echo-onset)/48.);
    }
    for(int typ:{1,2,3,4})for(int when:{0,1,2,4,16,64,128,255}) {
        Instrument dry,wet;
        for(Instrument* i:{&dry,&wet}){
            i->run(256,61,249./998.);
            note(when); i->run(256,60,i==&dry?0:typ/4.);
        }
        int onset=-1,echo=-1;
        for(int k=0;k<216;k++){
            if(k){dry.run(256);wet.run(256);}
            for(int i=0;i<256;i++){
                if(onset<0 && dry.l[i]!=0)onset=k*256+i;
                if(echo<0 && dry.l[i]!=wet.l[i])echo=k*256+i;
            }
        }
        int segment=when ? when : 256;
        assert(onset>=0 && std::abs(echo-onset-(segment==1?53000.:(typ<=2?12000.:1200.)*(segment-1)/segment))<=1);
        printf("VST3 type %d, TIME=250, 256-frame host, note offset %d on enable: dry onset %d, first difference %d, lag %d samples\n",typ,when,onset,echo,echo-onset);
    }
    // Three 2-second VST3 examples, with identical note lengths and offsets of 0, 1 and 2 samples.
    std::ofstream demo("out/renders/delay-offsets.f32",std::ios::binary);
    for(int when:{0,1,2}) {
        Instrument dry,wet;
        for(Instrument* i:{&dry,&wet}) {
            i->run(256,61,249./998.);
            note(when); i->run(256,60,i==&dry?0:.5);
        }
        int onset=-1,echo=-1;
        for(int k=0;k<375;k++){
            if(k)for(Instrument* i:{&dry,&wet}) {
                if(k==10){
                    v3_event e{};e.type=V3_EVENT_NOTE_OFF;e.note_off.pitch=60;
                    e.note_off.note_id=-1;e.sample_offset=when;events.push_back(e);
                }
                i->run(256);
            }
            for(int i=0;i<256;i++){
                if(onset<0 && dry.l[i]!=0)onset=k*256+i;
                if(echo<0 && dry.l[i]!=wet.l[i])echo=k*256+i;
                const float lr[2]={wet.l[i],wet.r[i]};
                demo.write(reinterpret_cast<const char*>(lr),sizeof(lr));
            }
        }
        printf("Listen at %d s, note offset %d, lag %d samples (%.6f ms)\n",2*when,when,echo-onset,(echo-onset)/48.);
    }
    demo.close(); assert(demo.good());
    // Distortion enabled partway into a block. Compare the change with a dry control.
    for(int time:{0,64,128,255}){
        Instrument dry,wet;
        for(Instrument* i:{&dry,&wet}){
            i->run(256,69,1.);i->run(256,70,1.);note();i->run(256);
        }
        int first=-1;
        for(int k=0;k<2;k++){
            dry.run(256);wet.run(256,k==0?68:-1,.5,time);
            for(int i=0;i<256;i++)if(first<0 && dry.l[i]!=wet.l[i])first=k*256+i;
        }
        assert(first==(time==0?0:256));
        printf("VST3 distortion enable requested frame=%d first changed frame=%d\n",time,first);
    }
}
