// From the PuchiKart project directory, link against Sim/Race.cpp.
// Pass an existing output directory to save the 120 Hz telemetry.
#include "../../Source/PuchiKart/Sim/Race.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

namespace {
constexpr int Hz = 120;
constexpr double Dt = 1. / Hz;
constexpr unsigned All = (1u << pk::Drivers) - 1u;
constexpr double Scale = 69. / 84.;
struct Scenario {
    const char* name;
    const char* map;
    pk::Build kart;
    double start, entry, speedKmh, steer;
    int side;
    double lane=0., throttle=.4;
    bool burrito=false;
};

void Require(bool ok, const char* label) {
    if (!ok) { std::fprintf(stderr,"FAIL: %s\n",label); std::exit(1); }
}

// A simple pursuit controller for the approach and the drive after recovery.
double Follow(const pk::Race& race,double lane) {
    const auto& c=race.cars[0];
    const auto p=race.CarPose(0);
    const auto goal=race.Sample(c.distance+std::clamp(c.speed*.37,5.,19.),lane);
    const double angle=std::atan2(goal.y-p.y,goal.x-p.x);
    return std::clamp(4.5*std::remainder(angle-c.heading,6.283185307179586),-1.,1.);
}

void Record(std::FILE* out, double t, const pk::Car& c, const pk::Input& u, pk::Pose p) {
    std::fprintf(out,"%.7f,0,%.6f,%.6f,%.6f,%.5f,%.6f,%.6f,%.6f,%.5f,%.5f,%.4f,%.4f,%.5f,%d,%.4f,%.5f,%.5f,%.5f,%.4f,%.4f,%.4f,%d,%d,0,%.4f,%.4f\n",
        t,p.x,p.y,p.z,3.6*c.speed,p.yaw,c.heading,p.pitch,c.distance,c.lateral,c.verticalSpeed,
        u.throttle,c.steer,c.gear,c.driftBlend,c.driftCharge,c.boost,c.airTime,c.gripBlend,
        c.compression,c.hop,c.surfaceKind,c.recoveries,c.lean,c.groundZ);
}

bool Run(const Scenario& test,const char* dir) {
    std::ifstream file(std::string("Content/Puchi/Tracks/")+test.map+".csv");
    std::string route((std::istreambuf_iterator<char>(file)),{});
    pk::Race race;
    std::array<pk::Build,pk::Drivers> grid{};
    grid[0]=test.kart;
    Require(race.LoadCsv(route.c_str()) && race.Start(grid,31) && race.surfaces.Active(),"load course");
    if (std::string(test.map)=="Canyon") {
        for (int s=0;s<race.length;++s) for (int side:{-1,1})
            Require((race.surfaces.Obstacle(s,side,race.Sample(s).halfWidth,0.,0.)==0.)==
                    race.surfaces.Cliff(s,side),"open only at the marked drops");
    }
    race.countdown=0.;
    race.autoShift=true;
    auto& c=race.cars[0];
    c.distance=test.start;
    c.lateral=test.lane;
    std::array<pk::Input,pk::Drivers> input{};
    race.StepPlayers(Dt,input,All);
    c.gear=4;
    c.speed=test.speedKmh/3.6;
    if (test.burrito) race.Give(0,pk::Item::Burrito);
    std::FILE* out=nullptr;
    if (dir) {
        out=std::fopen((std::string(dir)+"/"+test.name+".csv").c_str(),"w");
        Require(out!=nullptr,"open CSV");
        std::fprintf(out,"t,i,x,y,z,v,yaw,h,pitch,s,l,vz,gas,steer,gear,drift,charge,boost,airtime,grip,shock,hop,kind,reset,hit,lean,ground\n");
    }
    int contact=-1;
    double edge=0.,drop=0.,air=0.,lateral=0.,drift=0.,hitSpeed=0.;
    bool escaped=false;
    for (int k=0;k<10*Hz;++k) {
        const auto p=race.CarPose(0);
        if (c.impact>0 && contact<0 && escaped && c.contactSide*test.side>0) {
            contact=k;
            edge=c.distance;
            hitSpeed=3.6*c.speed;
            if (test.burrito)
                Require(c.boost>0. && c.wetness>.95 && race.surfaces.WaterFilm(edge/race.length)>.95,
                        "boosted contact in open rain");
        }
        escaped=escaped || c.distance>=test.entry;
        const bool follow=!escaped || contact>=0;
        auto& u=input[0];
        u.steer=follow?Follow(race,contact>=0?0.:test.lane):test.steer;
        u.throttle=contact>=0?1.:test.throttle;
        u.use=test.burrito && contact<0 && c.distance>=test.entry-13. && c.item==pk::Item::Burrito;
        u.drift=!follow && std::abs(test.steer)>.01;
        if (out) Record(out,k*Dt,c,u,p);
        drop=std::max(drop,c.groundZ-c.bodyZ);
        air=std::max(air,c.airTime);
        if (std::abs(c.lateral)>std::abs(lateral)) lateral=c.lateral;
        drift=std::max(drift,c.driftBlend);
        if (contact>=0 && k-contact==3*Hz) break;
        race.StepPlayers(Dt,input,All);
    }
    if (out) {
        const bool written=std::ferror(out)==0;
        Require(std::fclose(out)==0 && written,"write CSV");
    }
    const bool ok=contact>=0 && c.recoveries==0 && drop<.5 && edge>test.entry &&
        edge<test.entry+85. && c.distance>edge+65. && c.speed>20. && (!test.steer || drift>.3);
    std::printf("%s %s %s: contact %.1f m at %.1f km/h, lateral %+.1f m, air %.2f s, rescues %d, after 3 s at %.1f m and %.1f km/h, drift %.2f\n",
        test.map,test.name,ok?"OK":"FAIL",edge,hitSpeed,lateral,air,c.recoveries,c.distance,c.speed*3.6,drift);
    return ok;
}
}

int main(int argc,char** argv) {
    const Scenario cases[]={
        {"recto","Canyon",pk::TuneBuild({false,8,6,5,7,5,7,2.226*Scale,1.282*Scale},0,0),2590.,2700.,145.,0.,-1},
        {"drift","Canyon",pk::TuneBuild({true,9,9,4,8,6,9,1.865*Scale,.86*Scale},16,6),2250.,2360.,145.,.56,1},
        {"borde","Canyon",pk::TuneBuild({true,8,7,3,8,6,8,1.89*Scale,1.003*Scale},22,8),1340.,1468.,150.,0.,-1},
        {"lluvia","Rocky",pk::TuneBuild({false,6,8,7,6,6,6,2.352*Scale,1.24*Scale},21,1),2853.5,2960.5,155.,-1.,-1,3.4,1.,true}
    };
    bool ok=true;
    for (const auto& shot:cases) if (!Run(shot,argc>1?argv[1]:nullptr)) ok=false;
    return ok?0:1;
}
