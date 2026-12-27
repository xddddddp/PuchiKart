#include "../../Source/PuchiKart/Sim/Race.h"
#include <cstdio>
#include <numeric>

// An exact normalized table exported from the same policy used by a race.
// The prior item is None so these figures describe a first draw.
int main() {
    std::printf("case,rank,lap,sustained_rank,gap_s,stalling");
    for (int k=1;k<pk::ItemCount;++k) std::printf(",%s",pk::ItemName(pk::Item(k)));
    std::puts("");
    for(int rank=1;rank<=8;++rank)for(int lap=1;lap<=3;++lap) {
        const char* titles[]={"peloton","rezagado","caida_reciente","espera_deliberada"};
        for(int scene=0;scene<4;++scene) {
            pk::DrawContext ctx{rank,lap,double(scene==2?1:rank),rank==1?0.:(scene==0?.25:6.),scene==3?1.:0.,pk::Item::None};
            const auto w=pk::ItemWeights(ctx);
            const double total=std::accumulate(w.begin(),w.end(),0.);
            if (!(total>0.))return 1;
            std::printf("%s,%d,%d,%.1f,%.2f,%.1f",titles[scene],rank,lap,ctx.sustainedPlace,ctx.gapSeconds,ctx.stalling);
            for(int k=1;k<pk::ItemCount;++k)std::printf(",%.6f",100.*w[k]/total);
            std::puts("");
        }
    }
}
