#include "drums.h"
#include "app/deep303_engine.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace deep303;
int main(){
    pulse::Page pg{};pulse::Beat sample{};
    assert(pg.get(sample)&&!sample.fresh(10));
    drum::Synth master;drum::State ui;ui.play=true;master.update(ui);
    Deep303Engine bass;bass.prepare(44100);
    float lr[512],l[256],r[256];
    int edges=0,maxDiff=0;
    for(int block=0;block<20000;block++){
        if(block==2020)ui.bpm=98;
        if(block==4000)ui.bpm=173;
        if(block==6100)ui.swing=.34;
        if(block==9900)ui.play=false;
        if(block==10000)ui.play=true;
        if(block==15000){ui.bpm=124;ui.swing=0;}
        master.update(ui);
        double t=10.+block*256./44100;
        pg.send(master.beat(t));
        assert(pg.get(sample)&&sample.fresh(t));
        bass.syncAudio(true,sample.run,sample.at(t),sample.bpm,sample.swing);
        for(int i=0;i<256;i++){
            int prev=master.current;
            master.render(lr,1);bass.renderBlock(l,r,1);
            assert(std::isfinite(lr[0])&&std::isfinite(l[0]));
            if(master.current!=prev){++edges;maxDiff+=bass.currentStep()!=size_t(master.current);}
            if(master.current>=0&&master.current!=int(bass.currentStep()))maxDiff++;
        }
    }
    printf("Steps %d, mismatched frames incl. edges %d\n",edges,maxDiff);
    assert(edges>900&&maxDiff<edges/3);
    assert(!sample.fresh(sample.time+.4));
    bass.syncAudio(false,0,0,124,0);
    for(int i=0;i<11;i++){
        drum::Synth x;drum::State v;v.pat={};v.play=true;v.pat.hits[i]=1;x.update(v);x.phase=0;
        double power=0;
        for(int f=0;f<16;f++){x.render(lr,256);for(auto a:lr)power+=a*a;}
        assert(power>1.e-6);
    }
    puts("11 voices, disconnect and stale clock checks passed");
}
