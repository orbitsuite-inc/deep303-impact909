#define NOMINMAX
#include "drums.h"
#include <cmath>
#include <cstdio>
#include <vector>
#include <limits>
int main(){
 int checks=0, bad=0;
 auto check=[&](bool ok,const char* what){++checks;if(!ok){++bad;printf("FAIL %s\n",what);}};
 for(int i=0;i<11;++i){
   drum::Synth synth; drum::State s; synth.update(s);
   synth.hit(i,1.0);
   std::vector<float> b(44100*2);
   synth.render(b.data(),44100);
   double peak=0; bool finite=true; for(float x:b){finite &= std::isfinite(x); peak=std::max(peak,std::abs(double(x)));}
   printf("voice %d peak %.8f finite %s\n",i,peak,finite?"yes":"no");
   check(finite,"finite samples");check(peak>1e-6,"nonzero voice");check(peak<=1,"bounded samples");
 }
 for(auto bpm:{60.,124.,300.}){
  drum::Synth s; drum::State state; state.bpm=bpm; state.play=true; state.pat={};s.update(state);
  std::vector<float> frame(2);
  int previous=-1, count=0, last=-1; double maxerr=0;
  for(int i=0;i<44100*8;i++){
    s.render(frame.data(),1);
    if(s.current!=previous&&s.current>=0){
      if(last>=0)maxerr=std::max(maxerr,std::abs((i-last)-44100.*15./bpm));
      last=i;count++;
    } previous=s.current;
  }
  printf("clock %.0f bpm changes %d maxerr %.4f samples\n",bpm,count,maxerr);
  check(count>10,"sequencing advances");check(maxerr<=1.0001,"sample-accurate intervals");
  state.play=false;s.update(state);s.render(frame.data(),1);check(s.current==-1,"stopped transport");
 }
 printf("%d checks, %d failures\n",checks,bad);return bad?1:0;
}

