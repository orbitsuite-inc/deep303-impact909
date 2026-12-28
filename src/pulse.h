#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <bit>
#ifdef _WIN32
#include <windows.h>
#endif
namespace pulse {
constexpr double rate=44100.;
struct Beat {
    double time=0,phase=0,bpm=124,swing=0;
    uint64_t run=0;
    double at(double t)const{return phase+(t-time)*bpm/15.;}
    bool fresh(double t)const{return time>0 && t-time<.35 && t-time>-.08 && bpm>=20 && bpm<=300 && swing>=0 && swing<=.5 && std::isfinite(phase)&&phase>=-4&&phase<1.e11;}
};
// Filter callback bursts while preserving the actual stream rate.
struct Estimate {
    double next=0;
    double stamp(double t,int n){
        if(!next||std::abs(t-next)>.055)next=t;
        else next+=std::clamp((t-next)*.03,-.0002,.0002);
        double start=next;next+=n/rate;return start;
    }
};
struct Page{
    uint64_t serial,t,p,b,s,r;
    static uint64_t read(uint64_t& x){return std::atomic_ref<uint64_t>(x).load();}
    static void put(uint64_t& x,uint64_t v){std::atomic_ref<uint64_t>(x).store(v);}
    void send(Beat v){
        auto i=read(serial)&~1ULL;put(serial,i+1);
        put(t,std::bit_cast<uint64_t>(v.time));put(p,std::bit_cast<uint64_t>(v.phase));
        put(b,std::bit_cast<uint64_t>(v.bpm));put(s,std::bit_cast<uint64_t>(v.swing));put(r,v.run);
        put(serial,i+2);
    }
    bool get(Beat& v){
        for(int j=0;j<4;j++){
            auto i=read(serial);if(i&1)continue;
            Beat a{std::bit_cast<double>(read(t)),std::bit_cast<double>(read(p)),std::bit_cast<double>(read(b)),std::bit_cast<double>(read(s)),read(r)};
            if(i==read(serial)){v=a;return true;}
        }return false;
    }
};
#ifdef _WIN32
inline double now(){LARGE_INTEGER t,f;QueryPerformanceCounter(&t);QueryPerformanceFrequency(&f);return double(t.QuadPart)/f.QuadPart;}
struct Link {
    HANDLE map=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Page),L"Local\\ImpactDeepClock_v110");
    Page* page=map?static_cast<Page*>(MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(Page))):nullptr;
    bool get(Beat& b){return page&&page->get(b)&&b.fresh(now());}
    ~Link(){if(page)UnmapViewOfFile(page);if(map)CloseHandle(map);}
};
constexpr UINT remote=WM_APP+909;
#endif
}
