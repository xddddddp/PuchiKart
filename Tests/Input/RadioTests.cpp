#include "../../Source/PuchiKart/PKRadio.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
int main(){
    FPKRadio fm;
    auto a=fm.Tune(0,0.,219);assert(a.Track==0&&a.Channel==0&&!a.RandomOffset&&a.Announce);
    auto b=fm.Tune(1,10.,7);assert(b.Channel==1&&b.Announce&&b.RandomOffset);
    auto c=fm.Tune(1,18.,0);assert(c.Channel==2&&c.Announce);
    auto d=fm.Tune(-1,19.,7);assert(d.Channel==1&&!d.Announce&&d.Track!=b.Track);
    auto e=fm.Tune(-1,51.99,10);assert(e.Channel==0&&!e.Announce&&e.Track!=0);
    assert(!fm.Tune(1,55.,2).Announce);
    assert(fm.Tune(-1,56.,9).Announce);
    assert(fm.Tune(1,60.,9).Announce);
    assert(!fm.Tune(0,180.,9).Announce);
    assert(fm.Tune(1,181.,2).Announce);
    assert(fm.Tune(1,182.,2).Channel==3);
    assert(!fm.Tune(-1,210.,5).Announce);
    unsigned reached=0;
    int previous[3]={-1,-1,-1};
    for(unsigned i=0;i<10000;++i){
        auto p=fm.Tune(1,300.+i,(i*2654435761u)>>12);
        if(p.Channel==3)continue;
        assert(p.Track>=0 && p.Track<(p.Channel==0?6:5) && p.Track!=previous[p.Channel]);
        if(p.Channel==2)reached|=1u<<p.Track;
        previous[p.Channel]=p.Track;
    }
    assert(reached==31);
    std::puts("PASS all five GordilcarFM tracks, default song, no repeats, 42 s from departure, independent idents, off and auto-advance");
}
