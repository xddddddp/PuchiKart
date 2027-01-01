// Build stand-alone with any C++17 compiler. No engine or GLB originals required.
#include "../../Source/PuchiKart/VFX/TrailMotion.h"
#include <cstdlib>
#include <cstdio>
#include <initializer_list>

void Check(bool ok) { if (!ok) { std::puts("FAIL"); std::exit(1); } }

int main() {
    for (int car=0; car<9; ++car)
        Check(pkfx::MeshScale(car) == (car == 7 ? .90 : 1.));
    Check(pkfx::WaterAmount(true,true,0.,40.,0.)==1.);
    Check(pkfx::WaterAmount(true,true,0.,40.,.15)==0.);
    Check(pkfx::WaterAmount(true,true,0.,0.,0.)==0.);
    Check(pkfx::WaterAmount(true,true,.05,40.,0.)==0.);
    Check(pkfx::WaterAmount(true,false,0.,40.,0.)==0.);
    Check(pkfx::WaterAmount(false,true,0.,40.,0.)==0.);
    std::puts("PASS: Bala appearance 90%, spray stops under cover, stationary, hidden or airborne.");

    pkfx::Charge turbo;
    for(int level=1; level<=3; ++level) {
        turbo.Tick(true,level-1.e-6,false,false);
        Check(turbo.stage==level-1 && turbo.jet==0);
        turbo.Tick(true,level,false,false);
        Check(turbo.stage==level && turbo.jet==0);
        for (int frame=0; frame<50; ++frame) {
            turbo.Tick(false,0.,true,false);
            Check(turbo.jet==(level==3 ? 2 : 1));
        }
        turbo.Tick(false,0.,false,false);
        Check(turbo.jet==0);
    }
    turbo.Tick(true,3.,false,false);
    turbo.Tick(false,0.,true,true);
    Check(turbo.jet==0);
    turbo.Tick(true,3.,false,false);
    turbo.Tick(false,0.,false,false);
    Check(turbo.jet==0 && turbo.stage==0);
    std::puts("PASS: red before full charge, violet at level 3, release, interrupt, separate item boosts.");

    int drops=0, sparks=0;
    for (int hz : {30,60,144}) {
        for (int n=0; n<10*hz; ++n) {
            const double t=double(n)/hz;
            int active=0;
            for (int j=0; j<pkfx::DropCount; ++j) {
                const auto p=pkfx::SampleDrop(t,j);
                Check(p.age>=0. && p.age<=1. && p.size>=0. && p.size<=1.);
                Check(std::abs(p.lateral)<=1. && std::abs(p.lift)<=1.);
                active += p.size > .05;
                ++drops;
            }
            Check(active>0);
            for (const auto& ember:pkfx::Embers) {
                const auto p=pkfx::SampleFlame(t,ember);
                Check(p.along>=0. && p.along<=100. && std::abs(p.lateral)<22.);
                Check(p.width>=0. && p.width<3. && p.height>=0. && p.height<28.);
                Check(p.rise>0. && p.rise<23. && p.extent>0. && p.extent<80.);
                ++sparks;
            }
        }
    }
    std::printf("PASS: %d spray samples, %d embers across 30/60/144 Hz.\n",drops,sparks);
}
