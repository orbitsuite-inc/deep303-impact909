#include "app/deep303_engine.h"
#include "seq/presets.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace deep303;
int main(){
 for(unsigned bank=0;bank<4;++bank){
  Deep303Engine e;
  e.prepare(44100);
  auto p=builtInPreset(bank).value();
  EngineCommand cmd{EngineCommandType::SetLength};
  cmd.count=p.length();
  assert(e.postCommand(cmd));
  cmd.type=EngineCommandType::SetStep;
  for(auto& s:p.steps()){
   cmd.step={static_cast<uint8_t>(s.note),s.octave,static_cast<int8_t>(s.octaveOffset),static_cast<EngineGate>(s.gate),s.accent,s.slide,0.0};
   assert(e.postCommand(cmd)); ++cmd.index;
  }
  assert(e.postCommand({EngineCommandType::Play}));
  float l[256],r[256]; double power=0;
  for(int block=0;block<345;block++){
   e.renderBlock(l,r,256);
   for(int i=0;i<256;i++){assert(std::isfinite(l[i])&&std::isfinite(r[i]));power+=l[i]*l[i]+r[i]*r[i];}
  }
  printf("A%u stereo RMS %.6f\n",bank+1,sqrt(power/(345*512)));
  assert(power>0.01);
  assert(e.postCommand({EngineCommandType::Stop}));
  e.renderBlock(l,r,256);
  assert(e.postMidiMessage(0x90,48,100));
  e.renderBlock(l,r,256);
  assert(e.postMidiMessage(0x80,48,0));
  e.renderBlock(l,r,256);
  if(!bank)assert(e.exportWav("recovery-test.wav"));
 }
}
