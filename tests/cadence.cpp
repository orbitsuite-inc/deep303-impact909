#include "drums.h"
#include "app/waveout_driver.h"
#include "app/deep303_engine.h"
#include <cassert>
#include <cstdio>
using namespace deep303;
int main(){
    static_assert(WaveOutDriver::kFramesPerBuffer==441);
    for(int mode=0;mode<3;mode++){
        drum::State state;state.bpm=128;state.play=true;
        drum::Synth drum;drum.update(state);
        Deep303Engine bass;bass.prepare(44100);
        StreamMeter m;m.total=1323;
        double reference=10;
        int measured=0,hits=0,bassSteps=0,frames=0,first=-1,last=-1;
        float drums[2],l,r;
        for(int i=0;i<1500;++i){
            unsigned requested=mode==0?256:mode==1?441:std::array<unsigned,5>{220,441,662,882,0}[i%5];
            if(!requested)continue;
            double t=reference+(frames+requested)/(mode==0?25600.:44100.);
            auto j=refill(1323,1323-requested);
            auto hz=m.update(j.frames,1323-requested,t);
            if(hz)measured=hz;
            auto beat=drum.beat(t+j.queued);
            bass.syncAudio(true,beat.run,beat.phase,beat.bpm,beat.swing);
            for(unsigned k=0;k<j.frames;k++){
                auto prev=drum.current;
                drum.render(drums,1);bass.renderBlock(&l,&r,1);
                if(prev!=drum.current&&drum.current%4==0){
                    if(!hits)first=frames;
                    last=frames;hits++;
                }
                EngineEvent ev;
                while(bass.pollEvent(ev))if(ev.type==EngineEventType::StepFired){
                    assert(ev.index==unsigned(bassSteps%16));bassSteps++;
                }
                frames++;
            }
        }
        double actual=60.*measured*(hits-1)/(last-first);
        printf("Mode %d, rate %d frames/s, measured %.3f BPM, %d steps\n",mode,measured,actual,bassSteps);
        assert(std::abs(actual-(mode?128.:74.304))<.01);
        assert(mode==0||bassSteps==128);
    }
}
