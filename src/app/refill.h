#pragma once
#include <algorithm>
#include <cstdint>
namespace deep303 {
struct Refill {
    unsigned frames;
    double queued;
};
inline Refill refill(unsigned capacity,unsigned padding){
    return {capacity-std::min(capacity,padding),padding/44100.};
}
struct StreamMeter {
    double since=0;
    uint64_t origin=0,total=0;
    int update(unsigned frames,unsigned padding,double t){
        auto played=total-std::min<uint64_t>(total,padding);
        total+=frames;
        if(since==0){since=t;origin=played;return 0;}
        if(t-since<3.)return 0;
        int result=int((played-origin)/(t-since)+.5);
        since=t;origin=played;return result;
    }
};
}
