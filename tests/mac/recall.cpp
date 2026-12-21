#include <cmath>
#include <cassert>
#include <unistd.h>
#include <cstdio>
#include <algorithm>
#include "src/DistrhoPluginInternal.hpp"
#include "ProbePlugin.hpp"
#include "FactoryData.h"
#include "extra/Base64.hpp"
using namespace DISTRHO;
using namespace probe;
struct Test {
 PluginExporter w {nullptr,nullptr,nullptr,nullptr};
 ProbePlugin* p = static_cast<ProbePlugin*>(w.getInstancePointer());
 float run(const char* name) {
  TimePosition tp{}; tp.playing = true; tp.bbt.valid=true; tp.bbt.beatsPerMinute=120; tp.bbt.beatsPerBar=4;tp.bbt.beatType=4;tp.bbt.ticksPerBeat=1920;tp.bbt.bar=1;tp.bbt.beat=1;
  w.setTimePosition(tp);float l[512],r[512],*out[]={l,r};
  w.run(nullptr,out,512,nullptr,0);float peak=0;
  for(auto ch:out)for(int i=0;i<512;i++)assert(std::isfinite(ch[i]) && std::abs(ch[i])<=1.f);
  for (float v:l)peak=std::max(peak,std::abs(v));
  SeqStatus st=p->uiSeqStatus();
  printf("%s: doc=P%d / STEP%d, engine=P%d / STEP%d, armed=%d playing=%d, peak=%.8f\n",name,p->uiSeqDoc().pattern+1,p->uiSeqDoc().songStep,st.pattern+1,st.songStep,st.mode,st.running,peak);
  return peak;
 }
};
int main(){
 d_nextBufferSize=512; d_nextSampleRate=44100;
 Test a,b;
 SeqDoc d;d.pattern=3;d.songStep=5;d.song.sync=1;
 d.song.tracks[0].type=1;d.names[0]=seq::builtinSampleName(64);d.samples[0]=builtinSampleFor(d.names[0]);
 d.song.patterns[3].tracks[0].steps[0].note=1;
 a.p->uiSeqCommand(kSeqCmdPattern,3);
 a.p->uiSeqCommand(kSeqCmdSongStep,5);
 a.p->uiSeqSet(d);
 a.p->uiSeqCommand(kSeqCmdPlay,1);
 float original=a.run("Original");assert(original>.25f);
 auto state=a.w.getStateValue("sequence"); b.w.setState("sequence",state.buffer());
 { FILE* f=fopen("out/p4.b64","wb"); fputs(state.buffer(),f); fclose(f); }
 { SeqDoc x=d; x.armed=1; x.pattern=0; x.song.patterns[0]=x.song.patterns[3]; x.song.clearPattern(3); auto bytes=x.serialize(); FILE* f=fopen("out/p1.b64","wb"); fputs(String::asBase64(bytes.data(),bytes.size()).buffer(),f); fclose(f); }
 auto rec=b.w.getStateValue("sequence");
 printf("Saved arming=%d, after immediate resave arming=%d\n",d_getChunkFromBase64String(state.buffer()).back(),d_getChunkFromBase64String(rec.buffer()).back());
 assert(d_getChunkFromBase64String(rec.buffer()).back()==1);
 assert(b.run("Recalled")==original);
 assert(b.p->uiSeqStatus().pattern==3 && b.p->uiSeqStatus().songStep==5);
 for(int pat:{0,3,15})for(int armed:{0,1}){
  SeqDoc x=d;x.pattern=pat;x.armed=armed;x.song.patterns[pat]=x.song.patterns[3];
  const auto buf=x.serialize();Test target;
  target.w.setState("sequence",String::asBase64(buf.data(),buf.size()).buffer());
  assert(target.run("Pattern recall")==(armed?original:0.f));
  const auto st=target.p->uiSeqStatus();
  assert(st.pattern==pat && st.songStep==5 && st.mode==armed);
 }
 // Exercise the final output guard with 17 simultaneous tracks, with and without engine clipping.
 for(bool clip:{true,false}){
  Test mix;
  EngineSettings prefs;prefs.outputClip=clip;prefs.dcBlock=false;mix.p->uiSetGlobalPrefs(prefs);
  SeqDoc hot;hot.song.sync=1;
  for(int i=0;i<seq::kTracks;i++) {
   hot.song.tracks[i].type=1;hot.samples[i]=d.samples[0];
   hot.song.patterns[0].tracks[i].steps[0].note=1;
  }
  mix.p->uiSeqSet(hot);mix.p->uiSeqCommand(kSeqCmdPlay,1);
  assert(mix.run(clip?"17-track clip on":"17-track clip off")==(clip?.99f:1.f));
 }
 float value=b.w.getParameterValue(61);
 for(float bad:{NAN,INFINITY,-INFINITY}) {b.w.setParameterValue(61,bad);assert(b.w.getParameterValue(61)==value);}
 b.w.setState("sequence","broken");printf("After invalid state: empty=%d\n", b.p->uiSeqDoc().empty());
 assert(!b.p->uiSeqDoc().empty() && b.p->uiSeqDoc().pattern==3);
 // Additive editor pending vs newer patch
 {
 Test c,e;
 Patch p;
 p[F::VCO1_WAVE]=6;
 p[F::VCO1_LEVEL]=999;
 p[F::VCO2_LEVEL]=0;
 p[F::VCO3_LEVEL]=0;
 Patch old=p;old.setMwaH(F::MWA_VCO1,0,0,0);old.setMwaH(F::MWA_VCO1,1,0,0);
 c.p->uiSetMwaBlock(F::MWA_VCO1,old.v+F::MWA_VCO1);
 float after=0;
 for(Test* t:{&c,&e}){
  t->p->uiLoadPatch(p);
  t->p->uiSendMidi(0x90,60,110);
  printf("harmonic=%.3f, ",t->p->currentPatch().mwaH(F::MWA_VCO1,0,0));
  float peak=t->run(t==&c?"After edit":"Clean recall");
  if(t==&c)after=peak;else assert(peak>0 && peak==after);
 }
 assert(c.w.getStateValue("patch")==e.w.getStateValue("patch"));
 printf("Equal PSF=%d\n",c.w.getStateValue("patch")==e.w.getStateValue("patch"));
 }
 int fails=0;
 for(int i=0;i<factorySoundCount();i++){
  auto it=factorySound(i); Patch p,q;
  if(!p.loadPSF(it.data,it.size,nullptr)){printf("failed load %s\n",it.name);fails++;continue;}
  auto data=p.savePSF();
  if(!q.loadPSF(data.data(),data.size(),nullptr)||memcmp(p.v,q.v,sizeof(p.v))){printf("unequal roundtrip %s\n",it.name);fails++;continue;}
 }
 printf("Factory PSF load-save-load checks %d failures from %d\n",fails,factorySoundCount());
 assert(!fails);
 for(int i=0;i<factoryMorphCount();i++){
  auto it=factoryMorph(i);Patch p,q;
  if(!Patch::loadPMF(it.data,it.size,p.v+F::MWA_VCO1)){printf("failed load %s\n",it.name);fails++;continue;}
  auto data=Patch::savePMF(p.v+F::MWA_VCO1);
  if(!Patch::loadPMF(data.data(),data.size(),q.v+F::MWA_VCO1)||memcmp(p.v,q.v,sizeof(p.v))){printf("unequal roundtrip %s\n",it.name);fails++;continue;}
 }
 printf("Factory PMF load-save-load checks %d failures from %d\n",fails,factoryMorphCount());
 assert(!fails);
 for(int i=0;i<seq::builtinSampleCount();i++){
  auto n=seq::builtinSampleName(i);
  auto smp=builtinSampleFor(n);
  if(!smp||!smp->frames||seq::findBuiltinSample(n)!=i){printf("bad WAV %s\n",n);fails++;continue;}
  for(auto v:smp->data)if(!std::isfinite(v)){printf("nonfinite %s\n",n);fails++;break;}
 }
 printf("WAV decode, lookup and finite checks %d failures from %d\n",fails,seq::builtinSampleCount());
 assert(!fails);int unresolved=0;
 for(int i=0;i<demoSongCount();i++){
  const uint8_t* p=nullptr;size_t sz=0; SeqDoc a,b;
  if(!demoSongData(i,p,sz)||!seq::loadPSQ(p,sz,a.song,a.names,nullptr)){printf("bad PSQ %s\n",demoSongName(i));fails++;continue;}
  for (int j=0;j<seq::kTracks;j++){
   if(a.song.tracks[j].type==0) continue;
   Patch preset;
   bool ok=a.song.tracks[j].type==1 ? builtinSampleFor(a.names[j])!=nullptr : factorySoundFor(a.names[j],preset);
   if(!ok){printf("unresolved %s:%d [%s]\n",demoSongName(i),j+1,a.names[j].c_str());unresolved++;}
  }
  auto data=seq::savePSQ(a.song,a.names);
  if(!seq::loadPSQ(data.data(),data.size(),b.song,b.names,nullptr)||seq::savePSQ(b.song,b.names)!=data){printf("unequal PSQ roundtrip %s\n",demoSongName(i));fails++;continue;}
 }
 printf("Demo PSQ load-save-load %d failures from %d, unresolved instruments %d\n",fails,demoSongCount(),unresolved);
 assert(!fails && !unresolved);
 printf("Probe custom sample matching: /Samples/My own/Snare Drum 1.wav matches builtin index %d\n",seq::findBuiltinSample("/Samples/My own/Snare Drum 1.wav"));
 // Check linked WAV recovery after a missing reference
 {
 SeqDoc source,missing,restored,recovered;
 const uint8_t* raw=nullptr;size_t sz=0;seq::builtinSampleData(64,raw,sz);
 auto wav=std::make_shared<std::vector<uint8_t>>(raw,raw+sz);wav->resize(49u<<20);
 auto smp=std::make_shared<seq::Sample>();
 if (!seq::decodeWav(wav->data(),wav->size(),*smp,nullptr))return 2;
 source.song.tracks[0].type=1;
 char directory[]="out/links.XXXXXX";assert(mkdtemp(directory));
 source.samples[0]=smp;source.sampleFiles[0]=wav;source.names[0]=source.samplePaths[0]=std::string(directory)+"/Hand Clap.wav";
 auto state=source.serialize();std::string err;
 bool ok=missing.deserialize(state.data(),state.size(),&err);
 printf("WAV absent: restore returned %d, error='%s' track name '%s', external path '%s' decoded=%d\n",ok,err.c_str(),missing.names[0].c_str(),missing.samplePaths[0].c_str(),(bool)missing.samples[0]);
 auto saved=missing.serialize();
 assert(ok && !missing.samples[0] && missing.samplePaths[0]==source.samplePaths[0]);
 assert(writeFileReplace(source.names[0],*wav,false));
 assert(!writeFileReplace(source.names[0],{1,2,3},false));
 restored.deserialize(saved.data(),saved.size(),&err);
 recovered.deserialize(state.data(),state.size(),&err);
 assert(recovered.samples[0] && restored.samples[0] && restored.samples[0]->data==smp->data);
 assert(unlink(source.names[0].c_str())==0 && rmdir(directory)==0);
 printf("WAV back: original state decoded=%d, resaved state decoded=%d\n",(bool)recovered.samples[0],(bool)restored.samples[0]);
 }
 {
 SeqDoc x=d,y;x.sampleNames[0]=x.names[0];x.names[0]="Other.psf";x.song.tracks[0].type=2;
 auto bytes=x.serialize();assert(y.deserialize(bytes.data(),bytes.size(),nullptr));
 assert(y.samples[0] && y.samples[0]->data==d.samples[0]->data && y.names[0]==x.names[0]);
 }
 int changed=0,invalid=0;
 for(int i=0;i<factorySoundCount();i++){
  auto it=factorySound(i);Patch p;p.loadPSF(it.data,it.size,nullptr);
  a.w.loadProgram(i+1);auto q=a.p->currentPatch();
  if(memcmp(p.v,q.v,sizeof(p.v))){
   changed++;
   for(int j=0;j<F::NUM;j++)if(p.v[j]!=q.v[j]){assert(j==77 && p.v[j]==0 && q.v[j]==1);printf("factory mismatch %s: %d %d→%d\n",it.name,j,p.v[j],q.v[j]);}
  }
  for(int j=0;j<kParamCount;j++){
   auto v=a.w.getParameterValue(j);auto pi=paramInfo(j);
   if(v<pi.minimum||v>pi.maximum){invalid++;printf("out of range factory %s %s %f outside %d..%d\n",it.name,pi.name,v,pi.minimum,pi.maximum);}
  }
 }
 assert(changed==2 && !invalid);
 printf("Factory plugin vs PSF %d differ, %d out-of-range parameters\n",changed,invalid);
}
