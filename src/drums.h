#pragma once
#include "pulse.h"
#include "voices/voice_factory.hpp"
#include <array>
namespace drum {
struct Pattern {unsigned hits[11]{},acc[11]{};};
inline Pattern preset(int b){
    Pattern p;
    p.hits[0]=0x1111;p.acc[0]=1;p.hits[7]=0x3333;p.hits[8]=0x4444;p.hits[6]=0x1010;p.hits[9]=1;
    if(b==1){p.hits[0]=0x0949;p.hits[1]=0x1010;p.hits[7]=0x5555;p.hits[8]=0x4000;}
    if(b==2){p.hits[5]=0x4242;p.hits[10]=0x1111;p.hits[6]=0;p.hits[1]=0x1010;}
    if(b==3){p.hits[2]=0x8400;p.hits[3]=0x2000;p.hits[4]=0x800;p.hits[7]=0xffff;p.hits[8]=0;}
    return p;
}
struct Channel {double param[6]{.75,.5,.5,.5,.35,.5};bool mute=false,solo=false;};
struct State {
    Channel ch[11];Pattern pat=preset(0);
    bool play=false;double bpm=124,swing=0,volume=.72;
    int repeat=-1;unsigned fill=0;
};
struct Synth {
    using Id=impact::voices::VoiceId;
    impact::voices::VoiceFactory factory,defaults;
    State state;
    bool initialized=false;
    double phase=0;
    long long next=0;
    int current=-1;
    uint64_t run=0,sequence=0;
    unsigned fill=0;
    int remain=0;
    bool anySolo=false;
    double gains[11][2]{};
    Synth(){
        for(int i=0;i<11;i++)factory.withVoice(Id(i),[&](auto& v){
            if constexpr(requires{v.prepare(44100.,1u);})v.prepare(44100.,1357+i);
            else if constexpr(requires{v.prepare(44100.);})v.prepare(44100.);
            else v.setSampleRate(44100.);
        });
    }
    void hit(int i,double velocity){
        if(i==7)factory.withVoice(Id(8),[](auto& v){
            if constexpr(requires{v.receiveChoke(impact::voices::ChokeGroup::HiHat);})
                v.receiveChoke(impact::voices::ChokeGroup::HiHat);
        });
        factory.withVoice(Id(i),[&](auto& v){v.trigger(velocity);});
    }
    void update(const State& s){
        if(state.play!=s.play){
            phase=s.play?-s.bpm*.075/15.:0;next=0;current=-1;
            run=s.play?++sequence:0;remain=0;
            for(int i=0;i<11;i++)factory.withVoice(Id(i),[](auto& v){v.reset();});
        }
        if(s.fill!=fill){fill=s.fill;remain=4;}
        anySolo=false;
        for(int i=0;i<11;i++)anySolo|=s.ch[i].solo;
        for(int i=0;i<11;i++){
            auto p=s.ch[i].param;
            double level=(s.ch[i].mute||(anySolo&&!s.ch[i].solo))?0:std::pow(10.,(p[0]*32-24)/20.);
            gains[i][0]=level*std::min(1.,2-2*p[5]);gains[i][1]=level*std::min(1.,2*p[5]);
            if(initialized&&std::equal(p,p+6,state.ch[i].param))continue;
            factory.withVoice(Id(i),[&](auto& v){
                using V=std::remove_reference_t<decltype(v)>;
                defaults.withVoice(Id(i),[&](auto& base){
                    if constexpr(std::is_same_v<V,std::remove_reference_t<decltype(base)>>){
                        auto a=base.params();double ratio=std::exp2(2*p[1]-1);
                        if constexpr(requires{a.tuningHz;})a.tuningHz*=ratio;
                        else if constexpr(requires{a.tune;})a.tune*=ratio;
                        else a.spread=p[1];
                        if constexpr(requires{a.decayMs;})a.decayMs*=std::exp2(4*p[2]-2);
                        else a.decay*=std::exp2(4*p[2]-2);
                        a.tone=p[3];a.drive=p[4];v.setParams(a);
                    }
                });
            });
        }
        state=s;initialized=true;
    }
    pulse::Beat beat(double time)const{return {time,phase,state.bpm,state.swing,run};}
    void render(float* out,int n){
        for(int f=0;f<n;f++){
            if(state.play){
                if(phase+1e-10>=next+(next%2?state.swing/3.:0)){
                    current=next++%16;
                    unsigned m=1u<<current;
                    for(int i=10;i>=0;i--)if((state.pat.hits[i]&m)||state.repeat==i||(remain&&i==1))
                        hit(i,state.pat.acc[i]&m?1.:.72);
                    if(remain)--remain;
                }
                phase+=state.bpm/(15.*44100.);
            }
            double l=0,r=0;
            for(int i=0;i<11;i++)factory.withVoice(Id(i),[&](auto& v){
                if(!v.isActive())return;
                double z;
                if constexpr(requires{v.processSample();})z=v.processSample();
                else {float a=0,b=0;v.render(&a,&b,1);z=(a+b)*.5;}
                l+=z*gains[i][0];r+=z*gains[i][1];
            });
            *out++=float(std::tanh(l*state.volume));*out++=float(std::tanh(r*state.volume));
        }
    }
};
}
