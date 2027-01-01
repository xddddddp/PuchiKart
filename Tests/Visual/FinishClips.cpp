// Exercise the same playlist, frame selection and impact blending as the UE mesh.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../../Source/PuchiKart/FinishDance.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace pk::celebration;
    constexpr int sizes[]={254,194,155,195}, base[]={254,0,0,0};
    constexpr int begin[]={1,273,467,622};
    int finishes=0,samples=0;
    for(unsigned seed=0;seed<256;++seed)for(int map=0;map<12;++map) {
        int previous=-1;
        int count[4]={};
        for(int pos=1;pos<=8;++pos) {
            const auto p=Choose(seed,map,pos,8-pos,(6*pos+5)%23);
            const auto peer=Choose(seed,map,pos,8-pos,(6*pos+5)%23);
            assert(p.routine==peer.routine && p.startTime==peer.startTime);
            assert(p.routine>=0&&p.routine<4&&p.routine!=previous);
            assert(pos<=4?p.startTime==0.:p.startTime>=.5);
            previous=p.routine;
            ++count[p.routine];
            ++finishes;
            if(seed>7)continue;
            for(int tick=0;tick<1800;++tick) {
                const double t=tick/60.;
                const double impact=(tick%101)/100.;
                auto pose=At(t,p,sizes,24,impact);
                const int start=begin[p.routine],end=start+sizes[p.routine];
                if(t<.20)assert(pose.first==0);
                else assert(pose.first>=start&&pose.first<end);
                assert(pose.second>=start&&pose.second<end);
                assert(pose.between>=0.f&&pose.between<=1.f);
                assert(pose.hitFirst>=255&&pose.hitFirst<=272);
                assert(pose.hitSecond>=255&&pose.hitSecond<=272);
                assert(pose.hitWeight>=0.f&&pose.hitWeight<=1.f);
                if(impact==0.||impact==1.)assert(pose.hitWeight==0.f);
                if(impact>=.13&&impact<=.79)assert(pose.hitWeight==1.f);
                const auto fallback=At(t,p,base,24,impact);
                assert(fallback.first>=0&&fallback.first<255&&fallback.second>0&&fallback.second<255);
                ++samples;
            }
        }
        for(auto n:count)assert(n==2);
    }
    std::printf("PASS %d finishers and %d samples: paired clients, 4 routines per group, hit blend, recovery, loops and fallback.\n",finishes,samples);
}
