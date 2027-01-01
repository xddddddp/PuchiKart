#pragma once

#include <cmath>
#include <cstdint>

namespace pk::celebration {
// The simulation resolves ties by slot and freezes each result. The first four
// finishers all have different dances. Reorder the four for the second group.
// No local clock, local player index or gameplay RNG enters this choice.
struct Choice {
    int routine;
    double startTime;
};

inline Choice Choose(std::uint32_t seed,int course,int place,int seat,int pilot) {
    constexpr int sequence[8]={0,1,2,3,1,3,0,2};
    const int rank=place>0&&place<=8?place-1:0;
    const std::uint32_t key=(seed^(seed>>13))+std::uint32_t(course)*13u;
    const int shift=int(key&3u);
    const int stride=(key&4u)?3:1;
    const int pattern=(shift+sequence[rank]*stride)%4;
    const double phase=rank<4?0.:.5+double((unsigned(seat)*13u+unsigned(pilot)*7u+key)%17u)/24.;
    return {pattern,phase};
}

struct Sample {
    int first,second;
    float between;
    int hitFirst,hitSecond;
    float hitBetween,hitWeight;
};

inline double Curve(double v) {
    return v<=0.?0.:v>=1.?1.:v*v*(3.-2.*v);
}

// Frame zero is the neutral pose. All routines loop within their own range.
// Let the dance clock continue through a knockdown so it blends back in time.
inline Sample At(double time,Choice choice,const int lengths[4],int fps,double strike) {
    const int which=lengths[choice.routine]?choice.routine:0;
    const int hit=1+lengths[0];
    int begin=which==0?1:hit+18;
    for(int i=1;i<which;++i)begin+=lengths[i];
    const double age=time>.20?time-.20:0.;
    const double frame=std::fmod((age+choice.startTime)*fps,double(lengths[which]));
    const int i=int(frame);
    const int first=begin+i;
    const int second=begin+(i+1)%lengths[which];
    const double h=strike<0.?0.:strike>1.?1.:strike;
    const double impact=17.*h;
    const int a=int(impact);
    const float blend=float(Curve(h/.13)*Curve((1.-h)/.21));
    const bool enter=time<.20;
    return {enter?0:first,enter?first:second,float(enter?Curve(time/.20):frame-i),
            hit+a,hit+(a<17?a+1:a),float(impact-a),blend};
}
} // namespace pk::celebration
