#include "pulse.h"
#include "app/deep303_engine.h"
#include <cassert>
#include <cstdio>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
using namespace deep303;
int main(){
 auto page=static_cast<pulse::Page*>(mmap(nullptr,4096,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0));
 assert(page!=MAP_FAILED);
 int ch[2];assert(!pipe(ch));auto pid=fork();assert(pid>=0);
 if(!pid){
    close(ch[1]);char signal;
    for(int i=0;i<15000;i++){
        if(read(ch[0],&signal,1)!=1)_exit(2);
        double t=i*256./44100.;
        page->send({10+t,t*124/15,124,0,7});
    }
    _exit(0);
 }
 close(ch[0]);Deep303Engine b;b.prepare(44100);
 pulse::Estimate estimate;pulse::Beat v{};
 double prev=0,maxErr=0;int count=0;
 for(int i=0;i<15000;i++){
    assert(write(ch[1],"x",1)==1);
    while(!page->get(v)||v.time<=prev){}prev=v.time;
    double t=10.+i*256./44100.*1.0001+.002;
    double measured=t+.002*std::sin(i*.44);
    auto start=estimate.stamp(measured,256);
    assert(v.fresh(start));
    b.syncAudio(true,v.run,v.at(start),v.bpm,v.swing);
    for(int j=0;j<256;j++){
        float l,r;b.renderBlock(&l,&r,1);EngineEvent e;
        while(b.pollEvent(e))if(e.type==EngineEventType::StepFired){
            assert(e.index==unsigned(count%16));
            double ideal=10+count*15./124;
            if(count>0)maxErr=std::max(maxErr,std::abs(t+j/44100.-ideal));
            ++count;
        }
    }
 }
 int status;waitpid(pid,&status,0);assert(status==0);
 printf("Linux shared-page simulation, %d triggers, max post-join error %.3f ms\n",count,maxErr*1000);
 assert(maxErr<.003&&count>700);
}
